#include "core/scene.hpp"
#include "events.hpp"

namespace film {
namespace {
using namespace breakup;

constexpr float width(int i){return edge[i+1]-edge[i];}
constexpr float station(int i){return (edge[i]+edge[i+1])*.5f;}
constexpr float derivativeStep=.008f;
const V radial=norm({1,.36f,-.295f});

// One clock for attachments and loose bodies. The final dolly is in the camera.
float phase(float t){
    return t<=25?t:25+1.1f*(1-std::exp(-(t-25)/1.1f));
}

// Integral of a smoothstep in angular velocity, followed by unpowered drift.
float drift(float age,float rise){
    float x=sat(age/rise);
    return rise*x*x*x*(1-.5f*x)+std::max(0.f,age-rise);
}

float correction(float u){
    float sum=0;
    for(int i=0;i<3;i++){
        float age=u-rcs[i];
        if(age>0)sum+=(i==1?-1.f:1.f)*smooth(0,duration[i],age)*std::exp(-.92f*age);
    }
    return sum;
}

Rot attitude(float u){
    float a=u-10,run=drift(a,3.6f),load=smooth(10,14,u),jet=correction(u);
    float pitch=.055f*u+1.17f*run+.55f*load*std::sin(.59f*a)-.26f*jet;
    float yaw=.08f*u+1.11f*run+.92f*load*std::sin(.49f*a)+.31f*jet;
    float roll=.16f*u+3.95f*run+.82f*load*std::sin(.81f*a)-.83f*jet;
    return turn(Z,rad(pitch))*turn(Y,rad(yaw))*turn(X,rad(roll));
}

// Small bending and twisting modes, with stations on opposite sides of the
// middle bearing moving in opposite directions. Positions follow the bearings.
Rot flex(int i,float u){
    float s=station(i)*.01f,load=smooth(9.85f,19.8f,u);
    float bend=load*s*(3.15f+.82f*std::sin(1.85f*u))+.48f*s*correction(u);
    float yaw=load*(s*(1.8f+.6f*std::cos(1.56f*u))+.31f*std::sin(2.3f*u+2*s));
    float twist=load*(2.8f*s+1.12f*std::sin(2.08f*u-2*s));
    return turn(Z,rad(bend))*turn(Y,rad(yaw))*turn(X,rad(twist));
}

V joined(int j,float u,Rot a,Rot b){
    float play=smooth(14.8f,sever[j],u)*(.32f+.09f*std::sin(4.3f*u+j));
    return a.x*(.5f*width(j)+play)+b.x*(.5f*width(j+1));
}

V angularVelocity(Rot before,Rot now){
    return (cross(before.x,now.x)+cross(before.y,now.y)+cross(before.z,now.z))
           *(.5f/derivativeStep);
}

float unlatched(int i){
    if(i==0)return sever[0];
    if(i==4)return sever[3];
    return std::max(sever[i-1],sever[i]);
}

struct Separation {
    V link[4],speed[4],spin[5];
    Rot orientation[5];

    Separation(){
        for(int j=0;j<4;j++){
            auto connected=[j](float u){
                Rot r=attitude(u);
                return joined(j,u,r*flex(j,u),r*flex(j+1,u));
            };
            link[j]=connected(sever[j]);
            speed[j]=(link[j]-connected(sever[j]-derivativeStep))/derivativeStep;
        }
        for(int i=0;i<5;i++){
            float u=unlatched(i),prev=u-derivativeStep;
            orientation[i]=attitude(u)*flex(i,u);
            spin[i]=angularVelocity(attitude(prev)*flex(i,prev),orientation[i]);
        }
    }
};

// Radial geodesic deviation, initially at rest in the joint frame. Here
// exp(-age) is the ratio of the two remaining free-fall times (see docs).
float opening(int j,float age){
    float scale=.8f*std::exp(age/3)+.2f*std::exp(-4*age/3);
    return (station(j+1)-station(j))*(scale-1);
}

// Perpendicular tides have the opposite sign. Modulate the coasting offset
// by the zero-initial-velocity transverse solution 2*w^(1/3) - w^(2/3).
V focus(V d,float age){
    if(age<=0)return d;
    float f=1-std::exp(-age/3);
    return d+(radial*dot(radial,d)-d)*(f*f);
}

struct Formation {
    Pose hull[5];
    float tide[5]{};

