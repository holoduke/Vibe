#pragma once

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::treesun {

// Keep in step with shaders/tree_shadow_grid.glsl. Both levels share a
// device buffer and a light basis. 10.5 m is exactly 7 fine or 2 coarse
// texels. Moving the origin by that amount leaves world samples fixed.
constexpr uint32_t near_size = 1280, far_size = 1536;
// A third square after the two: the far shadows of still objects (buildings, the power station, towers,
// landmarks, crags - render/far_object_shadow.cpp), 3.5 m texels (3 to a snap step), +-3.6 km round the eye.
// Its own square: what a tree writes must not be read with the objects' distance band and back.
constexpr uint32_t obj_size = 2048;
constexpr float obj_step = 3.5f;
constexpr uint32_t obj_offset = near_size * near_size + far_size * far_size;      // (in uints)
constexpr uint32_t grid_bytes = (obj_offset + obj_size * obj_size) * sizeof(uint32_t);
// Separate from the three receiver grids. Only the alternate forest
// renderer allocates this world-space surface.
constexpr uint32_t stamp_size=2048;
// One bit per bilinear origin, packed into 8x4 tiles (plant_coverage.glsl).
constexpr uint32_t stamp_words=(stamp_size/8)*(stamp_size/4);
constexpr uint32_t stamp_bytes=(stamp_size*stamp_size+stamp_words)*sizeof(uint32_t);
constexpr uint32_t stamp_bit=1u<<31;
constexpr float snap = 10.5f;
// The objects' square is read where the ground's own far ray (terrain_rm_sun.glsl, out to 700 - 900 m) fades:
// from obj_read_near to obj_read_full metres from the eye (tree_shadow.glsl far_object_shadow). The ray's weight
// is 1 - smoothstep(700, 900, d): with this band the larger of the two never falls under 0.84 in between.
constexpr float obj_read_near = 620.0f, obj_read_full = 780.0f;

// Which still mesh parts go into the objects' square. A part must stand up (a road, a slab, a runway casts
// nothing worth a texel and would only shade its own edges), and the far end of its shadow on flat ground
// must reach the band where the square is read. h: the box's height; dist: the box's nearest point from the eye
// across the ground; sun: the direction to the sun; show_m: the part's fine-detail range (0 = always drawn).
// The square is read out to 3550 m from the eye IN LIGHT SPACE (tree_shadow.glsl: max(|right|, |up|)). At a mid
// sun that reaches much farther across the ground toward and away from the sun, so a caster is kept when any part
// of its box lies inside that edge (reach_max) - the reader's own test - and never past 3 x reach_max across the
// ground (the cost bound).
struct FarCaster { float min_height = 2.5f, reach_max = 3550.0f; };
inline bool far_caster(glm::vec3 bmin, glm::vec3 bmax, glm::vec3 eye, glm::vec3 sun, float show_m, FarCaster rule = {}) {
    const float h = bmax.y - bmin.y;
    sun = glm::normalize(sun);
    const float sun_y = sun.y;
    if (!(h >= rule.min_height) || sun_y <= 0.02f) return false;
    const glm::vec2 e(eye.x, eye.z);
    const glm::vec2 nearest = glm::clamp(e, glm::vec2(bmin.x, bmin.z), glm::vec2(bmax.x, bmax.z));
    const float dist = glm::length(e - nearest);
    if (dist > 3.0f * rule.reach_max) return false;
    {   // the basis of project() below (its snap moves the square by under one 10.5 m step)
        const glm::vec3 axis = sun.y > 0.9999f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
        const glm::vec3 right = glm::normalize(glm::cross(axis, sun)), up = glm::cross(sun, right);
        const glm::vec3 c = 0.5f * (bmin + bmax) - eye, ext = 0.5f * (bmax - bmin);
        const float rx = std::abs(glm::dot(c, right)) - glm::dot(ext, glm::abs(right));
        const float ry = std::abs(glm::dot(c, up)) - glm::dot(ext, glm::abs(up));
        if (std::max(rx, ry) > rule.reach_max) return false;
    }
    if (show_m > 0.0f && dist > show_m) return false;      // (not drawn there either)
    const float horiz = std::sqrt(std::max(1.0f - sun_y * sun_y, 0.0f));
    const float shadow = h * horiz / std::max(sun_y, 0.05f);
    const float box_r = 0.5f * glm::length(glm::vec2(bmax.x - bmin.x, bmax.z - bmin.z));
    return dist + 2.0f * box_r + shadow >= obj_read_near;
}
// A caster's number, for the sum that says whether the square still holds what stands there: where it is (its box to a
// quarter of a metre) and which geometry - never where its record happens to lie in memory.
inline uint64_t caster_id(glm::vec3 bmin, glm::vec3 bmax, uint64_t geometry) {
    uint64_t k = geometry * 0x9E3779B97F4A7C15ull;
    for (const float v : { bmin.x, bmin.y, bmin.z, bmax.x, bmax.y, bmax.z })
        k ^= uint64_t(int64_t(std::floor(v * 4.0f + 0.5f))) + 0x632BE59BD9B4E019ull + (k << 6) + (k >> 2);
    k *= 0x9E3779B97F4A7C15ull;
    return k ^ (k >> 29);
}
// The index range drawn into the square: the coarsest premade level whose error stays under half a texel
// (levels: engine/mesh_lod.h, coarser with each index; error in metres). -1 = the mesh's own list.
inline int far_caster_lod(const float* error, int levels, float max_error = 0.5f * obj_step) {
    int pick = -1;
    for (int l = 0; l < levels; ++l)
        if (error[l] <= max_error) pick = l;
    return pick;
}
struct Projection {
    glm::vec4 right{}, up{}, sun{};
};
inline Projection project(glm::vec3 sun, glm::vec3 eye) {
    sun = glm::normalize(sun);
    const glm::vec3 axis = sun.y > 0.9999f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const glm::vec3 right = glm::normalize(glm::cross(axis, sun));
    const glm::vec3 up = glm::cross(sun, right);
    auto plane = [eye](glm::vec3 dir) {
        return glm::vec4(dir, snap * std::round(glm::dot(eye, dir) / snap));
    };
    return {plane(right), plane(up), plane(sun)};
}

// TLAS selection follows the player, who may be well away from a free camera.
// Terrain rays fade out by 900 m even if the ray instance list extends farther.
inline float ray_coverage(float radius, glm::vec3 eye, glm::vec3 pick) {
    return std::clamp(radius - glm::distance(glm::vec2(eye.x, eye.z), glm::vec2(pick.x, pick.z)), 0.0f, 820.0f);
}

struct Key {
    glm::vec3 eye{}, sun{};
    float range{}, winter{}, pixels{}, rim{}, altitude{};
    uint32_t chart{}, count{}, revision{};
    uint64_t frame{};
};
inline bool refresh(const Key& old, const Key& next) {
    if (!old.count || old.count != next.count || old.chart != next.chart || old.range != next.range) return true;
    const auto delta = next.eye - old.eye;
    const auto light = next.sun - old.sun;
    if (glm::dot(delta, delta) >= 16.0f * 16.0f || glm::dot(light, light) >= 0.004f * 0.004f ||
        std::abs(next.winter - old.winter) > 0.025f || std::abs(next.rim - old.rim) > 32.0f ||
        std::abs(next.altitude - old.altitude) > 16.0f ||
        std::abs(next.pixels - old.pixels) > old.pixels * 0.05f) return true;
    // Coalesce batches of arriving cells. A stopped camera must still
    // see the last batch, with no timer running once the forest settles.
    return old.revision != next.revision && next.frame - old.frame >= 8;
}

} // namespace vibe::treesun
