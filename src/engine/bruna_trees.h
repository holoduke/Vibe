#pragma once

#include "engine/forest_stand.h"
#include "engine/globe.h"
#include "engine/range.h"
#include "engine/volcano.h"
#include "engine/bruna_flows.h"
#include "../../shaders/bruna_lake.glsl"

namespace vibe::volcano::woodland {

// The west is drier, but sheltered pockets support woodland on every
// aspect. Share the patch scales with brunaMeadow in volcanic_ground.glsl.
constexpr float treeline = 715.f;
constexpr float max_cover = .76f;
constexpr float max_density = .96f*max_cover*max_cover;

inline float cover(float east, float south, float altitude, float normal_y, Sample ground) {
    using stand::smoothstep;
    if (ground.weight<=.10f || ground.road<12.f || altitude<=18.f ||
        altitude>=treeline || normal_y<=.70f) return 0.f;
    if (lake::brunaLakeZone({east,south}) && altitude<lake::brunaLakeRise+1.4f) return 0.f;
    const float bed=cold::cover(east,south);
    if (bed>=.35f) return 0.f;
    const float dx=east-x, dz=south-z;
    const float aspect=(dx-.23f*dz)/std::sqrt(std::max(1.f,dx*dx+dz*dz));
    const float grove=stand::vnoise(east/210.f+17.f,south/210.f-9.f);
    const float patch=stand::vnoise(east/53.f-12.f,south/53.f+32.f);
    const float rain=.79f+.21f*smoothstep(-.8f,.63f,aspect+.44f*(grove-.5f));
    const float line=altitude/treeline+.22f*(.5f-grove);
    const float band=smoothstep(18.f,68.f,altitude)*(1.f-smoothstep(.49f,.95f,line));
    const float soil=smoothstep(.70f,.92f,normal_y)*smoothstep(.10f,.65f,ground.weight)*
                     (1.f-smoothstep(.01f,.35f,bed));
    float canopy=rain*band*smoothstep(.20f,.66f,.64f*grove+.36f*patch);
    // Moist soil behind the strand sustains trees even on Bruna's dry side.
    // Keep the open beach, then taper back into the existing hillside stands.
    if (lake::brunaLakeZone({east,south})) {
        const float rise=altitude-lake::brunaLakeRise;
        const float shore=smoothstep(1.4f,3.2f,rise)*(1.f-smoothstep(9.f,17.f,rise));
        canopy=std::max(canopy,shore*(.76f+.24f*patch));
    }
    return max_cover*soil*smoothstep(12.f,23.f,ground.road)*canopy;
}

inline float dead_share(float cover) {
    return 1.f-.92f*stand::smoothstep(.05f,.52f,cover);
}

// Short, spreading scrub can take hold on exposed banks where a tree
// cannot. Keep the centre of a cooled flow clear even at maximum density.
constexpr float scrub_limit=.32f;
constexpr float bare_bed=.56f;
inline float scrub(float east,float south,float altitude,float ny,Sample ground) {
    using stand::smoothstep;
    if (ground.weight<=.25f || ground.road<11.f || altitude<=64.f ||
        altitude>=treeline || ny<=.64f) return 0.f;
    if (lake::brunaLakeZone({east,south}) && altitude<lake::brunaLakeRise+1.4f) return 0.f;
    const float bed=cold::cover(east,south);
    if (bed>=bare_bed) return 0.f;
    const float bank=1.f-smoothstep(18.f,31.f,ground.road);
    const float rim=smoothstep(.01f,.16f,bed);
    const float exposure=std::max(bank,rim);
    const float pocket=stand::vnoise(east/31.f-7.f,south/31.f+23.f);
    const float patch=stand::vnoise(east/8.f+17.f,south/8.f-41.f);
    const float thicket=smoothstep(.36f,.72f,.59f*pocket+.41f*patch);
    const float soil=smoothstep(.25f,.75f,ground.weight)*smoothstep(.64f,.84f,ny)*
                     (1.f-smoothstep(.28f,bare_bed,bed));
    const float climate=smoothstep(64.f,105.f,altitude)*(1.f-smoothstep(.64f,1.f,altitude/treeline));
    return scrub_limit*soil*climate*(.18f+.82f*exposure)*(.1f+.9f*thicket);
}
} // namespace vibe::volcano::woodland

namespace vibe::volcano::snags {

// The live forest ends before the ash fields do. Retain the same jittered
// candidates on both sides of the treeline, including in the far stream.
constexpr float top_altitude = 715.f;
constexpr float max_density = .22f;
inline bool intersects(float x0, float z0, float side) {
    const float dx = std::clamp(x,x0,x0+side)-x;
    const float dz = std::clamp(z,z0,z0+side)-z;
    return dx*dx+dz*dz < 3900.f*3900.f;
}

struct Stand {
    float density = 0.f;
    float pine = 0.f;
    float size = 1.f;
};

inline Stand at(float east, float south, float altitude, float normal_y, Sample ground) {
    using stand::smoothstep;
    if (ground.weight<=.02f || ground.road<12.f || altitude<=20.f ||
        altitude>=top_altitude || normal_y<=.62f) return {};
    if (lake::brunaLakeZone({east,south}) && altitude<lake::brunaLakeRise+1.4f) return {};
    // Old stands break into clumps on sheltered benches. Two independent
    // scales of noise stagger the retreat and leave exposed gaps.
    const float grove=stand::vnoise(east/128.f+23.f,south/128.f-11.f);
    const float group=stand::vnoise(east/32.f-64.f,south/32.f+5.f);
    const float patch=smoothstep(.32f,.78f,.62f*grove+.38f*group);
    const float foothill=smoothstep(20.f,83.f,altitude)*smoothstep(.02f,.42f,ground.weight);
    const float wind=smoothstep(145.f,top_altitude,altitude);
    const float ledge=smoothstep(.62f,.9f,normal_y);
    const float verge=.46f+.54f*smoothstep(12.f,23.f,ground.road);
    const float density=max_density*foothill*(1.f-wind)*ledge*verge*(.045f+.955f*patch*patch);
    return {density,.48f+.27f*wind+.2f*grove,1.f-.34f*wind};
}

// A driver on a high switchback still needs the nearby trunks. Use the
// surveyed land under the eye in the stream, the draw and the shadow pass.
inline float eye_height(glm::vec3 eye, float water) {
    const auto& chart=globe::current();
    glm::dvec2 p(eye.x,eye.z);
    if (!chart.home && globe::ring_now().on)
        p=globe::home_az(globe::to_planet(chart,eye.x,eye.z));
    const float base=water+60.f;
    const auto s=(chart.home || globe::ring_now().on) ? sample(float(p.x),float(p.y)) : Sample{};
    float land=std::clamp(s.ground(base),base,water+top_altitude);
    // (the long range the same way, 2026-12-28: on its slopes, 400 m up, who walked or drove there counted as flying - no bush
    //  stood near him and no trunk was solid)
    if (chart.home || globe::ring_now().on) land=std::max(land,water+range::height(p.x,p.y));
    return std::max(eye.y-land,0.f);
}
} // namespace vibe::volcano::snags