    explicit Formation(float u){
        static const Separation release;
        // Bearing recoil, in m/s and degrees/s. Only the radial component of
        // the growing separation is attributed to the gravitational gradient.
        constexpr V shear[]{{0,3.8f,-2.2f},{0,-7.4f,3.1f},{0,6.2f,3.4f},{0,-5.3f,-2.6f}};
        constexpr V torque[]{{9,-2,-2.1f},{-14,4.6f,4},{19,-5,-6},{-13,-6,5},{8,4.5f,-4.4f}};
        const Rot base=attitude(u);
        V center[5]{},mean{};
        float common=0;
        for(int i=0;i<5;i++){
            float age=u-unlatched(i);
            if(age<=0)hull[i].r=base*flex(i,u);
            else {
                V angle=release.spin[i]*age+torque[i]*rad(drift(age,.36f));
                hull[i].r=turn(angle,len(angle))*release.orientation[i];
            }
            if(i>0){
                int j=i-1;
                float elapsed=u-sever[j];
                V step;
                tide[i]=tide[j];
                if(elapsed<=0)step=joined(j,u,hull[j].r,hull[i].r);
                else {
                    V coast=release.link[j]+release.speed[j]*elapsed+shear[j]*drift(elapsed,.28f);
                    step=focus(coast,elapsed);
                    tide[i]+=opening(j,elapsed);
                }
                center[i]=center[j]+step;
            }
            mean+=center[i]*width(i);
            common+=tide[i]*width(i);
        }
        mean=mean/246.f;
        for(int i=0;i<5;i++){
            tide[i]-=common/246.f;
            hull[i].d=center[i]-mean+radial*tide[i]-hull[i].r.x*station(i);
        }
    }

