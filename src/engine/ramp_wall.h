#pragma once
// THE INTERCHANGE'S RETAINING WALLS (2026-12-11, agent "terr3"; docs/ARCHITECTURE.md "Visual tour fixes, terr3").
//
// Where a ramp climbs beside another road, the road field holds ONE road per 4 m texel (highway.cpp kMainFirst: within
// 8.5 m of a road that is not a ramp, that road owns the texel). The lower road's shelf and the ramp's - up to 6.8 m
// higher - then meet along one texel: a ground face of 50 - 60 degrees that the ground draws as rock (the "garbled grid"
// on the bank under the flyover). A real interchange holds that height with a RETAINING WALL. This is the rule that
// finds one, from the ground as drawn across the ramp (pure: tests/test_ramp_wall.cpp, tag [rampwall]); the wall itself
// is a mesh made with the bridges (vk_engine/places/bridges.cpp place_ramp_walls): a concrete block from the ramp's
// asphalt edge out to the wall's face on the other road's verge, level with the ramp, a parapet on it, its face down
// into the other road's shelf - the whole bank (the shader's texel of blend on either side of the seam) lies inside it.
// Only between two roads: a ramp's own fill out over open land keeps its grass slope.
#include <algorithm>
#include <cstddef>
#include <vector>
#include <glm/vec3.hpp>

namespace vibe::ramp_wall {

// Indices in world_.aabbs. Walkers use these bounds, while Jolt has
// the actual wall faces. A diagonal run of boxes forms a staircase.
struct WalkBoxes {
    size_t begin=0,end=0;
    bool contains(size_t index) const { return index>=begin && index<end; }
};
extern WalkBoxes walk_boxes;

// A stretch of the generated parapet for the live wall slide test.
struct SlideLine {
    glm::vec3 face{}, along{}, normal{};
    float score=-1.f;
};
extern SlideLine slide_line;

constexpr float kStep      = 0.5f;     // the samples across, metres apart, from the ramp's asphalt edge outward
constexpr float kWindow    = 2.0f;     // a fall is measured over this much ground across ...
constexpr float kFall      = 1.2f;     // ... and a wall is wanted where it falls more than this there (over 31 degrees: no fill slope holds that)
constexpr float kMinHigh   = 1.0f;     // no wall lower than this (its top over the lower road's shelf)
constexpr float kBury      = 0.5f;     // the face goes this far into the lower ground
constexpr float kParapet   = 0.85f;    // the parapet's height over the wall's top ...
constexpr float kParapetW  = 0.35f;    // ... and its width
constexpr float kRoadClear = 6.2f;     // the face stands this far from the other road's centre line (a highway's asphalt ends at 5.5)

// Each pair of stations shares exactly the same vertices at the join.
// Only the two terminals have faces perpendicular to the road.
struct Section {
    glm::vec3 inner, parapet, outer;
    float foot, top;
    static glm::vec3 at(glm::vec3 q,float y) { return {q.x,y,q.z}; }
    template<class Quad> void cap(glm::vec3 end,Quad&& quad) const {
        // A diagonal across both parts would block the shoulder at bumper height.
        quad(at(inner,foot),at(outer,foot),at(outer,top),at(inner,top),end);
        quad(at(parapet,top),at(outer,top),at(outer,top+kParapet),at(parapet,top+kParapet),end);
    }
    template<class Quad> void join(const Section& b,glm::vec3 outward,Quad&& quad) const {
        const glm::vec3 up(0,1,0);
        const float h=top+kParapet, bh=b.top+kParapet;
        quad(at(inner,top),at(b.inner,b.top),at(b.parapet,b.top),at(parapet,top),up);
        quad(at(parapet,top),at(b.parapet,b.top),at(b.parapet,bh),at(parapet,h),-outward);
        quad(at(parapet,h),at(b.parapet,bh),at(b.outer,bh),at(outer,h),up);
        quad(at(outer,foot),at(b.outer,b.foot),at(b.outer,bh),at(outer,h),outward);
    }
};

struct Wall {
    bool  on = false;
    float face = 0.0f;     // the face's offset across from the ramp's centre line (m)
    float top = 0.0f;      // the wall's top (m, world height)
    float foot = 0.0f;     // its foot, in the lower ground
};

// g[i]: the ground as drawn at offset o0 + i * kStep from the ramp's centre line; y: the ramp's surface at its asphalt
// edge; face_at: where across another road comes within kRoadClear of its centre line (< 0: no road within the samples).
// A wall where, before that road, the ground falls steeply from the ramp's level (a FILL - not a hillside rising from
// the ramp) by more than kMinHigh: its face on the other road's verge, at face_at.
inline Wall find(const std::vector<float>& g, float o0, float y, float face_at) {
    Wall w;
    if (face_at < o0 + 0.6f) return w;                                       // (no road beside it, or no room: a slip lane on a road's shoulder)
    const int n = int(g.size()), win = int(kWindow / kStep + 0.5f);
    const int last = std::min(n - 1, int((face_at - o0) / kStep + 0.5f));     // (the sample at the face)
    if (last < win || g[0] > y + 0.30f) return w;                            // (a hillside: the ground rises from the ramp)
    float best = 0.0f;
    for (int i = 0; i + win <= last + 2 && i + win < n; ++i) best = std::max(best, g[size_t(i)] - g[size_t(i + win)]);
    if (best < kFall) return w;
    float top = y - 0.02f, foot = 1e9f;
    for (int i = 0; i < n; ++i) {
        const float o = o0 + float(i) * kStep;
        if (o < face_at - 0.25f) top = std::max(top, g[size_t(i)] + 0.02f);      // (the ground inside never stands through the top ...)
        else if (o <= face_at + 3.0f) foot = std::min(foot, g[size_t(i)]);       // (the lower road's shelf before the face and beyond it)
    }
    if (foot > 1e8f) foot = g[size_t(last)];
    top = std::min(top, y + 0.25f);                                           // (... within reason: past that it is no fill)
    if (top - foot < kMinHigh) return w;
    w.on = true; w.face = face_at; w.top = top; w.foot = foot - kBury;
    return w;
}

}  // namespace vibe::ramp_wall
