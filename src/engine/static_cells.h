#pragma once
// STATIC WORLD COLLIDERS, STREAMED BY CELL - the arithmetic (physics_world.cpp has the Jolt side;
// docs/ARCHITECTURE.md "Static colliders by cell"). No Jolt here, so the tests can reach it.
//
// The world's solid boxes (the castle, buildings, bridges' decks and parapets, rails, trunks, a
// site's houses) are kept in square cells of `cell` metres. A cell is a physics body (ONE body,
// one compound shape of all its boxes) only while something needs it: the player (bolts are aimed
// 400 m), and every body that moves - a crate, a bolt, a ragdoll, the driven car. A place asks for
// the cells within `want` metres of it (built on a worker), the ones within `urgent` metres must
// be there before the next step (built at once if the worker has not delivered), and a cell is
// let go only beyond `want + hysteresis` of every place (so a body on a cell's edge does not
// make it come and go).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <unordered_map>

namespace vibe::static_cells {

// (VIBE_STATIC_BODIES_OLD, the way before 2026-12-01 - a body per box - was taken out 2026-12-05: it had lost the bridges' decks.)

inline int cell_of(float v, float cell) { return int(std::floor(v / cell)); }

inline int64_t key_of(int cx, int cz) { return (int64_t(cx) << 32) | int64_t(uint32_t(cz)); }
inline int key_x(int64_t k) { return int(k >> 32); }
inline int key_z(int64_t k) { return int(int32_t(uint32_t(k & 0xffffffffu))); }

// The distance in the ground plane from (px, pz) to cell (cx, cz)'s square (0 inside it).
inline float dist_to_cell(float px, float pz, int cx, int cz, float cell) {
    const float x0 = float(cx) * cell, z0 = float(cz) * cell;
    const float dx = px < x0 ? x0 - px : (px > x0 + cell ? px - (x0 + cell) : 0.0f);
    const float dz = pz < z0 ? z0 - pz : (pz > z0 + cell ? pz - (z0 + cell) : 0.0f);
    return std::sqrt(dx * dx + dz * dz);
}

struct Centre {
    float x = 0.0f, z = 0.0f, want = 0.0f, urgent = 0.0f;
    bool operator==(const Centre& c) const {
        return x == c.x && z == c.z && want == c.want && urgent == c.urgent;
    }
};

// If both circles fit, the outer request already covers every cell
// the inner body can promote. The keep radii have the same padding.
// This also holds for a body moving across a cell seam or at altitude.
inline bool covers(const Centre& outer, const Centre& body) {
    const float slack = std::min(outer.urgent - body.urgent, outer.want - body.want);
    const float x = outer.x - body.x, z = outer.z - body.z;
    return slack > 0.f && x*x + z*z < slack*slack;
}

enum Need : uint8_t { kNone = 0, kKeep = 1, kWant = 2, kUrgent = 3 };
struct CellNeed { uint8_t need = kNone, previous = kNone; float dist = 1e30f; };

// Only installed cells participate in eviction. A sleeping vehicle
// waking briefly should not churn the surrounding collision bodies.
class Residents {
    static constexpr double never = std::numeric_limits<double>::max();
    std::unordered_map<int64_t, double> release_;
    double next_ = never;
public:
    void installed(int64_t key) { release_[key] = never; }
    void removed(int64_t key) { release_.erase(key); }
    bool due(double now) const { return now >= next_; }

    // Called after a change of demand or at the next expiration. Start
    // the grace period when a cell leaves the outermost keep radius.
    template<class Release>
    void update(double now, const std::unordered_map<int64_t,CellNeed>& needs, Release release, bool at_capacity = false) {
        next_ = never;
        for (auto it = release_.begin(); it != release_.end();) {
            double& deadline = it->second;
            if (needs.count(it->first)) deadline = never;
            else if (at_capacity || now >= deadline) {
                release(it->first);
                it = release_.erase(it);
                continue;
            } else if (deadline == never) deadline = now + 10.;
            if (deadline < next_) next_ = deadline;
            ++it;
        }
    }
};

// What a body moving at `speed` m/s asks for: the cells it can reach in about a second (built on
// the worker), and the ones it can reach in a tenth (needed now).
// Capped: a body moved by hand (a kinematic car put somewhere new, a teleport) can report a speed of
// kilometres a second for one step - uncapped, that one body asked for every cell of the world and
// the call took 90 ms (found 2026-12-01 at the stone bridge).
inline void body_radii(float speed, float& want, float& urgent) {
    if (!(speed >= 0.0f)) speed = 0.0f;
    if (speed > 400.0f) speed = 400.0f;
    want = 24.0f + speed * 1.0f;
    urgent = 6.0f + speed * 0.1f;
}

// Every cell within want + hysteresis of a centre, with the strongest need any centre gives it
// and its distance to the nearest (the worker builds the nearest first).
// Reuse the map nodes across steps. Changing only a distance doesn't
// require revisiting either catalogue. Crossing any radius does.
inline bool needs(const Centre* c, size_t n, float cell, float hysteresis, std::unordered_map<int64_t, CellNeed>& out) {
    for (auto& [key, o] : out) {
        o.previous = o.need;
        o.need = kNone;
        o.dist = 1e30f;
    }
    for (size_t i = 0; i < n; ++i) {
        const Centre& C = c[i];
        const float reach = C.want + hysteresis;
        const int x0 = cell_of(C.x - reach, cell), x1 = cell_of(C.x + reach, cell);
        const int z0 = cell_of(C.z - reach, cell), z1 = cell_of(C.z + reach, cell);
        for (int cz = z0; cz <= z1; ++cz)
            for (int cx = x0; cx <= x1; ++cx) {
                const float d = dist_to_cell(C.x, C.z, cx, cz, cell);
                if (d > reach) continue;
                const uint8_t nd = d <= C.urgent ? kUrgent : d <= C.want ? kWant : kKeep;
                CellNeed& o = out[key_of(cx, cz)];
                if (nd > o.need) o.need = nd;
                if (d < o.dist) o.dist = d;
            }
    }
    bool changed = false;
    for (auto it = out.begin(); it != out.end();) {
        if (it->second.previous != it->second.need) changed = true;
        if (it->second.need == kNone) it = out.erase(it);
        else ++it;
    }
    return changed;
}

} // namespace vibe::static_cells
