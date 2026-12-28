#include "core/render.hpp"

namespace film {
namespace {
float frac(float x){return x-std::floor(x);}
float cell(float x,float y){
    return rnd(uint32_t(int(x))*1597334677u+uint32_t(int(y))*3812015801u);
}
float dirt(float u,float v){
    float a=std::floor(u),b=std::floor(v);
    u=smooth(0,1,u-a);v=smooth(0,1,v-b);
    return mix(mix(cell(a,b),cell(a+1,b),u),mix(cell(a,b+1),cell(a+1,b+1),u),v);
}
}

// The rest-space projection locks the brushed finish, seams and fasteners
// to their own panel even when the parent assembly starts tumbling.
Surface weather(const Hit& h,const Rot& r,float px){
    V p=h.rest,n=h.localNormal;
    auto [a,b,c]=V{std::abs(n.x),std::abs(n.y),std::abs(n.z)};
    V tu=a>std::max(b,c)?Z:X,tv=b>std::max(a,c)?Z:Y;
    float u=dot(p,tu)+11.37f,v=dot(p,tv)+3.47f;
    Mat m=h.mat;
    if(m.finish==Finish::Glass || m.finish==Finish::Marking) return {m.color,h.normal,m.metal,m.rough};
    float cloudy=dirt(u*.68f,v*.68f)-.5f;
    float brushed=(dirt(u*3.5f,v*41)-.5f)*(1-smooth(.016f,.19f,px));
    float grunge=dirt(u*5.6f,v*5.6f)-.5f;
    float patina=cloudy*.17f+brushed*.28f+grunge*.11f;
    float wear=0,groove=0,shade=1;
    V perturb=tu*(.019f*grunge)+tv*(.045f*brushed+.018f*cloudy);
    if(m.finish==Finish::Paint||m.finish==Finish::Steel||m.finish==Finish::Ceramic){
        float y=v*.53f,x=u*.31f+.27f*std::floor(y);
        float key=cell(std::floor(x),std::floor(y));
        float dx=(frac(x)-.5f)*3.2258f,dy=(frac(y)-.5f)*1.8868f;
        float du=1.6129f-std::abs(dx),dv=.9434f-std::abs(dy),d=std::min(du,dv);
        float aa=std::clamp(px,.004f,.3f);
        float seam=(1-smooth(.003f,.024f+aa,d))*(.021f/(.021f+aa));
        groove=seam*.78f;
        perturb+=(du<dv?tu*std::copysign(1.f,dx):tv*std::copysign(1.f,dy))*seam*.38f;
        wear=(.22f+.19f*grunge)*(1-smooth(.013f,.046f+aa,d))*(1-smooth(.02f,.24f,aa));
        float rivet=(du-.085f)*(du-.085f)+(dv-.083f)*(dv-.083f);
        groove+=.78f*(1-smooth(.00032f,.0012f+aa*aa,rivet))*(1-smooth(.012f,.104f,aa));
        shade+=.19f*(key-.5f)-.11f*(1-smooth(.02f,.15f,d));
        float scrape=dirt(1.83f*u,52*(v+u*.123f));
        wear+=.48f*smooth(.83f,.95f,scrape)*(1-smooth(.01f,.09f,px));
    }else if(m.finish==Finish::Insulation){
        perturb+=tu*(.28f*grunge)+tv*(.31f*cloudy);
    }else if(m.finish==Finish::Carbon){
        shade-=.18f*(1-smooth(.04f,.17f,px))*smooth(.62f,.67f,frac(v*8));
    }
    V albedo=mix(m.color,V{.58f,.58f,.56f},wear)*((shade+patina)*(1-sat(groove)));
    return {albedo,norm(h.normal+r*perturb),mix(m.metal,.88f,wear),
        std::clamp(m.rough+patina*.57f-wear*.18f,.12f,.94f)};
}
}
