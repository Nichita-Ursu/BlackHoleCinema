#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace film {
constexpr float pi=3.14159265358979323846f, tau=2*pi;
inline float rad(float a){return a*(pi/180.f);}
inline float sat(float x){return std::clamp(x,0.f,1.f);}
inline float smooth(float a,float b,float x){float u=sat((x-a)/(b-a));return u*u*(3-2*u);}
struct V {
    float x=0,y=0,z=0;
    constexpr V()=default;
    constexpr explicit V(float a):x(a),y(a),z(a){}
    constexpr V(float a,float b,float c):x(a),y(b),z(c){}
    constexpr V operator-()const{return {-x,-y,-z};}
    constexpr V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    constexpr V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    constexpr V operator*(V b)const{return {x*b.x,y*b.y,z*b.z};}
    constexpr V operator*(float b)const{return {x*b,y*b,z*b};}
    constexpr V operator/(float b)const{return *this*(1.f/b);}
    V& operator+=(V b){return *this=*this+b;}
    V& operator-=(V b){return *this=*this-b;}
    V& operator*=(float b){return *this=*this*b;}
};
constexpr V operator*(float a,V b){return b*a;}
constexpr V X{1,0,0},Y{0,1,0},Z{0,0,1};
constexpr float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
constexpr V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float len(V a){return std::sqrt(dot(a,a));}
inline V norm(V a){return a/std::sqrt(std::max(dot(a,a),1.e-20f));}
inline V mix(V a,V b,float u){return a+(b-a)*u;}
inline float mix(float a,float b,float u){return a+(b-a)*u;}
inline uint32_t hash32(uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
inline float rnd(uint32_t i){return float(hash32(i)>>8)*(1.f/16777216.f);}
struct Rng {
    uint32_t seed=0x1913u;
    float next(){return rnd(seed++);}
    float range(float a,float b){return mix(a,b,next());}
    V unit(){float u=range(-1,1),v=range(0,tau),r=std::sqrt(std::max(0.f,1-u*u));return {r*std::cos(v),r*std::sin(v),u};}
};
struct Rot {
    V x=X,y=Y,z=Z;
    V operator*(V p)const{return x*p.x+y*p.y+z*p.z;}
    Rot operator*(Rot b)const{return {*this*b.x,*this*b.y,*this*b.z};}
    V inv(V v)const{return {dot(v,x),dot(v,y),dot(v,z)};}
};
inline Rot turn(V axis,float radians){
    V a=norm(axis);float c=std::cos(radians),s=std::sin(radians);
    auto r=[&](V v){return c*v+s*cross(a,v)+(1-c)*dot(v,a)*a;};return {r(X),r(Y),r(Z)};
}
struct Pose {
    Rot r{}; V d{};
    V operator*(V p)const{return r*p+d;}
    Pose operator*(Pose p)const{return {r*p.r,*this*p.d};}
};
// Camera in a co-moving metric frame. Projection units: full frame height, +y up.
struct View {
    V eye{},aim{},up=Y;
    float fov=38; // vertical degrees
    float hx=.18f,hy=.03f,radius=.24f; // projected shadow centre and radius
    float tilt=7,roll=-9; // disc elevation and CCW position angle, degrees
    float exposure=1;
    V forward{},right{},top{},center{};float focal=1;
    void prepare(){
        forward=norm(aim-eye);right=norm(cross(forward,up));top=cross(right,forward);
        focal=.5f/std::tan(.5f*rad(fov)); center=ray(hx,hy);
    }
    V ray(float x,float y)const{return norm(forward*focal+x*right+y*top);}
};
View camera(float t); // caller calls prepare()
class Sky {
    struct Data;std::shared_ptr<Data> data;
public:
    Sky(const View& view,float t,int height);
    V radiance(V unitRay)const; // linear HDR; thread safe
};

enum class Finish { Steel,Paint,Carbon,Gold,Glass,Ceramic,Insulation,Marking,Engine,Window,Red,Nav,Jet,Arc };
struct Mat {
    Finish finish=Finish::Steel;
    V color{.34f,.36f,.38f}; // linear albedo or linear emissive radiance
    float metal=.68f,rough=.38f;
};
enum class Kind { Core,Panel,Truss,Antenna,Radiator,Thruster,Chip,Rock };
struct Part {
    int module=0; // 0 aft, 1 tank, 2 spine, 3 lab, 4 bridge; -1 space environment
    Kind kind=Kind::Core;
    V pivot{};uint32_t id=0;
};
struct Tri { V a,b,c,na,nb,nc;Mat mat;uint32_t part; };
struct Lamp {V p,color;float radius;uint32_t part;Finish finish;};
struct Clip {Pose rest;float scale;uint32_t part;};
struct Mesh {
    std::vector<Part> parts;
    std::vector<Tri> tris;
    std::vector<Lamp> lights;
    std::vector<Clip> clips;
    uint32_t active=0;
    void begin(int module,Kind kind,V pivot){active=uint32_t(parts.size());parts.push_back({module,kind,pivot,active});}
    void light(V p,V color,float radius,Finish f){lights.push_back({p,color,radius,active,f});}
    void tri(V a,V b,V c,Mat m); // flat, all surfaces double-sided
    void quad(V a,V b,V c,V d,Mat m);
    void box(V center,V fullSize,Mat m,Rot r={},float bevel=0);
    void tube(V a,V b,float radiusA,float radiusB,Mat m,int sides=12,bool caps=true,bool smoothNormals=true);
    void beam(V a,V b,float radius,Mat m,int sides=8){tube(a,b,radius,radius,m,sides);}
    void ball(V center,V radii,Mat m,int slices=12,int stacks=8,Rot r={});
    void ring(V center,V axis,float major,float minor,Mat m,int slices=24,int sides=6);
};
Mesh clipPrototype(); // identical folded latches share one Embree child scene
void ship(Mesh& m); // static rest geometry in metres, +X bow, Y dorsal, Z starboard
void fragments(Mesh& m); // append generated debris and nearby rocks in rest space
Pose body(float t); // motion relative to centre of mass
Pose motion(const Part& part,float t); // rest to world, includes body()
float power(Finish f,float t); // multiplier on lights and emissive materials
struct Sprite {V p,color;float radius;}; // additive soft Gaussian, sigma in metres
void transients(Mesh& m,std::vector<Sprite>& sprites,float t); // append after copying ship, rest coords, sprites in world
struct Hit {float dist=0;V normal,rest,localNormal;Mat mat;uint32_t part=0;};
class Trace {
    struct Data;std::shared_ptr<Data> data;
public:
    Trace(const Mesh& mesh,const std::vector<Pose>& transforms);
    bool hit(V origin,V ray,Hit& out)const;
    bool blocked(V origin,V ray,float distance)const;
};
}
