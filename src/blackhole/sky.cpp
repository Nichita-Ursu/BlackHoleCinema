#include "core/scene.hpp"

namespace film {
namespace {

constexpr float sq(float x) { return x*x; }

// Impact b and radius r are in critical impact radii (3 sqrt(3) GM/c^2).
// The Schwarzschild null orbit in its own plane is v = b/r,
// v'' = -v + v^2/(sqrt(3) b), with v(0)=0 and v'(0)=1 at infinity.
// Tabulate in log |b-1| on either side of capture to resolve the extra turns.
struct Orbits {
    static constexpr int halfTurn=192, steps=3*halfTurn, rate=128;
    static constexpr int inner=12*rate+1, outer=16*rate+1;
    struct Row { float bend=0, v[steps+1]{}; };
    std::vector<Row> rows;

    Orbits():rows(inner+outer) {
        constexpr double p=3.14159265358979323846, h=p/halfTurn;
        #pragma omp parallel for schedule(static)
        for(int i=0;i<inner+outer;i++) {
            const bool captured=i<inner;
            const double logOffset=double(captured?i:i-inner)/rate-12.;
            const double b=std::max(.001,1+(captured?-1:1)*std::exp(logOffset));
            const double k=1/(std::sqrt(3.)*b);
            auto accel=[k](double v){return v*(k*v-1);};
            Row& row=rows[i];
            // Strong-deflection limit for rays still winding after three images.
            row.bend=float(-logOffset-.40023004);
            double v=0, d=1;
            for(int j=1;j<=steps;j++) {
                const double a1=accel(v), d2=d+.5*h*a1;
                const double a2=accel(v+.5*h*d), d3=d+.5*h*a2;
                const double a3=accel(v+.5*h*d2), d4=d+h*a3;
                const double a4=accel(v+h*d3), old=v;
                v+=(h/6)*(d+2*d2+2*d3+d4);
                d+=(h/6)*(a1+2*a2+2*a3+a4);
                row.v[j]=float(v);
                if(v<=0) {
                    row.bend=float(h*(j-v/(v-old))-p);
                    // Continue the zero crossing for interpolation at infinity.
                    for(int l=j+1;l<=steps;l++) row.v[l]=float(v-h*(l-j));
                    break;
                }
                if(v>=2.59807621*b) {
                    std::fill(row.v+j+1,row.v+steps+1,float(2.59807621*b));
                    break;
                }
            }
        }
    }

    struct Path {
        const Row* row;
        float f, scale, bend, derivative;
        // The two derivatives give the texture footprint without tracing neighbours.
        float sample(float angle,float& db,float& da) const {
            const float t=angle*(halfTurn/pi);
            const int i=std::min(int(t),steps-1);
            const float* a=row[0].v+i;
            const float* b=row[1].v+i;
            const float u=mix(a[0],a[1],t-i), v=mix(b[0],b[1],t-i);
            db=(v-u)*scale;
            da=mix(a[1]-a[0],b[1]-b[0],f)*(halfTurn/pi);
            return mix(u,v,f);
        }
    };

    Path trace(float b) const {
        const float offset=std::max(6.15e-6f,std::abs(b-1));
        const float t=(12+std::log(offset))*rate;
        const int i=std::clamp(int(t),0,(b<1?inner:outer)-2);
        const Row* r=rows.data()+(b<1?0:inner)+i;
        const float f=sat(t-i), scale=(b<1?-rate:rate)/offset;
        return {r,f,scale,mix(r[0].bend,r[1].bend,f),(r[1].bend-r[0].bend)*scale};
    }
};

// A periodic polar map of emissivity and optical depth. Long magnetic strands
// follow a common distorted sheet, while smaller eddies shred their edges.
// Filtering the radiance *after* forming the narrow ridges preserves their energy.
struct Plasma {
    struct Noise {
        std::vector<float> lattice;
        Noise():lattice(512*256) {
            for(uint32_t i=0;i<lattice.size();i++) lattice[i]=4.6f*rnd(i+0x7a65301u)-2.3f;
        }
        float operator()(float turn,float r,int cycles) const {
            const float x=turn*cycles;
            const int ix=int(std::floor(x)), iy=int(std::floor(r));
            const int a=ix&(cycles-1), b=(ix+1)&(cycles-1);
            const float* low=lattice.data()+(iy&255)*512;
            const float* high=lattice.data()+((iy+1)&255)*512;
            const float u=smooth(0,1,x-ix), v=smooth(0,1,r-iy);
            return mix(mix(low[a],low[b],u),mix(high[a],high[b],u),v);
        }
    };
    struct Texel { uint16_t light, dust; };
    struct Gas { float light, dust; };
    struct Level { int w,h; std::vector<Texel> tex; };
    static constexpr int last=12, width=2048, height=4096;
    Level levels[last+1];

