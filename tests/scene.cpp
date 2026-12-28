#include "core/render.hpp"
#include <cstdio>
#include <stdexcept>

using namespace film;
namespace {
void require(bool value,const char* what){if(!value)throw std::runtime_error(what);}
bool finite(V p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
void rotation(Rot r){
    require(std::abs(dot(cross(r.x,r.y),r.z)-1)<.001f,"singular or reflected orientation");
    require(len(r.inv(r*V{1,2,3})-V{1,2,3})<.001f,"non-orthogonal pose");
}
}
int main(){
    Mesh hull;ship(hull);fragments(hull);
    bool modules[5]{};unsigned long pieces=0;
    for(const Part& p:hull.parts){
        if(p.module>=0&&p.module<5)modules[p.module]=true;
        pieces+=p.kind==Kind::Chip;
    }
    for(bool present:modules)require(present,"missing main module");
    require(pieces>=200,"insufficient independent fragments");
    for(float at:{11.2f,12.7f,14.1f})require(power(Finish::Jet,at+.06f)>.5f,"missing RCS impulse");
    for(float at:{16.2f,17.7f,19.25f})require(power(Finish::Arc,at+.02f)>.4f,"missing electrical arc");
    require(power(Finish::Engine,7)>.8f&&power(Finish::Engine,8.4f)<.25f,"missing pressure loss");
    require(power(Finish::Engine,22.41f)==0&&power(Finish::Window,25)==0,"late power cutoff");
    for(const Tri& f:hull.tris){
        require(f.part<hull.parts.size(),"invalid mesh owner");
        require(finite(f.a)&&finite(f.b)&&finite(f.c),"non-finite vertex");
        require(finite(f.na)&&finite(f.nb)&&finite(f.nc),"non-finite normal");
        require(finite(f.mat.color),"invalid material");
    }
    for(int n=0;n<900;++n){
        float t=n/30.f;View c=camera(t);c.prepare();
        require(finite(c.eye)&&finite(c.aim)&&c.fov>5&&c.fov<90,"invalid lens");
        rotation({c.right,c.top,-c.forward});
        V mid=project(c,c.aim,1920,1080);
        require(std::abs(mid.x-959.5f)<.02f&&std::abs(mid.y-539.5f)<.02f,"projection drift");
        for(const Part& p:hull.parts){
            Pose q=motion(p,t);
            require(finite(q.d),"non-finite translation");rotation(q.r);
        }
    }
    Mesh test;test.begin(0,Kind::Core,{});test.box({},V{1,2,3},Mat{});
    std::vector<Pose> poses{{turn(Y,pi/2),V{6,2,3}}};
    Trace trace(test,poses);
    Hit hit; V origin{1,2,3};
    require(trace.hit(origin,X,hit),"missed translated box");
    require(std::abs(hit.dist-3.5f)<.001f&&dot(hit.normal,X)<-.99f,"incorrect intersection");
    require(len(poses.front()*hit.rest-(origin+X*hit.dist))<.0001f,"incorrect object coordinates");
    require(!trace.blocked(origin,X,3)&&trace.blocked(origin,X,4),"bad occlusion distance");
    Mesh instances;
    instances.begin(0,Kind::Chip,{});
    instances.clips.push_back({Pose{{},Y},2,0});
    Trace secondary(instances,poses);
    require(secondary.hit(origin+Y,X,hit)&&hit.part==0,"missed latch instance");
    require(len(poses.front()*hit.rest-(origin+Y+X*hit.dist))<.0001f,"incorrect instance coordinates");
    std::printf("Validated %zu triangles, %zu assemblies, %lu fragments with %zu instances and all 900 poses.\n",
                hull.tris.size(),hull.parts.size(),pieces,hull.clips.size());
}
