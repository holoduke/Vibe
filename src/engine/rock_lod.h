#pragma once

// The three authored meshes of a formation share an instance and a collision
// mesh. Only the raster passes need both meshes during a change.
#include "engine/mesh_lod.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace vibe::rock_lod {

inline float wall_reach(float span) {
    return std::clamp(.17f + .007f * span, .21f, .46f);
}

// Stream before the silhouette arrives. The cell centre can be farther
// from the eye than the nearest point of a tilted wall.
constexpr float wall_load(bool coast) { return coast ? 1280.f : 980.f; }
constexpr float wall_free(bool coast) { return wall_load(coast) + 160.f; }
inline float wall_range(float size, bool coast) {
    const float limit = wall_load(coast) - 160.f;
    // Keep infill with the face, but let small loose stones end much sooner.
    return (std::min)(size * 130.f, std::clamp(size * 94.f, coast ? 740.f : 420.f, limit));
}

// How far a cell of walls is off for who is on the way (2026-12-31; "make sure that the rocks are not popping in"): d the cell's offset
// from the eye, lead the way ahead (stream_director.h). What the path passes counts from there, plus a share of the way to it: of two
// cells the one needed sooner is made first. At 300 m/s a cell asked for by its distance alone came half a second late, 100 pixels tall.
constexpr float kLeadMost = 600.f, kLeadShare = .3f;
inline float ahead_distance(float dx, float dz, float lx, float lz) {
    const float whole = std::sqrt(lx * lx + lz * lz), l = (std::min)(whole, kLeadMost);
    if (l < 1.f) return std::sqrt(dx * dx + dz * dz);
    const float along = (dx * lx + dz * lz) / whole, side = std::abs(dx * lz - dz * lx) / whole;
    // (the least of side-and-rest plus kLeadShare x the way: where its slope is nought)
    const float x = std::clamp(along - side * kLeadShare / std::sqrt(1.f - kLeadShare * kLeadShare), 0.f, l);
    return std::sqrt((along - x) * (along - x) + side * side) + kLeadShare * x;
}

// Match mesh detail to projected size while bounding the extra work of
// narrow fields of view. Keep the authored near distances as a floor.
inline float wall_detail(float reach, float size, float pixels_per_metre_at_one) {
    return std::clamp(size * pixels_per_metre_at_one / 20000.f, reach, reach * 2.f);
}

