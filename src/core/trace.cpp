#include "scene.hpp"
#include <embree4/rtcore.h>

#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace film {
namespace {

using Device = std::unique_ptr<std::remove_pointer_t<RTCDevice>,decltype(&rtcReleaseDevice)>;
using Scene = std::unique_ptr<std::remove_pointer_t<RTCScene>,decltype(&rtcReleaseScene)>;
using Geometry = std::unique_ptr<std::remove_pointer_t<RTCGeometry>,decltype(&rtcReleaseGeometry)>;

RTCDevice sharedDevice() {
    static const Device device(rtcNewDevice(nullptr),rtcReleaseDevice);
    if (!device) throw std::runtime_error("Embree: cannot create device");
    return device.get();
}

void check(RTCDevice device, const char* operation, bool success=true) {
    const RTCError error = rtcGetDeviceError(device);
    if (!success || error!=RTC_ERROR_NONE)
        throw std::runtime_error(std::string("Embree: ")+operation+" failed (error "
                                 +std::to_string(int(error))+")");
}

struct alignas(16) Vertex { V p; float pad; };
struct Indices { uint32_t a,b,c; };
static_assert(sizeof(V)==3*sizeof(float) && sizeof(Vertex)==16 && sizeof(Indices)==12);

constexpr float nearDistance = .001f;

RTCRay makeRay(V origin, V direction, float farDistance) {
    RTCRay ray;
    ray.org_x = origin.x;    ray.org_y = origin.y;    ray.org_z = origin.z;
    ray.dir_x = direction.x; ray.dir_y = direction.y; ray.dir_z = direction.z;
    ray.tnear = nearDistance;
    ray.tfar = farDistance;
    ray.time = 0.f;
    ray.mask = ~0u;
    ray.id = 0;
    ray.flags = 0;
    return ray;
}

} // namespace

struct Trace::Data {
    Scene scene;
    const Tri* tris;
    const Pose* poses;
    const Clip* clips;
    const Tri* prototype=nullptr;

    Data(RTCDevice device, const Mesh& mesh, const std::vector<Pose>& transforms)
        : scene(rtcNewScene(device),rtcReleaseScene),
          tris(mesh.tris.data()), poses(transforms.data()), clips(mesh.clips.data()) {
        check(device,"scene creation",bool(scene));
        // One static build per frame, shared by all primary and shadow rays.
        rtcSetSceneBuildQuality(scene.get(),RTC_BUILD_QUALITY_MEDIUM);
        rtcSetSceneFlags(scene.get(),RTC_SCENE_FLAG_ROBUST);
        const std::size_t count = mesh.tris.size();
        if (count) {
            if (count>std::numeric_limits<uint32_t>::max()/3u)
                throw std::length_error("Trace: too many vertices for 32-bit indices");
            Geometry geometry(rtcNewGeometry(device,RTC_GEOMETRY_TYPE_TRIANGLE),rtcReleaseGeometry);
            check(device,"geometry creation",bool(geometry));
            auto* vertices = static_cast<Vertex*>(rtcSetNewGeometryBuffer(
                geometry.get(),RTC_BUFFER_TYPE_VERTEX,0,RTC_FORMAT_FLOAT3,sizeof(Vertex),3*count));
            auto* indices = static_cast<Indices*>(rtcSetNewGeometryBuffer(
                geometry.get(),RTC_BUFFER_TYPE_INDEX,0,RTC_FORMAT_UINT3,sizeof(Indices),count));
            check(device,"triangle buffer allocation",vertices && indices);

            // Preserve primitive IDs so rest data and materials stay in Mesh.
            const std::size_t partCount = transforms.size();
            int missingPose = 0;
            #pragma omp parallel for schedule(static) if(count>=16384) reduction(|:missingPose)
            for (std::size_t i=0; i<count; ++i) {
                const Tri& t = tris[i];
                if (t.part>=partCount) {
                    missingPose = 1;
                    continue;
                }
                const Pose& p = poses[t.part];
                const uint32_t k = uint32_t(3*i);
                vertices[k]   = {p*t.a,0.f};
                vertices[k+1] = {p*t.b,0.f};
                vertices[k+2] = {p*t.c,0.f};
                indices[i] = {k,k+1,k+2};
            }
            if (missingPose) throw std::invalid_argument("Trace: missing part transform");
            rtcCommitGeometry(geometry.get());
            check(device,"geometry commit");
            rtcAttachGeometryByID(scene.get(),geometry.get(),0);
            check(device,"geometry attachment");
        }
        if(!mesh.clips.empty()){
            static const Mesh source=clipPrototype();
            static const std::vector<Pose> identity(1);
            static const Data child(device,source,identity);
            prototype=source.tris.data();
            for(uint32_t i=0;i<mesh.clips.size();i++){
                const Clip& clip=clips[i];
                Pose m=transforms.at(clip.part)*clip.rest;
                const V basis[4]{m.r.x*clip.scale,m.r.y*clip.scale,m.r.z*clip.scale,m.d};
                Geometry instance(rtcNewGeometry(device,RTC_GEOMETRY_TYPE_INSTANCE),rtcReleaseGeometry);
                check(device,"instance creation",bool(instance));
                rtcSetGeometryInstancedScene(instance.get(),child.scene.get());
                rtcSetGeometryTransform(instance.get(),0,RTC_FORMAT_FLOAT3X4_COLUMN_MAJOR,basis);
                rtcCommitGeometry(instance.get());
                rtcAttachGeometryByID(scene.get(),instance.get(),i+1);
            }
            check(device,"clip instancing");
        }
        rtcCommitScene(scene.get());
        check(device,"scene commit");
    }
};

