#pragma once

// Tree roots (2026-12-12, agent "roots"): the root system at the foot of every grown tree, part of
// the tree's own generation (eztree.cpp calls it with the tree's seed, so every machine and every
// player grows the same roots). What it makes:
//   * THE FLARE - the trunk's foot widening into the ground, lobed toward each buttress root, with
//     concave fillets between the lobes; its top ring lies ON the trunk's own facets (same angles),
//     so the trunk runs into it without a ledge, and its normals turn into the trunk's there.
//   * BUTTRESS ROOTS - tall and narrow where they leave the trunk (plank-like), turning round and
//     then flat as they run out; they meander, their cross-section twists, they lie at the surface,
//     some ARCH over it, and they DIVE into the ground at the end (every tip ends below it).
//   * SPLITS - each root forks into side roots, and those fork again (finer detail levels only).
//   * Species, age and the seed set count, spread, height of the buttresses, how flat the roots
//     lie, how often they fork and how gnarled they are.
// The skeleton is grown once and is the same for every detail level; each level only samples it
// more or less finely (rings along a root, sides round it), so a tree changes no shape when it
// changes level.
//
// GROUND: the mesh stands on flat ground at y = 0. Every root and flare vertex carries a WEIGHT w
// (0 near the trunk .. 1 out along the roots) in its material slot: v = 8 + kGroundSpan * (0.02 + 0.98 w)
// (the shaders still read material 8, bark tube). veg.vert (shaders/veg_roots.glsl) lowers the vertex
// by the ground's drop from the trunk, or raises it by w x its rise (ground_weight, ground_offset) -
// the drawn ground's height (the home tile's height map / the near-field bake round the camera), so roots follow slopes and
// hollows and never stand in the air, and buries them by (1 - exposure) x kBuryM: exposure is
// per tree, from its slope, the water, the lawn and its own number (root_exposure below - the
// shader has the same lines: KEEP IN STEP).
//
// RAY TRACING: the traced shape of a tree is its archetype's (no ground following), so a root far
// out on a slope would be traced where it is not drawn. The triangles beyond traced_reach() are
// therefore put first in the index list and left out of the ray-tracing shape
// (LevelMesh::rt_index_start): the flare and the buttresses cast shadows, the far thin roots do not.
//
// Tests: tests/test_tree_roots.cpp, tag [roots].

#include "game/level.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::roots {

constexpr float kGroundSpan = 0.45f;     // v = 8 + kGroundSpan * w (stays material 8 when rounded)
constexpr float kBuryM      = 0.04f;     // metres (x the tree's scale) a root is lowered at exposure 0
constexpr float kMaxDy      = 8.0f;      // metres: the most a root vertex is moved to the ground (veg_roots.glsl: the same clamp)

// (a root vertex always has a little: v > 8.004 says "a root" whatever its weight)
inline float encode_v(float w) { return 8.0f + kGroundSpan * (0.02f + 0.98f * std::clamp(w, 0.0f, 1.0f)); }
inline float decode_w(float v) { return std::clamp(((v - 8.0f) / kGroundSpan - 0.02f) / 0.98f, 0.0f, 1.0f); }
inline bool  is_root(float v) { return v > 8.004f && v < 8.5f; }

