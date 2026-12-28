#include "core/render.hpp"
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <omp.h>

namespace film {
using Clock=std::chrono::steady_clock;
static double seconds(Clock::time_point start){return std::chrono::duration<double>(Clock::now()-start).count();}

std::vector<unsigned char> shoot(const Mesh& shipMesh,int frame,int w,int h,int spp){
    auto start=Clock::now();
    float t=frame/30.f;
    // Never derive an exposure from the other side of an edit.
    float other=t+((frame+1)%150==0?-1.f:1.f)/30.f;
    View cam=camera(t),next=camera(other);cam.prepare();next.prepare();
    Sky sky(cam,t,h);
    Mesh mesh(shipMesh);std::vector<Sprite> sprites;
    transients(mesh,sprites,t);
    std::vector<Pose> poses,neighbors;
    for(const auto& p:mesh.parts){poses.push_back(motion(p,t));neighbors.push_back(motion(p,other));}
    Trace trace(mesh,poses);
    Lighting lights(cam,trace,poses,mesh,t);lights.exhaust(sprites);
    double build=seconds(start);
    Plate image(w,h);std::vector<V> motionBuffer(w*h);
    float pixel=1.f/(cam.focal*h);
    float red=smooth(24.16f,27.18f,t);
    float dim=1-smooth(25.9f,28.14f,t);
    V shift=V{1+.54f*red,(1-red)*(1-red),std::pow(1-red,4.f)}*dim;
    float drag=stretch(t);
    V origin=project(cam,{},w,h);
    V tangent=norm(V{origin.y-(.5f-cam.hy)*h,cam.hx*h+.5f*w-origin.x,0});
    V offsets[16]{};
    for(int k=0;k<spp;k++){
        float a=(k+.5f)/spp-.5f;
        float b=std::fmod(k*.61803398875f+.5f,1.f)-.5f;
        offsets[k]={a,b,0};
    }
    if(spp==3){offsets[0]={-.33f,-.25f,0};offsets[1]={.34f,-.14f,0};offsets[2]={-.01f,.39f,0};}
    if(spp==4){offsets[0]={-.375f,.125f,0};offsets[1]={.125f,.375f,0};offsets[2]=-offsets[0];offsets[3]=-offsets[1];}
    float nearest=1.e8f;
    int hitPixels=0,invalid=0;
    #pragma omp parallel for schedule(dynamic,4) reduction(min:nearest) reduction(+:hitPixels,invalid)
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        int idx=y*w+x;
        float u=x+.5f-w*.5f,v=h*.5f-y-.5f;
        V bend{};
        if(drag>0){
            V delta{x-origin.x,y-origin.y,0};
            float along=dot(tangent,delta);
            bend=tangent*(along*drag)+V{-tangent.y,tangent.x,0}*(along*along*drag/h);
        }
        V color{};int hits=0;V velocity{0,0,1.e8f};
        for(int sample=0;sample<spp;sample++){
            V s=offsets[sample];
            V ray=cam.ray((u+s.x-bend.x)/h,(v+s.y+bend.y)/h);
            Hit hit;
            if(!trace.hit(cam.eye,ray,hit))continue;
            color+=lights.shade(hit,ray,pixel*hit.dist,uint32_t(idx)*19u+sample);
            hits++;
            V pt=cam.eye+ray*hit.dist;
            float depth=dot(ray,cam.forward)*hit.dist;
            if(depth<velocity.z){
                V dv=project(next,neighbors[hit.part]*hit.rest,w,h)-project(cam,pt,w,h);
                velocity={dv.x,dv.y,depth};
            }
        }
        color=color*shift;
        if(hits<spp)color+=sky.radiance(cam.ray(u/h,v/h))*float(spp-hits);
        image.rgb[idx]=color/float(spp);
        invalid+=!std::isfinite(luminance(image.rgb[idx]));
        nearest=std::min(nearest,velocity.z);
        hitPixels+=hits>0;
        motionBuffer[idx]=velocity;
    }
    if(invalid)throw std::runtime_error("invalid HDR radiance");
    double shading=seconds(start)-build;
    auto bytes=develop(image,motionBuffer,sprites,cam,frame);
    std::fprintf(stderr,"frame=%03d t=%.5f parts=%zu tris=%zu cover=%.3f%% near=%.3fm build=%.3fs trace=%.3fs post=%.3fs total=%.3fs\n",
        frame,t,mesh.parts.size(),mesh.tris.size(),100.*hitPixels/(w*h),nearest,
        build,shading,seconds(start)-build-shading,seconds(start));
    return bytes;
}
}

int main(int argc,char** argv){
    try{
        bool batch=argc==2 && std::string_view(argv[1])=="batch";
        if(argc!=6&&!batch)throw std::runtime_error("usage: cinema FIRST COUNT WIDTH HEIGHT SAMPLES > raw.rgb");
        auto arg=[&](int i,int lo,int hi){
            std::string_view s(argv[i]);int n=0;
            auto [p,err]=std::from_chars(s.begin(),s.end(),n);
            if(err!=std::errc{}||p!=s.end()||n<lo||n>hi)throw std::runtime_error("invalid frame or raster parameter");
            return n;
        };
        film::Mesh model;film::ship(model);film::fragments(model);
        if(model.tris.empty()||model.parts.empty())throw std::runtime_error("empty model");
        std::fprintf(stderr,"threads=%d static triangles=%zu\n",omp_get_max_threads(),model.tris.size());
        auto output=[&](int f,int width,int height,int samples){
            if(f<0||f>=900||width<16||width>4096||height<9||height>2160||width*9!=height*16||samples<1||samples>16)
                throw std::runtime_error("invalid frame number, 16:9 gate or sample count");
            auto data=film::shoot(model,f,width,height,samples);
            if(std::fwrite(data.data(),1,data.size(),stdout)!=data.size()||std::fflush(stdout))
                throw std::runtime_error("encoder closed the pipe");
        };
        if(batch){
            int f,w,h,s;
            while(std::scanf("%d%d%d%d",&f,&w,&h,&s)==4)output(f,w,h,s);
        }else{
            int first=arg(1,0,899),count=arg(2,1,900-first),width=arg(3,16,4096),height=arg(4,9,2160),samples=arg(5,1,16);
            for(int f=first;f<first+count;f++)output(f,width,height,samples);
        }
    }catch(const std::exception& e){std::fprintf(stderr,"cinema: %s\n",e.what());return 1;}
}
