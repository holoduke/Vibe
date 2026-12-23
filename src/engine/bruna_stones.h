#pragma once
// The CPU's reading of the rule in shaders/bruna_stones.glsl, from the same
// survey. The placement itself runs on the GPU (tuft_place.comp).
#include "../../shaders/bruna_snow.glsl"
#include "../../shaders/bruna_stones.glsl"
#include "../../shaders/bruna_lake.glsl"
#include "engine/bruna_flows.h"
#include "engine/bruna_vent.h"

namespace vibe::volcano::litter {
inline BrunaGround ground(float px,float pz,float up,float patchy) {
    const auto s=sample(px,pz);
    const glm::vec2 d(px-x+56.f,pz-z+28.f);
    return {s.height,up,s.weight,std::min(s.road,31.875f),.5f*cold::cover(px,pz),
            std::min(flow::lavaEdge(d,flow::lavaCoord(d)),streams::lavaStream(d).edge),0.f,0.f,patchy,
            lake::brunaLakeZone({px,pz}) ? s.height-20.9f-lake::brunaLakeRise : 1e3f};
}
} // namespace vibe::volcano::litter
