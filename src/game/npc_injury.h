#pragma once

namespace vibe::game {
// Per world slot. Recovery runs on simulation time, including in vehicles.
struct NpcInjury {
    float quiet = 0;
    int hits = 0;
    unsigned identity = 0;

    void tick(float dt) {
        if (hits && (quiet -= dt) <= 0) *this = {};
    }

    bool fatal(unsigned who, bool uniformed) {
        if (identity != who) *this = {};
        identity = who;
        quiet = 18.0f;
        return ++hits >= (uniformed ? 4 : 3);
    }
};
}
