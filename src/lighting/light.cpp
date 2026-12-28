#include "core/render.hpp"

namespace film {
namespace {
float fifth(float x){return x*x*x*x*x;}
V fresnel(V f0,float cosine){return mix(f0,V(1),fifth(1-sat(cosine)));}
V direct(const Surface& s,V v,V l,V f0,float angularSize){
    float nl=sat(dot(s.n,l)),nv=std::max(.035f,dot(s.n,v));
    if(nl<=0)return {};
    V h=norm(l+v);float nh=sat(dot(s.n,h));
    float a=s.rough*s.rough+angularSize,a2=a*a;
    float div=nh*nh*(a2-1)+1,distribution=a2/(div*div*pi);
    float k=.5f*a;
    float visibility=.25f/((nv*(1-k)+k)*(nl*(1-k)+k));
    V f=fresnel(f0,dot(h,v));
    return (s.base*(V(1)-f)*((1-s.metal)/pi)+f*(distribution*visibility))*nl;
}
}
Lighting::Lighting(const View& v,const Trace& tr,const std::vector<Pose>& ps,const Mesh& mesh,float t)
    :view(v),trace(tr),poses(ps),time(t){
    // Extended source: two effective lobes from the upper arc and the disk surface.
    V vertical=norm(v.top*std::cos(rad(v.roll))-v.right*std::sin(rad(v.roll)));
    diskNormal=norm(vertical-v.center*(dot(v.center,vertical)+std::sin(rad(v.tilt))));
    key=norm(v.center*.85f+diskNormal*.86f+v.right*.28f);
    warm=norm(diskNormal+.52f*v.right-.17f*v.forward);
    fill=norm(-.75f*v.forward-.88f*v.right+.38f*v.top);
    for(auto lamp:mesh.lights){
        float energy=power(lamp.finish,t);
        if(energy<.0001f)continue;
        lamp.p=poses[lamp.part]*lamp.p;lamp.color*=energy;
        if(lamp.finish==Finish::Red){lamp.radius*=3.8f;lamp.color*=2.f;}
        lights.push_back(lamp);
    }
}

V Lighting::shade(const Hit& hit,V ray,float px,uint32_t seed)const{
    const Mat& mat=hit.mat;
    if(mat.finish>=Finish::Engine){
        float drive=power(mat.finish,time);
        if(drive<.001f)return {.005f,.005f,.005f};
        if(mat.finish==Finish::Window){
            // Interior emergency lighting on the dorsal lab and bridge buses.
            float warning=sat((power(Finish::Red,time)-.04f)*.85f);
            float relay=smooth(8.35f,9.36f,time)*smooth(15,58,hit.rest.x);
            float red=relay*(.28f+.72f*warning);
            return mix(mat.color*(.36f-.22f*relay),V{3.7f,.046f,.006f}*(.23f+.77f*warning),red)*drive;
        }
        float profile=mat.finish==Finish::Engine?.115f+.18f*std::abs(dot(hit.normal,ray)):1.f;
        return mat.color*(drive*profile);
    }
    V p=view.eye+ray*hit.dist+hit.normal*.008f;
    Surface s=weather(hit,poses[hit.part].r,px);
    V v=-ray,n=s.n,f0=mix(V(.045f),s.base,s.metal),r=2*dot(n,v)*n-v;
    float nv=sat(dot(n,v));
    V color{};
    auto source=[&](V l,V radiance,float width){
        if(dot(n,l)>0 && !trace.blocked(p,l,850)) color+=radiance*direct(s,v,l,f0,width);
    };
    float boost=smooth(10,21,time);
    source(key,V{5.7f,2.72f,1.06f}*(1+boost*.46f),.145f);
    source(warm,V{1.46f,.76f,.36f},.22f);
    source(fill,V{.43f,.67f,.98f}*(1-boost*.43f),.24f);
    // Local occlusion is sampled separately from the long shadow rays.
    V tangent=norm(cross(std::abs(n.y)<.88f?Y:Z,n)),bitangent=cross(n,tangent);
    float phase=tau*rnd(seed),cs=std::cos(phase),sn=std::sin(phase);
    V ao=tangent*cs+bitangent*sn;
    float ambient=1-.32f*trace.blocked(p,n*.8f+ao*.6f,3.8f)-.37f*trace.blocked(p,n*.6f-ao*.8f,8.f);
    V env=mix(V{.025f,.034f,.053f},V{.15f,.20f,.29f},sat(.49f+.53f*dot(r,view.top)));
    // Rough-metal proxy for the distant luminous ribbon & lensed arc.
    float latitude=std::abs(dot(r,diskNormal)),facing=sat(dot(r,view.center));
    float width=.016f+.26f*s.rough;
    float stripe=1.f/(1+latitude*latitude/(width*width));
    float rim=std::abs(dot(r,view.center)-std::cos(std::atan(view.radius/view.focal)));
    float ring=1-smooth(.002f,width*.62f,rim);
    V reflected=V{3.5f,1.62f,.51f}*((.67f*ring+stripe*facing)/(1+4*s.rough));
    if((stripe*facing+ring)>.025f && trace.blocked(p,r,120)) reflected*=.09f;
    V f=fresnel(f0,nv);
    color+=((env*.83f+reflected)*f*(1-.49f*s.rough)+s.base*V{.049f,.068f,.096f}*(1-.65f*s.metal))*ambient;
    for(const Lamp& l:lights){
        V d=l.p-p;float d2=dot(d,d),a=l.radius*l.radius;
        if(d2>121*a||dot(d,n)<=0)continue;
        float distance=std::sqrt(d2);V dir=d/std::max(distance,.001f);
        if(!trace.blocked(p,dir,std::max(.003f,distance-.6f*l.radius)))
            color+=direct(s,v,dir,f0,.12f)*l.color*(a/(a+d2));
    }
    return color;
}

void Lighting::exhaust(std::vector<Sprite>& out)const{
    for(const auto& l:lights){
        if(l.finish==Finish::Engine){
            V axis=poses[l.part].r*(-X);
            float burn=power(Finish::Engine,time);
            for(int i=0;i<36;i++){
                float u=(i+.5f)/36.f;
                float pulse=1+.13f*std::sin(u*39-time*27+l.part);
                float sigma=l.radius*(.33f+.35f*u+.027f*std::sin(u*31));
                V position=l.p+axis*(u*l.radius*(3+4.4f*burn));
                float near=smooth(50,210,len(view.eye-l.p));
                V c=l.color*V{.40f,.59f,1.f}*((.0024f+.0053f*near)*std::pow(1-u,2.75f)*pulse);
                out.push_back({position,c,sigma});
                out.push_back({position,c*V{2.4f,1.5f,.96f},sigma*.44f});
            }
        }else if(l.finish==Finish::Nav||l.finish==Finish::Red){
            out.push_back({l.p,l.color*(l.finish==Finish::Red?.22f:.085f),l.radius*.41f});
        }
    }
}
}
