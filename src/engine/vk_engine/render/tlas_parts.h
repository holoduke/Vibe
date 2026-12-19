#pragma once
// CPU selection rules shared by the ray-tracing setup, frame builder and tests.
// No graphics device or engine state is needed here.
#include <glm/glm.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vibe::tlas {

// The shader uses the primitive ID for the merged brushes. Reserve the top
// 24-bit custom index so no dynamic material can be mistaken for a brush.
inline constexpr uint32_t kMergedBrushIndex = 0xFFFFFFu;
inline constexpr float kFarMaskD = 150.f;
inline constexpr float kFarMaskDiag = 2.f;
inline constexpr uint32_t kRtMaskGiRefl = 0x04u | 0x08u | 0x10u;

constexpr uint32_t part_room(uint32_t capacity, uint32_t occupied) {
    constexpr uint32_t reserve = 256;  // objects, effects and characters follow
    const uint32_t remaining = capacity > occupied ? capacity - occupied : 0;
    return remaining > reserve ? remaining - reserve : 0;
}

// Small distant objects still cast shadows. Measure to the closest point
// of their bounds, so a long part cannot disappear at its near end.
struct FarMask {
    glm::vec3 eye;
    bool enabled;

    uint32_t operator()(uint32_t mask, glm::vec3 lo, glm::vec3 hi, uint32_t& masked) const {
        if (!enabled || glm::length(hi - lo) >= kFarMaskDiag) return mask;
        const glm::vec3 d = glm::clamp(eye, lo, hi) - eye;
        if (glm::dot(d, d) <= kFarMaskD * kFarMaskD) return mask;
        ++masked;
        return mask & ~kRtMaskGiRefl;
    }
};

// Rank only on overflow. Restoring source order means an unchanged set of
// references can refit the existing tree even when their apparent sizes change.
class PartSelection {
    struct Rank { float size; size_t index; };
    std::vector<Rank> ranks_;

public:
    template<class Part>
    void limit(std::vector<const Part*>& parts, size_t room, glm::vec3 eye) {
        if (parts.size() <= room) return;
        if (!room) { parts.clear(); return; }

        ranks_.clear();
        ranks_.reserve(parts.size());
        for (size_t i = 0; i < parts.size(); ++i) {
            const auto& g = *parts[i];
            const float radius = .5f * glm::length(g.bmax - g.bmin);
            const float distance = (std::max)(glm::distance(eye, glm::clamp(eye, g.bmin, g.bmax)), 1.f);
            ranks_.push_back({radius / distance, i});
        }
        const auto cut = ranks_.begin() + std::ptrdiff_t(room);
        std::nth_element(ranks_.begin(), cut, ranks_.end(),
                         [](Rank a, Rank b) { return a.size > b.size; });
        std::sort(ranks_.begin(), cut, [](Rank a, Rank b) { return a.index < b.index; });
        // At position i, the ith surviving source index is always >= i.
        for (size_t i = 0; i < room; ++i) parts[i] = parts[ranks_[i].index];
        parts.resize(room);
    }
};

} // namespace vibe::tlas
