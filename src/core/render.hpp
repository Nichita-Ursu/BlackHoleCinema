#pragma once
#include "core/scene.hpp"

namespace film {
struct Surface {
    V base,n;
    float metal,rough;
};
Surface weather(const Hit& hit,const Rot& pose,float footprint);
struct Lighting {
    const View& view;
    const Trace& trace;
    const std::vector<Pose>& poses;
    std::vector<Lamp> lights;
    float time;
    V key,warm,fill,diskNormal;
    Lighting(const View&,const Trace&,const std::vector<Pose>&,const Mesh&,float);
    V shade(const Hit& hit,V ray,float pixelSize,uint32_t seed)const;
    void exhaust(std::vector<Sprite>& sprites)const;
};
struct Plate {
    int w,h;
    std::vector<V> rgb;
    Plate(int w,int h):w(w),h(h),rgb(w*h){}
    V& operator()(int x,int y){return rgb[y*w+x];}
    V fetch(int x,int y)const{return rgb[std::clamp(y,0,h-1)*w+std::clamp(x,0,w-1)];}
    V sample(float x,float y)const{
        x=std::clamp(x,0.f,w-1.f);y=std::clamp(y,0.f,h-1.f);
        int i=int(x),j=int(y);float a=x-i,b=y-j;
        return mix(mix(fetch(i,j),fetch(i+1,j),a),mix(fetch(i,j+1),fetch(i+1,j+1),a),b);
    }
};
inline V project(const View& cam,V p,int w,int h){
    V v=p-cam.eye;float z=dot(v,cam.forward);
    float k=h*cam.focal/std::max(z,.0001f);
    return {.5f*w+k*dot(v,cam.right)-.5f,.5f*h-k*dot(v,cam.top)-.5f,z};
}
// Near the end, weak angular magnification stretches the remaining ship image
// tangent to the shadow. The sky shader computes its own, much stronger bending.
inline float stretch(float t){return smooth(25.38f,27.8f,t)*.52f;}
inline float luminance(V a){return .2126f*a.x+.7152f*a.y+.0722f*a.z;}
std::vector<unsigned char> develop(Plate& plate,const std::vector<V>& velocityDepth,
    const std::vector<Sprite>& sprites,const View& view,int frame);
}
