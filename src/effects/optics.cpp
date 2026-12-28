#include "core/render.hpp"

namespace film {
namespace {
// Depth-tested integration of compact emissive volumes. Accumulation order is
// fixed; the fine vapour trails have no effect on the visibility of solid parts.
void volumes(Plate& src,const std::vector<V>& motion,const std::vector<Sprite>& particles,const View& view){
    for(const auto& particle:particles){
        V mid=project(view,particle.p,src.w,src.h);
        if(mid.z<=.25f)continue;
        float sigma=particle.radius*src.h*view.focal/mid.z;
        float r2=sigma*sigma+.26f,k=-.5f/r2;
        float radius=std::min(3.2f*std::sqrt(r2),float(src.w));
        V color=particle.color*(sigma*sigma/r2);
        int x0=std::max(0,int(mid.x-radius)),x1=std::min(src.w-1,int(mid.x+radius));
        int y0=std::max(0,int(mid.y-radius)),y1=std::min(src.h-1,int(mid.y+radius));
        for(int y=y0;y<=y1;++y){
            float dy=mid.y-y;
            for(int x=x0;x<=x1;++x){
                float dx=mid.x-x,sq=dx*dx+dy*dy;
                if(sq>10*r2)continue;
                float dz=motion[y*src.w+x].z-mid.z;
                if(dz< -particle.radius*2)continue;
                float visibility=smooth(-particle.radius*2,particle.radius*2,dz);
                src(x,y)+=color*(visibility*std::exp(k*sq));
            }
        }
    }
}

void shutter(Plate& src,const std::vector<V>& motion,const View& cam,float t){
    Plate copy=src;
    float focus=len(cam.aim-cam.eye);
    float aperture=(focus<240.f?120.f:48.f)*src.h/1080.f;
    #pragma omp parallel for schedule(static)
    for(int y=0;y<src.h;y++)for(int x=0;x<src.w;x++){
        int i=y*src.w+x;auto m=motion[i];
        if(m.z>=1.e7f)continue;
        float length=std::sqrt(m.x*m.x+m.y*m.y);
        float blur=std::min(4.f,aperture*std::abs(1/m.z-1/focus));
        if(length<.48f&&blur<.38f)continue;
        float scale=std::min(.32f,7.35f/std::max(length,.01f))*(1-smooth(26,28,t));
        V sum=copy.rgb[i]*1.6f;float weight=1.6f;
        for(int j=0;j<8;j++){
            float q=(j-3.5f)/8;
            float dx=(j*5%8-3.5f)*.222f,dy=(j*3%8-3.5f)*.222f;
            float u=x+q*scale*m.x+blur*dx,v=y+q*scale*m.y+blur*dy;
            int xx=std::clamp(int(u+.5f),0,src.w-1),yy=std::clamp(int(v+.5f),0,src.h-1);
            float d=motion[yy*src.w+xx].z;
            float w=d<m.z*.84f?.12f:1.f;
            sum+=copy.sample(u,v)*w;weight+=w;
        }
        src.rgb[i]=sum/weight;
    }
}

Plate bloom(const Plate& image){
    std::vector<Plate> pyr;pyr.reserve(7);
    for(int level=0;level<7;++level){
        const Plate& src=level?pyr.back():image;
        Plate& dst=pyr.emplace_back((src.w+1)/2,(src.h+1)/2);
        #pragma omp parallel for schedule(static)
        for(int y=0;y<dst.h;y++)for(int x=0;x<dst.w;x++){
            V val{};
            for(int j=0;j<2;j++)for(int i=0;i<2;i++){
                V c=src.fetch(2*x+i,2*y+j);
                if(level==0){float l=luminance(c);c*=smooth(.18f,1.35f,l)/(1+l*.035f);}
                val+=c;
            }
            dst(x,y)=val*.25f;
        }
    }
    // A tent reconstruction avoids the hard edges of a thresholded glow mask.
    for(int j=int(pyr.size())-1;j>=0;j--){
        Plate& a=pyr[j];Plate b(a.w,a.h);
        #pragma omp parallel for schedule(static)
        for(int y=0;y<a.h;y++)for(int x=0;x<a.w;x++){
            V kernel=(a(x,y)*2+a.fetch(x-1,y)+a.fetch(x+1,y))*.25f;
            if(j==2){ // weak horizontal anamorphic flare
                for(int w:{3,6,9,12,15,21,29,39})kernel+=(a.fetch(x+w,y)+a.fetch(x-w,y))*.013f;
            }
            b(x,y)=kernel;
        }
        #pragma omp parallel for schedule(static)
        for(int y=0;y<a.h;y++)for(int x=0;x<a.w;x++){
            V c=(b(x,y)*2+b.fetch(x,y-1)+b.fetch(x,y+1))*.25f;
            a(x,y)=c*(j<2?.024f:.034f);
            if(j+1<int(pyr.size()))a(x,y)+=pyr[j+1].sample(x*.5f-.25f,y*.5f-.25f);
        }
    }
    return std::move(pyr[0]);
}
float filmic(float x){
    // ACES fitted display curve, followed by the display-referred grade.
    x=std::max(x-.0012f,0.f);
    return sat((x*(2.51f*x+.03f))/(x*(2.43f*x+.59f)+.14f));
}
unsigned char code(float a,float offset,float fade){
    return static_cast<unsigned char>(std::clamp((std::sqrt(sat(a))*255.f+offset)*fade+.5f,0.f,255.f));
}
}
std::vector<unsigned char> develop(Plate& plate,const std::vector<V>& velocityDepth,
    const std::vector<Sprite>& sprites,const View& cam,int frame){
    float t=frame/30.f;
    volumes(plate,velocityDepth,sprites,cam);
    shutter(plate,velocityDepth,cam,t);
    Plate veil=bloom(plate);
    int w=plate.w,h=plate.h;
    std::vector<unsigned char> result(w*h*3);
    float fade=1-smooth(28.87f,29.9666667f,t);
    #pragma omp parallel for schedule(static)
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        int i=y*w+x;
        float u=(x+.5f)/w-.5f,v=(y+.5f)/h-.5f;
        float vig=1-.34f*(u*u+v*v);
        V light=(plate.rgb[i]+veil.sample(x*.5f-.25f,y*.5f-.25f))*(cam.exposure*vig);
        float lum=luminance(light);
        light=mix(light,V(lum),.017f+.16f*smooth(.74f,5.8f,lum));
        V color{filmic(light.x),filmic(light.y),filmic(light.z)};
        float grain=(rnd(uint32_t(i)+uint32_t(frame)*2350211u)-.5f)*(.85f+1.55f*smooth(.008f,.14f,lum));
        result[3*i]=code(color.x,grain,fade);
        result[3*i+1]=code(color.y,grain,fade);
        result[3*i+2]=code(color.z,grain,fade);
    }
    return result;
}
}
