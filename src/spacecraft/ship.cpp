#include "core/scene.hpp"

#include <array>
#include <initializer_list>

namespace film {
namespace {

// VELA / 06. Dimensions are metres; the origin of a mounting plane is on
// the *outside* of the finished part. Castings extend back into their seats.
constexpr Mat shell  {Finish::Paint,     {.685f,.732f,.753f},.13f,.36f};
constexpr Mat frost  {Finish::Ceramic,   {.826f,.851f,.842f},.08f,.32f};
constexpr Mat grey   {Finish::Paint,     {.377f,.446f,.494f},.27f,.41f};
constexpr Mat slate  {Finish::Paint,     {.118f,.157f,.199f},.37f,.40f};
constexpr Mat black  {Finish::Carbon,    {.029f,.039f,.055f},.19f,.49f};
constexpr Mat recess {Finish::Carbon,    {.009f,.014f,.021f},.12f,.56f};
constexpr Mat iron   {Finish::Steel,     {.152f,.173f,.196f},.76f,.39f};
constexpr Mat nickel {Finish::Steel,     {.445f,.493f,.545f},.78f,.29f};
constexpr Mat silver {Finish::Steel,     {.705f,.747f,.785f},.85f,.24f};
constexpr Mat bronze {Finish::Steel,     {.438f,.251f,.134f},.74f,.36f};
constexpr Mat copper {Finish::Gold,      {.803f,.395f,.126f},.78f,.31f};
constexpr Mat foil   {Finish::Insulation,{.726f,.428f,.159f},.68f,.49f};
constexpr Mat wrap   {Finish::Insulation,{.277f,.266f,.243f},.51f,.55f};
constexpr Mat ochre  {Finish::Paint,     {.962f,.378f,.044f},.11f,.38f};
constexpr Mat stripe {Finish::Marking,   {.986f,.430f,.048f},.10f,.40f};
constexpr Mat ink    {Finish::Marking,   {.026f,.046f,.066f},.09f,.51f};
constexpr Mat chalk  {Finish::Marking,   {.806f,.841f,.837f},.08f,.45f};
constexpr Mat glass  {Finish::Glass,     {.014f,.055f,.092f},.64f,.12f};
constexpr Mat blue   {Finish::Window,    {1.42f,2.53f,3.22f},0,0};
constexpr Mat cabin  {Finish::Window,    {3.12f,2.06f,1.13f},0,0};
constexpr Mat beacon {Finish::Red,       {8.20f,.260f,.069f},0,0};
constexpr Mat amber  {Finish::Nav,       {6.80f,2.31f,.449f},0,0};
constexpr Mat green  {Finish::Nav,       {.167f,4.52f,3.00f},0,0};
constexpr Mat flood  {Finish::Nav,       {4.51f,6.21f,7.80f},0,0};
constexpr Mat arc    {Finish::Engine,    {2.16f,9.51f,21.0f},0,0};
constexpr Mat plasma {Finish::Engine,    {13.5f,19.3f,22.0f},0,0};
constexpr Mat halo   {Finish::Engine,    {.204f,2.46f,9.15f},0,0};
constexpr Mat indigo {Finish::Glass,     {.026f,.044f,.135f},.45f,.26f};
constexpr Mat wafer  {Finish::Glass,     {.049f,.079f,.208f},.47f,.30f};

Mat tone(Mat mat,float k){mat.color*=k;return mat;}
V radial(float a){return std::cos(a)*Y+std::sin(a)*Z;}
Rot tangent(V n){return {X,cross(n,X),n};}

struct Pad {
    V p;
    Rot q{};
    V at(float u=0,float v=0,float h=0)const{return p+q*V{u,v,h};}
    Pad shift(float u,float v,float h=0)const{return {at(u,v,h),q};}
};

void box(Mesh& m,Pad f,float w,float h,float d,Mat mat){
    m.box(f.at(0,0,-.5f*d),{w,h,d},mat,f.q);
}

// Octagonal face with clipped corners and a narrow bevel to catch grazing light.
void plate(Mesh& m,Pad f,float w,float h,float d,float clip,Mat mat,float bevel=.068f){
    const float b=std::min({bevel,d*.5f,w*.105f,h*.105f});
    const float c=std::min({clip,w*.42f,h*.42f});
    auto rim=[&](float inset,float z){
        float x=w*.5f-inset,y=h*.5f-inset,k=c-inset*.4f;
        return std::array<V,8>{f.at(k-x,-y,z),f.at(x-k,-y,z),f.at(x,k-y,z),f.at(x,y-k,z),
                               f.at(x-k,y,z),f.at(k-x,y,z),f.at(-x,y-k,z),f.at(-x,k-y,z)};
    };
    auto base=rim(0,-d),edge=rim(0,-b),top=rim(b,0);
    for(int i=0;i<8;i++){
        int j=(i+1)%8;
        m.quad(base[i],base[j],edge[j],edge[i],tone(mat,.78f));
        m.quad(edge[i],edge[j],top[j],top[i],mat);
    }
    for(int i=1;i<7;i++){
        m.tri(top[0],top[i],top[i+1],mat);
        m.tri(base[0],base[i+1],base[i],mat);
    }
}

void rect(Mesh& m,Pad f,float w,float h,Mat mat){
    float a=w*.5f,b=h*.5f;
    m.quad(f.at(-a,-b),f.at(a,-b),f.at(a,b),f.at(-a,b),mat);
}

// Decals are actual cut stencil shapes. Coordinates for each glyph are in ems.
Pad type(Pad f,float size){return {f.p,{f.q.x*size,f.q.y*size,f.q.z}};}
Pad upright(Pad f,float size){return type(f,f.q.y.y<0?-size:size);}
void chevrons(Mesh& m,Pad f,float size,int count,Mat mat){
    Pad g=type(f,size);
    for(int i=0;i<count;i++){
        float u=.36f*(i-(count-1)*.5f);
        for(float s:{-1.f,1.f})
            m.quad(g.at(u+.025f,0),g.at(u+.207f,0),g.at(u-.08f,.5f*s),g.at(u-.262f,.5f*s),mat);
    }
}

void serial(Mesh& m,Pad f,float height,Mat mat){
    Pad g=upright(f,height);
    // 0, with paint bridges down the centres of the two horizontal strokes.
    for(float s:{-1.f,1.f})for(float t:{-1.f,1.f}){
        auto p=[&](float x,float y){return g.at(-.398f+s*x,t*y);};
        m.quad(p(.025f,.336f),p(.141f,.336f),p(.213f,.5f),p(.025f,.5f),mat);
        m.quad(p(.141f,.336f),p(.172f,.305f),p(.342f,.371f),p(.213f,.5f),mat);
        m.quad(p(.172f,.305f),p(.172f,0),p(.342f,0),p(.342f,.371f),mat);
    }
    // 6. Keep the top right open and cut the lower counter through the die.
    Pad a=g.shift(.398f,0);
    m.quad(a.at(-.342f,-.371f),a.at(-.172f,-.305f),a.at(-.172f,.305f),a.at(-.342f,.371f),mat);
    for(float t:{-1.f,1.f}){
        auto p=[&](float x,float y){return a.at(x,t*y);};
        m.quad(p(-.342f,.371f),p(-.172f,.305f),p(-.142f,.336f),p(-.213f,.5f),mat);
        m.quad(p(-.213f,.5f),p(-.142f,.336f),p(-.023f,.336f),p(-.023f,.5f),mat);
        m.quad(p(.023f,.336f),p(.142f,.336f),p(.213f,.5f),p(.023f,.5f),mat);
        m.quad(p(.142f,.336f),p(.172f,.305f),p(.342f,.371f),p(.213f,.5f),mat);
        m.quad(p(.172f,.305f),p(.172f,.247f),p(.342f,.247f),p(.342f,.371f),mat);
    }
    rect(m,a.shift(.257f,-.112f),.17f,.27f,mat);
    m.quad(a.at(.172f,.023f),a.at(.342f,.023f),a.at(.223f,.142f),a.at(.142f,-.012f),mat);
    m.quad(a.at(-.172f,-.012f),a.at(.142f,-.012f),a.at(.223f,.142f),a.at(-.172f,.142f),mat);
}

void nameplate(Mesh& m,Pad f,float height,Mat mat){
    Pad g=upright(f,height);
    for(float s:{-1.f,1.f}){
        auto v=[&](float x,float y){return g.at(-1.72f+x*s,y);};
        m.quad(v(.02f,-.5f),v(.17f,-.5f),v(.51f,.5f),v(.32f,.5f),mat);
        auto a=[&](float x,float y){return g.at(1.72f+x*s,-y);};
        m.quad(a(.02f,-.5f),a(.17f,-.5f),a(.51f,.5f),a(.32f,.5f),mat);
    }
    rect(m,g.shift(1.72f,-.177f),.325f,.142f,mat);
    for(float x:{-.947f,.207f}){
        rect(m,g.shift(x,0),.18f,1.f,mat);
        rect(m,g.shift(x+.429f,-.416f),.678f,.168f,mat);
    }
    rect(m,g.shift(-.518f,.416f),.678f,.168f,mat);
    rect(m,g.shift(-.589f,0),.536f,.152f,mat);
}

// All coaxial profiles share one angular basis. In particular the lip and
// the inside of a bell meet vertex-for-vertex, including at the exhaust end.
struct Lathe {
    Mesh& m;
    V p;
    int count;
    Rot q{};
    V ray(float angle)const{return q*radial(angle);}
    V at(float x,float r,float angle)const{return p+x*q.x+r*ray(angle);}
    void surface(float x0,float r0,float x1,float r1,Mat mat,
                 V n0,V n1)const{
        V a=at(x0,r0,0),b=at(x1,r1,0);
        V na=q*n0,nb=q*n1;
        for(int i=1;i<=count;i++){
            V w=ray(i==count?0.f:tau*i/count);
            V c=p+q.x*x0+w*r0,d=p+q.x*x1+w*r1;
            V nc=q.x*n0.x+w*n0.y,nd=q.x*n1.x+w*n1.y;
            if(r0>0)m.tris.push_back({a,c,d,na,nc,nd,mat,m.active});
            if(r1>0)m.tris.push_back({a,d,b,na,nd,nb,mat,m.active});
            a=c;b=d;na=nc;nb=nd;
        }
    }
    void skin(float x0,float r0,float x1,float r1,Mat mat)const{
        V n=norm(V{r0-r1,x1-x0,0});
        surface(x0,r0,x1,r1,mat,n,n);
    }
    void collar(float x,float width,float r,float lip,Mat mat)const{
        float l=x-.5f*width,h=x+.5f*width;
        float b=std::min(.24f*width,lip*.53f);
        skin(l,r-lip,l+b,r,mat);
        skin(l+b,r,h-b,r,mat);
        skin(h-b,r,h,r-lip,mat);
    }
    void sector(float x0,float r0,float x1,float r1,float start,float end,int n,Mat mat)const{
        V a=at(x0,r0,start),b=at(x1,r1,start);
        for(int i=1;i<=n;i++){
            float u=mix(start,end,float(i)/n);
            V c=at(x0,r0,u),d=at(x1,r1,u);
            m.quad(a,c,d,b,mat);a=c;b=d;
        }
    }
};

// A miter at each bend keeps even the small-bore lines continuous in silhouette.
void pipe(Mesh& m,float r,Mat mat,std::initializer_list<V> path){
    const V* a=path.begin();
    V d=norm(a[1]-a[0]);
    V u=norm(cross(d,std::abs(d.y)<.8f?Y:Z));
    std::array<V,8> prev{};
    for(const V* p=a;p!=path.end();p++){
        V next=(p+1==path.end())?d:norm(p[1]-p[0]);
        V plane=norm(d+next),v=cross(d,u);
        std::array<V,8> ring;
        for(int j=0;j<8;j++){
            V delta=r*(u*std::cos(j*tau/8)+v*std::sin(j*tau/8));
            ring[j]=*p+delta-d*(dot(delta,plane)/std::max(.1f,dot(d,plane)));
        }
        if(p!=a)for(int j=0;j<8;j++){
            int k=(j+1)%8;
            m.quad(prev[j],prev[k],ring[k],ring[j],mat);
        }
        prev=ring;d=next;
        V b=ring[0]-*p;
        u=norm(b-d*dot(b,d));
    }
}

void louver(Mesh& m,Pad f,float w,float h,int n){
    plate(m,f,w,h,.24f,.19f,recess,.04f);
    for(int i=0;i<n;i++){
        float pitch=(h-.24f)/n,y=pitch*(i-.5f*(n-1));
        Rot q=f.q*turn(X,rad(-24));
        m.box(f.at(0,y,.057f),{w-.39f,pitch*.55f,.082f},i%3?iron:slate,q);
    }
}

void hatch(Mesh& m,Pad f,float w,float h,Mat mat){
    plate(m,f,w,h,.21f,.23f,black,.035f);
    plate(m,f.shift(0,0,.056f),w-.17f,h-.17f,.097f,.18f,mat,.031f);
    for(float s:{-1.f,1.f}){
        box(m,f.shift(.5f*s*(w-.51f),0,.125f),.13f,h*.41f,.099f,iron);
        rect(m,f.shift(.5f*s*(w-.51f),.092f,.139f),.084f,.15f,stripe);
    }
    rect(m,f.shift(0,h*.24f,.075f),w*.31f,.09f,ink);
}

void lamp(Mesh& m,V seat,V n,Mat lens,float r=.24f){
    m.tube(seat-.18f*n,seat+.085f*n,1.52f*r,1.2f*r,iron,12);
    m.tube(seat+.078f*n,seat+.19f*n,r,r*.86f,lens,12);
    m.light(seat+.28f*n,lens.color*.49f,r*2.06f,lens.finish);
}

// The two strips in a window stand for a recessed light well and the sill.
void windows(Mesh& m,Pad f,float w,float h,int n,unsigned seed){
    plate(m,f,w,h,.42f,.27f,black);
    float pitch=(w-.7f)/n;
    for(int i=0;i<n;i++){
        float x=(i-.5f*(n-1))*pitch;
        Pad g=f.shift(x,0,.035f);
        float u=rnd(seed+i);
        box(m,g,pitch*.79f,h*.65f,.08f,glass);
        if(u>.19f){
            Mat light=u>.68f?cabin:blue;
            rect(m,g.shift(0,.044f*h,.017f),pitch*.69f,h*.39f,tone(light,.34f+.55f*rnd(seed+i+100)));
        }
        box(m,g.shift(0,-.296f*h,.074f),pitch*.85f,.065f,.11f,nickel);
    }
}

// A closed, chamfered pressure body through a list of transverse frames.
struct Station {float x,top,keel,beam;};
void bodywork(Mesh& m,V origin,std::initializer_list<Station> stations,Mat mat){
    std::array<V,8> prev{};
    for(const Station* s=stations.begin();s!=stations.end();s++){
        V o=origin+X*s->x,u=Y*s->top,d=-Y*s->keel,w=Z*s->beam;
        std::array<V,8> ring{o+u+.46f*w,o+.44f*u+w,o+.44f*d+w,o+d+.46f*w,
                             o+d-.46f*w,o+.44f*d-w,o+.44f*u-w,o+u-.46f*w};
        for(int i=0;i<8;i++){
            int j=(i+1)%8;
            if(s==stations.begin())m.tri(o,ring[j],ring[i],mat);
            else m.quad(prev[i],prev[j],ring[j],ring[i],mat);
            if(s+1==stations.end())m.tri(o,ring[i],ring[j],mat);
        }
        prev=ring;
    }
}

// Four three-axis reaction-control pallets per end. The large radial port is
// at the quoted jet origin; the smaller opposing ones trim pitch and yaw.
void controlJets(Mesh& m,int module,float x,float y,float z){
    for(float sy:{-1.f,1.f})for(float sz:{-1.f,1.f}){
        V p{x,sy*y,sz*z},n=norm(Y*sy+Z*sz);
        Pad f{p,tangent(n)};
        m.begin(module,Kind::Thruster,p-n);
        plate(m,f.shift(0,0,-.68f),4.13f,3.71f,3.45f,.78f,grey,.18f);
        plate(m,f.shift(0,0,-.41f),3.89f,3.29f,.48f,.71f,black);
        for(float s:{-1.f,1.f}){
            box(m,f.shift(0,1.42f*s,-.29f),2.21f,.19f,.26f,ochre);
            for(float j:{-1.f,1.f}){
                V a=f.at(j*1.57f,.85f*s,-.46f);
                m.beam(a,a+.16f*n,.115f,silver,6);
            }
        }
        for(int i=-2;i<=2;i++){
            float r=i==0?.606f:.291f;
            V off=i==0?V{}:((std::abs(i)==2?X:f.q.y)*(i<0?-1.f:1.f));
            V axis=norm(n+.84f*off),up=norm(cross(axis,f.q.y));
            V lip=p+1.17f*off+.122f*n;
            Lathe port{m,lip,14,{axis,up,cross(axis,up)}};
            port.skin(-.89f,.58f*r,0,r,iron);
            port.skin(0,r,0,.79f*r,nickel);
            port.skin(0,.79f*r,-.39f,.42f*r,recess);
            port.skin(-.39f,.42f*r,-.39f,0,black);
        }
    }
}

// DRIVE SECTION. The converging inner liner, radiant thrust vanes, and the
// segmented outer heat shield use the same set of longitudinal stations.
void drive(Mesh& m,V c,bool main){
    float e=main?-123.f:-119.75f,r=main?7.45f:5.76f;
    int blades=main?24:20;
    const float throat=-105.85f,L=throat-e;
    auto x=[&](float u){return e+L*u;};
    m.begin(0,Kind::Thruster,c+X*x(.76f));
    Lathe b{m,c,blades*3};
    m.light(c+(e-.14f)*X,{2,9,24},.9f*r,Finish::Engine);

    b.skin(e,.91f*r,e,.985f*r,nickel);
    b.skin(e,.985f*r,e+.24f,r,silver);
    b.skin(e+.24f,r,e+.59f,.994f*r,iron);
    b.skin(e+.59f,.994f*r,e+.72f,.968f*r,bronze);
    b.skin(e+.72f,.968f*r,x(.32f),.87f*r,iron);
    b.skin(x(.32f),.87f*r,x(.64f),.698f*r,black);
    b.skin(x(.64f),.698f*r,x(.89f),.466f*r,iron);
    b.skin(x(.89f),.466f*r,throat,.431f*r,bronze);
    b.skin(throat,.431f*r,-104.61f,.596f*r,iron);
    b.skin(-104.61f,.596f*r,-97.4f,.604f*r,wrap);
    b.skin(-97.4f,.604f*r,-93.9f,.83f*r,iron);

    b.skin(throat,0,throat,.205f*r,plasma);
    b.skin(throat,.205f*r,throat-.17f,.274f*r,arc);
    b.skin(throat-.17f,.274f*r,throat,.35f*r,plasma);
    b.skin(throat,.35f*r,x(.83f),.421f*r,arc);
    b.skin(x(.83f),.421f*r,x(.67f),.556f*r,halo);
    b.skin(x(.67f),.556f*r,x(.64f),.588f*r,plasma);
    b.skin(x(.64f),.588f*r,x(.39f),.752f*r,halo);
    b.skin(x(.39f),.752f*r,x(.36f),.768f*r,arc);
    b.skin(x(.36f),.768f*r,x(.14f),.851f*r,iron);
    b.skin(x(.14f),.851f*r,x(.115f),.866f*r,arc);
    b.skin(x(.115f),.866f*r,e+.33f,.882f*r,black);
    b.skin(e+.33f,.882f*r,e,.91f*r,bronze);
    for(int i=0;i<blades;i++){
        float a=tau*i/blades,w=tau/blades;
        b.sector(x(.65f),.567f*r,x(.359f),.749f*r,a+.16f*w,a+.85f*w,2,arc);
        b.sector(x(.359f),.749f*r,x(.113f),.847f*r,a+.235f*w,a+.78f*w,2,plasma);
        b.sector(x(.113f),.847f*r,e+.41f,.871f*r,a+.33f*w,a+.67f*w,2,arc);
        b.sector(e+.71f,.982f*r,x(.32f),.893f*r,a+.06f*w,a+.94f*w,3,i%5?slate:grey);
        b.sector(x(.32f),.893f*r,x(.61f),.732f*r,a+.11f*w,a+.89f*w,3,i%2?iron:slate);
        b.sector(e+.057f,.998f*r,e+.43f,1.007f*r,a+.1f*w,a+.9f*w,3,i%5?nickel:ochre);
        V p=b.at(x(.307f),.897f*r,a),q=b.at(x(.633f),.719f*r,a);
        pipe(m,.084f,i%3?nickel:copper,{b.at(e+.5f,.981f*r,a),p,q,b.at(x(.91f),.464f*r,a)});
    }
    b.collar(x(.31f),.34f,.918f*r,.325f,bronze);
    b.collar(x(.632f),.52f,.754f*r,.46f,nickel);
    b.collar(x(.865f),.32f,.525f*r,.36f,copper);
    b.collar(-104.2f,.67f,.665f*r,.57f,nickel);
    b.collar(-99.6f,.53f,.682f*r,.62f,bronze);
    b.collar(-96.8f,1.28f,.857f*r,1.72f,black);
    b.collar(-95.77f,.69f,.906f*r,1.7f,nickel);

    // Gimbal actuators, expansion loops and removable pump shrouds.
    for(int i=0;i<8;i++){
        float a=tau*i/8;
        V n=radial(a),v=cross(n,X);
        V start=b.at(x(.634f),.74f*r,a),end=b.at(-96.f,.846f*r,a);
        m.begin(0,Kind::Truss,(start+end)*.5f);
        m.beam(start,end,.172f,silver,8);
        m.beam(mix(start,end,.47f),end,.338f,i%2?slate:grey,10);
        m.beam(mix(start,end,.46f),mix(start,end,.52f),.396f,bronze,10);
        m.beam(start-.42f*v,start+.42f*v,.327f,iron,8);
        float t=a+.235f;
        pipe(m,.152f,i%2?copper:nickel,{b.at(-105.7f,.395f*r,t),b.at(-104.28f,.733f*r,t),
             b.at(-101.16f,.744f*r,t),b.at(-100.23f,.851f*r,t),b.at(-96.f,.91f*r,t),b.at(-94.f,.7f*r,t)});
        if(i%2==0){
            m.begin(0,Kind::Panel,b.at(-101.1f,.61f*r,a+.39f));
            b.sector(-104.14f,.69f*r,-103.26f,.783f*r,a+.27f,a+.65f,5,grey);
            b.sector(-103.26f,.783f*r,-99.2f,.802f*r,a+.27f,a+.65f,5,shell);
            b.sector(-99.2f,.802f*r,-98.64f,.809f*r,a+.27f,a+.65f,5,ochre);
            b.sector(-98.64f,.809f*r,-96.1f,.876f*r,a+.27f,a+.65f,5,grey);
        }
    }
}

void engineering(Mesh& m){
    m.begin(0,Kind::Core,{-86,0,0});
    bodywork(m,{},{{-95.3f,14.3f,14.3f,15.2f},{-93.4f,15.6f,15.6f,16.3f},
                   {-91.3f,15.6f,15.6f,16.3f},{-89.8f,13.6f,13.6f,14.4f},
                   {-78.1f,13.6f,13.6f,14.4f},{-74.58f,10.9f,10.9f,11.8f}},iron);
    bodywork(m,{},{{-93.24f,15.9f,15.9f,16.62f},{-92.55f,15.9f,15.9f,16.62f},
                    {-92.29f,15.4f,15.4f,16.1f}},grey);
    m.tube({-78,0,0},{-74.47f,0,0},9.3f,8.74f,slate,24);
    for(float sy:{-1.f,1.f})for(float sz:{-1.f,1.f}){
        V p{0,sy*9.65f,sz*10.25f};
        m.begin(0,Kind::Core,p-X*91.f);
        // Neck down behind the thrust plate, clear of the RCS pallet at -84.
        Lathe mount{m,p,20};
        mount.skin(-95.41f,0,-95.41f,5.62f,slate);
        mount.skin(-95.41f,5.62f,-92.f,6.07f,slate);
        mount.skin(-92.f,6.07f,-86.7f,2.43f,black);
        mount.skin(-86.7f,2.43f,-81.51f,2.26f,iron);
        mount.skin(-81.51f,2.26f,-77.f,2.93f,slate);
        mount.skin(-77.f,2.93f,-77.f,0,iron);
        drive(m,p,false);
    }
    drive(m,{},true);
    for(int i=0;i<4;i++){
        V n=radial(i*pi*.5f);
        Pad f{V{-84,0,0}+n*(i%2?14.4f:13.6f),tangent(n)};
        m.begin(0,Kind::Panel,f.p);
        plate(m,f.shift(.3f,0,.68f),13.7f,10.45f,1.37f,2.06f,black,.16f);
        plate(m,f.shift(-.3f,0,.96f),11.89f,9.84f,.58f,1.58f,i==2?slate:grey,.16f);
        louver(m,f.shift(-3.13f,0,1.08f),4.34f,6.28f,10);
        plate(m,f.shift(2.05f,.34f,1.5f),5.63f,7.39f,.78f,.92f,shell,.16f);
        rect(m,f.shift(3.76f,.34f,1.52f),.66f,6.85f,stripe);
        hatch(m,f.shift(1.14f,1.27f,1.61f),2.36f,2.74f,grey);
        chevrons(m,f.shift(1.37f,-1.71f,1.53f),1.68f,3,ink);
        for(float s:{-1.f,1.f}){
            V inlet=f.at(-10.f,s*4.26f,-.18f);
            pipe(m,.38f,nickel,{inlet,f.at(-8.f,s*4.26f,2.47f),f.at(-6.71f,s*5.18f,2.47f),
                 f.at(-3.36f,s*5.61f,1.25f),f.at(4.6f,s*5.61f,1.25f),f.at(9.8f,s*4.2f,-1.36f)});
            pipe(m,.16f,copper,{f.at(-6.8f,s*4.5f,.26f),f.at(-5.f,s*4.5f,1.24f),
                 f.at(3.82f,s*4.5f,1.24f),f.at(7.58f,s*4.16f,-.27f)});
            for(float x:{-4.26f,1.6f,4.46f})
                box(m,f.shift(x,s*5.59f,1.76f),.41f,1.26f,2.05f,slate);
        }
        m.begin(0,Kind::Panel,f.at(-8.1f,0,1.58f));
        plate(m,f.shift(-8.42f,0,2.67f),3.41f,7.02f,1.31f,.64f,grey);
        box(m,f.shift(-8.43f,0,2.78f),.91f,6.81f,.25f,ochre);
        if(i!=2)lamp(m,f.at(-8.43f,0,2.8f),n,i==0?beacon:amber);
    }
    controlJets(m,0,-84,13,11);
}

// CRYOGEN FARM. The ellipsoidal ends have analytic normals; the two poles
// meet the hard points on the transverse manifolds at x = -72 and -28.
void reservoir(Mesh& m,V centre,float r,float barrel,Mat jacket){
    const bool small=r<5;
    const float cap=21.43f-barrel;
    const V out=norm(V{0,centre.y,centre.z});
    m.begin(1,Kind::Panel,centre);
    Lathe tank{m,centre,small?32:44};
    tank.skin(-barrel,r,barrel,r,jacket);
    for(float s:{-1.f,1.f}){
        float pole=s*21.43f;
        auto point=[&](int i){
            float t=(s<0?i:8-i)*pi/16;
            return V{s*(barrel+cap*std::cos(t)),r*std::sin(t),0};
        };
        auto normal=[&](V p){return norm(V{(p.x-s*barrel)/(cap*cap),p.y/(r*r),0});};
        for(int i=0;i<8;i++){
            V a=point(i),b=point(i+1);
            int band=s<0?i:7-i;
            Mat finish=band<2?iron:(band==2?bronze:(band==7?grey:(small?wrap:foil)));
            tank.surface(a.x,a.y,b.x,b.y,finish,normal(a),normal(b));
        }
        V flange=centre+pole*X;
        m.tube(flange-s*1.16f*X,flange+s*1.46f*X,1.27f,1.22f,iron,16);
        tank.collar(pole-.071f*s,.62f,1.58f,.67f,nickel);
        tank.collar(s*barrel,.68f,r+.11f,.27f,iron);
        tank.collar(s*(barrel-.57f),.22f,r+.09f,.22f,bronze);
        float tie=s*(barrel-3.63f);
        tank.collar(tie,1.34f,r+.208f,.292f,black);
        tank.collar(tie,.72f,r+.342f,.207f,nickel);
        for(float edge:{-1.f,1.f})
            tank.skin(tie+.44f*edge-.055f,r+.225f,tie+.44f*edge+.055f,r+.225f,silver);
        for(float t:{-.58f,.34f,1.24f}){
            V n=turn(X,t)*out;
            Pad buckle{centre+tie*X+(r+.53f)*n,tangent(n)};
            plate(m,buckle,1.76f,1.29f,.52f,.25f,slate);
            box(m,buckle.shift(0,0,.112f),.81f,.96f,.18f,grey);
            for(float k:{-.65f,.65f})box(m,buckle.shift(k,0,.178f),.16f,1.08f,.31f,copper);
        }
        // Meridional welds in the thermal blanket over each head.
        for(int i=0;i<12;i++){
            float a=tau*i/12;
            for(int j=2;j<7;j++){
                V p=point(s<0?j:8-j),q=point(s<0?j+1:7-j);
                tank.sector(p.x,p.y+.054f,q.x,q.y+.054f,a-.011f,a+.011f,1,bronze);
            }
        }
    }
    float colourBand=small?7.6f:(centre.y>0?-7.41f:6.85f);
    tank.skin(colourBand-1.21f,r+.036f,colourBand+1.21f,r+.036f,small?slate:ochre);
    tank.skin(colourBand+1.52f,r+.036f,colourBand+1.87f,r+.036f,small?ochre:ink);
    tank.skin(-2.8f,r+.023f,-2.67f,r+.023f,grey);
    tank.skin(3.16f,r+.023f,3.24f,r+.023f,iron);

    // Pressure-relief gallery on one flank, with a smaller parallel return.
    V side=small?out:Z*(centre.z<0?-1.f:1.f);
    V n=small?turn(X,.61f)*side:norm(side+Y*(centre.y>0?1.27f:-1.27f));
    Pad f{centre+n*(r+.42f),tangent(n)};
    for(int j=0;j<2;j++){
        float y=j?.47f:-.33f;
        pipe(m,j?.126f:.255f,j?bronze:silver,
             {f.at(-barrel-3.56f,y,-2),f.at(-barrel-1.79f,y,.14f),
              f.at(barrel+1.79f,y,.14f),f.at(barrel+3.56f,y,-2)});
    }
    for(float k:{-.94f,-.39f,.14f,.63f,.94f}){
        Pad clamp=f.shift(barrel*k,0,.5f);
        box(m,clamp,.41f,1.52f,1.02f,iron);
        box(m,clamp.shift(0,0,.077f),.35f,1.26f,.13f,nickel);
    }
    if(!small){
        Pad f2{centre+(r+.176f)*side,tangent(side)};
        if(centre.y>0){
            plate(m,f2.shift(.4f,0),9.51f,2.66f,.48f,.45f,frost);
            nameplate(m,f2.shift(-.12f,0,.023f),1.48f,ink);
            rect(m,f2.shift(4.31f,0,.023f),.41f,2.01f,stripe);
        }else{
            plate(m,f2.shift(-2.08f,0),10.47f,2.22f,.48f,.43f,black);
            louver(m,f2.shift(-3.41f,0,.12f),6.51f,1.87f,4);
            chevrons(m,f2.shift(1.24f,0,.022f),1.43f,3,stripe);
        }
    }
}

void propellant(Mesh& m){
    m.begin(1,Kind::Core,{-50,0,0});
    m.tube({-73.53f,0,0},{-26.49f,0,0},4.9f,4.9f,black,16);
    for(int i=0;i<8;i++){
        V v=radial(tau*i/8)*4.94f;
        m.beam(v-X*73.61f,v-X*26.3f,.37f,i%2?iron:bronze,8);
    }
    for(int i=0;i<6;i++){
        float s=i%2?-1.f:1.f;
        bool aux=i>=4;
        V offset=aux?V{0,s*12.84f,0}:V{0,s*6.96f,i<2?9.28f:-9.28f};
        reservoir(m,offset-50*X,aux?4.19f:(s>0?5.92f:5.74f),
                  aux?15.63f:(s>0?14.38f:13.68f),aux?grey:(s>0?shell:nickel));
        for(float end:{-1.f,1.f}){
            float x=-50+end*22.16f;
            V start=X*x+norm(offset)*4.1f,hub=X*x+offset;
            m.begin(1,Kind::Truss,(start+hub)*.5f);
            m.tube(start,hub,1.27f,.97f,slate,10,true,false);
            V v=cross(norm(offset),X);
            for(float t:{-1.f,1.f}){
                m.beam(start+3.17f*t*v,hub+1.04f*t*v,.34f,nickel,8);
                pipe(m,.218f,t<0?copper:iron,{start+1.91f*t*v,hub+1.97f*t*v,
                     hub-end*1.48f*X+2.2f*t*v,hub-end*3.02f*X+1.6f*t*v});
            }
            m.beam(hub-1.02f*X,hub+1.05f*X,1.71f,grey,12);
        }
    }

    // External transfer tunnels bolt into the transverse frames above and
    // below the inter-tank gap, leaving the dished tank ends exposed.
    for(float s:{-1.f,1.f}){
        Pad f{{-50,0,s*13.69f},tangent(s*Z)};
        m.begin(1,Kind::Core,f.p);
        for(float t:{-1.f,1.f}){
            m.beam(f.at(-23.85f,t*1.27f),f.at(23.85f,t*1.27f),.307f,grey,8);
            pipe(m,t<0?.25f:.485f,t<0?copper:iron,
                 {f.at(-23.67f,t*.47f,-2.38f),f.at(-21.43f,t*.47f,-.48f),
                  f.at(20.73f,t*.47f,-.48f),f.at(23.61f,t*.47f,-3.34f)});
        }
        for(int i=0;i<12;i++){
            float x=-21.45f+3.9f*i,k=i%2?-1.f:1.f;
            m.begin(1,Kind::Truss,f.at(x));
            m.beam(f.at(x-1.95f,k*1.27f,.13f),f.at(x+1.95f,-k*1.27f,.13f),.158f,nickel,6);
            if(i%3==0){
                box(m,f.shift(x,0,.62f),1.436f,3.48f,1.83f,slate);
                for(float t:{-1.f,1.f})m.beam(f.at(x,0,-1),f.at(x,t*5.1f,-2.93f),.59f,iron,8);
                box(m,f.shift(x,0,.75f),1.11f,2.73f,.23f,i==0?ochre:grey);
            }
        }
        for(float t:{-1.f,1.f}){
            Pad block=f.shift(t*10.54f,0,1.07f);
            m.begin(1,Kind::Panel,block.p);
            plate(m,block,5.92f,3.68f,1.89f,.71f,grey);
            hatch(m,block.shift(-1.24f,0,.108f),2.19f,2.7f,shell);
            louver(m,block.shift(1.24f,0,.114f),1.89f,2.31f,6);
            if(t>0)lamp(m,block.at(0,1.49f),s*Z,amber,.19f);
        }
    }
}

// THERMAL CONTROL. Each leaf has its own knuckles, fluid header and two
// independent emitting faces. Leave a gap between the four banks of tiles.
void radiatorFace(Mesh& m,Pad f,float w,float h,int rows,int id){
    float pitch=(h-.19f)/rows;
    for(int i=0;i<rows;i++)for(int j=0;j<2;j++){
        float x=(j?1.f:-1.f)*(.25f*w+.035f),y=(i-.5f*(rows-1))*pitch;
        float a=.5f*w-.21f,b=pitch-.125f;
        Pad cell=f.shift(x,y,.027f);
        Mat base=(i+2*j+id)%4?indigo:wafer;
        rect(m,cell,a,b,tone(base,.86f+.28f*rnd(101*id+2*i+j)));
        for(int k=1;k<10;k++){
            Mat line=k==5?slate:tone(wafer,1.43f);
            rect(m,cell.shift(a*(k*.1f-.5f),0,.016f),k==5?.055f:.024f,b-.04f,line);
        }
        for(float s:{-1.f,1.f}){
            rect(m,cell.shift(0,s*.314f*b,.026f),a-.04f,.024f,slate);
            rect(m,cell.shift(s*.41f*a,.5f*b+.031f,.015f),.32f,.063f,bronze);
        }
    }
    box(m,f.shift(0,0,.064f),.092f,h,.083f,iron);
    for(float s:{-1.f,1.f}){
        box(m,f.shift(s*(w*.5f-.026f),0,.076f),.071f,h,.092f,copper);
        for(float t:{-1.f,1.f}){
            Pad key=f.shift(s*(w*.5f-.094f),t*(h*.5f-.207f),.121f);
            box(m,key,.313f,.427f,.145f,nickel);
            rect(m,key.shift(0,0,.022f),.17f,.24f,ink);
        }
    }
}

void radiator(Mesh& m,V pivot,V a,V b,float width,int id,bool distal,bool nav){
    m.begin(2,Kind::Radiator,pivot);
    V along=norm(b-a),n=cross(X,along);
    float length=len(b-a),w=width-.79f,h=length-1.42f;
    Pad f{(a+b)*.5f,{X,along,n}};
    m.box(f.p,{width-.39f,length-.79f,.211f},black,f.q);
    for(float s:{-1.f,1.f}){
        Pad surface{f.at(0,0,.111f*s),{X,along*s,n*s}};
        radiatorFace(m,surface,w,h,h>13.f?5:4,id);
        float x=(width*.5f-.196f)*s;
        box(m,f.shift(x,0,.196f),.326f,length-.59f,.392f,distal?grey:shell);
        m.beam(f.at(x,0.54f-length*.5f,-.221f),f.at(x,length*.5f-.54f,-.221f),.108f,bronze,8);
        float y=(length*.5f-.569f)*s;
        box(m,f.shift(0,y,.202f),width-.32f,.388f,.404f,iron);
        box(m,f.shift(0,y,.253f),width*.54f,.318f,.102f,grey);
        for(float u:{-.387f,.387f}){
            box(m,f.shift(width*u,y,.281f),.68f,.455f,.562f,s>0&&distal?ochre:nickel);
        }
    }
    // Odd/even interleaved hinge barrels at the fold.
    for(int i=0;i<5;i++){
        float x=(i-2)*width*.184f;
        V at=(i%2)?a:b;
        m.beam(at+(x-.64f)*X,at+(x+.64f)*X,.315f,slate,10);
        m.beam(at+(x-.21f)*X,at+(x+.21f)*X,.338f,i==2?ochre:nickel,10);
        m.box(at+x*X+along*(i%2?.33f:-.33f),{.52f,.68f,.296f},grey,f.q);
    }
    m.tube(b-X*(width*.5f-.083f),b+X*(width*.5f-.083f),.17f,.17f,nickel,10);
    if(nav){
        V base=b-X*(width*.5f-.46f);
        m.box(base,{.76f,.71f,.65f},slate,f.q,.073f);
        lamp(m,base+along*.344f,along,b.z>0?green:beacon,.205f);
    }
}

void wings(Mesh& m,float s,bool upper){
    int count=upper?3:2;
    for(int i=0;i<count;i++){
        float x=upper?-20.91f+9.21f*i:.68f+9.13f*i;
        float k=upper?1.f:-1.f;
        V root{x,8.68f*k,8.68f*s},p{x,upper?11.84f:-10.25f,12.8f*s};
        V a{x,upper?14.16f:-11.43f,16.7f*s};
        V b{x,upper?28.46f:-15.27f,s*(upper?29.41f:26.42f)};
        V c{x,upper?24.25f:-23.18f,s*(upper?44.21f:36.64f)};
        // Keep the inner yoke on the truss. Both panels swing about the same
        // hinge, so the hinge stays continuous up to the first failed latch.
        m.begin(2,Kind::Truss,(root+p)*.5f);
        m.beam(p-2.4f*X,p+2.4f*X,.61f,iron,12);
        for(float t:{-1.f,1.f}){
            m.beam(root+3.73f*t*X,p+t*1.48f*X,.39f,shell,8);
            m.beam(root-t*X,p+t*1.48f*X,.205f,nickel,8);
            m.beam(p+t*1.69f*X,p+t*2.19f*X,.729f,ochre,12);
        }
        m.begin(2,Kind::Radiator,p);
        m.beam(p-.83f*X,p+.83f*X,.726f,grey,12);
        for(float t:{-1.f,1.f}){
            m.beam(p+.59f*t*X,a+3.43f*t*X,.276f,nickel,8);
            m.beam(p+1.29f*t*X,a-.37f*t*X,.188f,grey,8);
            pipe(m,.135f,bronze,{p+2.13f*t*X,p+1.94f*t*X+Z*s,
                 a+2.29f*t*X-Z*s*.8f,a+2.64f*t*X});
        }
        m.beam(a-X*4.23f,a+X*4.23f,.226f,iron,12);
        radiator(m,p,a,b,8.81f,2*i,false,false);
        radiator(m,p,b,c,8.59f,2*i+1,true,upper&&i==0);
    }
}

void accumulator(Mesh& m,float s){
    Pad f{{14.39f,-.78f,10.73f*s},tangent(s*Z)};
    m.begin(2,Kind::Truss,f.p);
    for(float u:{-1.f,1.f}){
        m.beam(f.at(5.02f*u,-8,-2.1f),f.at(5.02f*u,8,-2.1f),.37f,slate,8);
        m.beam(f.at(-5.11f,u*2.48f,-.37f),f.at(5.11f,u*2.48f,-.37f),.32f,grey,8);
        for(float v:{-1.f,1.f})m.beam(f.at(5.01f*u,6.11f*v,-2.09f),f.at(5.01f*u,2.52f*v,-.37f),.32f,iron,8);
    }
    for(float u:{-1.f,1.f}){
        V centre=f.at(2.43f*u,0);
        m.begin(2,Kind::Panel,centre);
        m.ball(centre,{2.19f,2.19f,2.19f},u>0?foil:nickel,20,12);
        m.ring(centre,Y,2.17f,.102f,iron,24,5);
        m.ring(centre,X,2.164f,.118f,grey,24,5);
        for(float v:{-1.f,1.f}){
            V seat=centre+Y*(2.06f*v);
            m.beam(seat,seat+v*.7f*Y,.49f,iron,10);
            m.beam(seat+.32f*v*Y,seat+.51f*v*Y,.56f,copper,10);
        }
        pipe(m,.111f,bronze,{centre-2.56f*Y,centre-3.07f*Y,centre-3.46f*Y-1.75f*f.q.z,
              centre-3.46f*Y-6.21f*f.q.z});
    }
}

void spine(Mesh& m){
    constexpr float stations[]{-24.88f,-14.51f,-2.24f,10.27f,21.94f};
    constexpr V corner[]{ {0,8.68f,8.68f},{0,-8.68f,8.68f},
                           {0,-8.68f,-8.68f},{0,8.68f,-8.68f} };
    m.begin(2,Kind::Core,{-1.5f,0,0});
    m.tube({-25.52f,0,0},{22.56f,0,0},3.79f,3.79f,black,16,true,false);
    for(int i=0;i<12;i++){
        V n=radial(tau*i/12),offset=4.29f*n;
        float r=i%3?.225f:.521f;
        m.beam(offset-25.82f*X,offset+22.86f*X,r,i%3?nickel:bronze,10);
        for(float x:{-18.77f,3.64f,18.12f})m.beam(offset+(x-.31f)*X,offset+(x+.31f)*X,r+.116f,slate,8);
    }
    Lathe hub{m,{},24};
    for(int i=0;i<5;i++){
        const float x=stations[i];
        V c=X*x;
        m.begin(2,Kind::Core,c);
        hub.collar(x,1.72f,5.86f,2.27f,iron);
        hub.collar(x,.78f,6.03f,.4f,i==2?ochre:grey);
        for(int j=0;j<4;j++){
            V a=c+corner[j],b=c+corner[(j+1)%4];
            V outward=norm(a+b-c*2),edge=norm(b-a);
            m.begin(2,Kind::Truss,(a+b)*.5f);
            m.beam(a,b,.365f,i%2?slate:grey,8);
            m.beam(c+outward*4.65f,a,.298f,nickel,8);
            m.beam(c+outward*4.65f,b,.298f,nickel,8);
            m.box(a,{1.82f,1.68f,1.68f},iron,{},.165f);
            m.box(a+outward*.868f,{1.56f,1.46f,.27f},i==2?ochre:grey,tangent(outward));
            if(i==0||i==4){
                m.beam(c+outward*4.96f,c+outward*8.7f,.76f,bronze,8);
                for(float t:{-1.f,1.f})m.beam(c+outward*5.5f,c+outward*8.68f+t*3.6f*edge,.18f,iron,6);
            }
        }
    }
    for(int j=0;j<4;j++){
        V a=corner[j],b=corner[(j+1)%4],n=norm(a+b),v=norm(b-a);
        m.begin(2,Kind::Core,a-X*1.5f);
        m.beam(a-25.91f*X,a+22.91f*X,.556f,shell,8);
        V loom=a-n*.57f+v*1.16f;
        m.beam(loom-25.61f*X,loom+22.8f*X,.284f,bronze,8);
        for(int i=0;i<4;i++){
            float l=stations[i],h=stations[i+1],x=(l+h)*.5f;
            V p=X*l+((i+j)%2?a:b),q=X*h+((i+j)%2?b:a);
            m.begin(2,Kind::Truss,(p+q)*.5f);
            m.beam(p,q,.361f,(i==1||i==2)?shell:grey,8);
            m.beam(p-.64f*n,q-.64f*n,.161f,nickel,8);
            m.beam(mix(p,q,.434f),mix(p,q,.566f),.44f,i%2?slate:ochre,8);
            for(float t:{.12f,.84f})m.beam(mix(p,q,t),mix(p,q,t+.047f),.457f,iron,8);
            m.begin(2,Kind::Truss,X*x+a);
            m.beam(a+X*x,cross(n,X)*2.18f+n*2.91f+X*x,.22f,slate,8);
            m.beam(a+X*(x-.51f),a+X*(x+.51f),.68f,iron,8);
            m.beam(X*l+(i%2?a:b)-n,X*h+(i%2?b:a)-n,.082f,copper,6);
            for(float t:{.25f,.75f}){
                V o=a+X*mix(l,h,t);
                m.beam(o,o+loom-a,.243f,slate,6);
                m.beam(o-.165f*X,o+.165f*X,.622f,nickel,8);
            }
        }
        if(j%2==1){
            Pad f{n*6.2f-X*7.8f,tangent(n)};
            m.begin(2,Kind::Panel,f.p);
            plate(m,f,10.53f,4.72f,2.34f,.66f,grey);
            hatch(m,f.shift(-2.61f,0,.107f),3.63f,3.28f,shell);
            louver(m,f.shift(2.24f,0,.112f),4.62f,3.41f,7);
        }
    }
    for(float s:{-1.f,1.f}){
        accumulator(m,s);
        wings(m,s,true);
        wings(m,s,false);
    }
}

// SCIENCE SECTION. A recessed pressure door sits behind the capture ring.
// Axial distances in this assembly run outboard along the docking axis.
void docking(Mesh& m,float s){
    Pad f{{42.39f,.22f,14.52f*s},tangent(s*Z)};
    V n=f.q.z;
    m.begin(3,Kind::Core,f.p);
    Lathe d{m,f.p,48,{n,f.q.x,f.q.y}};
    d.skin(-.63f,5.35f,.29f,5.35f,iron);
    d.skin(.29f,5.35f,.64f,5.04f,slate);
    d.skin(.64f,5.04f,.64f,3.97f,black);
    d.skin(.64f,3.97f,1.71f,3.76f,grey);
    d.skin(1.71f,3.76f,1.83f,3.46f,iron);
    d.skin(1.83f,3.46f,2.99f,3.46f,black);
    d.skin(2.99f,3.46f,2.99f,2.73f,nickel);
    d.skin(2.99f,2.73f,2.76f,2.51f,bronze);
    d.skin(2.76f,2.51f,1.17f,2.51f,recess);
    d.skin(1.17f,2.51f,1.17f,0,slate);
    d.collar(2.61f,.51f,3.72f,.37f,iron);
    d.collar(1.87f,.268f,3.84f,.443f,ochre);
    m.ring(f.at(0,0,3.012f),n,3.08f,.071f,black,48,6);
    m.ring(f.at(0,0,1.23f),n,2.27f,.134f,silver,40,6);
    m.ring(f.at(0,0,2.62f),n,2.505f,.076f,grey,48,6);
    for(float t:{-1.f,1.f}){
        Pad door=f.shift(.895f*t,0,1.325f);
        plate(m,door,1.72f,2.76f,.265f,.49f,grey);
        box(m,door.shift(.39f*t,0,.092f),.13f,1.49f,.143f,iron);
        rect(m,door.shift(-.353f*t,.68f,.016f),.43f,.153f,stripe);
        m.tube(door.at(-.22f*t,0,-.054f),door.at(-.22f*t,0,.13f),.429f,.39f,nickel,16);
        m.beam(door.at(-.22f*t,0,.126f),door.at(-.22f*t,0,.157f),.29f,glass,16);
    }
    for(int i=0;i<12;i++){
        float a=tau*i/12;
        V r=d.ray(a),v=cross(n,r);
        V base=d.at(.53f,4.55f,a),tip=d.at(2.63f,3.56f,a);
        m.begin(3,Kind::Truss,(base+tip)*.5f);
        m.beam(base,tip,.221f,silver,10);
        m.beam(base,mix(base,tip,.55f),.356f,i%3?iron:bronze,10);
        m.beam(base-.54f*v,base+.54f*v,.43f,slate,8);
        m.beam(tip-.35f*v,tip+.35f*v,.339f,grey,8);
        d.sector(.81f,4.26f,.81f,5.08f,a+.115f,a+.406f,4,i%3?grey:ochre);
        d.sector(3.011f,3.24f,3.011f,3.425f,a+.078f,a+.442f,4,i%2?ink:stripe);
        if(i%4==1){
            // Tapered capture guides leave a clear cylindrical approach.
            Pad pad{d.at(3.27f,3.52f,a),{v,-r,n}};
            plate(m,pad,1.48f,.8f,.92f,.2f,grey);
            m.tube(d.at(3.22f,3.53f,a),d.at(3.96f,3.75f,a),.351f,.173f,silver,8,true,false);
        }else{
            V pin=d.at(2.97f,2.871f,a);
            m.beam(pin,pin+n*.117f,.094f,i%3?iron:amber,8);
        }
    }
    m.begin(3,Kind::Panel,f.at(0,s*4.85f,1.11f));
    Pad porch=f.shift(0,s*4.88f,1.63f);
    plate(m,porch,4.45f,1.42f,1.59f,.364f,shell);
    rect(m,porch.shift(0,0,.018f),1.73f,.87f,ink);
    serial(m,porch.shift(0,0,.036f),.68f,chalk);
    for(float t:{-1.f,1.f}){
        V p=porch.at(t*1.61f,0);
        if(t<0)lamp(m,p,n,flood,.219f);
        else m.tube(p-n*.08f,p+n*.16f,.224f,.197f,amber,10);
    }
}

// Outboard instrument launches. The inboard rails and pipes stay with the lab.
void sidePod(Mesh& m,float s){
    V c{0,-9.71f,s*15.78f};
    m.begin(3,Kind::Core,c+48.7f*X);
    bodywork(m,c,{{30.27f,2.1f,2.1f,2.22f},{32.41f,3.66f,3.66f,3.68f},
                  {37.12f,4.06f,4.07f,4.25f},{57.43f,4.06f,4.07f,4.25f},
                  {62.74f,3.11f,3.61f,3.59f},{67.93f,1.41f,2.18f,1.91f}},slate);
    Lathe cap{m,c,24};
    cap.skin(28.89f,1.68f,31.78f,2.95f,iron);
    cap.skin(28.89f,0,28.89f,1.68f,black);
    cap.skin(28.84f,.71f,28.84f,1.33f,bronze);
    cap.skin(28.79f,.87f,28.79f,1.08f,glass);
    cap.collar(30.74f,.47f,2.72f,.66f,grey);
    for(float x:{35.37f,59.19f}){
        m.begin(3,Kind::Truss,c+X*x-Z*s*3.79f);
        for(float t:{-1.f,1.f}){
            V seat=V{x+t*2.62f,-9.65f,8.83f*s},p=c+X*x;
            m.beam(seat,p,.724f,iron,8);
            m.beam(seat-Y*1.29f,p-Y*1.7f,.36f,grey,8);
            m.beam(seat+Y*2.13f,p+Y*2.21f,.43f,nickel,8);
        }
        pipe(m,.193f,copper,{c+X*x-Y*1.2f-Z*s*2.61f,c+X*x-Y*3.25f-Z*s*3.54f,
             c+X*x-Y*3.25f-Z*s*6.1f,c+X*x-Z*s*8.39f});
    }
    m.begin(3,Kind::Panel,c+X*64.23f);
    bodywork(m,c,{{61.4f,3.63f,3.95f,3.97f},{62.66f,3.51f,3.92f,3.87f},
                  {67.55f,1.89f,2.64f,2.27f},{68.47f,1.46f,2.18f,1.75f}},shell);
    m.tube(c+68.32f*X-.34f*Y,c+69.03f*X-.34f*Y,1.66f,1.46f,nickel,16);
    m.tube(c+68.88f*X-.34f*Y,c+69.34f*X-.34f*Y,1.28f,.94f,glass,16);
    for(int i=0;i<5;i++){
        V n=turn(X,(i-2)*pi*.25f)*(s*Z);
        Pad f{c+n*(i%2?4.68f:4.34f),tangent(n)};
        m.begin(3,Kind::Panel,f.at(46.24f));
        plate(m,f.shift(46.79f,0,.17f),20.38f,3.49f,.67f,.68f,i==2?shell:grey);
        plate(m,f.shift(34.19f,0,-.14f),4.17f,3.08f,.78f,.39f,black);
        for(int j=0;j<4;j++)box(m,f.shift(32.97f+.78f*j,0,.046f),.32f,2.97f,.36f,nickel);
        rect(m,f.shift(39.12f,0,.19f),1.48f,3.28f,stripe);
        rect(m,f.shift(40.23f,0,.19f),.25f,3.28f,ink);
        if(i==2){
            hatch(m,f.shift(43.34f,0,.28f),3.28f,2.38f,grey);
            chevrons(m,f.shift(47.03f,0,.194f),1.79f,3,ink);
            windows(m,f.shift(52.87f,0,.36f),6.36f,1.97f,4,756);
        }else if(i%2){
            for(float t:{-1.f,1.f}){
                pipe(m,.166f,t<0?iron:nickel,{f.at(41.37f,t*.87f),f.at(42.5f,t*.87f,.45f),
                     f.at(56.43f,t*.87f,.45f),f.at(60.69f,t*.87f,-.31f)});
                for(float x:{43.11f,49.42f,55.74f})
                    box(m,f.shift(x,t*.87f,.68f),.325f,.56f,.59f,slate);
            }
        }else louver(m,f.shift(53.04f,0,.29f),6.23f,2.62f,6);
    }
}

void labDrum(Mesh& m){
    m.begin(3,Kind::Core,{68.8f,0,0});
    Lathe d{m,{},48};
    d.skin(62.39f,10.6f,64.16f,13.56f,grey);
    d.skin(64.16f,13.56f,73.41f,13.56f,iron);
    d.skin(73.41f,13.56f,75.84f,11.34f,black);
    d.collar(63.98f,.73f,14.25f,1.96f,nickel);
    d.collar(73.27f,1.03f,14.28f,1.54f,slate);
    d.collar(74.59f,.38f,13.16f,1.28f,bronze);
    d.collar(75.24f,.54f,12.72f,1.21f,grey);
    for(int i=0;i<12;i++){
        V n=radial(tau*i/12);
        Pad f{X*68.53f+n*14.26f,tangent(n)};
        m.begin(3,Kind::Panel,f.p);
        plate(m,f,8.11f,6.97f,1.43f,.84f,i==6?slate:shell,.154f);
        rect(m,f.shift(2.917f,0,.019f),.77f,6.25f,stripe);
        rect(m,f.shift(2.246f,0,.019f),.176f,6.57f,ink);
        if(i==0||i==6){
            louver(m,f.shift(-1.12f,0,.137f),4.81f,5.28f,8);
        }else if(i==3||i==9){
            windows(m,f.shift(-.79f,1.26f,.24f),5.36f,1.91f,4,i*31);
            hatch(m,f.shift(-2.15f,-1.27f,.11f),2.52f,2.32f,grey);
            serial(m,f.shift(.72f,-1.24f,.022f),1.27f,ink);
        }else{
            hatch(m,f.shift(-1.33f,.61f,.131f),3.86f,3.96f,grey);
            rect(m,f.shift(-1.33f,-2.16f,.021f),4.07f,.36f,ink);
            V p=f.at(1.48f,0);
            m.beam(p-2.53f*f.q.y,p+2.53f*f.q.y,.196f,nickel,8);
            for(float s:{-1.f,1.f})box(m,f.shift(1.48f,2.29f*s,.228f),.56f,.29f,.49f,slate);
        }
    }
}

// A parabolic reflector assembled from tapered gores. Its secondary and
// waveguide sit at the focus; the graphite backing has an open rib cage.
void reflector(Mesh& m,V mount,V aim,float r,int petals){
    V axis=norm(aim),v=norm(Y-axis*axis.y),w=cross(axis,v);
    V centre=mount+axis*(r*.313f);
    Lathe dish{m,centre,petals*2,{axis,v,w}};
    float focus=.908f*r;
    auto depth=[&](float rho){return rho*rho/(4*focus);};
    m.tube(mount-.26f*axis,centre,.235f*r,.162f*r,iron,16);
    dish.collar(-.11f*r,.129f*r,.241f*r,.10f*r,bronze);
    dish.skin(.03f*r,.18f*r,.03f*r,0,grey);
    dish.skin(-.06f*r,.176f*r,.03f*r,.18f*r,iron);
    for(int j=0;j<6;j++){
        float a=r*(.15f+.85f*j/6),b=r*(.15f+.85f*(j+1)/6);
        dish.skin(depth(a)-.019f*r,a,depth(b)-.019f*r,b,black);
        for(int i=0;i<petals;i++){
            float theta=tau*i/petals,k=tau/petals;
            Mat mat=i%7==0?grey:(i%3?shell:frost);
            if(j==5&&i<3)mat=ochre;
            dish.sector(depth(a),a,depth(b),b,theta+k*.014f,theta+k*.986f,2,mat);
        }
    }
    m.ring(centre+axis*depth(r),axis,r,.018f*r,silver,petals*2,6);
    for(int i=0;i<petals;i+=2){
        float a=tau*i/petals;
        V root=dish.at(-.12f*r,.187f*r,a),p=dish.at(.025f*r,.646f*r,a);
        V edge=dish.at(depth(r),r,a);
        m.beam(root,p,.017f*r,slate,6);
        m.beam(p,edge,.015f*r,nickel,6);
        m.beam(p,dish.at(.025f*r,.646f*r,a+2*tau/petals),.013f*r,bronze,6);
    }
    for(int i=0;i<4;i++){
        float a=tau*(i+.5f)/4;
        V foot=dish.at(depth(.927f*r),.927f*r,a),tip=dish.at(focus,.076f*r,a);
        m.beam(foot,tip,.013f*r,iron,8);
        m.beam(foot,mix(foot,tip,.114f),.027f*r,nickel,8);
        m.beam(foot,dish.at(focus*.83f,.078f*r,a+pi*.5f),.007f*r,bronze,6);
    }
    V focal=centre+focus*axis;
    m.tube(focal-.245f*r*axis,focal+.06f*r*axis,.112f*r,.082f*r,foil,16);
    m.beam(focal-.21f*r*axis,focal-.18f*r*axis,.121f*r,nickel,16);
    m.beam(focal+.047f*r*axis,focal+.086f*r*axis,.057f*r,iron,12);
    m.beam(centre,centre+.16f*r*axis,.051f*r,silver,12);
    m.tube(centre+.153f*r*axis,centre+.27f*r*axis,.044f*r,.104f*r,bronze,12);
}

void mast(Mesh& m){
    const V base{48,16,6};
    m.begin(3,Kind::Core,base-1.58f*Y);
    Pad plinth{base-.89f*Y,tangent(Y)};
    plate(m,plinth,9.11f,8.58f,3.66f,1.86f,slate,.252f);
    plate(m,plinth.shift(0,0,.308f),8.47f,8.02f,.83f,1.69f,grey,.167f);
    m.tube(base-1.01f*Y,base-.063f*Y,3.72f,3.2f,iron,32);
    m.ring(base-.15f*Y,Y,3.21f,.161f,nickel,36,8);
    for(int i=0;i<12;i++){
        V p=base+turn(Y,tau*i/12)*X*3.61f;
        m.beam(p-.71f*Y,p-.33f*Y,.185f,bronze,6);
    }

    m.begin(3,Kind::Antenna,base);
    Lathe shaft{m,base,24,{Y,Z,X}};
    shaft.skin(-.19f,0,-.19f,2.91f,iron);
    shaft.skin(-.19f,2.91f,.57f,2.91f,black);
    shaft.skin(.57f,2.91f,1.61f,2.11f,shell);
    shaft.skin(1.61f,2.11f,1.76f,0,slate);
    shaft.skin(.11f,2.94f,.323f,2.94f,ochre);
    shaft.collar(1.47f,.41f,2.46f,.47f,nickel);
    m.tube(base+Y,base+16.04f*Y,.631f,.436f,iron,12);
    for(int i=0;i<4;i++){
        float a=tau*(i+.5f)/4;
        auto leg=[&](int station,int side){
            return shaft.at(1.57f+station*2.47f,1.89f-.193f*station,a+side*pi*.5f);
        };
        m.tube(leg(0,0),leg(5,0),.214f,.141f,grey,8);
        m.beam(leg(0,0),mix(leg(0,0),leg(5,0),.194f),.255f,nickel,8);
        for(int j=0;j<5;j++){
            V a0=leg(j,0),b=leg(j+1,1);
            m.beam(a0,b,.077f,nickel,6);
            m.beam(leg(j,1),leg(j+1,0),.044f,iron,6);
            m.beam(a0,leg(j,1),.103f,j==2?ochre:grey,6);
            m.beam(a0-.18f*Y,a0+.16f*Y,.241f,slate,8);
        }
        V r=shaft.ray(a);
        pipe(m,.069f,i%2?copper:black,{base+r*1.49f+Y,base+2.37f*Y+1.39f*r,
             base+8.84f*Y+1.16f*r,base+13.8f*Y+.72f*r});
    }
    shaft.collar(13.67f,.78f,1.28f,1.04f,grey);
    m.tube(base+13.88f*Y,base+15.82f*Y,1.06f,1.06f,slate,16);
    m.tube(base+15.76f*Y,base+19.29f*Y,.726f,.42f,shell,12);
    m.tube(base+19.22f*Y,base+24.85f*Y,.32f,.201f,nickel,12);
    m.tube(base+24.71f*Y,base+27.94f*Y,.155f,.11f,grey,10);
    shaft.collar(19.21f,.55f,.61f,.36f,bronze);
    shaft.collar(23.31f,.485f,.44f,.32f,slate);
    for(float t:{-1.f,1.f}){
        V o=base+Y*21.36f+X*(2.82f*t);
        m.beam(base+Y*21.36f,o,.125f,grey,8);
        m.beam(base+Y*19.26f,o,.079f,iron,6);
        m.beam(o-.79f*Y,o+1.17f*Y,.087f,silver,8);
        m.beam(o+.39f*Y,o+.61f*Y,.154f,bronze,8);
    }
    for(int j=0;j<6;j++){
        V o=base+(24.47f+.405f*j)*Y;
        V arm=(1.12f-.133f*j)*norm(X+.34f*Z);
        m.beam(o-arm,o+arm,.044f,silver,6);
    }
    lamp(m,base+27.91f*Y,Y,beacon,.213f);
    reflector(m,base+14.79f*Y,{-.701f,.419f,.619f},5.79f,28);
}

void aerials(Mesh& m){
    V foot{36.8f,14.12f,-4.9f};
    m.begin(3,Kind::Antenna,foot);
    m.tube(foot-.24f*Y,foot+3.78f*Y,1.1f,.61f,iron,12);
    m.tube(foot+1.06f*Y,foot+1.71f*Y,1.16f,1.03f,grey,12);
    reflector(m,foot+Y*3.51f,{.54f,.63f,-.56f},3.44f,16);
    for(float s:{-1.f,1.f}){
        V p{68.49f,12.72f,s*6.34f};
        m.begin(3,Kind::Antenna,p);
        V top=p+V{-1.63f,7.61f,1.28f*s};
        m.tube(p-.7f*Y,top,.279f,.085f,slate,8);
        m.beam(p-X*2.21f,mix(p,top,.48f),.094f,nickel,8);
        m.beam(mix(p,top,.79f),mix(p,top,.88f),.21f,ochre,8);
        m.beam(top,top+Y*1.04f,.071f,silver,8);
    }
}

void lab(Mesh& m){
    m.begin(3,Kind::Core,{49.5f,0,0});
    m.tube({23.51f,0,0},{75.51f,0,0},9.59f,11.26f,black,40);
    Lathe hull{m,{},40};
    hull.skin(23.46f,9.58f,25.1f,11.38f,iron);
    hull.skin(25.1f,11.38f,28.43f,11.38f,wrap);
    hull.skin(28.43f,11.38f,30.16f,12.26f,slate);
    hull.collar(25.29f,1.02f,12.05f,1.56f,grey);
    hull.collar(28.21f,.57f,12.18f,1.31f,bronze);
    hull.collar(60.48f,1.03f,11.68f,1.04f,nickel);
    hull.collar(61.51f,.45f,11.52f,.91f,copper);
    bodywork(m,{},{{28.93f,10.92f,10.57f,11.43f},{31.24f,13.36f,12.93f,14.06f},
                   {56.5f,13.36f,12.93f,14.06f},{59.29f,10.83f,10.56f,10.9f}},slate);
    for(int i=0;i<16;i++){
        V n=radial(tau*(i+.5f)/16);
        Pad f{n*12.12f,tangent(n)};
        m.begin(3,Kind::Truss,f.at(26.72f));
        m.beam(f.at(23.55f,0,-2.82f),f.at(27.41f,0,-.44f),.401f,grey,8);
        plate(m,f.shift(26.79f,0,.379f),2.51f,3.24f,1.31f,.47f,i%4?slate:ochre);
        box(m,f.shift(26.79f,0,.47f),1.78f,.82f,.297f,nickel);
        m.begin(3,Kind::Truss,f.at(60.78f));
        pipe(m,.3f,i%3?nickel:bronze,{f.at(56.67f,0,-.35f),f.at(59.53f,0,.91f),
             f.at(62.22f,0,.91f),f.at(65.74f,0,-.44f)});
        box(m,f.shift(60.38f,0,1.38f),.57f,1.14f,1.99f,iron);
    }

    for(float s:{-1.f,1.f}){
        Pad side{{43.87f,0,14.53f*s},tangent(s*Z)};
        m.begin(3,Kind::Core,side.p);
        plate(m,side,25.42f,11.37f,1.09f,1.55f,grey,.164f);
        m.begin(3,Kind::Panel,side.at(-9.56f));
        plate(m,side.shift(-9.56f,0,.37f),5.29f,9.83f,.93f,.91f,shell,.164f);
        louver(m,side.shift(-9.56f,1.64f,.52f),4.16f,4.11f,7);
        hatch(m,side.shift(-9.56f,-2.49f,.514f),3.66f,2.63f,grey);
        m.begin(3,Kind::Panel,side.at(8.45f));
        plate(m,side.shift(8.45f,0,.389f),8.25f,10.17f,.92f,1.13f,shell,.149f);
        rect(m,side.shift(10.66f,0,.408f),1.17f,9.63f,stripe);
        rect(m,side.shift(9.73f,0,.408f),.24f,9.67f,ink);
        hatch(m,side.shift(6.94f,.68f,.51f),3.93f,4.2f,grey);
        chevrons(m,side.shift(7.06f,-3.09f,.417f),1.89f,3,ink);
        for(float t:{-1.f,1.f}){
            V n=norm(t*Y+s*Z);
            Pad f{V{43.87f,t>0?9.61f:-9.31f,10.26f*s}+.61f*n,tangent(n)};
            m.begin(3,Kind::Panel,f.p);
            plate(m,f,25.41f,10.19f,1.19f,1.48f,t>0?shell:grey,.19f);
            if(t>0){
                windows(m,f.shift(-4.58f,1.27f*s,.225f),14.41f,2.58f,10,s>0?141:351);
                windows(m,f.shift(7.12f,1.27f*s,.225f),8.27f,2.58f,5,s>0?173:273);
                box(m,f.shift(0,2.98f*s,.38f),23.37f,.304f,.57f,grey);
                for(float u:{-1.f,1.f}){
                    Pad cell=f.shift(u*6.06f,-2.55f*s,.13f);
                    plate(m,cell,11.46f,3.42f,.38f,.49f,grey);
                    hatch(m,cell.shift(2.07f,0,.117f),4.37f,2.61f,shell);
                    louver(m,cell.shift(-3.01f,0,.122f),3.86f,2.14f,5);
                }
            }else{
                for(float u:{-1.f,1.f}){
                    m.beam(f.at(-10.7f,3.51f*u),f.at(10.7f,3.51f*u),.341f,nickel,8);
                    for(float x:{-9.83f,0.f,9.83f})box(m,f.shift(x,3.51f*u,.511f),.71f,1.21f,.79f,slate);
                }
            }
        }
        docking(m,s);
        sidePod(m,s);
    }
    for(float k:{-1.f,1.f}){
        Pad f{{43.87f,k>0?14.19f:-13.76f,0},tangent(k*Y)};
        m.begin(3,Kind::Core,f.p);
        plate(m,f,25.68f,12.31f,1.07f,1.76f,grey,.207f);
        plate(m,f.shift(-6.61f,0,.24f),10.86f,11.18f,.72f,.91f,shell,.157f);
        for(float t:{-1.f,1.f})hatch(m,f.shift(-6.87f,t*2.53f,.367f),6.64f,3.72f,grey);
        for(float t:{-1.f,1.f}){
            m.begin(3,Kind::Panel,f.at(5.87f,t*2.69f));
            plate(m,f.shift(5.87f,t*2.69f,.51f),12.37f,5.16f,1.31f,.88f,slate);
            louver(m,f.shift(6.24f,t*2.69f,.628f),9.81f,4.12f,8);
        }
    }
    labDrum(m);
    mast(m);
    aerials(m);
}

// COMMAND SECTION. The armour follows nine chines on each side. The four
// corners of a field lie on successive frames, so even the very narrow
// visor and its mullions follow the changing sheer of the bow.
struct Field {
    V a,b,c,d,n;
    V at(float u,float v,float h=0)const{return mix(mix(a,b,u),mix(d,c,u),v)+n*h;}
    float width()const{return len(at(1,.5f)-at(0,.5f));}
    float height()const{return len(at(.5f,1)-at(.5f,0));}
    Pad pad(float u,float v,float h)const{
        V x=norm(at(1,v)-at(0,v));
        V y=norm(cross(n,x));
        return {at(u,v,h),{x,y,cross(x,y)}};
    }
    void paint(Mesh& m,float u0,float u1,float v0,float v1,float lift,Mat mat)const{
        m.quad(at(u0,v0,lift),at(u1,v0,lift),at(u1,v1,lift),at(u0,v1,lift),mat);
    }
};

using Chines=std::array<V,10>;
Chines frame(Station s,float side){
    float t=s.top,b=s.keel,w=s.beam*side,x=s.x;
    return {V{x,t,0},V{x,t,.382f*w},V{x,.598f*t,.798f*w},V{x,.446f*t,.977f*w},
            V{x,.251f*t,.977f*w},V{x,.215f*t,w},V{x,-.382f*b,w},V{x,-.655f*b,.858f*w},
            V{x,-b,.423f*w},V{x,-b,0}};
}

Field field(const Chines& a,const Chines& b,int i,float side){
    V along=b[i]+b[i+1]-a[i]-a[i+1],across=b[i]+a[i]-b[i+1]-a[i+1];
    return {a[i+1],b[i+1],b[i],a[i],norm(cross(along,across))*side};
}

// Individually closed tiles with a black gasket between the hull and the bevel.
void armour(Mesh& m,const Field& f,float lift,float corner,Mat mat,
            float u0=0,float u1=1,float v0=0,float v1=1,float foot=-.18f){
    float w=f.width(),h=f.height();
    float span=std::min(w*(u1-u0),h*(v1-v0));
    float bevel=std::min({span*.107f,lift*.281f,.119f});
    float cut=std::min(corner,span*.28f),gap=std::min(.079f,span*.091f);
    auto path=[&](float z,float inset){
        float l=u0+(gap+inset)/w,r=u1-(gap+inset)/w;
        float a=v0+(gap+inset)/h,b=v1-(gap+inset)/h;
        float x=(cut-.35f*inset)/w,y=(cut-.35f*inset)/h;
        return std::array<V,8>{f.at(l+x,a,z),f.at(r-x,a,z),f.at(r,a+y,z),f.at(r,b-y,z),
                               f.at(r-x,b,z),f.at(l+x,b,z),f.at(l,b-y,z),f.at(l,a+y,z)};
    };
    auto base=path(foot,0),edge=path(lift-bevel,0),top=path(lift,bevel);
    V centre=f.at(.5f*(u0+u1),.5f*(v0+v1),lift);
    for(int i=0;i<8;i++){
        int j=(i+1)%8;
        m.quad(base[i],base[j],edge[j],edge[i],tone(mat,.61f));
        m.quad(edge[i],edge[j],top[j],top[i],mat);
        m.tri(centre,top[i],top[j],mat);
    }
    for(int i=1;i<7;i++)m.tri(base[0],base[i+1],base[i],black);
}

void visor(Mesh& m,const Field& f,int bay){
    f.paint(m,.004f,.996f,.002f,.998f,.062f,black);
    int n=bay==0?3:(bay==1?9:(bay==4?2:6));
    for(int j=0;j<n;j++){
        float l=(j+.076f)/n,r=(j+.924f)/n;
        f.paint(m,l,r,.069f,.937f,.129f,glass);
        float light=rnd(651+13*bay+j);
        if(bay>0&&light>.182f){
            Mat lit=light>.715f?cabin:blue;
            float k=bay==1?.52f:.84f;
            f.paint(m,l+.067f/n,r-.067f/n,.288f,.728f,.183f,tone(lit,k*(.24f+.66f*light)));
            f.paint(m,l+.067f/n,r-.067f/n,.184f,.25f,.181f,tone(lit,.71f));
        }
        if(bay==2||bay==3){
            float u=(l+r)*.5f;
            m.beam(f.at(u,.08f,.217f),f.at(u,.936f,.217f),.04f,iron,6);
        }
        V a=f.at(l-.031f/n,0,.146f),b=f.at(l-.031f/n,1,.146f);
        m.beam(a,b,.105f,j%3?iron:grey,8);
        m.beam(a,mix(a,b,.15f),.136f,nickel,8);
    }
    for(float v:{.018f,.978f})m.beam(f.at(.012f,v,.24f),f.at(.988f,v,.24f),.126f,slate,8);
}

void cheek(Mesh& m,const Field& f,int bay){
    if(bay==0){
        armour(m,f,.63f,.74f,grey);
        for(float t:{.31f,.49f,.72f}){
            V a=f.at(t,.16f,.671f),b=f.at(t,.84f,.671f);
            m.beam(a,b,.192f,t<.4f?bronze:iron,8);
            for(float k:{.07f,.93f})m.beam(mix(a,b,k-.052f),mix(a,b,k+.052f),.274f,nickel,8);
        }
    }else if(bay==1){
        armour(m,f,.787f,1.262f,frost);
        f.paint(m,.108f,.216f,.066f,.934f,.807f,stripe);
        f.paint(m,.239f,.261f,.044f,.956f,.807f,ink);
        serial(m,f.pad(.617f,.514f,.811f),5.57f,ink);
        for(float u:{.063f,.94f})for(float v:{.283f,.715f}){
            Pad h=f.pad(u,v,.829f);
            box(m,h,.18f,.571f,.11f,iron);
            rect(m,h.shift(0,.142f,.017f),.106f,.17f,stripe);
        }
        f.paint(m,.359f,.578f,.086f,.113f,.81f,ink);
        for(int j=0;j<4;j++)f.paint(m,.598f+.029f*j,.614f+.029f*j,.086f,.113f,.81f,stripe);
    }else if(bay==2){
        armour(m,f,.687f,.948f,shell);
        nameplate(m,f.pad(.5f,.616f,.711f),1.851f,ink);
        f.paint(m,.115f,.884f,.414f,.462f,.715f,stripe);
        for(float u:{.232f,.77f}){
            Pad p=f.pad(u,.22f,.806f);
            plate(m,p,3.54f,1.462f,.31f,.261f,grey);
            for(float j:{-1.f,1.f})box(m,p.shift(1.26f*j,0,.064f),.22f,.94f,.16f,slate);
            rect(m,p.shift(0,0,.019f),1.41f,.134f,ink);
        }
        for(float u:{.061f,.939f}){
            V a=f.at(u,.408f,.71f),b=f.at(u,.791f,.71f);
            m.beam(a,b,.089f,nickel,6);
            m.beam(mix(a,b,.411f),mix(a,b,.59f),.149f,iron,8);
        }
    }else if(bay==3){
        armour(m,f,.561f,.87f,grey);
        louver(m,f.pad(.271f,.5f,.697f),4.33f,3.3f,6);
        armour(m,f,.873f,.576f,shell,.541f,.95f,.105f,.894f,.438f);
        chevrons(m,f.pad(.731f,.5f,.899f),1.93f,2,stripe);
        lamp(m,f.at(.837f,.522f,.876f),f.n,flood,.196f);
    }else{
        armour(m,f,.221f,.372f,shell);
        f.paint(m,.192f,.302f,.158f,.842f,.243f,stripe);
        for(int i=0;i<3;i++){
            float u=.45f+.153f*i;
            f.paint(m,u,u+.067f,.348f,.652f,.248f,i==1?amber:ink);
        }
    }
}

void slope(Mesh& m,const Field& f,int bay,bool upper){
    if(bay==0){
        armour(m,f,.62f,.789f,slate);
        louver(m,f.pad(.525f,.494f,.812f),4.86f,4.364f,7);
    }else if(bay==1){
        armour(m,f,.58f,.81f,upper?shell:grey,0,.591f);
        armour(m,f,.468f,.773f,slate,.591f,1);
        f.paint(m,.122f,.213f,.061f,.939f,.625f,stripe);
        f.paint(m,.238f,.259f,.051f,.949f,.632f,ink);
        hatch(m,f.pad(.403f,.621f,.731f),3.26f,3.21f,grey);
        for(float v:{.066f,.15f,.894f}){
            V a=f.at(.586f,v,.377f),b=f.at(.711f,v,.863f),c=f.at(.946f,v,.827f);
            pipe(m,.112f,v>.85f?copper:nickel,{a,b,c,f.at(.992f,v,.349f)});
            m.beam(mix(b,c,.28f),mix(b,c,.39f),.178f,iron,8);
        }
        // A recessed pad leaves the radial control port clear of the armour.
        Pad h=f.pad(.752f,.496f,.583f);
        plate(m,h,2.02f,3.96f,.34f,.387f,grey);
        for(int i=0;i<4;i++)rect(m,h.shift(0,.539f*i-.81f,.016f),1.41f,.216f,ink);
    }else if(bay==2||bay==3){
        float height=bay==2?.62f:.475f;
        armour(m,f,height,.76f,upper?shell:grey);
        if(bay==2){
            armour(m,f,.872f,.42f,upper?grey:iron,.183f,.94f,.173f,.826f,.41f);
            Pad service=f.pad(.413f,.492f,.988f);
            if(upper)hatch(m,service,3.44f,2.97f,shell);
            else louver(m,service,3.44f,2.97f,6);
            for(float v:{.291f,.427f,.563f,.699f}){
                V a=f.at(.64f,v,.911f),b=f.at(.867f,v,.911f);
                m.beam(a,b,.14f,v<.4f?copper:nickel,6);
                for(V p:{a,b})m.beam(p-.15f*f.n,p+.15f*f.n,.202f,black,8);
            }
        }else{
            f.paint(m,.141f,.205f,.124f,.876f,.531f,slate);
            f.paint(m,.23f,.261f,.108f,.892f,.531f,stripe);
            for(float v:{.206f,.794f}){
                V a=f.at(.371f,v,.578f),b=f.at(.846f,v,.578f);
                m.beam(a,b,.11f,nickel,6);
                for(float t:{.123f,.452f,.886f})m.beam(mix(a,b,t-.037f),mix(a,b,t+.037f),.173f,slate,8);
            }
        }
    }else armour(m,f,.219f,.456f,grey);
}

void bowShell(Mesh& m){
    constexpr Station frames[]{
        {76.52f,11.62f,11.25f,11.79f}, {82.21f,16.26f,14.58f,15.27f},
        {97.58f,14.19f,13.34f,15.27f}, {108.46f,11.91f,10.46f,12.69f},
        {118.67f,7.93f,6.76f,8.55f},   {122.73f,4.88f,3.53f,5.39f}
    };
    for(float s:{-1.f,1.f})for(int bay=0;bay<5;bay++){
        Chines a=frame(frames[bay],s),b=frame(frames[bay+1],s);
        m.begin(4,Kind::Core,(a[5]+b[5])*.5f);
        for(int i=0;i<9;i++){
            m.quad(a[i+1],b[i+1],b[i],a[i],i<5?black:slate);
            if(bay==0)m.tri(X*a[i].x,a[i],a[i+1],iron);
            if(bay==4)m.tri(X*b[i].x,b[i+1],b[i],black);
        }
        for(int i=0;i<9;i++){
            Field f=field(a,b,i,s);
            m.begin(4,Kind::Panel,f.at(.5f,.5f,.29f));
            switch(i){
            case 0: case 8:
                armour(m,f,bay==4?.212f:.379f,.673f,i==0?grey:iron);
                if(bay==3)louver(m,f.pad(.451f,.5f,.529f),5.34f,2.71f,5);
                break;
            case 1: case 7: slope(m,f,bay,i==1);break;
            case 2:{
                float lip=bay==4?.25f:(bay==0?.512f:.931f);
                armour(m,f,lip,.509f,shell);
                f.paint(m,.077f,.923f,.223f,.32f,lip+.044f,bay<2?stripe:ink);
                if(bay>0&&bay<4){
                    for(float u:{.166f,.545f,.849f}){
                        Pad p=f.pad(u,.613f,lip+.112f);
                        plate(m,p,1.61f,.742f,.27f,.154f,grey);
                        rect(m,p.shift(0,0,.022f),1.16f,.207f,slate);
                    }
                }
                break;
            }
            case 3: visor(m,f,bay);break;
            case 4: armour(m,f,bay==4?.156f:.359f,.087f,nickel);break;
            case 5: cheek(m,f,bay);break;
            case 6:
                armour(m,f,bay==4?.21f:.416f,.46f,iron);
                if(bay==1||bay==2||bay==3){
                    for(float v:{.244f,.501f,.758f}){
                        V a0=f.at(.04f,v,.263f),a1=f.at(.143f,v,.782f);
                        V b0=f.at(.86f,v,.782f),b1=f.at(.968f,v,.261f);
                        pipe(m,.168f,v==.501f?copper:nickel,{a0,a1,b0,b1});
                    }
                    for(float u:{.194f,.481f,.823f}){
                        Pad p=f.pad(u,.5f,1.061f);
                        box(m,p,.374f,f.height()*.817f,.713f,slate);
                        box(m,p.shift(0,0,.071f),.242f,f.height()*.63f,.134f,grey);
                    }
                }
                break;
            }
        }
    }
}

void conningDeck(Mesh& m){
    m.begin(4,Kind::Core,{92,16,0});
    bodywork(m,Y*14.21f,{{79.45f,1.47f,2.96f,3.14f},{83.4f,5.6f,2.74f,5.65f},
                         {94.84f,5.6f,2.74f,5.65f},{100.77f,3.94f,2.88f,4.77f},
                         {106.21f,.55f,3.24f,3.91f}},slate);
    Pad roof{{89.12f,20.28f,0},tangent(Y)};
    plate(m,roof,12.14f,5.48f,1.29f,.891f,shell,.172f);
    for(float s:{-1.f,1.f}){
        V n=norm(Y+Z*(1.03f*s));
        Pad f{{89.12f,18.36f,4.31f*s},tangent(n)};
        m.begin(4,Kind::Panel,f.p);
        plate(m,f,11.45f,4.35f,.83f,.781f,grey);
        windows(m,f.shift(0,0,.21f),10.52f,2.47f,6,772);
        box(m,f.shift(.06f,1.51f*s,.39f),9.96f,.418f,.61f,shell);
        m.beam(f.at(-4.79f,-1.55f*s,.212f),f.at(4.79f,-1.55f*s,.212f),.164f,bronze,8);
        for(float x:{-4.07f,0.f,4.07f})box(m,f.shift(x,-1.54f*s,.414f),.38f,.612f,.66f,iron);
        V a{95.46f,18.54f,2.69f*s},b{100.33f,17.32f,2.14f*s};
        m.beam(a,b,.41f,nickel,8);
        m.beam(a,mix(a,b,.38f),.517f,iron,8);
        m.beam(mix(a,b,.38f),mix(a,b,.48f),.53f,ochre,8);
        pipe(m,.137f,copper,{a-X*1.25f,a+Y*.42f,b+Y*.45f,b+X*1.54f-Y*.82f});
    }
    m.begin(4,Kind::Panel,roof.p);
    louver(m,roof.shift(2.24f,0,.134f),5.72f,3.63f,7);
    V turret{86.47f,20.31f,0};
    m.tube(turret-.33f*Y,turret+.55f*Y,2.18f,1.91f,iron,20);
    m.ring(turret+.538f*Y,Y,1.88f,.103f,nickel,24,6);
    m.ball(turret+.55f*Y,{1.784f,1.38f,1.784f},frost,24,12);
    lamp(m,turret+1.89f*Y,Y,beacon,.189f);
    V foot{91.86f,20.28f,-2.18f};
    m.begin(4,Kind::Antenna,foot);
    m.tube(foot-.23f*Y,foot+.42f*Y,.58f,.38f,grey,10);
    V tip=foot+4.16f*Y-1.01f*X;
    m.tube(foot,tip,.17f,.055f,silver,8);
    m.beam(foot+X,mix(foot,tip,.52f),.08f,nickel,8);
    for(int i=0;i<4;i++){
        V p=mix(foot,tip,.63f+.091f*i);
        m.beam(p-.52f*Z,p+.52f*Z,.032f,iron,6);
    }
}

void chin(Mesh& m){
    m.begin(4,Kind::Core,{96,-12,0});
    bodywork(m,-Y*9.27f,{{79.71f,1.89f,3.63f,3.91f},{86.32f,1.93f,7.98f,6.61f},
                         {98.55f,1.93f,7.98f,6.61f},{105.81f,2.69f,5.81f,5.26f},
                         {114.3f,3.73f,1.41f,3.28f}},black);
    for(float s:{-1.f,1.f}){
        V n=norm(-Y+Z*s*1.23f);
        Pad f{{92.44f,-15.35f,5.09f*s},tangent(n)};
        m.begin(4,Kind::Panel,f.p);
        plate(m,f,12.35f,5.37f,1.08f,.97f,slate,.16f);
        plate(m,f.shift(-2.88f,0,.413f),5.33f,4.73f,.732f,.78f,grey);
        louver(m,f.shift(-2.91f,0,.561f),4.36f,3.48f,7);
        hatch(m,f.shift(2.71f,0,.13f),4.24f,3.54f,grey);
        V a{97.43f,-15.82f,4.73f*s},b{105.28f,-13.48f,4.18f*s};
        pipe(m,.274f,nickel,{a-Y*.41f,a+X+Y*.17f,b, V{112.46f,-10.21f,3.23f*s}});
        m.beam(mix(a,b,.43f),mix(a,b,.71f),.411f,iron,8);
    }
    Pad floor{{92.44f,-17.63f,0},tangent(-Y)};
    m.begin(4,Kind::Panel,floor.p);
    plate(m,floor,12.09f,5.81f,1.29f,1.37f,grey);
    for(float s:{-1.f,1.f})m.beam(floor.at(-4.21f,2.31f*s),floor.at(4.21f,2.31f*s),.211f,iron,8);
    windows(m,floor.shift(0,0,.21f),8.44f,2.38f,5,2109);
    V o{108.41f,-13.24f,0};
    m.begin(4,Kind::Core,o);
    m.ball(o,{2.8f,2.8f,2.8f},nickel,24,14);
    m.ring(o,Z,2.784f,.116f,iron,32,8);
    for(float s:{-1.f,1.f}){
        m.beam(o+2.14f*s*Z,o+2.88f*s*Z,1.66f,slate,16);
        m.beam(o+2.87f*s*Z,o+3.08f*s*Z,1.27f,grey,16);
        m.beam(o+3.03f*s*Z,o+3.16f*s*Z,.852f,glass,16);
    }
    V eye=norm(X-Y*.38f);
    m.tube(o+2.18f*eye,o+3.64f*eye,1.41f,1.21f,black,24);
    m.ring(o+3.6f*eye,eye,1.13f,.109f,bronze,24,6);
    m.beam(o+3.53f*eye,o+3.683f*eye,.938f,glass,20);
}

void command(Mesh& m){
    bowShell(m);
    conningDeck(m);
    chin(m);
    controlJets(m,4,96,12,10);
    m.begin(4,Kind::Core,{122.65f,0,0});
    Pad f{{122.91f,0,0},{-Z,Y,X}};
    plate(m,f,7.81f,4.8f,.611f,1.061f,iron);
    for(float s:{-1.f,1.f}){
        V p=f.at(2.58f*s,-.14f);
        m.tube(p-.08f*X,p+.063f*X,.858f,.724f,nickel,16);
        m.beam(p+.038f*X,p+.09f*X,.524f,glass,16);
        box(m,f.shift(2.48f*s,1.28f,.071f),1.17f,.371f,.29f,black);
        rect(m,f.shift(2.48f*s,1.28f,.086f),.87f,.189f,flood);
    }
    plate(m,f.shift(0,0,.066f),2.79f,3.75f,.342f,.48f,grey,.036f);
    serial(m,f.shift(0,.24f,.088f),1.31f,ink);
    rect(m,f.shift(0,-1.061f,.087f),1.82f,.261f,stripe);
}

// Both halves of each separation joint carry a pressure bulkhead. The inner
// seals and latch shoes only come into view once the stations pull apart.
void coupling(Mesh& m,int aft,float x,float r){
    for(float s:{-1.f,1.f}){
        int module=s>0?aft:aft+1;
        V o=X*x,n=X*s;
        m.begin(module,Kind::Core,o-.62f*n);
        Lathe flange{m,o,32,{n,Y,Z*s}};
        flange.skin(-1.51f,.57f*r,-1.04f,r-.23f,iron);
        flange.skin(-1.04f,r-.23f,-.37f,r,slate);
        flange.skin(-.37f,r,-.214f,r-.17f,nickel);
        flange.skin(-.214f,r-.17f,-.214f,0,black);
        flange.skin(-.193f,2.52f,-.193f,.659f*r,iron);
        m.ring(o-n*.176f,n,.889f*r,.112f,grey,32,6);
        m.ring(o-n*.168f,n,2.37f,.131f,bronze,32,6);
        Pad door{o-n*.097f,{-Z*s,Y,n}};
        plate(m,door,2.91f,3.18f,.31f,.674f,slate,.051f);
        rect(m,door.shift(0,0,.023f),.203f,2.82f,ink);
        for(float t:{-1.f,1.f}){
            box(m,door.shift(t*.957f,0,.047f),.215f,1.22f,.127f,nickel);
            rect(m,door.shift(t*.625f,.918f,.023f),.77f,.192f,stripe);
        }
        for(int i=0;i<8;i++){
            float a=tau*(i+.5f)/8;
            V u=flange.ray(a),v=cross(n,u);
            Pad lock{flange.at(-.03f,r-.39f,a),{v,-u,n}};
            m.begin(module,Kind::Truss,lock.at(0,0,-.47f));
            plate(m,lock,1.42f,1.67f,1.23f,.337f,i%2?grey:slate);
            box(m,lock.shift(0,-.561f,.012f),1.01f,.16f,.176f,ochre);
            for(float j:{-1.f,1.f}){
                V bolt=lock.at(.387f*j,.19f,-.082f);
                m.beam(bolt,bolt+n*.103f,.168f,iron,6);
            }
            V p=flange.at(-.161f,2.62f,a),q=flange.at(-.161f,r-1.07f,a);
            m.beam(p,q,.096f,i%2?copper:nickel,6);
            flange.sector(-.161f,r*.68f,-.161f,r*.789f,a+.174f,a+.612f,3,slate);
        }
    }
}

// Static plumbing at the coolant outlet and contacts on the three terminal
// blocks. The transient system owns all of the escaping gas and arc light.
void services(Mesh& m){
    V port{36,14.43f,5.4f},dir=norm(V{-.82f,.87f,.57f});
    m.begin(3,Kind::Core,port);
    m.tube(port-dir*.91f,port+dir*.041f,.52f,.381f,bronze,12);
    m.ring(port+dir*.057f,dir,.36f,.069f,nickel,16,6);
    m.beam(port+dir*.022f,port+dir*.075f,.289f,recess,12);
    for(V o:{V{49,15.93f,7},V{3.5f,9,9},V{21.94f,9.35f,9.35f}}){
        bool main=o.x>30;
        V normal=main?Y:norm(Y+Z);
        Pad f{o,tangent(normal)};
        m.begin(main?3:2,Kind::Core,o);
        for(float s:{-1.f,1.f}){
            Pad lug=f.shift(s*.867f,0,.26f);
            plate(m,lug,.38f,.674f,.81f,.084f,black);
            m.beam(lug.p-.46f*normal,lug.p+.12f*normal,.145f,copper,8);
            m.beam(lug.p+.12f*normal,lug.p+.12f*normal-.276f*s*X,.096f,silver,8);
        }
    }
}

} // namespace

void ship(Mesh& m){
    m.tris.reserve(m.tris.size()+280000);
    engineering(m);
    propellant(m);
    spine(m);
    lab(m);
    command(m);
    coupling(m,0,-74,8.76f);
    coupling(m,1,-26,5.64f);
    coupling(m,2,23,8.85f);
    coupling(m,3,76,11.42f);
    services(m);
}

} // namespace film
