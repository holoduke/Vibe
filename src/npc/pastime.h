#pragma once
// WHAT PEOPLE DO WHILE THEY STAND ABOUT (2026-12-23; the owner: "more animations of people performing an activity: smoking,
// jogging, searching for something (rare), and many more"). Somebody who waits, rests on a walk or looks out over the water does
// something of his own now and then: smokes, telephones, takes a picture, ties a shoe, pats his pockets for his keys. What and
// when follows from who he is and the world's clock alone - nothing is remembered and nothing costs a step. On the wire it is
// the time of an act that is not there (View::act None, act_t: kCode a kind), so every machine shows the same.
// The clips: assets/character/life_motion.qanim. The renderer: vk_engine/people/pastime_play.h. Tests: tests/test_pastime.cpp.
#include <cmath>
#include <cstdint>

namespace vibe::npc::pastime {
enum Kind : uint8_t { None, SmokeA, SmokeB, SmokeOut, Phone, Photo, Pockets, SearchGround, SearchSquat, TieShoe, ColdHands, JogRest, Thigh, Calf, kKinds };
constexpr float kCode = 0.5f;                   // (a twentieth of a second is the wire's step: far from it)
// Seconds a kind takes; the loops go on for as long as the turn lasts
constexpr float kTakes[kKinds] = { 0, 34.0f, 34.0f, 2.5f, 27.0f, 7.0f, 8.0f, 9.0f, 9.0f, 8.0f, 16.0f, 8.0f, 7.0f, 7.0f };
constexpr float kTurn = 42.0f;                  // a turn: one thing at most in each
constexpr bool smoking(int k) { return k == SmokeA || k == SmokeB; }
constexpr float code(Kind k) { return kCode * float(k); }
inline Kind of(float act_t) {
    const int k = int(std::lround(act_t / kCode));
    return k > None && k < kKinds && std::abs(act_t - code(Kind(k))) < 0.06f ? Kind(k) : None;
}
inline float chance(uint32_t a, uint32_t b) {
    uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u;
    h ^= h >> 15; h *= 3266489917u; h ^= h >> 13; h *= 668265263u; h ^= h >> 16;
    return float(h & 0xFFFFFFu) / 16777216.0f;
}
constexpr float kSmokers = 0.22f;               // the share of people who smoke
inline bool smoker(uint32_t who) { return chance(who, 9001u) < kSmokers; }

struct Where {
    bool open_air = false;      // under the sky, nobody's floor: only there does he smoke
    bool jogger = false;        // resting on his round
    bool roams = false;         // on a walk of his own (a hiker): he may have lost something out here
    bool cold = false;          // night, or snow about
    bool light = true;          // daylight: pictures
};
// `rest`: how long he has been standing (his first seconds are for coming to a stand), who: his number, clock: the world's
inline Kind now(uint32_t who, double clock, const Where& w) {
    const double at = clock / double(kTurn) + double(chance(who, 77u));
    const uint32_t turn = uint32_t(int64_t(std::floor(at)));
    const float t = float(at - std::floor(at)) * kTurn;
    float r = chance(who, turn);
    auto takes = [&](Kind k) { return t < kTakes[k] ? k : None; };
    if (w.jogger) return r < 0.40f ? takes(JogRest) : r < 0.62f ? takes(Thigh) : r < 0.84f ? takes(Calf) : takes(TieShoe);
    if (w.open_air && smoker(who)) {
        if (r < 0.55f) {        // (the cigarette, then his heel on it)
            const Kind k = chance(who, turn ^ 0x5A5Au) < 0.5f ? SmokeA : SmokeB;
            return t < kTakes[k] ? k : t < kTakes[k] + kTakes[SmokeOut] ? SmokeOut : None;
        }
        r = (r - 0.55f) / 0.45f;
    }
    const float phone = 0.10f, photo = w.open_air && w.light ? 0.07f : 0.0f, shoe = 0.035f, keys = 0.02f;
    const float cold = w.cold && w.open_air ? 0.16f : 0.0f, lost = w.roams ? 0.05f : 0.0f;
    if ((r -= phone) < 0.0f) return takes(Phone);
    if ((r -= photo) < 0.0f) return takes(Photo);
    if ((r -= shoe) < 0.0f) return takes(TieShoe);
    if ((r -= keys) < 0.0f) return takes(Pockets);
    if ((r -= cold) < 0.0f) return takes(ColdHands);
    if ((r -= lost) < 0.0f) return t < kTakes[SearchGround] ? SearchGround : t < kTakes[SearchGround] + kTakes[SearchSquat] ? SearchSquat : None;
    return None;
}
// How a jogger goes: metres a second, steady
constexpr float jog_pace(uint32_t look) { return 2.45f + 0.12f * float(look & 7u); }
}  // namespace vibe::npc::pastime
