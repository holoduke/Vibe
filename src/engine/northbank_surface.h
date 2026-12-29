#pragma once

#include "engine/highway.h"
#include "engine/northbank.h"
#include "../../shaders/pavement.glsl"
#include <glm/geometric.hpp>

namespace vibe::northbank {
inline float gravel_at(float x,float z) {
    if (x<20.f || x>1250.f || z<-4530.f || z>-3470.f) return 0.f;
    float d,h,s;
    int line;
    if (!highway::nearest(x,z,17.f,d,h,s,line) || s<start ||
        line!=highway::road_line("northbank/loop")) return 0.f;
    return gravel(s-start,d*highway::line_width(line));
}

// The circuit's own strip, track to rail: asphalt, kerbs, run-offs, gravel and a lawn cut so short that the ground's
// shader draws it whole (terrain_rm_main_light.glsl). No blade, tuft or weed is planted in it.
inline bool kept_strip(float x,float z) {
    if (x<20.f || x>1250.f || z<-4530.f || z>-3470.f) return false;
    float d,h,s;
    int line;
    if (!highway::nearest(x,z,17.5f,d,h,s,line) || s<start ||
        line!=highway::road_line("northbank/loop")) return false;
    return std::abs(d*highway::line_width(line))<17.f;
}

constexpr float tyre_edge=5.7f; // in road widths, including the asphalt shoulder
// The car's 2 m terrain grid cannot resolve the width or the 2 m
// wavelength of a strip. Evaluate the same cross-section as highway::ground
// on the circuit shelf. The pit lane has overlapping station numbers.
struct Surface {
    float height=0, lift=0, distance=0;
    bool paved() const { return distance<tyre_edge || lift>0.f; }
};

inline bool surface_at(float x,float z,Surface& out) {
    float d,h,s;
    int line;
    if (!highway::nearest(x,z,highway::kVerge,d,h,s,line) ||
        s<start || line!=highway::road_line("northbank/loop")) return false;
    out.distance=std::abs(d);
    const float width=highway::line_width(line);
    out.lift=kerb(s-start,d*width);
    out.height=h-highway::cross_fall(out.distance)+pavement::roadRelief({x,z},out.distance,width)+out.lift;
    return true;
}

// Keep the concrete under the outside shoulder of the tyre hard too.
inline bool on_kerb(float x,float z) {
    Surface s;
    return surface_at(x,z,s) && s.lift>0.f;
}

inline bool on_pavement(float x,float z) {
    const float d=highway::distance(x,z);
    return d<tyre_edge || (d<highway::kVerge && on_kerb(x,z));
}

// Only refine hits on the ground patch close to the paved surface.
// A tyre spans a patch of the bevel, so measure the slope across it.
inline bool support(glm::vec3 hit,float& height,glm::vec3& normal) {
    Surface centre,x0,x1,z0,z1;
    constexpr float r=.16f;
    if (!surface_at(hit.x,hit.z,centre) || !centre.paved() ||
        std::abs(centre.height-hit.y)>.20f ||
        !surface_at(hit.x-r,hit.z,x0) || !surface_at(hit.x+r,hit.z,x1) ||
        !surface_at(hit.x,hit.z-r,z0) || !surface_at(hit.x,hit.z+r,z1)) return false;
    height=centre.height;
    normal=glm::normalize(glm::vec3(x0.height-x1.height,2*r,z0.height-z1.height));
    return true;
}
} // namespace vibe::northbank