    static Texel turbulence(const Noise& n,float a,float r) {
        const float tide=n(a+.045f*r,3.8f*r+7,4);
        const float roll=n(a-.014f*tide,8.5f*r+31,16);
        const float curl=n(a+.011f*roll,19*r+.46f*tide+84,32);
        const float tuft=n(a-.004f*curl,48*r+.64f*roll+109,128);
        const float wisp=n(a+.0016f*tuft,119*r+.55f*curl+183,256);
        const float fuzz=n(a+.001f*wisp,264*r+.58f*tuft+28,512);
        const float s=a+.024f*tide-.009f*roll+.003f*curl+.0009f*tuft;
        const float z=r+.026f*tide+.012f*roll+.0055f*curl+.0021f*tuft
                       +.00086f*wisp+.00042f*fuzz;
        const float a0=n(s-.07f*z,5.7f*z+51,4);
        const float a1=n(s+.038f*z,13*z+136,8);
        const float a2=n(s-.066f*z,29*z+192,16);
        const float a3=n(s+.071f*z,62*z+77,32);
        const float a4=n(s-.019f*z,127*z+35,64);
        const float a5=n(s+.094f*z,261*z+98,128);
        const float a6=n(s,537*z+214,256);
        const float ropes=.42f*a0+.5f*a1+.48f*a2+.41f*a3+.34f*a4+.25f*a5+.17f*a6;
        const float eddies=.42f*roll+.37f*curl+.26f*tuft+.21f*wisp+.14f*fuzz;
        const float folds=n(s-.18f*z,17*z+.48f*curl+11,32);
        const float soot=.67f*folds+.68f*eddies-.34f*a2+.35f*a4-.28f*a5;
        const float dust=smooth(.08f,1.6f,soot);
        const float strands=1.36f/(1+sq(4.6f*(a3+.32f*a2+.18f*a5)))
                            +.85f/(1+sq(5.8f*(a5+.29f*a4+.24f*a6)));
        const float flux=std::exp(.82f*ropes+.36f*eddies-.33f)*(.75f+strands)*(1-.92f*dust);
        return {uint16_t(std::min(65535.f,flux*8192)),uint16_t(dust*65535)};
    }

    Plasma() {
        const Noise noise;
        for(int i=0;i<=last;i++) {
            Level& dst=levels[i];
            // Start with a radial-only reduction: the most compressed images
            // still have substantial resolution along the arc.
            dst.w=width>>std::max(0,i-1);
            dst.h=height>>i;
            dst.tex.resize(dst.w*dst.h);
            #pragma omp parallel for schedule(static)
            for(int y=0;y<dst.h;y++) for(int x=0;x<dst.w;x++) {
                Texel& out=dst.tex[y*dst.w+x];
                if(i==0) {
                    out=turbulence(noise,(x+.5f)/width,(y+.5f)/1024-.5f);
                } else {
                    const Level& src=levels[i-1];
                    const int step=i==1?0:1;
                    const Texel* t=src.tex.data()+2*y*src.w+(x<<step);
                    const Texel* u=t+src.w;
                    out={uint16_t((t[0].light+t[step].light+u[0].light+u[step].light+2)/4),
                         uint16_t((t[0].dust+t[step].dust+u[0].dust+u[step].dust+2)/4)};
                }
            }
        }
    }

