#pragma once
// HOW PEOPLE SIT, TALK AND LISTEN ON A CHAIR (2026-12-24). Before: a seated person held one pose with a stretch, a raised hand or a laugh laid
// over it every 16 s, each on his own clock; at a table everybody "talked" at once and to nobody. Now, as on one's feet (stand_life.h):
//   - the legs have a way of their own for half a minute or more: flat, one knee over the other, an ankle on the knee;
//   - who sits by himself rests: leaning back, the hands in the lap, the arms crossed;
//   - two who chat (face_life.h chat: the same turns their faces follow) have one speaker; the other listens in a way of his own, and a
//     laugh is shared;
//   - with a table before him nobody crosses his legs - there is a table top - and a uniform keeps both feet on the floor.
// Two clips at once: `legs` is the whole seated body, `over` lies on it from the spine up. Those who talk have the upper body of the standing
// takes (live_motion.qanim), the hands before the belly: over the lap. All of it follows from the people's numbers and a clock.
// The seated clips: assets/character/seat_motion.qanim (tools/anim/kimodo_seated.txt).
// Used by vk_engine/npc_world.cpp. Tests: tests/test_seat_life.cpp.
#include <cmath>
#include <cstdint>

#include "npc/face_life.h"
#include "npc/stand_life.h"

namespace vibe::npc::seatlife {

using standlife::chance;
using standlife::mix;

constexpr const char* kFlat = "kimodo_seat_back";
constexpr const char* kCrossed[2] = { "kimodo_seat_cross", "kimodo_seat_ankle" };
constexpr const char* kRest[3] = { "kimodo_seat_back", "kimodo_seat_lap", "kimodo_seat_arms" };
constexpr const char* kListen[3] = { "kimodo_live_listen_a", "kimodo_seat_lap", "kimodo_seat_lap" };      // (not listen_b: a hand held beside the head that touches nothing; not listen_c: a hand on the hip)
constexpr float kLetGo = 0.6f;      // seconds the arms have to leave what they did before a laugh begins

struct Seat {
    const char* legs = kFlat;
    const char* over = nullptr;      // none: the seated clip's own upper body
    float at = -1.0f;                // seconds into `over`, for what is done once; -1: a loop on its own clock
};

inline uint32_t slot_of(uint32_t who, double clock, double period, uint32_t salt) { return uint32_t(int64_t(std::floor(clock / period + double(chance(who, salt))))); }

// What he does now. `c.on` false: nobody to talk to. `table`: there is a top over his knees, or a row of seats before them. `tidy`: a uniform.
inline Seat sitting(uint32_t who, double clock, const facelife::Chat& c, bool table, bool tidy) {
    Seat s;
    if (!table && !tidy) {
        const uint32_t n = slot_of(who, clock, 34.0 + 30.0 * double(chance(who, 811u)), 812u);
        if (chance(who, n ^ 0x813u) < 0.55f) s.legs = kCrossed[chance(who, 814u) < 0.5f ? 0 : 1];      // (each has one way of crossing them)
    }
    if (!c.on) {
        // (round the three: never the same twice in a row)
        s.over = kRest[(mix(who, 817u) % 3u + slot_of(who, clock, 16.0 + 16.0 * double(chance(who, 815u)), 816u) % 3u) % 3u];
        if (s.over == s.legs) s.over = nullptr;
        return s;
    }
    // (the laugh begins with the turn - at what was just said - each a moment of his own after it; the end of the turn ends it)
    const float late = 0.1f + 0.6f * chance(who, c.n), t = c.t - late - kLetGo;
    if (c.joke && t > -kLetGo && t < standlife::kLaughFor && chance(who, c.n ^ 0x77u) < 0.75f) {
        if (t >= 0.0f) { s.over = standlife::kLaugh; s.at = t; }
    } else if (c.mine) s.over = standlife::speaking(who, c.n).clip;
    else s.over = kListen[mix(who, (c.n + (who & 3u)) / 3u) % 3u];      // (one way of listening for some three turns)
    return s;
}
}  // namespace vibe::npc::seatlife
