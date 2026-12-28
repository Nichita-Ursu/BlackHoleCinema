#pragma once
#include "core/scene.hpp"

namespace film::breakup {

// Ordered along the keel, independent of the order in which the joints let go.
inline constexpr float edge[]{-123,-74,-26,23,76,123};
inline constexpr float sever[]{20.35f,22.15f,22.42f,21.30f};
inline constexpr float mastBreak=15.55f;
inline constexpr float rcs[]{11.2f,12.7f,14.1f};
inline constexpr float duration[]{.42f,.31f,.57f};

struct Fault { float time; int module; V site; };
inline constexpr Fault faults[]{
    {16.20f,3,{49,15.93f,7}},
    {17.70f,2,{3.5f,9,9}},
    {19.25f,2,{21.94f,9.35f,9.35f}}
};
inline constexpr float arcLength[]{.126f,.192f,.156f};

// The mesh part number selects a packet of hardware, so the geometry generator
// and the trajectory solver agree about its origin without a simulation cache.
inline Fault packet(uint32_t id){
    int slot=int(id%32);
    if(slot<8)return faults[slot<2?0:slot<5?1:2];
    int joint=slot%4;
    bool right=(slot/4)%2!=0;
    float a=tau*rnd(id+4891u);
    return {sever[joint],joint+int(right),
            {edge[joint+1]+(right?1.f:-1.f)*3.f,9*std::cos(a),9*std::sin(a)}};
}
inline bool foreground(uint32_t id){return id%256==2 || id%256==65;}

} // namespace film::breakup
