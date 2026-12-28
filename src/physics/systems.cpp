#include "core/scene.hpp"
#include "events.hpp"

namespace film {
namespace {
using namespace breakup;

float pulse(float age,float duration,float attack,float decay){
    return smooth(0,attack,age)*(1-smooth(duration-decay,duration,age));
}

float ignition(float t,int i){
    if(t<rcs[i])return 0;
    return pulse(t-rcs[i]+.01f,duration[i]+.01f,.024f,.078f);
}
float arc(float t,int i){
    float age=t-faults[i].time;
    if(age<0)return 0;
    return pulse(age+.006f,arcLength[i]+.006f,.006f,.041f)*(.78f+.22f*std::sin(98*age));
}

// Match the feed pressure dropouts and the skipped alarm cycle in score.py.
struct Bus {
    float time,engine,window,red,nav,jet=0,flash=0;

    explicit Bus(float t):time(t){
        struct Drop {float at,length,depth;};
        constexpr Drop drops[]{
            {8.04f,.095f,.78f},{8.32f,.17f,.96f},{8.61f,.062f,.62f},{8.79f,.19f,.93f},
            {13.49f,.12f,.47f},{18.83f,.18f,.57f},{20.48f,.13f,.62f},
            {21.42f,.16f,.79f},{21.95f,.24f,.95f}
        };
        float pressure=1;
        for(auto drop:drops){
            float a=t-drop.at;
            pressure*=1-drop.depth*(smooth(0,.012f,a)-smooth(drop.length,drop.length+.047f,a));
        }
        float drive=.86f+.30f*smooth(0,7.9f,t)-.25f*smooth(7.9f,9.3f,t)
                    +.34f*smooth(9.3f,15.4f,t)-.23f*smooth(15.4f,16.6f,t)
                    +.46f*smooth(16.6f,21.7f,t)-.67f*smooth(21.7f,22.4f,t);
        engine=drive*pressure*(1-smooth(22.362f,22.4f,t))*(1+.022f*std::sin(39*t));

        float reserve=(1-.37f*smooth(20.3f,22.4f,t))*(1-smooth(24.36f,25,t));
        float bus=reserve*(.38f+.62f*pressure);
        for(int i=0;i<3;i++){
            jet+=ignition(t,i);
            flash+=arc(t,i);
            bus*=1-.64f*pulse(t-faults[i].time,.28f,.017f,.12f);
        }
        window=bus*(1-.62f*smooth(22.4f,23.75f,t));
        nav=bus*(.56f+.44f*pulse(std::fmod(t,1.87f),.24f,.027f,.15f))*(1-smooth(23.4f,24.1f,t));
        constexpr float lengths[]{.35f,.32f,.29f,.30f,.30f,.28f,0,.26f,.25f,.19f,.18f,.11f,.09f};
        red=.036f*reserve;
        for(int i=0;i<13;i++){
            if(lengths[i]==0)continue;
            float a=t-(8.43f+1.2f*i);
            red+=1.36f*reserve*pulse(a,lengths[i],.022f,std::min(.1f,.68f*lengths[i]));
        }
    }
};

// Flight at a fixed emission time, including the nozzle's inherited velocity.
// All sprite positions computed from it are in world coordinates.
struct Emitter {
    V point,velocity;
    Rot r;
    Emitter(int module,V p,float birth){
        Part parent{module,Kind::Core,p,0};
        Pose pose=motion(parent,birth);
        r=pose.r;
        point=pose*p;
        velocity=(point-motion(parent,birth-.01f)*p)*100;
    }
    V at(V out,float age)const{return point+(velocity+r*out)*age;}
};

void jetPair(Mesh& m,std::vector<Sprite>& sprites,float t,int i){
    float age=t-rcs[i];
    if(age<0 || age>duration[i]+.39f)return;
    for(int j=0;j<2;j++){
        const bool aft=(i!=1)==(j==0);
        const int module=aft?0:4;
        float sz=j==0?1.f:-1.f,sy=i==2?sz:-sz;
        V p=aft?V{-84,13*sy,11*sz}:V{96,12*sy,10*sz};
        V n=norm({0,sy,sz});
        float strength=j==0?1.f:.72f;
        V glow=V{4.2f,8.6f,12.5f}*strength;
        if(ignition(t,i)>0){
            m.begin(module,Kind::Thruster,p);
            Mat jet{Finish::Jet,glow,0,0};
            m.tube(p+n*.12f,p+n*(1.91f+.26f*std::sin(47*t)),.42f,.066f,jet,9);
            m.light(p+n*.86f,glow,1.26f,Finish::Jet);
        }
        // The cold jet is brightest near the throat. Its outer edge continues
        // to travel after the valve closes, even for a single shutter sample.
        for(int k=0;k<116;k++){
            float birth=rcs[i]+(k+.5f)*.005f,life=t-birth;
            if(life<0 || life>.39f || birth>=rcs[i]+duration[i])continue;
            float f=life/.39f;
            Rng rng{hash32(1301u*i+221u*j+k)};
            Emitter gas(module,p,birth);
            float spread=rng.range(.96f,4.36f);
            V v=n*49+rng.unit()*spread;
            float energy=.21f*ignition(birth,i)*(1-f)*(1-f)/(1+9*f);
            sprites.push_back({gas.at(v,life),glow*energy,.27f+1.52f*f});
        }
    }
}

void coolant(std::vector<Sprite>& sprites,float t){
    if(t<16.4f || t>=19)return;
    constexpr V port{36,14.43f,5.4f};
    V out=norm({-.82f,.87f,.57f});
    for(int k=0;k<312;k++){
        float birth=16.4f+(k+.3f)/120,age=t-birth;
        if(age<0 || age>1.17f)continue;
        Rng rng{hash32(k+187u)};
        float speed=rng.range(19,31);
        float spread=rng.range(1.4f,5.7f);
        V velocity=out*speed+rng.unit()*spread;
        Emitter gas(3,port,birth);
        float pressure=pulse(birth-16.4f,2.6f,.047f,.45f)*(1-.31f*(birth-16.4f)/2.6f);
        float energy=pressure*(1-smooth(.49f,1.17f,age))*(1-smooth(18.51f,19,t));
        float sigma=.23f+age*rng.range(1.75f,3.13f);
        V color=V{.105f,.142f,.18f}*(energy/(1+11*age));
        sprites.push_back({gas.at(velocity,age),color,sigma});
    }
}

// Glowing swarf cools along short straight paths; there is no buoyancy or
// downward acceleration in the local falling frame.
void spark(std::vector<Sprite>& sprites,const Emitter& origin,V v,float age,float lifetime,float size){
    float f=age/lifetime;
    V color=mix(V{13,8.1f,3.6f},V{3.7f,.42f,.044f},smooth(0,.67f,f));
    color*=1-smooth(.3f,1,f);
    for(int j=0;j<3;j++){
        float lag=.0038f*j;
        if(age>=lag)sprites.push_back({origin.at(v,age-lag),color/(1+2.f*j),size});
    }
}

void shortCircuit(Mesh& m,std::vector<Sprite>& sprites,float t,int i){
    Fault fault=faults[i];
    float age=t-fault.time;
    if(age<0 || age>arcLength[i]+.52f)return;
    V p=fault.site,n=norm({0,p.y,p.z}),side=cross(X,n);
    float energy=arc(t,i);
    if(energy>0){
        // A short conducting path between two torn contacts, attached to the
        // structure. The depth-tested halo and ejecta share its world origin.
        m.begin(fault.module,Kind::Core,p);
        Mat metalArc{Finish::Arc,{8.9f,16,24},0,0};
        V a=p-1.17f*X;
        Rng rng{hash32(i*351u+uint32_t(age*45))};
        for(int j=1;j<=8;j++){
            float q=j*.125f;
            V b=p+X*mix(-1.17f,1.17f,q);
            if(j<8){
                float height=rng.range(.34f,1.06f),across=rng.range(-.42f,.42f);
                b+=(n*height+side*across)*std::sin(q*pi);
            }
            m.beam(a,b,.037f,metalArc,5);
            a=b;
        }
        m.light(p+n*.97f,metalArc.color,1.72f,Finish::Arc);
        Emitter source(fault.module,p+n*.51f,t);
        sprites.push_back({source.point,metalArc.color*(.39f*energy),.22f});
        sprites.push_back({source.point,metalArc.color*(.023f*energy),1.06f});
    }
    for(int k=0;k<27;k++){
        Rng rng{hash32(2017u+i*103u+k)};
        float birth=fault.time+rng.next()*arcLength[i],life=t-birth;
        float limit=rng.range(.18f,.51f);
        if(life<0 || life>limit)continue;
        Emitter source(fault.module,p+n*.27f+X*rng.range(-.95f,.95f),birth);
        V dir=norm(n*.72f+rng.unit());
        float speed=rng.range(7.f,26.f);
        spark(sprites,source,dir*speed,life,limit,rng.range(.021f,.055f));
    }
}

void bolts(std::vector<Sprite>& sprites,float t,int j){
    if(t<sever[j] || t>sever[j]+.95f)return;
    for(int k=0;k<34;k++){
        Rng rng{hash32(9301u+j*93u+k)};
        float birth=sever[j]+rng.range(0,.49f),age=t-birth;
        float limit=rng.range(.16f,.45f);
        if(age<0 || age>limit)continue;
        float angle=rng.range(-.75f,2.f);
        V n=Y*std::sin(angle)+Z*std::cos(angle);
        int right=k%2;
        V p=X*(edge[j+1]+(right?.6f:-.6f))+n*rng.range(9.3f,13.1f);
        Emitter bearing(j+right,p,birth);
        V dir=norm(n+rng.unit()*.66f);
        float speed=rng.range(9,28);
        spark(sprites,bearing,dir*speed,age,limit,rng.range(.093f,.21f));
    }
}
} // namespace

float power(Finish f,float t){
    // This is also called per emissive ray hit, across renderer threads.
    thread_local Bus state(0);
    if(state.time!=t)state=Bus(t);
    switch(f){
    case Finish::Engine: return state.engine;
    case Finish::Window: return state.window;
    case Finish::Red: return state.red;
    case Finish::Nav: return state.nav;
    case Finish::Jet: return state.jet;
    case Finish::Arc: return state.flash;
    default: return 1;
    }
}

void transients(Mesh& m,std::vector<Sprite>& sprites,float t){
    for(int i=0;i<3;i++){
        jetPair(m,sprites,t,i);
        shortCircuit(m,sprites,t,i);
    }
    coolant(sprites,t);
    for(int j=0;j<4;j++)bolts(sprites,t,j);
}
} // namespace film
