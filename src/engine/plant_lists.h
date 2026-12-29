#pragma once
// The small plants' packed lists: how much room each (species, level) list gets in the packed instance list
// (vk_engine/nature/plant_gpu.cpp, shaders/plant_lists.glsl; docs/systems/performance.md "The plants' packed list").
//
// A list's WORST CASE is every plant of its species plus the room of the GPU-placed kinds that write into it - a plant
// is in one level only, but any level could in principle take all of them, so the old buffer gave every level the worst
// case (about 100 MB). Measured, the lists hold a few per cent of that. So a list starts with room for what it is
// likely to hold, and the cull shaders count what does not fit; the CPU reads the count back and grows the lists (logged;
// 2026-12-29: before they are full where it can be seen coming, and without a wait for the frames in flight - that was a
// frame of 13 ms). Never beyond the worst case, so nothing that fitted before is dropped for long.
#include <algorithm>
#include <cstdint>

namespace vibe::plant_lists {

constexpr uint32_t kGranule = 1024;      // rooms are whole granules (32 KB of records)
// The share of its worst case each level's lists start with (level 0 near, 1, 2 far; the stone carpet's distant
// lists count as level 2) - from the lists' peaks over the test views (docs/systems/performance.md).
constexpr float kStartShare[3] = { 0.10f, 0.10f, 0.10f };

inline uint32_t round_up(uint32_t n) { return (n + kGranule - 1) / kGranule * kGranule; }

// The room a list starts with: `share` of its worst case (by level: the near level holds the fewest), at least
// one granule, never more than the worst case.
inline uint32_t start_room(uint32_t worst, float share) {
    if (worst == 0) return 0;
    const double want = double(worst) * double(std::clamp(share, 0.0f, 1.0f));
    return std::min(worst, std::max(kGranule, round_up(uint32_t(std::min(want, 4.0e9)))));
}

// After a frame in which `missed` records did not fit a list of room `room`: its new room - what it needed and a
// quarter more, and at least half as much again (a list that grows grows in few steps), up to the worst case.
inline uint32_t grown_room(uint32_t room, uint32_t missed, uint32_t worst) {
    if (missed == 0 || room >= worst) return room;
    const uint64_t need = (uint64_t(room) + missed) * 5 / 4;
    const uint64_t step = uint64_t(room) * 3 / 2;
    const uint64_t r = std::max(need, step);
    return std::min(worst, round_up(uint32_t(std::min<uint64_t>(r, 0xFFFF0000ull))));
}

// The room after a frame in which a list held `held` records and `missed` did not fit: grown as above if some did not, and
// already when it is over 7/8 full - the next few steps of the eye would have dropped plants until the count came back.
inline uint32_t next_room(uint32_t room, uint32_t held, uint32_t missed, uint32_t worst) {
    if (missed == 0 && uint64_t(held) * 8 > uint64_t(room) * 7) missed = 1;
    return grown_room(room, missed, worst);
}

} // namespace vibe::plant_lists
