#pragma once

#include <cstddef>
#include <cstdint>

namespace vibe::garden {

// Home planters discovered after the initial placement keep stable indices up
// to the next full replant. All of these slots could be the same archetype.
// Distant gardens share the woods' cell pool and have their own draw quota.
struct LateSlots {
    static constexpr uint32_t capacity = 2048;
    static constexpr uint32_t cell_quota = 512;
    uint32_t first = UINT32_MAX;
    uint32_t used = 0;

    bool ready() const { return first != UINT32_MAX; }
    void reset(uint32_t begin) { first = begin; used = 0; }

    // Claim a whole planter or leave it to the full rebuild. Never write into
    // the neighbouring woods pool, even if a single bed exceeds the reserve.
    uint32_t claim(std::size_t count) {
        if (!ready() || count > capacity - used) return UINT32_MAX;
        const uint32_t index = first + used;
        used += uint32_t(count);
        return index;
    }
};

} // namespace vibe::garden
