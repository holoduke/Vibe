#pragma once
#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace vibe::vegrt {

// Keep a wider disc than the ray scene. Any 650 m pick within 96 m of
// the centre is a subset, with a metre of slack for float roundoff.
// Retain source order so distance ties and the capped selection are stable.
class Candidates {
    struct Point { float x, z; uint32_t index; };
    static constexpr float travel = 96.f;
    float x_ = 0, z_ = 0;
    uint32_t count_ = 0;
    bool valid_ = false;
    std::vector<Point> nearby_;
public:
    static constexpr float radius = 650.f;
    bool covers(float x, float z) const {
        constexpr float outer = radius + travel + 1.f;
        const float dx = x - x_, dz = z - z_;
        return !valid_ || dx * dx + dz * dz <= outer * outer;
    }

    // A caller changing the source must invalidate on edits inside the
    // disc (including both ends of a move), or on any bulk replacement.
    template<class Position>
    bool collect(float x, float z, uint32_t count, bool invalidate, Position position,
                 std::vector<std::pair<float, uint32_t>>& out) {
        const float dx = x - x_, dz = z - z_;
        const bool rebuild = invalidate || !valid_ || count != count_ || dx * dx + dz * dz > travel * travel;
        out.clear();
        auto consider = [&](Point p) {
            const float a = p.x - x, b = p.z - z;
            const float d2 = a * a + b * b;
            if (d2 < radius * radius) out.emplace_back(d2, p.index);
        };
        if (rebuild) {
            nearby_.clear();
            x_ = x;
            z_ = z;
            count_ = count;
            valid_ = true;
            for (uint32_t i = 0; i < count; ++i) {
                const auto& p = position(i);
                if (p.w <= 0.f || !covers(p.x, p.z)) continue;
                nearby_.push_back({p.x, p.z, i});
                consider(nearby_.back());
            }
        } else {
            for (const Point& p : nearby_) consider(p);
        }
        return rebuild;
    }
};

// A stream tick may change a level without touching any instance bytes.
struct StreamWrites {
    uint32_t first = UINT32_MAX, end = 0;
    bool affects_pick = false;
    void record(uint32_t slot, const Candidates& cache, float x, float z) {
        first = std::min(first, slot);
        end = std::max(end, slot + 1);
        affects_pick = affects_pick || cache.covers(x, z);
    }
};
}
