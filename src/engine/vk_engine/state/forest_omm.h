#pragma once
#include <cstdint>
#include <vector>

namespace vibe::forest_omm {
// Latched at device creation. Changing the menu must never change a live BLAS.
inline bool enabled = false;
inline int requested_options = 0;
inline bool launch_override = false;
inline bool hardware = false;
inline bool built = false;
inline bool adaptive_ground = false;
inline bool clusters = false;
inline constexpr uint32_t level = 7;
// Indexed by tree model. Only point to triangles actually used by that
// model's last ray detail level. A missing bake keeps the instance tint.
inline std::vector<int> surface_first;
inline uint64_t surface_address = 0;
inline uint64_t grove_address = 0;

// Two placement words (gust and bone slot) after the fade array, then
// one owner and eight two-clock bone signals per persistent GPU slot.
inline constexpr uint32_t pose_slots=4096;
inline constexpr uint32_t free_words=pose_slots/32;
static_assert(pose_slots%128==0);
inline bool poses=false, reset_poses=true;
inline uint64_t draw_bytes(uint32_t slots, uint32_t placements) {
    const uint64_t motion=enabled ? placements : 0ull;
    const uint64_t bones=poses ? placements + free_words + 9ull*pose_slots : 0ull;
    return sizeof(uint32_t) * (slots + motion + bones);
}

void prepare(const std::vector<unsigned char>& atlas, int width, int height);
} // namespace vibe::forest_omm