    static Gas blend(Gas a,Gas b,float t) { return {mix(a.light,b.light,t),mix(a.dust,b.dust,t)}; }
    static Gas read(Texel c) { return {c.light*(1.f/8192),c.dust*(1.f/65535)}; }
    static Gas sample(const Level& l,float u,float v) {
        const float x=u*l.w-.5f, y=v*l.h-.5f;
        const int ix=int(std::floor(x)), iy=int(std::floor(y));
        const int a=ix&(l.w-1), b=(ix+1)&(l.w-1);
        const Texel* lo=l.tex.data()+std::clamp(iy,0,l.h-1)*l.w;
        const Texel* hi=l.tex.data()+std::clamp(iy+1,0,l.h-1)*l.w;
        return blend(blend(read(lo[a]),read(lo[b]),x-ix),
                     blend(read(hi[a]),read(hi[b]),x-ix),y-iy);
    }
    Gas lookup(float angle,float logRadius,float da,float dr) const {
        const float u=angle/tau, v=.25f*(logRadius+.5f);
        const float spread=std::max(dr*1024,da*(width/tau));
        const float lod=std::min(float(last),std::log2(std::max(1.f,.82f*spread)));
        const int i=std::min(int(lod),last-1);
        return blend(sample(levels[i],u,v),sample(levels[i+1],u,v),lod-i);
    }
};

// World-space catalogue in padded 3D bins. Neither cubemap boundaries nor
// changes of camera orientation can create or extinguish individual stars.
struct Firmament {
    static constexpr int cells=98, scale=48, side=32;
    static constexpr float pad=.008f;
    struct Star { V dir, color; float variance; int next; };
    std::vector<int> heads;
    std::vector<Star> stars;
    std::vector<float> noise;

    static int cell(float x) { return int((1+x)*scale)+1; }
    static int bin(int x,int y,int z) { return (x*cells+y)*cells+z; }
    void add(V dir,V color,float size) {
        for(int i=cell(dir.x-pad);i<=cell(dir.x+pad);i++)
        for(int j=cell(dir.y-pad);j<=cell(dir.y+pad);j++)
        for(int k=cell(dir.z-pad);k<=cell(dir.z+pad);k++) {
            int& head=heads[bin(i,j,k)];
            stars.push_back({dir,color,sq(size),head});
            head=int(stars.size())-1;
        }
    }
    Firmament():heads(cells*cells*cells,-1),noise(side*side*side) {
        Rng rng{0x372b2ee7u};
        for(float& n:noise) n=rng.range(-1,1);
        stars.reserve(180000);
        for(int i=0;i<24500;i++) {
            const V dir=rng.unit();
            const float p=rng.next(), q=sq(sq(sq(p))), u=sq(sq(q));
            const float flux=.017f+.135f*q+.52f*u+1.54f*sq(sq(u));
            const float hue=rng.next();
            const V tint=hue<.28f?mix(V{1,.55f,.29f},V{1,.95f,.86f},hue/.28f)
                                  :mix(V{1,.97f,.93f},V{.51f,.72f,1},(hue-.28f)/.72f);
            add(dir,tint*flux,rng.range(.00016f,.00030f)+.00013f*u);
        }
        for(int i=0;i<155;i++) {
            const V center=rng.unit();
            const float extent=rng.range(.009f,.044f);
            const int count=15+int(rng.next()*60);
            for(int j=0;j<count;j++) {
                const float radius=extent*sq(rng.next());
                const V dir=norm(center+radius*rng.unit());
                const V color=V{.62f,.78f,1}*rng.range(.006f,.065f);
                add(dir,color,rng.range(.00015f,.00025f));
            }
        }
    }
    float cloud(V p) const {
        const int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));
        const float a=smooth(0,1,p.x-x),b=smooth(0,1,p.y-y),c=smooth(0,1,p.z-z);
        auto row=[&](int j,int k) {
            const float* n=noise.data()+side*((j&31)+side*(k&31));
            return mix(n[x&31],n[(x+1)&31],a);
        };
        return mix(mix(row(y,z),row(y+1,z),b),mix(row(y,z+1),row(y+1,z+1),b),c);
    }
    V light(V dir,V radial,float dr,float dt) const {
        const float bulk=cloud(dir*3.7f), wisps=cloud(dir*12+V{4,9,2});
        const float mist=sat(.36f+.62f*bulk+.32f*wisps+.16f*cloud(dir*31));
        const float patch=sq(mist)*(.26f+.74f*smooth(-.4f,.68f,cloud(dir*6.8f)));
        V result=V{.00079f,.00125f,.00228f}+V{.00081f,.00137f,.0025f}*mist
                +V{.0061f,.0067f,.0091f}*patch;
        const float spread=std::max(dr,dt);
        if(spread>=.0043f) return result;
        const float fade=1-smooth(.0025f,.0043f,spread);
        const V tangent=cross(dir,radial);
        const float vr=sq(.54f*dr), vt=sq(.54f*dt);
        const int first=heads[bin(cell(dir.x),cell(dir.y),cell(dir.z))];
        for(int i=first;i>=0;i=stars[i].next) {
            const Star& star=stars[i];
            const V d=star.dir-dir;
            const float sr=vr+star.variance, st=vt+star.variance;
            const float d2=sq(dot(d,radial))/sr+sq(dot(d,tangent))/st;
            if(d2>=11) continue;
            const float gain=std::min(1.12f,(sq(.00032f)+star.variance)/std::sqrt(sr*st));
            result+=star.color*(fade*gain*(std::exp(-.5f*d2)-.00408677f));
        }
        return result;
    }
};

