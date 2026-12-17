#pragma once

namespace vibe::game {
// The station keeps a separate issue record for each player. Confiscation
// returns the guns to their stands. The original kit also includes the tools.
struct Inventory {
    bool starter = true;
    unsigned taken = 0;
    static constexpr unsigned guns = (1u << 2) | (1u << 3) | (1u << 4);
    static constexpr unsigned kit = guns | (1u << 1);
    constexpr unsigned slots() const { return starter ? kit : taken; }
    constexpr bool empty() const { return slots() == 0; }
    constexpr bool has(int w) const { return w >= 1 && w <= 4 && (slots() & (1u << w)); }
    constexpr bool available(int w) const { return w >= 2 && w <= 4 && !(taken & (1u << w)); }
    bool take(int w) {
        if (!available(w)) return false;
        taken |= 1u << w;
        return true;
    }
};
} // namespace vibe::game
