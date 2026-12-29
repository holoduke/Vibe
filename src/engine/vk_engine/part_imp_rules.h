#pragma once
// WHICH MESH PARTS MAY STAND ON A FAR CARD (render/part_impostor.cpp; docs/ARCHITECTURE.md "Far impostors
// for mesh parts", "Buildings' levels and far cards: an audit" 2026-12-04). One rule, kept here so the
// unit tests (tests/test_mesh_lod.cpp [part_imp]) and the audit log (VIBE_LOG_LOD_AUDIT) read the same one.
//
// Until 2026-12-04 the cards took four lists only (home's level parts, the site's, the highway stretches,
// the landmarks): the buildings that stream as places of their own - the airfield's hangars and offices,
// Shoreside's houses, the quarry's works, the road works depot, the station's fine detail - were drawn
// part by part at any distance. Now every STATIC part of the frame's list (mesh_parts_now) is a candidate;
// what moves (aircraft, cars, the bus, doors, the signals' lamps: mesh_part_moves) is not.

#include <glm/glm.hpp>
#include <algorithm>

#include "engine/facade_glass.h"

namespace vibe {

enum class ImpSkip : int {
    None = 0,      // a candidate: grouped by its 64 m cell
    Empty,         // no triangles (an unloaded slot)
    Glass,         // material -3: the glass pass draws it over the card
    Sway,          // its vertices move in the shader
    Moving,        // it moves or may move (mesh_part_moves, or this frame's matrix differs from last frame's)
    Rock,          // a rock formation's kit piece: its look comes from the kit's bake (rock_form.glsl), not the card's bake
    Wide,          // wider than kImpMaxPartWidth (a road, a sheet of ground) or taller than kImpMaxPartHeight (a high-rise)
    Flat,          // flat and wide (an apron, paving): a sliver in most baked views
    Count
};

constexpr float kImpMaxPartWidth = 150.0f;
// ... nor one taller than this (2026-12-23, the owner: "long distance version of the skyscraper is a bit transparent"): a card's
// tile has 64 texels for the whole group, so the 320 m tower was 8 texels wide on it and the storeys under its crown fell
// between two of the baked views - the sky showed through. The far models of such buildings are a few parts: they stay meshes.
constexpr float kImpMaxPartHeight = 180.0f;
constexpr float kImpFlatMaxHeight = 2.5f;       // a part this high or more is never "flat" (an apron, paving, a canopy's roof is less)

inline const char* imp_skip_name(ImpSkip s) {
    static const char* const n[] = { "ok", "empty", "glass", "sway", "moving", "rock", "wide", "flat" };
    return n[std::clamp(int(s), 0, int(ImpSkip::Count) - 1)];
}

// ext: the part's box (bmax - bmin).
inline ImpSkip imp_skip_reason(int tex_albedo, bool sway, bool moving, int rock_piece, bool empty, const glm::vec3& ext) {
    if (empty) return ImpSkip::Empty;
    if (tex_albedo == -3) return ImpSkip::Glass;
    if (sway) return ImpSkip::Sway;
    if (moving) return ImpSkip::Moving;
    if (rock_piece >= 0) return ImpSkip::Rock;
    const float wide = std::max(ext.x, ext.z);
    if (wide > kImpMaxPartWidth || ext.y > kImpMaxPartHeight) return ImpSkip::Wide;
    // (flat: under a tenth of its width AND under kImpFlatMaxHeight. Until 2026-12-04 the tenth alone: the
    //  launch site's row of houses (80 m long, 6 m high, its parts by material over the whole row) and
    //  Shoreside's far model (the houses' boxes merged by colour over the quarter) were "flat" and never
    //  stood on a card.)
    if (wide > 8.0f && ext.y < std::min(0.1f * wide, kImpFlatMaxHeight)) return ImpSkip::Flat;
    return ImpSkip::None;
}

// A BUILDING WITH A CURTAIN WALL HAS NO CARD (2026-12-29): which of its rooms are lit is drawn pixel by pixel from the wall's own
// coordinates (shaders/facade_glass.glsl), at any distance; a card has one light for all its panes, and three towers of four stood as
// plain grey blocks in the night from 1.5 km on. Its far model is a few hundred triangles: nothing to win by a card either.
inline bool imp_keeps_group(int tex_albedo) { return facade::curtain_wall(tex_albedo) || facade::media_wall(tex_albedo); }

}  // namespace vibe