struct Tables { Orbits lens; Plasma plasma; Firmament sky; };
const Tables& tables() {
    static const Tables t;
    return t;
}

} // namespace

struct Sky::Data {
    const Tables& atlas;
    View view;
    float pixel, sinTilt, cosTilt, sinRoll, cosRoll, time;
    Data(const View& v,float t,int h):atlas(tables()),view(v),pixel(1/(v.radius*h)),
        sinTilt(std::sin(rad(v.tilt))),cosTilt(std::cos(rad(v.tilt))),
        sinRoll(std::sin(rad(v.roll))),cosRoll(std::cos(rad(v.roll))),time(t) {}

    V background(V ray,float b,const Orbits::Path& path) const {
        const float c=dot(view.center,ray);
        const V toward=view.center-ray*c;
        const float s=std::max(len(toward),1.e-7f);
        const V inward=toward/s;
        const float cs=std::cos(path.bend), sn=std::sin(path.bend);
        const V dir=ray*cs+inward*sn;
        // Radial compression and tangential magnification of the sensor PSF.
        const float dr=pixel*(s/b*dot(ray,view.forward)/dot(view.center,view.forward)-path.derivative);
        const float dt=(pixel/b)*std::abs(s*cs-c*sn);
        return atlas.sky.light(dir,inward*cs-ray*sn,dr,dt);
    }

