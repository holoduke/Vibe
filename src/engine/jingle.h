#pragma once
// THE SIGNATURE TUNE (2026-12-13; the owner: "a characteristic short tune of music which we hear when we start the
// game. and when we are busted. and when starting again." - and: "pick one song randomly").
//
// A SET is one theme in three versions, files `assets/sounds/jingle/set_<n>/start.ogg`, `busted.ogg`, `again.ogg`
// (n from 1, no gaps; `tools/sound/make_jingle.sh` makes a set from one start tune - busted and again are cut from the
// same audio). One set is drawn by the clock when the game starts and kept for the session:
//   start   once, when the window and the loading screen come up (jingle::begin) - never again in that session;
//   busted  at the arrest's caption (jingle::busted); the rest of the mix sinks 6 dB under it (jingle::world_duck);
//   again   when the player has control back after an arrest, and after a death or a restart (jingle::again).
// Only in a player's start: a scripted run (--frames, --screenshot, --autodemo: main.cpp's "not Window::player_launch"),
// a run with any VIBE_TEST_* variable set (pictures, story captures) and VIBE_NO_JINGLE=1 play nothing.
// The rules are here (no sound engine: tests/test_jingle.cpp); what plays them is jingle.cpp.
#include <cstdint>
#include <filesystem>
#include <string>

namespace vibe {
class AudioEngine;
}

namespace vibe::jingle {

enum class Kind { Start = 0, Busted = 1, Again = 2 };
constexpr int   kMaxSets   = 8;
constexpr float kLevel     = 0.80f;      // a jingle's level in the mix (the story's score plays at 0.75)
constexpr float kDuck      = 0.5f;       // the rest of the mix under "busted": -6 dB
constexpr float kDuckInS   = 0.15f;      // ... reached in
constexpr float kDuckOutS  = 0.60f;      // ... and let go over
constexpr float kBustedS   = 4.2f;       // how long "busted" is ducked for (the file's length)
constexpr float kAgainGapS = 6.0f;       // two "again"s closer than this are one (a death that is also a restart)

inline const char* file_name(Kind k) { return k == Kind::Start ? "start.ogg" : k == Kind::Busted ? "busted.ogg" : "again.ogg"; }
inline std::string path(int set, Kind k, const std::string& root = "assets/sounds/jingle") {
    return root + "/set_" + std::to_string(set + 1) + "/" + file_name(k);
}

// Is one of the environment's variables a test hook (VIBE_TEST_...)? `env`: "NAME=value" strings, ended by a null.
inline bool test_env(const char* const* env) {
    for (; env && *env; ++env) if (std::string(*env).rfind("VIBE_" "TEST_", 0) == 0) return true;
    return false;
}
// Does this start play jingles at all? `player`: nobody scripted the run (no --frames / --screenshot / --autodemo);
// `test`: test_env(); `off`: VIBE_NO_JINGLE.
inline bool enabled(bool player, bool test, bool off) { return player && !test && !off; }

// Which set (0-based) of `sets` for this session, from a seed taken from the clock.
inline int pick(int sets, uint64_t seed) {
    if (sets <= 0) return -1;
    seed ^= seed >> 33; seed *= 0xff51afd7ed558ccdULL; seed ^= seed >> 33;      // (a clock's low bits are not spread)
    return int(seed % uint64_t(sets));
}

// The world's gain `t` seconds into "busted": down to kDuck, held, and back by kBustedS.
inline float duck_at(float t) {
    if (t < 0.0f || t >= kBustedS) return 1.0f;
    const float in = t / kDuckInS, out = (kBustedS - t) / kDuckOutS;
    const float k = in < 1.0f ? in : (out < 1.0f ? out : 1.0f);
    return 1.0f + (kDuck - 1.0f) * k;
}

// One session's state: what may play, and when.
struct Session {
    bool  on = false;            // (enabled() and at least one whole set on disk)
    int   set = -1;
    bool  start_done = false;
    float busted_t = -1.0f;      // seconds since "busted" began (-1: none)
    float again_in = -1.0f;      // "again" is due in so many seconds (-1: none)
    float since_again = 1.0e9f;

    void open(bool enabled_, int sets, uint64_t seed) { on = enabled_ && sets > 0; set = on ? pick(sets, seed) : -1; }
    // each returns whether that jingle is to be played now
    bool start() { if (!on || start_done) return false; start_done = true; return true; }
    // `back_after_s` > 0: nothing else will say when the player is free again - "again" follows by itself after it
    bool busted(float back_after_s) {
        if (!on) return false;
        busted_t = 0.0f; again_in = back_after_s > 0.0f ? back_after_s : -1.0f;
        return true;
    }
    // asked for in `after_s`; while "busted" plays it waits for its end
    void again(float after_s) { if (on) again_in = after_s > 0.0f ? after_s : 0.0f; }
    // a frame; true: play "again" now
    bool tick(float dt) {
        if (!on) return false;
        since_again += dt;
        if (busted_t >= 0.0f) { busted_t += dt; if (busted_t >= kBustedS) busted_t = -1.0f; }
        if (again_in < 0.0f) return false;
        again_in -= dt;
        if (again_in > 0.0f || busted_t >= 0.0f) { if (again_in < 0.0f) again_in = 0.0f; return false; }
        again_in = -1.0f;
        if (since_again < kAgainGapS) return false;
        since_again = 0.0f;
        return true;
    }
    float world_duck() const { return on && busted_t >= 0.0f ? duck_at(busted_t) : 1.0f; }
};

// How many whole sets `root` holds: set_1, set_2, ... until one lacks any of its three files.
inline int count_sets(const std::string& root = "assets/sounds/jingle") {
    int n = 0;
    std::error_code ec;
    for (; n < kMaxSets; ++n)
        for (Kind k : { Kind::Start, Kind::Busted, Kind::Again })
            if (!std::filesystem::is_regular_file(path(n, k, root), ec)) return n;
    return n;
}

// ---- the game's side (jingle.cpp) ----
void  begin(AudioEngine& audio, bool player_launch);      // the window is up: draws the set, plays "start" (once a process)
void  busted(float back_after_s = 0.0f);                  // the arrest's caption
void  again(float after_s = 0.0f);                        // the player has control back / came back after a death
float tick(AudioEngine& audio, float dt);                 // once a frame; returns the world's duck (1: none)

}  // namespace vibe::jingle
