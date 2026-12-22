#pragma once

// The three authored meshes of a formation share an instance and a collision
// mesh. Only the raster passes need both meshes during a change.
#include <algorithm>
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