    V shade(V ray) const {
        // Use the inverse rectilinear projection, including principal-point offset.
        // The critical curve stays circular even far from the optical axis.
        const float project=view.focal/std::max(dot(ray,view.forward),1.e-6f);
        const float u=(project*dot(ray,view.right)-view.hx)/view.radius;
        const float v=(project*dot(ray,view.top)-view.hy)/view.radius;
        const float b=std::sqrt(u*u+v*v);
        if(b<.5f*sinTilt) return {};
        const float x=(u*cosRoll+v*sinRoll)/b, y=(v*cosRoll-u*sinRoll)/b;
        const auto path=atlas.lens.trace(b);
        if(b>23) return background(ray,b,path);

        // In the ray plane the height/radius above the equator is
        // A sin(phase-angle). Equatorial crossings therefore alternate every pi.
        const float A=std::sqrt(sq(sinTilt)+sq(y*cosTilt));
        const float phase=std::atan2(sinTilt,-y*cosTilt);
        const float azimuth=std::atan2(-y,x*sinTilt);
        const float along=x*cosTilt;
        V result{}, trans(1);
        for(int image=0;image<3;image++) {
            const float crossing=phase+image*pi;
            if(image && (b<=1 || crossing-.019f/A>pi+path.bend)) break;
            const float resolved=image==0?1.f:smooth(.35f,1.8f,(b-1)/pixel);
            const float strength=image==0?1.f:(image==1?.49f:.39f);
            // A tenuous cooler skin precedes the dense midplane on each visit.
            // The first-order cone displacement is in orbital angle, so its
            // apparent thickness varies across the image, including the caustic.
            for(int skin=1;skin>=0;skin--) {
                const float lift=skin?.019f/A:0;
                float db,da;
                const float vr=path.sample(crossing-lift,db,da);
                if(vr<=b/22 || vr>=b/.73f) continue;
                const float r=b/vr, invR=vr/b, root=std::sqrt(invR);
                const float slope=(sinTilt+lift*y*cosTilt)/(A*A);
                const float radial=pixel*(1/b-db/vr);
                const float tangent=-pixel*da*along*slope/(vr*b);
                const float dr=std::sqrt(sq(radial)+sq(tangent));

                // Keplerian advection with a small inward drift. The reference
                // epoch keeps the winding of the texture moderate over the shot.
                const float orbit=invR*root;
                const float travel=(time-12)*orbit*(skin?.305f:.355f);
                const float theta=azimuth+image*pi+lift*along-travel+(skin?1.73f:0);
                const float dx=1.5f*travel*radial, dy=1.5f*travel*tangent-pixel*slope/b;
                const float angleFoot=std::sqrt(dx*dx+dy*dy+sq(.009f*orbit));
                float logR=std::log(r);
                auto gas=atlas.plasma.lookup(theta,logR+.005f*travel,angleFoot,dr);
                // Partially corotating magnetic domains: a second, much less
                // sheared field breaks up long streaks in the brightest arcs.
                if(!skin && dr<.18f){
                    const float phi=azimuth+image*pi-.14f*time-.21f*travel;
                    const V eddy{std::cos(phi),std::sin(phi),logR*1.48f};
                    const float large=atlas.sky.cloud(eddy*8+V{7,4,time*.09f});
                    const float medium=atlas.sky.cloud(eddy*28+V{large,9,large*1.2f});
                    const float small=atlas.sky.cloud(eddy*68+V{3,medium,17});
                    const float d=.95f*large+.67f*medium*(1-smooth(.009f,.04f,dr))
                                +.44f*small*(1-smooth(.004f,.016f,dr));
                    float wisps=smooth(.05f,.82f,d)*(1-smooth(.026f,.16f,dr));
                    gas.light*=1-.79f*wisps;
                    gas.dust=mix(gas.dust,1.f,.68f*wisps);
                }

                // A softened plunging edge near the ISCO, thermal falloff and
                // a tempered Doppler boost (the observed band is not bolometric).
                const float edge=r+.029f*(gas.light-1)-.067f*gas.dust;
                const float blur=.32f*std::min(.72f,dr);
                float envelope=resolved*smooth(.73f,.89f,r)*smooth(.823f-blur,1.18f+blur,edge)
                               *(1-smooth(14,22,r));
                if(image==0 && y<0) {
                    // Model the loss of the hot photosphere at grazing incidence
                    // through the cool near rim. Tangential lanes stay visible.
                    const float depth=r*sinTilt*sq(y/A);
                    envelope*=1-smooth(.26f,.79f,depth*(1+.21f*gas.dust-.038f*sat(gas.light)));
                }
                const float velocity=.43869134f*along*vr*root;
                const float doppler=1/(1-velocity);
                const float gain=doppler*doppler*(1.055f-.15f*invR);
                const float rim=1/(1+sq((edge-1.236f)/(.105f+blur)));
                const float flux=1.94f*envelope*(1+.28f*rim)/((.91f+r*r)*(1+.047f*r*r));
                const float column=.91f+.129f/(.24f+A*vr);
                const float light=flux*gas.light*gain*column*strength*(skin?.136f:1);
                const float heat=sat(.891f*root+.28f*velocity+.077f*(gas.light-1)
                                   +.045f*rim-.103f*gas.dust-(skin?.095f:0));
                const V tint{1,.124f+.629f*sq(heat),.018f+.46f*sq(sq(heat))};
                result+=trans*tint*light;
                const float opacity=skin?(.035f+.84f*gas.dust)/(1+.006f*r*r*r)
                        :(.76f+.12f*sat(gas.light)+.11f*gas.dust)/(1+.014f*r*r*r);
                trans=trans*(V(1)-V{.945f,1,1.01f}*(opacity*envelope));
            }
        }

        // Higher orders are unresolved: convolve a narrow line with the pixel
        // footprint at constant integrated energy. Foreground gas can eclipse it.
        const float width=std::sqrt(sq(.00131f)+sq(.43f*pixel));
        const float ring=(b-1.00145f)/width;
        if(std::abs(ring)<4) {
            const float light=(1.37f+.67f*along)*(.00131f/width)*std::exp(-.5f*ring*ring);
            result+=trans*V{1,.648f+.12f*along,.28f+.10f*along}*light;
        }
        if(b>1) result+=trans*background(ray,b,path);
        // Smooth shoulder for the few caustic knots above display-white.
        if(result.x>3) result*=(3+(result.x-3)/(1+.32f*(result.x-3)))/result.x;
        return result;
    }
};

Sky::Sky(const View& view,float t,int height):data(std::make_shared<Data>(view,t,height)) {}
V Sky::radiance(V unitRay) const { return data->shade(unitRay); }

} // namespace film