inline float wall_hide(float distance, float limit) {
    if (limit <= 0.f) return 0.f;
    const float t = std::clamp((distance - .78f * limit) / (.22f * limit), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

// Stream before the first visible pixels. The extra ring includes pieces
// spilling past their source cell (lava fragments and groups of columns).
constexpr float outcrop_range = 300.f;
constexpr float rock_prefetch = 56.f;
inline float rock_coverage(float d, float radius, float limit, float px, float cut, float age_ms) {
    auto smooth = [](float t) {
        t = std::clamp(t, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };
    // Small fragments yield to the ground grain sooner. Never thin a
    // newly loaded solid within contact range, even after a teleport.
    const float end = (std::min)(limit, 105.f + 116.f * radius);
    const float distance = 1.f - smooth((d / end - .68f) / .32f);
    const float projected = cut > 0.f ? smooth((px - cut) / (.80f * cut)) : 1.f;
    const float arrival = 1.f - smooth((d - 22.f) / 34.f) * (1.f - smooth(age_ms / 460.f));
    return distance * projected * arrival;
}

// How much of a rock's shape the ray scene holds (2026-12-28, "make sure indeed we have no popping in"): a rock came into it whole
// at the moment it looked big enough, and its shadow stood on the ground from one frame to the next. Now the shape grows from its foot,
// inside the drawn rock, and the shadow with it. look: radius / distance; least: the look from which it is held (the budget's last one
// when there are too many); everything within 25 m is, whatever its size. Whole at the look it used to come in at.
constexpr float kTracedLook = .0125f, kTracedWhole = 1.45f, kTracedNear = 25.f, kTracedStep = 2.f;
inline float traced_share(float look, float d, float least) {
    auto smooth = [](float t) {
        t = std::clamp(t, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };
    return (std::max)(smooth((look / least - 1.f) / (kTracedWhole - 1.f)), 1.f - smooth((d - .6f * kTracedNear) / (.4f * kTracedNear)));
}

// Integrate the screen-error picker across a short approach to the eye.
// Each crossed threshold contributes one smooth step. Even if several
// thresholds coincide only the two neighbouring meshes need drawing.
struct MeshBlend {
    int fine, coarse;   // -1 is the full mesh
    float coarse_share;
};
struct MeshThresholds {
    float fraction[kMeshLods]{};

    // Invert the triangle budget in pick_mesh_lod once per shared mesh.
    // Level k becomes eligible when the previous mesh exceeds this budget.
    void prepare(uint32_t whole, const uint32_t* count, int levels) {
        for (int k = 0; k < levels; ++k) {
            const uint32_t prev = k == 0 ? whole : count[k - 1];
            fraction[k] = 0.f;
            for (int i = 1; i <= kMeshLods; ++i) {
                if (uint64_t(prev) * (1u << i) <= whole) continue;
                fraction[k] = 1.f / float(1u << i);
                break;
            }
        }
    }

    MeshBlend blend(const float* error, int levels, uint32_t whole, float diag, float scale,
                    float distance, float px_m, float half_h, float lod_px, float quality) const {
        diag *= scale;
        if (diag <= 2.f) quality *= (std::min)(1.f, float(whole) / (std::max)(diag * diag, 1.e-4f) * 2.e-5f);
        const float span = .5f * diag * px_m / (std::max)(half_h, 1.f);
        const float error_scale = scale * px_m / lod_px;
        const float d = (std::max)(.5f, distance);
        const float start = (std::max)(.5f, .84f * d);
        float level = -1.f;
        for (int k = 0; k < levels; ++k) {
            // The budget can relax the pixel error up to kMaxErrPx.
            // Both the cumulative errors and the budget distances increase.
            const float strict = error[k] * error_scale;
            const float budget = fraction[k] > 0.f ? span / (std::max)(.01f, quality * fraction[k]) : strict;
            const float edge = (std::min)(strict, (std::max)(budget, strict / kMaxErrPx));
            if (edge > d) break;
            if (edge <= start) { level += 1.f; continue; }
            const float u = (d - edge) / (d - start);
            level += u * u * (3.f - 2.f * u);
        }
        const int fine = int(level + 1.f) - 1;
        const float share = level - float(fine);
        if (share < .005f) return {fine, fine, 0.f};
        if (share > .995f) return {fine + 1, fine + 1, 0.f};
        return {fine, fine + 1, share};
    }
};

inline bool adds_face(size_t newly_covered, size_t footprint) {
    return newly_covered > 0 && newly_covered * 3 >= footprint;
}

inline int select(int current, float distance, float reach, float far_limit) {
    auto pick = [&](float close, float middle, float limit) {
        if (distance >= limit) return -1;
        return distance < close * reach ? 0 : (distance < middle * reach ? 1 : 2);
    };
    const int enter = pick(55.f, 170.f, far_limit);
    const int leave = pick(66.f, 195.f, far_limit * 1.08f);
    return current == leave ? current : enter;
}

// Avoid spending the first few hundred frames preparing tiny river stones
// while an entire cliff is still missing. A kit piece can serve many walls.
inline float priority(float size, float distance, bool missing) {
    return size / (std::max)(distance, 2.f) * (missing ? 2.f : 1.f);
}

// Keep the resident mesh until the requested one arrives. On a new slot
// borrow a coarser one if possible, never a costly close mesh at long range.
template<class Levels>
int resident(const Levels& levels, int current, int requested) {
    if (requested < 0 || levels[requested].made) return requested;
    if (current >= 0) return current;
    for (int i = requested + 1; i < int(levels.size()); ++i)
        if (levels[i].made) return i;
    return -1;
}

struct State {
    static constexpr int8_t idle = -2;   // -1 is the empty side of a fade
    uint64_t start = 0;
    int draw = -1;                       // index of the last primary draw
    int8_t level = -1, previous = idle;

    bool update(int next, uint64_t frame, uint64_t duration, bool fade) {
        bool changed = false;
        if (previous != idle) {
            if (fade && frame - start < duration) return false;
            previous = idle;
            changed = true;
        }
        if (level != next) {
            previous = fade ? level : idle;
            start = frame;
            draw = -1;
            level = int8_t(next);
            changed = true;
        }
        return changed;
    }
};

// A box can get at most this much closer before the next list refresh.
// Keep the full trace hysteresis even for pieces with a short draw range.
// The unbounded authored range also covers changes to the view settings.
constexpr float list_step = 64.f;
constexpr float trace_exit = 1.1f;
inline bool needs_update(const State& state, float distance_squared, float range, float trace) {
    if (state.level >= 0 || state.previous != State::idle) return true;
    const float bound = (std::max)(range, trace * trace_exit) + list_step + .01f;
    return distance_squared <= bound * bound;
}

}  // namespace vibe::rock_lod