Trace::Trace(const Mesh& mesh, const std::vector<Pose>& transforms)
    : data(std::make_shared<Data>(sharedDevice(),mesh,transforms)) {}

bool Trace::hit(V origin, V ray, Hit& out) const {
    RTCRayHit query;
    query.ray = makeRay(origin,ray,std::numeric_limits<float>::infinity());
    query.hit.geomID = RTC_INVALID_GEOMETRY_ID;
    query.hit.instID[0] = RTC_INVALID_GEOMETRY_ID;
    rtcIntersect1(data->scene.get(),&query,nullptr);
    if (query.hit.geomID==RTC_INVALID_GEOMETRY_ID) return false;

    const unsigned inst=query.hit.instID[0];
    const Clip* clip=inst==RTC_INVALID_GEOMETRY_ID?nullptr:data->clips+inst-1;
    const Tri& t = (clip?data->prototype:data->tris)[query.hit.primID];
    const uint32_t part=clip?clip->part:t.part;
    const Rot& r = data->poses[part].r;
    const float u = query.hit.u, v = query.hit.v;
    V rest = t.a+(t.b-t.a)*u+(t.c-t.a)*v;
    V local = t.na+(t.nb-t.na)*u+(t.nc-t.na)*v;
    if(clip){rest=clip->rest*(rest*clip->scale);local=clip->rest.r*local;}
    float squared = dot(local,local);
    if (!(squared>1.e-20f)) {
        local = r.inv({query.hit.Ng_x,query.hit.Ng_y,query.hit.Ng_z});
        squared = dot(local,local);
        if (!(squared>0)) return false;
    }
    local = local/std::sqrt(squared);
    V normal = r*local;
    if (dot(normal,ray)>0) {
        normal = -normal;
        local = -local;
    }
    out = {query.ray.tfar,normal,rest,local,t.mat,part};
    return true;
}

bool Trace::blocked(V origin, V ray, float distance) const {
    if (!(distance>nearDistance)) return false;
    RTCRay query = makeRay(origin,ray,distance);
    rtcOccluded1(data->scene.get(),&query,nullptr);
    return query.tfar<0.f;
}

} // namespace film