    // Fragments leaving a joint sample both neighbouring accelerations. This
    // keeps a trail across the opening instead of two rigid clouds of debris.
    float field(float x)const{
        int i=0;
        while(i<3 && x>station(i+1))i++;
        return mix(tide[i],tide[i+1],sat((x-station(i))/(station(i+1)-station(i))));
    }
};

// The motion pass alternates shutter endpoints for every part. Memoize just
// those two samples; all evaluation, including launch conditions, is stateless.
const Formation& formation(float u){
    struct Sample {float time; Formation value;};
    thread_local Sample cache[2]{{0,Formation(0)},{0,Formation(0)}};
    thread_local int next=0;
    for(const auto& s:cache)if(s.time==u)return s.value;
    Sample& s=cache[next];
    next^=1;
    s={u,Formation(u)};
    return s.value;
}

bool mainMast(const Part& p){return p.kind==Kind::Antenna && std::abs(p.pivot.x-48)<5;}
bool tank(const Part& p){
    return p.kind==Kind::Panel && p.module==1 && std::abs(p.pivot.x+50)<.01f;
}

float wingFailure(const Part& p){
    // Each folded wing has a yoke and two leaves sharing a common pivot.
    float across=sat((p.pivot.x+21)/31);
    return p.pivot.z>0 ? 18.39f+1.74f*across : 19.59f+1.8f*(1-across);
}

float releaseTime(const Part& p){
    uint32_t k=hash32(p.id+137u);
    float choice=rnd(k),delay=rnd(k+1);
    switch(p.kind){
    case Kind::Antenna: return mainMast(p)?mastBreak:17.2f+4.7f*delay;
    case Kind::Radiator: return wingFailure(p)+.31f*delay;
    case Kind::Panel:
        if(tank(p))return p.pivot.y>0?21.95f+1.1f*delay:32;
        // Two visible lab panels: the grille beside the mast, then the window bank.
        if(p.module==3 && p.pivot.z>0 && p.pivot.y>0){
            if(std::abs(p.pivot.x-49.74f)<.05f)return 16.52f;
            if(std::abs(p.pivot.x-43.87f)<.05f)return 17.38f;
        }
        if(choice<.17f)return 16.28f+3.98f*delay;
        if(choice<.61f)return unlatched(p.module)-.95f+2.1f*delay;
        break;
    case Kind::Truss:
        if(choice<.32f)return unlatched(p.module)-.3f+1.48f*delay;
        break;
    case Kind::Chip:
        if(foreground(p.id))return packet(p.id).time+.05f+.17f*((p.id/256)%2);
        return packet(p.id).time-.13f+delay*(p.id%32<8?.62f:.94f);
    default: break;
    }
    return 32;
}

Pose about(Rot r,V pivot){return {r,pivot-r*pivot};}

Pose attached(const Formation& f,const Part& p,float u,float detach){
    Pose carrier=f.hull[p.module];
    if(p.kind==Kind::Antenna){
        float amplitude=smooth(10,detach,u),a=u-detach;
        float bend=rad(amplitude*(-9.5f+3.6f*std::sin(4.7f*a)+1.5f*std::sin(10*a)));
        float sway=rad(amplitude*(3.7f*std::sin(3.8f*a+1.3f)));
        return carrier*about(turn(Z,bend)*turn(X,sway),p.pivot);
    }
    if(p.kind==Kind::Radiator){
        float side=p.pivot.z<0?-1.f:1.f;
        float bend=smooth(11.5f,wingFailure(p),u)*(4.7f+3.5f*std::sin(3.7f*u+.052f*p.pivot.x));
        return carrier*about(turn(X,side*rad(bend)),p.pivot);
    }
    if(p.kind==Kind::Panel && !tank(p) && u>detach-1.3f){
        V out=norm({0,p.pivot.y,p.pivot.z});
        if(dot(out,out)<.5f)out=Z;
        float lift=smooth(detach-1.3f,detach,u)*(.48f+.23f*std::cos((u-detach)*14));
        Pose flap=about(turn(cross(X,out),rad(11*lift)),p.pivot);
        flap.d+=out*lift;
        return carrier*flap;
    }
    return carrier;
}

Pose loose(const Formation& now,const Part& p,float u,float start){
    // Sample the actual hinged attachment, including its tangential velocity.
    Formation at(start),before(start-derivativeStep);
    Pose a=attached(at,p,start,start),b=attached(before,p,start-derivativeStep,start);
    V center=p.pivot;
    if(mainMast(p))center+=16*Y;
    if(p.kind==Kind::Radiator && std::abs(center.z)<19){
        center.z+=std::copysign(11.f,center.z);
        center.y+=center.y>0?7.f:-4.f;
    }
    float age=u-start;
    V here=a*center;
    V v=(here-b*center)/derivativeStep;
    V spin=angularVelocity(b.r,a.r);
    Rng rng{hash32(p.id+3771u)};
    V normal=norm({0,center.y,center.z});
    V kick=norm(normal+.46f*rng.unit());
    float speed=rng.range(3,8.2f),rate=rng.range(.4f,1.45f);
    if(p.kind==Kind::Chip){
        speed=rng.range(9.f,24.f);
        rate=rng.range(.83f,4.5f);
        if(foreground(p.id)){
            float across=p.module==3?-.68f:-.1f;
            float side=(p.id/256)%2==0?1.f:-1.f;
            kick=norm({across+.21f*side,.32f+.16f*side,1});
            speed=39+4*side;
            rate=rng.range(.86f,2.2f);
        }
    }else if(p.kind==Kind::Radiator){
        speed*=.68f;
        rate*=.48f;
    }else if(tank(p)){
        speed*=.58f;
        rate*=.22f;
    }else if(p.kind==Kind::Truss){
        rate*=.72f;
    }
    if(mainMast(p)){
        kick=norm({.23f,1,.25f});
        speed=6.8f;
        spin+=a.r*V{.25f,0,-1.1f};
    }else spin+=rng.unit()*rate;
    // The release velocity already contains the first derivative of the
    // tidal displacement. Integrate only its subsequent change here.
    float x=center.x;
    float offset=at.field(x);
    float slope=(offset-before.field(x))/derivativeStep;
    V coast=here+(v+a.r*kick*speed)*age;
    V pos=focus(coast,u-std::max(start,sever[0]))+radial*(now.field(x)-offset-slope*age);
    Rot r=turn(spin,len(spin)*age)*a.r;
    return {r,pos-r*center};
}

Pose rock(const Part& p,float u){
    Rng rng{hash32(p.id+127u)};
    V v{rng.range(-13,-6),rng.range(-1.6f,1.6f),rng.range(-1.2f,1.2f)};
    V w=rng.unit();
    Pose pose=about(turn(w,u*rng.range(.05f,.52f)),p.pivot);
    pose.d=v*(u-10)+pose.d;
    return pose;
}
} // namespace

Pose body(float t){return {attitude(phase(t)),{}};}

Pose motion(const Part& p,float t){
    float u=phase(t);
    if(p.module<0 || p.kind==Kind::Rock)return rock(p,u);
    const Formation& current=formation(u);
    float release=releaseTime(p);
    if(u<=release)return attached(current,p,u,release);
    return loose(current,p,u,release);
}
} // namespace film
