#pragma once

namespace vibe::game {
struct WeaponPickup {
    int slot = 0;
    bool range = false;
};

// Each site has its own stands. The low nibble plus bit 4 retain the original
// station save format. A second pickup of the same model supplies a magazine.
struct Inventory {
    bool starter = true;
    unsigned taken = 0;
    static constexpr unsigned guns = (1u << 2) | (1u << 3) | (1u << 4);
    static constexpr unsigned kit = guns | (1u << 1);
    static constexpr unsigned range_guns = (1u << 2) | (1u << 3);
    static constexpr unsigned box = 1u << 8;              // the pistol in the old cabin's metal box (game/strongbox.h)
    static constexpr unsigned stands = guns | (range_guns << 4) | box;
    constexpr unsigned slots() const { return starter ? kit : (taken & guns) | ((taken >> 4) & range_guns) | (taken & box ? 1u << 3 : 0u); }
    constexpr bool empty() const { return slots() == 0; }
    constexpr bool has(int w) const { return w >= 1 && w <= 4 && (slots() & (1u << w)); }
    constexpr bool available(int w, bool range = false) const {
        return w >= 2 && w <= (range ? 3 : 4) && !(taken & (1u << (w + (range ? 4 : 0))));
    }
    bool take(int w, bool range = false) {
        if (!available(w,range)) return false;
        taken |= 1u << (w + (range ? 4 : 0));
        return true;
    }
    constexpr bool box_pistol() const { return !(taken & box); }      // it still lies there
    bool take_box_pistol() { const bool there = box_pistol(); taken |= box; return there; }
};
} // namespace vibe::game
