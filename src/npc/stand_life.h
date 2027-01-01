#pragma once
// HOW PEOPLE STAND, TALK AND LISTEN (2026-12-24; the owner: "improve animations of npcs. make them more lively, more realistic").
// Before: whoever waited changed between four or five stances every 13 s, everybody the same ones, and in a group each picked
// "talk" or "listen" for himself - three spoke at once, or nobody. Now
//   - somebody who waits has a few ways of standing of his own (his favourites), each held for 12 - 24 s, no two the same in a
//     row, now and then a stretch of the neck; a uniform keeps to the tidy ones;
//   - a group has ONE speaker at a time. The turn is 6 - 11 s and goes to another; the others turn their heads to him, listen
//     each in a way of his own, and some turns end in a laugh.
// All of it follows from the people's numbers and a clock: nothing is remembered. The clips: assets/character/live_motion.qanim
// (tools/anim/kimodo_live.txt). Used by vk_engine/npc_world.cpp. Tests: tests/test_stand_life.cpp.
#include <cmath>
#include <cstdint>

namespace vibe::npc::standlife {

inline uint32_t mix(uint32_t a, uint32_t b) {
    uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u;
    h ^= h >> 15; h *= 3266489917u; h ^= h >> 13; h *= 668265263u; h ^= h >> 16;
    return h;
}
inline float chance(uint32_t a, uint32_t b) { return float(mix(a, b) & 0xFFFFFFu) / 16777216.0f; }

constexpr int kWaits = 8, kTalks = 6, kListens = 2;
constexpr const char* kWait[kWaits] = { "kimodo_live_wait_a", "kimodo_live_wait_b", "kimodo_live_wait_c", "kimodo_live_wait_d",
                                        "kimodo_live_wait_e", "kimodo_live_wait_f", "kimodo_live_wait_g", "kimodo_live_wait_h" };
constexpr const char* kTalk[kTalks] = { "kimodo_live_talk_a", "kimodo_live_talk_b", "kimodo_live_talk_c", "kimodo_live_talk_d", "kimodo_live_talk_e", "kimodo_live_talk_f" };
constexpr const char* kListen[kListens] = { "kimodo_live_listen_a", "kimodo_live_listen_c" };      // (not listen_b: a hand held beside the head that touches nothing)
constexpr const char* kLaugh = "kimodo_live_listen_laugh";
constexpr const char* kNeck = "kimodo_live_habit_neck";
constexpr float kLaughFor = 7.8f, kNeckFor = 6.8f;      // seconds (played once, from the start)

struct Stand {
    const char* clip = nullptr;      // none: the plain stand (the animator's own)
    float at = -1.0f;                // seconds into it, for what is done once; -1: a loop on its own clock
};

// Somebody who waits. `tidy`: a uniform - straight, the hands behind or before him.
inline Stand waiting(uint32_t who, double clock, bool tidy) {
    const double period = 12.0 + 12.0 * double(chance(who, 501u));
    const double x = clock / period + double(chance(who, 502u));
    const uint32_t slot = uint32_t(int64_t(std::floor(x)));
    const float t = float((x - std::floor(x)) * period);
    if (tidy) {
        static constexpr int kTidy[4] = { 3, 4, 3, 0 };
        return { kWait[kTidy[(slot + who) & 3u]] };
    }
    // (four favourites of the eight: a start and an odd stride are never the same clip twice within them)
    const uint32_t first = mix(who, 503u) % uint32_t(kWaits), stride = 1u + 2u * (mix(who, 504u) % 4u);
    const uint32_t turn = (slot + (chance(who, slot >> 2) < 0.5f ? 0u : 2u)) % 4u;
    if (turn == 3u && chance(who, slot ^ 0x3333u) < 0.5f) return t < kNeckFor ? Stand{ kNeck, t } : Stand{};
    return { kWait[(first + turn * stride) % uint32_t(kWaits)] };
}

// A group's talk at `clock`: whose turn it is, and what each does. `group`: any number the members share (the lowest id).
struct Turn { uint32_t n = 0; float t = 0.0f; };
inline Turn turn_of(uint32_t group, double clock) {
    const double period = 6.0 + 5.0 * double(chance(group, 601u)), x = clock / period + double(chance(group, 602u));
    return { uint32_t(int64_t(std::floor(x))), float((x - std::floor(x)) * period) };
}
// Who speaks: the member with the highest bid (each works it out for himself, from the same numbers).
inline float bid(uint32_t who, uint32_t turn) { return chance(who, turn * 7u + 11u); }
inline bool laughs(uint32_t group, uint32_t turn) { return chance(group, turn ^ 0x1A06u) < 0.16f; }
inline Stand speaking(uint32_t who, uint32_t turn) { return { kTalk[mix(who, turn + 77u) % uint32_t(kTalks)] }; }
inline Stand listening(uint32_t who, uint32_t group, const Turn& now) {
    // (a laugh starts with the turn: at what was just said, each a moment of his own after it)
    const float late = 0.1f + 0.7f * chance(who, now.n);
    if (laughs(group, now.n) && now.t > late && now.t < late + kLaughFor && chance(who, now.n ^ 0x77u) < 0.8f) return { kLaugh, now.t - late };
    // (one way of listening for some three turns, not all changing at once)
    const uint32_t spell = (now.n + (who & 3u)) / 3u;
    if (chance(who, spell + 900u) < 0.2f) return {};      // (plainly)
    return { kListen[mix(who, spell) % uint32_t(kListens)] };
}
}  // namespace vibe::npc::standlife
