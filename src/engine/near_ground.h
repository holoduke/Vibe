#pragma once
#include <algorithm>
#include <cstdint>
#include <glm/vec4.hpp>

namespace vibe::near_ground {
// A lawn is either clipped wild grass or planted turf covering the soil.
// The two mask values both fall in the short-grass band for flowers.
struct Lawn {
    glm::vec4 bounds;
    bool planted = false;
};
constexpr uint8_t mown = 222, planted = 221;
// A ROAD'S VERGE in the cut mask (always wholly kept ground): 64..100 = `w` 0..1, from its gravel to its outer edge. Its
// tufts stand where the ground shader draws them (terrain_rm_main_ground.glsl hw_tuft; tuft_place.comp verge_tuft). Who does
// not know of it reads next to no grass. `past` = metres beyond verge_edge (road_surface.h), `ad` = from the road's middle.
constexpr uint8_t verge0 = 64, verge1 = 100;
inline uint8_t verge(float ad, float past) {
    if (ad < 5.85f) return 0;
    const float t = std::clamp((past + 2.6f) / 2.4f, 0.f, 1.f);
    return uint8_t(float(verge0) + float(verge1 - verge0) * t * t * (3.f - 2.f * t) + .5f);
}
// THE TREES, written over the open ground's 255 last of all (veg_stream.cpp; near_ground.glsl near_trees reads them):
//   1 .. 62    a tree's foot, 1 and 2 at its stem - forest floor, no grass (63 = bare ground without a tree). A byte says one of
//              the two, so a foot also stands for a share of crown (`under`), and where the crowns take more than that theirs is kept.
//              (Until 2026-12-30 every foot stood for a whole crown, to its last metre: a tree by itself had a round mat of leaves,
//              cut off like a carpet.)
//   241 .. 254 open ground under crowns: 248 - n below conifers, 255 - n below broadleaf trees, n = 1 .. 7 how much of the sky they take
// Who reads the mask as a share of grass finds whole ground in the second and none in the first.
constexpr int wood_steps = 7;
inline uint8_t foot(float s, bool conifer) {
    return uint8_t(1 + 2 * int((1.f - std::clamp(s,0.f,1.f)) * 30.f + .5f) + (conifer ? 1 : 0));
}
inline uint8_t wood(float cover, bool conifer) {
    const int n = int(std::clamp(cover,0.f,1.f) * float(wood_steps) + .5f);
    return n == 0 ? uint8_t(255) : uint8_t((conifer ? 248 : 255) - n);
}
// The share of sky a foot's byte stands for: none at its edge, slowly more inward - less than the foot itself asks for in leaves
// (wood_floor.glsl), so the foot draws its own border -, and near the stem all of it. near_ground.glsl near_trees1.
inline float under(float s) {
    const float t = std::clamp((s - .55f) / .2f, 0.f, 1.f);
    return std::min(.8f * s + .56f * t * t * (3.f - 2.f * t), 1.f);
}
// What the mask holds where `al` was and a tree's foot of strength s comes. 0 (a road, a building) stays 0.
inline uint8_t with_foot(uint8_t al, float s, bool conifer) {
    if (s <= .02f || al == 0) return al;
    if (al > 240 && al < 255 && float((al < 248 ? 248 : 255) - al) / float(wood_steps) > under(s)) return al;
    return std::min(al, foot(s, conifer));
}
// 1 m streamed ground grid. RGB holds metres above -64 in unsigned 12.12
// fixed point. The origin in row zero and the cut mask in A are separate.
// Keep in step with shaders/near_ground.glsl.
constexpr float limit = 4032.f;
inline void pack(unsigned char* rgb, float height) {
    const auto v = uint32_t(std::clamp((height+64.f)*4096.f,0.f,16777215.f));
    rgb[0]=uint8_t(v>>16);
    rgb[1]=uint8_t(v>>8);
    rgb[2]=uint8_t(v);
}
inline float unpack(const unsigned char* rgb) {
    return float((rgb[0]<<16) | (rgb[1]<<8) | rgb[2])/4096.f-64.f;
}
// THE KEPT GROUND'S SHARE (engine/kept_ground.h) in the lowest three bits of the height: 0..7, two millimetres at most.
inline void tag_kept(unsigned char* rgb, float share) {
    rgb[2] = (unsigned char)((rgb[2] & 0xF8) | int(std::clamp(share,0.f,1.f)*7.f+.5f));
}
inline float kept(const unsigned char* rgb) { return float(rgb[2] & 7)/7.f; }
} // namespace vibe::near_ground