inline float smooth01(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// How fully a point `dh` metres from the trunk's axis follows the ground where the ground RISES from the
// trunk (R0: the trunk's radius at the ground). Where it falls, every root vertex follows it fully - nothing
// stands in the air on the low side. Where it rises, the flare and the buttresses stay at the trunk's foot
// (the slope buries them, as on a real tree) and the roots come up to the surface further out.
// (2026-12-12, first tries: w from 0 at the trunk to 1 at 2.4 trunk radii both ways - on a steep slope the
// roots stood half a metre in the air on the low side; then w = 1 everywhere - the flare's high side was
// lifted up the trunk into a block.)
inline float ground_weight(float dh, float R0) { return smooth01(1.5f * R0, 4.0f * R0 + 0.6f, dh); }
// Root triangles further out than this from the trunk's axis are left out of the ray-tracing shape (a
// shape cannot follow each tree's ground: on a slope they would cast the shadow of where they lie on flat
// ground). The flare and the buttresses' first stretch stay in it.
inline float traced_reach(float R0) { return 1.7f * R0 + 0.10f; }

// THE DRAWN GROUND'S RISE round a tree's foot (roots round 2): the shader lays the roots on the height map (or the
// near-field bake), but the ground drawn close by differs - the close-range relief the raymarcher adds
// (terrain.h raymarch_ground_relief: always >= 0, up to 6 cm inland or 9 cm on sand) and, on the home tile, its finer octaves
// (raymarch_fine_correction, either way; round 3). The tree's placement measures its mean over the
// bare ring and stores it in the instance's spare vertical-scale slot: rot_arch_phase.w = -(1 + cm) (every reader
// of that slot takes a value <= 0 as "no squash"). veg.vert raises the roots by it - else they were buried.
// (round 3: signed, -0.4 .. +0.4 m - with the fine octaves' difference the drawn ground may also lie lower)
inline float encode_lift(float m) { return -(1.0f + std::round((std::clamp(m, -0.4f, 0.4f) + 0.4f) * 100.0f)); }
inline float decode_lift(float w) { return w < -0.5f ? (-w - 1.0f) * 0.01f - 0.4f : 0.0f; }

// How exposed a tree's roots are, 0 (only the backs of the big ones show) .. 1 (as grown: arching
// over the ground). `slope` = |ground gradient| round the tree, `above_water` = metres over the sea,
// `lawn` = 0..1 the lawn's mask, `hash` = the tree's own number 0..1. veg_roots.glsl vr_exposure.
inline float root_exposure(float slope, float above_water, float lawn, float hash) {
    float e = 0.30f + 0.40f * hash + 1.30f * std::min(slope, 0.6f);
    e += 0.35f * (1.0f - smooth01(0.5f, 4.0f, above_water));     // a bank: the water washed the soil away
    e -= 0.25f * std::clamp(lawn, 0.0f, 1.0f);                     // a lawn: mown over, only the backs
    return std::clamp(e, 0.0f, 1.0f);
}
// The vertical change veg.vert makes to a root vertex (metres): the ground's drop from the trunk fully,
// its rise x w, less (1 - exposure) x kBuryM x scale.
// `y`: the vertex's height over the foot as it was grown (2026-12-23: "the bottom part that goes in the ground is not always
// aligned with the trunk" - on a slope the whole foot slid down the trunk and stood off it as a ledge): what lies on the
// trunk's own wall stays with the trunk, only the foot's lower part and the roots follow the ground.
inline float foot_hold(float w, float y) { return (1.0f - w) * smooth01(0.10f, 0.80f, y); }
inline float ground_offset(float w, float ground_here, float ground_trunk, float exposure, float scale, float y = 0.0f) {
    // (the clamp: a root reaches 6 m x the tree's scale; beyond kMaxDy the height source is taken to be wrong - an edge
    //  of the bake, a wall. It was 3 m in the shader only: on steep ground the low side's far roots hung in the air)
    const float dy = std::clamp(ground_here - ground_trunk, -kMaxDy, kMaxDy);
    // (round 3: near the trunk on the high side the roots go DOWN into the slope by 0.6 of its rise - the slope buries
    //  the buttresses there; at w = 0 they stood at the trunk's level and rose out of a steep slope as blocks)
    return (std::min(dy, 0.0f) + std::max(dy, 0.0f) * (w - 0.6f * (1.0f - w)) - (1.0f - exposure) * kBuryM * scale) * (1.0f - foot_hold(w, y));
}

// The trunk's first rings, as the tree's mesh draws them (metres, mesh space).
struct TrunkRing { glm::vec3 c; glm::quat q; float r; };

struct Params {
    uint32_t seed = 0;
    int   kind = 1;          // eztree.h TreeHabit::kind: 1 oak, 2 birch, 3 spruce, 4 pine, else a generic small foot
    float amount = 1.0f;     // EzTreeOptions::roots: 0 none, 1 well rooted, up to 1.5 old giants
    float age = 0.5f;
    std::vector<TrunkRing> trunk;   // at least two rings, from the ground up
    int   trunk_segs = 8;           // sides of the trunk's tube
};

// One root: its centre line, densely sampled (a few cm apart), with the cross-section's half axes.
struct RootSample {
    glm::vec3 c;             // centre
    float rx, ry;            // half width (across, level) and half height
    float roll;              // the cross-section's turn about the root's line (radians)
    float s;                 // arc length from the root's start (m)
};
struct Root {
    std::vector<RootSample> pts;
    int   level = 0;         // 0 a main (buttress) root, 1 a side root, 2 a side root's side root
    float prio = 0.0f;       // detail priority (already compressed as eztree.cpp sp())
    float phase = 0.0f;      // its own number for the bark lumps
    float heading = 0.0f;    // main roots: the direction it leaves the trunk (radians, atan2(z, x))
    float hs = 0.0f;         // main roots: the buttress's height at the trunk's wall (m) - the flare's lobe over it
    float lam = 0.1f;        // main roots: how fast that buttress comes down along it (m, e-folding)
};
struct System {
    std::vector<Root> roots;
    float R0 = 0.3f;         // trunk radius at the ground
    float flare_h = 0.5f;    // the flare's top (m above the ground)
    float flare_k = 1.0f;    // its general swell
};

// The skeleton: a pure function of the parameters (the same for every detail level).
System grow(const Params& p);
// Appends the flare and the roots for one detail level (eztree.h max_detail) to `m`. The root
// triangles that are not traced (traced_reach) are put at the front of the mesh's opaque part and
// m.rt_index_start is moved past them. Triangles added: returned.
size_t emit(game::LevelMesh& m, const System& sys, const Params& p, float max_detail, bool coarse = false);

}  // namespace vibe::roots
