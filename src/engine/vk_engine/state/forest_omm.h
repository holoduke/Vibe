#pragma once
#include <cstdint>
#include <vector>

namespace vibe::forest_omm {
// Latched at device creation. Changing the menu must never change a live BLAS.
inline bool enabled = false;
inline bool hardware = false;
inline bool built = false;
inline bool adaptive_ground = false;
inline bool clusters = false;
inline constexpr uint32_t level = 7;
// Indexed by tree model. Only point to triangles actually used by that
// model's last ray detail level. A missing bake keeps the instance tint.
inline std::vector<int> surface_first;
inline uint64_t surface_address = 0;

// The usual per-draw fade words, then one motion word per placement,
// including streamed slots. Clustered rocks never read the tail.
inline uint64_t draw_bytes(uint32_t slots, uint32_t placements) {
    return sizeof(uint32_t) * (uint64_t(slots) + (enabled ? placements : 0u));
}

void prepare(const std::vector<unsigned char>& atlas, int width, int height);
} // namespace vibe::forest_omm
