#include "core/scene.hpp"
#include "events.hpp"

namespace film {
namespace {
using namespace breakup;

constexpr Mat alloy{Finish::Steel,{.54f,.58f,.64f},.77f,.29f};
constexpr Mat plate{Finish::Paint,{.68f,.72f,.75f},.14f,.39f};
constexpr Mat ceramic{Finish::Ceramic,{.81f,.83f,.84f},.07f,.46f};
constexpr Mat black{Finish::Carbon,{.05f,.061f,.074f},.24f,.55f};
constexpr Mat stripe{Finish::Paint,{.91f,.29f,.026f},.12f,.34f};
constexpr Mat blanket{Finish::Insulation,{.77f,.39f,.11f},.63f,.45f};

// Chipped paint above a dark backing, with bare metal along the torn edge.
// The two broken corners differ on every piece, including the reverse side.
void shard(Mesh& m,V p,Rot r,float size,Mat face,Rng& rng,bool close){
    float w=rng.range(.18f,.33f),thick=rng.range(.028f,.066f);
    auto at=[&](float a,float b,float c){return p+r*V{a,b,c}*size;};
    V rim[]{at(-.5f,-w,0),at(.26f,-w,0),at(.5f,-w*rng.next(),0),
            at(.5f-rng.range(.02f,.22f),w,0),at(-.32f,w,0),at(-.5f,w*rng.next(),0)};
    V lift=r.z*(size*thick);
    for(int i=0;i<6;i++){
        V a=rim[i],b=rim[(i+1)%6];
        m.quad(a,b,b+lift,a+lift,alloy);
        m.tri(p+lift,a+lift,b+lift,face);
        m.tri(p,b,a,black);
    }
    if(!close)return;
    // Reinforcing runners and a flush yellow witness stripe survive the tear.
    for(int i=0;i<2;i++){
        float h=(i?1.f:-1.f)*.61f*w;
        m.box(at(-.08f,h,-.032f),V{.68f,.045f,.069f}*size,alloy,r);
        m.tube(at(-.22f,h,thick),at(-.22f,h,thick+.014f),.027f*size,.021f*size,black,8);
    }
    m.box(at(-.29f,0,thick+.001f),V{.086f,1.97f*w,.003f}*size,stripe,r);
    m.box(at(.026f,0,thick+.001f),V{.28f,.032f,.003f}*size,black,r);
}

void hardware(Mesh& m){
    uint32_t id=uint32_t(m.parts.size());
    Rng rng{hash32(id+62031u)};
    Fault source=packet(id);
    bool close=foreground(id),early=id%32<8;
    // Start under the skin. Nothing is created or culled when a joint fails.
    V out=norm({0,source.site.y,source.site.z});
    float depth=early?rng.range(.47f,.72f)*len(source.site-X*source.site.x):rng.range(1.7f,3.1f);
    if(source.module==2)depth=rng.range(1.02f,1.79f); // 3.79 m service tunnel
    V p=X*(source.site.x+rng.range(-1.8f,1.8f))+out*depth;
    p+=cross(X,out)*rng.range(-1.45f,1.45f);
    m.begin(source.module,Kind::Chip,p);
    V axis=rng.unit();
    Rot r=turn(axis,rng.range(0,tau));
    float u=rng.next(),scale=early?.25f+1.2f*u*u:.54f+3.45f*u*u;
    if(close)scale=rng.range(1.65f,2.48f);
    float type=rng.next();
    if(close || type<.38f){
        Mat finish=close?plate:(rng.next()<.55f?ceramic:alloy);
        shard(m,p,r,scale,finish,rng,close);
    }else if(type<.59f){
        // Snapped tie rod, retaining the hexagonal compression fitting.
        V arm=r.x*scale;
        float bore=rng.range(.044f,.097f)*scale;
        m.tube(p-.5f*arm,p+.49f*arm,bore,bore*.84f,alloy,5);
        m.tube(p-.44f*arm,p-.27f*arm,bore*1.73f,bore*1.73f,black,6,true,false);
    }else if(type<.77f){
        m.clips.push_back({Pose{r,p},scale,m.active});
    }else{
        // Crumpled multilayer foil: a ridge and two oblique flanges.
        float fold=rng.range(.12f,.41f);
        auto at=[&](float a,float b,float c){return p+r*V{a,b,c}*scale;};
        V a=at(-.43f,-.08f,0),b=at(.5f,.02f,0);
        m.quad(a,b,at(.23f,.24f,fold),at(-.39f,.16f,fold*.4f),blanket);
        m.quad(b,a,at(-.31f,-.27f,fold*.8f),at(.38f,-.14f,fold*.25f),blanket);
        m.quad(a,b,at(.43f,.02f,-.035f),at(-.41f,-.08f,-.035f),alloy);
    }
}

// Two irregular latitude rings and broken poles, flat shaded so even small
// tumbling grains get changing glints against the distant sky.
void stone(Mesh& m,Rng& rng,V p,float radius){
    m.begin(-1,Kind::Rock,p);
    V scale=V{rng.range(.75f,1.32f),rng.range(.61f,.93f),rng.range(.67f,1.12f)}*radius;
    V a[7],b[7];
    V top=p+scale*V{.1f,1,.15f},bottom=p+scale*V{-.11f,-1,.1f};
    for(int i=0;i<7;i++){
        float theta=i*tau/7;
        auto sample=[&](float angle,float y){
            float f=rng.range(.63f,1.08f);
            return p+scale*V{f*std::cos(angle),y,f*std::sin(angle)};
        };
        a[i]=sample(theta,rng.range(.13f,.58f));
        b[i]=sample(theta+.31f,rng.range(-.53f,-.18f));
    }
    float reflectance=rng.range(.11f,.34f);
    Mat dust{Finish::Carbon,V{.93f,.84f,.77f}*reflectance,.08f,.79f};
    auto facet=[&](auto&& self,V a,V b,V c,int level)->void{
        if(level==0){
            Mat surface=dust;
            surface.color*=.72f+.55f*rnd(hash32(uint32_t(m.tris.size())));
            m.tri(a,b,c,surface);return;
        }
        auto split=[&](V a,V b){
            V v=(a+b)*.5f-p;
            float rough=.09f*std::sin(v.x*11+v.y*9-v.z*7);
            return p+norm(v)*(len(v)+len(a-b)*(.052f+rough));
        };
        V d=split(a,b),e=split(b,c),f=split(a,c);
        self(self,a,d,f,level-1);self(self,d,b,e,level-1);
        self(self,d,e,f,level-1);self(self,f,e,c,level-1);
    };
    for(int i=0;i<7;i++){
        int j=(i+1)%7,l=radius>.45f?2:0;
        facet(facet,top,a[j],a[i],l);
        facet(facet,a[i],a[j],b[j],l);facet(facet,b[j],b[i],a[i],l);
        facet(facet,bottom,b[i],b[j],l);
    }
}
} // namespace

Mesh clipPrototype(){
    Mesh m;
    m.begin(0,Kind::Chip,{});
    m.box({},V{.86f,.28f,.22f},black,{},.025f);
    m.box(.134f*Z,V{.63f,.29f,.051f},alloy,{},.008f);
    for(float x:{-.21f,.21f})m.beam({x,0,.14f},{x,0,.19f},.065f,black,6);
    m.box({-.06f,0,.162f},{.064f,.277f,.012f},stripe);
    return m;
}

void fragments(Mesh& m){
    for(int i=0;i<512;i++)hardware(m);
    // Coasting material outside the vehicle's frame. Positions refer to 10 s.
    Rng rock{0x1ce6u};
    stone(m,rock,{-79,57,118},1.75f);
    stone(m,rock,{167,-71,55},2.45f);
    stone(m,rock,{33,-42,94},.72f);
    stone(m,rock,{-153,31,-48},1.27f);
    for(int i=0;i<25;i++){
        V p{rock.range(-180,135),rock.range(-34,35),rock.range(26,69)};
        if(std::abs(p.y)<10)p.y=std::copysign(10.f,p.y);
        float size=rock.range(.044f,.19f);
        stone(m,rock,p,size);
    }
}
} // namespace film
