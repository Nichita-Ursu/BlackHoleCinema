#include "scene.hpp"

namespace film {
namespace {

struct Sample {
    V p, n;
};

bool usableArea(float squared) {
    return squared > 1.e-30f && std::isfinite(squared);
}

void triangle(Mesh& mesh, Sample a, Sample b, Sample c, const Mat& m) {
    const V g = cross(b.p-a.p, c.p-a.p);
    if (!usableArea(dot(g,g))) return;
    mesh.tris.push_back({a.p,b.p,c.p, a.n,b.n,c.n, m,mesh.active});
}

void patch(Mesh& mesh, Sample a, Sample b, Sample c, Sample d, const Mat& m) {
    triangle(mesh,a,b,c,m);
    triangle(mesh,a,c,d,m);
}

V magnitudes(V v) {
    return {std::abs(v.x),std::abs(v.y),std::abs(v.z)};
}

// A right-handed section through an axis. Reversing the axis keeps u fixed.
struct Section {
    V u, v;
    explicit Section(V axis) {
        v = norm(cross(axis, std::abs(axis.y)<.9f ? Y : Z));
        u = cross(v,axis);
    }
    V radial(int i, int count) const {
        if (i==0 || i==count) return u;
        const float a = tau*float(i)/float(count);
        return u*std::cos(a) + v*std::sin(a);
    }
};

// Sweep either a closed circular profile (torus) or a semicircle between
// exact poles (ellipsoid). Reuse both rows of vertices across strip seams.
template<class Evaluate>
void revolve(Mesh& mesh, V axis, int slices, int bands, bool closed,
             const Mat& m, Evaluate evaluate) {
    slices = std::max(slices,3);
    bands = std::max(bands,closed ? 3 : 2);
    const Section section(axis);
    struct Meridian { V radial; Sample lo, hi; };
    std::vector<Meridian> ring(slices);
    for (int i=0; i<slices; ++i) ring[i].radial = section.radial(i,slices);

    for (int j=0; j<=bands; ++j) {
        const float t = float(j)/float(bands);
        const float angle = closed ? (j==bands ? 0.f : tau*t) : pi*(t-.5f);
        const bool pole = !closed && (j==0 || j==bands);
        const float radius = pole ? 0.f : std::cos(angle);
        const float height = pole ? (j==0 ? -1.f : 1.f) : std::sin(angle);
        for (auto& v : ring) {
            v.lo = v.hi;
            v.hi = evaluate(v.radial,radius,height);
        }
        if (j==0) continue;
        for (int i=0; i<slices; ++i) {
            const auto& a = ring[i];
            const auto& b = ring[i+1==slices ? 0 : i+1];
            if (closed || j>1)     triangle(mesh,a.lo,b.lo,b.hi,m);
            if (closed || j<bands) triangle(mesh,a.lo,b.hi,a.hi,m);
        }
    }
}

} // namespace

void Mesh::tri(V a, V b, V c, Mat m) {
    V n = cross(b-a,c-a);
    const float squared = dot(n,n);
    if (!usableArea(squared)) return;
    n = n/std::sqrt(squared);
    tris.push_back({a,b,c, n,n,n, m,active});
}

void Mesh::quad(V a, V b, V c, V d, Mat m) {
    tri(a,b,c,m);
    tri(a,c,d,m);
}

void Mesh::box(V center, V fullSize, Mat m, Rot r, float bevel) {
    const V half = .5f*magnitudes(fullSize);
    const float radius = std::clamp(bevel,0.f,std::min({half.x,half.y,half.z}));
    const V core = half-V(radius);
    const float h[] = {core.x,core.y,core.z};
    constexpr V axis[] = {X,Y,Z};
    // All three types of patches evaluate shared vertices identically.
    auto point = [&](V p, V n) -> Sample {
        return {center+r*(p+radius*n), r*n};
    };

    for (int i=0; i<3; ++i) {
        const int j = (i+1)%3, k = (i+2)%3;
        if (h[j]>0 && h[k]>0) {
            for (float sign : {-1.f,1.f}) {
                if (sign<0 && h[i]==0 && radius==0) continue;
                const V n = axis[i]*sign, p = n*h[i];
                const V u = axis[j]*h[j], v = axis[k]*(sign*h[k]);
                patch(*this,point(p-u-v,n),point(p+u-v,n),
                            point(p+u+v,n),point(p-u+v,n),m);
            }
        }
        if (radius==0 || h[i]==0) continue;

        // Two strips per quarter cylinder; the middle normal also occurs
        // on the boundary of the spherical octant at either end.
        for (float a : {-1.f,1.f}) for (float b : {-1.f,1.f}) {
            const V u = axis[j]*a, v = axis[k]*b, mid = norm(u+v);
            const V p = u*h[j]+v*h[k], d = axis[i]*(a*b*h[i]);
            const Sample l = point(p-d,mid), q = point(p+d,mid);
            patch(*this,point(p-d,u),l,q,point(p+d,u),m);
            patch(*this,l,point(p-d,v),point(p+d,v),q,m);
        }
    }
    if (radius==0) return;

    for (float x : {-1.f,1.f}) for (float y : {-1.f,1.f}) for (float z : {-1.f,1.f}) {
        const V p = core*V{x,y,z};
        V u = X*x, v = Y*y, w = Z*z;
        if (x*y*z<0) std::swap(v,w);
        const Sample uv = point(p,norm(u+v)), vw = point(p,norm(v+w)), wu = point(p,norm(w+u));
        triangle(*this,point(p,u),uv,wu,m);
        triangle(*this,point(p,v),vw,uv,m);
        triangle(*this,point(p,w),wu,vw,m);
        triangle(*this,uv,vw,wu,m);
    }
}

void Mesh::tube(V a, V b, float radiusA, float radiusB, Mat m, int sides,
                bool caps, bool smoothNormals) {
    radiusA = std::max(0.f,radiusA);
    radiusB = std::max(0.f,radiusB);
    const float height = len(b-a);
    if (!(height>1.e-10f) || (radiusA==0 && radiusB==0)) return;
    sides = std::max(sides,3);
    const V axis = (b-a)/height, slope = axis*(radiusA-radiusB);
    const Section section(axis);
    auto normal = [&](V d) { return norm(d*height+slope); };
    V u = section.u;
    for (int i=1; i<=sides; ++i) {
        const V v = section.radial(i,sides);
        const V a0 = a+radiusA*u, a1 = a+radiusA*v;
        const V b0 = b+radiusB*u, b1 = b+radiusB*v;
        V n0, n1;
        if (smoothNormals) {
            n0 = normal(u);
            n1 = normal(v);
        } else {
            const V mid = norm(u+v);
            n0 = n1 = norm(mid*height+slope*dot(mid,u));
        }
        // A cone has one side triangle per sector. Give its tip the
        // sector's midpoint normal, keeping the end caps sharp.
        if (radiusA>0) {
            const V tip = radiusB==0 && smoothNormals ? normal(norm(u+v)) : n1;
            triangle(*this,{a0,n0},{a1,n1},{b1,tip},m);
            if (caps) triangle(*this,{a,-axis},{a1,-axis},{a0,-axis},m);
        }
        if (radiusB>0) {
            const V tip = radiusA==0 && smoothNormals ? normal(norm(u+v)) : n0;
            triangle(*this,{a0,tip},{b1,n1},{b0,n0},m);
            if (caps) triangle(*this,{b,axis},{b0,axis},{b1,axis},m);
        }
        u = v;
    }
}

void Mesh::ball(V center, V radii, Mat m, int slices, int stacks, Rot r) {
    radii = magnitudes(radii);
    if (!(radii.x>0 && radii.y>0 && radii.z>0)) return;
    const V inverse{1.f/radii.x,1.f/radii.y,1.f/radii.z};
    revolve(*this,Y,slices,stacks,false,m,[&](V radial, float c, float s) -> Sample {
        const V p = radial*c+Y*s;
        return {center+r*(p*radii), r*norm(p*inverse)};
    });
}

void Mesh::ring(V center, V axis, float major, float minor, Mat m, int slices, int sides) {
    const float length = len(axis);
    if (!(length>0 && major>0 && minor>0)) return;
    axis = axis/length;
    revolve(*this,axis,slices,sides,true,m,[&](V radial, float c, float s) -> Sample {
        const V n = radial*c+axis*s;
        return {center+radial*major+n*minor,n};
    });
}

} // namespace film
