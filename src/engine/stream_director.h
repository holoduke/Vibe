#pragma once
// THE STREAMING DIRECTOR: what every streamer shares. No Vulkan here: tests/test_stream_director.cpp, tag [director].
//
// Each streamer (places, packages, roadside, cars, people, rock) keeps its own list of what exists and its own rule of
// what a thing looks like near and far. Three questions are not its own to answer, and are answered here once:
//
//   WHERE WILL THE PLAYER BE   `Motion`: the camera's speed, evened out. A streamer asks for the distance to the PATH of
//                  the next seconds (swept_box, swept_point), not to where the camera is now: on foot that is the same
//                  thing, in a jet the airfield ahead is asked for a kilometre earlier. What lies behind is not kept longer.
//   WHOSE TURN IS IT           `Turns`: one time budget a frame for all of them together. Each says how soon its most
//                  urgent piece is needed; the most urgent is served first, and nobody waits more than kPatience frames.
//   IS THERE ROOM              `Room`: one number, 1 = plenty .. kLeast, that every geometry streamer multiplies its
//                  distances by. Textures give way first (tex_stream.h); when they are down to kTextureFloor the
//                  distances shrink, slowly, and grow back only when there is clearly room again.
#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace vibe::director {

// ---- where the player will be ---------------------------------------------------------------------------------------
struct Motion {
    static constexpr float kEven = 0.4f;          // s: how fast the evened speed follows
    static constexpr float kJump = 120.0f;        // m in one frame: a jump (fast travel, a new spawn), not travel. (Not by the speed: a
                                                  // short frame after a long one shows twice the speed, and the look ahead was lost for a moment)
    static constexpr float kSlow = 9.0f;          // m/s: on foot nothing is looked ahead for (turning round costs nothing)
    static constexpr float kAheadS = 5.0f;        // s looked ahead ...
    static constexpr float kAheadM = 900.0f;      // ... and at most this far

    glm::vec3 last{0.0f}, vel{0.0f};
    bool have = false;

    // `rebased`: the coordinates changed under the camera this frame (another chart): the speed stands.
    void update(glm::vec3 eye, float dt, bool rebased) {
        if (!have || rebased || dt <= 1e-5f) { last = eye; have = true; return; }
        const glm::vec3 v = (eye - last) / dt;
        const float moved = glm::distance(eye, last);
        last = eye;
        if (moved > kJump) { vel = glm::vec3(0.0f); return; }
        vel += (v - vel) * (1.0f - std::exp(-dt / kEven));
    }
    // From the camera to where it will be.
    glm::vec3 lead() const {
        const float s = glm::length(vel);
        if (s < kSlow) return glm::vec3(0.0f);
        const float in = std::min((s - kSlow) / kSlow, 1.0f);      // (comes in between 9 and 18 m/s: no step)
        return vel * (std::min(s * kAheadS, kAheadM) * in / s);
    }
};

// The nearest the path eye .. eye + lead comes to a point / a box.
inline float swept_point(glm::vec3 eye, glm::vec3 lead, glm::vec3 p) {
    const float l2 = glm::dot(lead, lead);
    const float t = l2 > 1e-4f ? std::clamp(glm::dot(p - eye, lead) / l2, 0.0f, 1.0f) : 0.0f;
    return glm::distance(eye + lead * t, p);
}
inline float box_distance(glm::vec3 p, glm::vec3 lo, glm::vec3 hi) { return glm::distance(p, glm::clamp(p, lo, hi)); }

// The lowest value on the way of anything that has one lowest place on it (the distance to a box has): `at(t)`, t = 0 the
// camera now, 1 the end of the lead. Good to half a metre on the longest lead.
template <class F>
float swept(glm::vec3 lead, F at) {
    const float here = at(0.0f);
    if (glm::dot(lead, lead) < 1e-4f) return here;
    float a = 0.0f, b = 1.0f;
    for (int i = 0; i < 16; ++i) {
        const float m1 = a + (b - a) * 0.382f, m2 = a + (b - a) * 0.618f;
        if (at(m1) <= at(m2)) b = m2; else a = m1;
    }
    return std::min({ here, at(0.5f * (a + b)), at(1.0f) });
}
inline float swept_box(glm::vec3 eye, glm::vec3 lead, glm::vec3 lo, glm::vec3 hi) {
    return swept(lead, [&](float t) { return box_distance(eye + lead * t, lo, hi); });
}

// ---- whose turn it is -----------------------------------------------------------------------------------------------
enum Client : int { kPlaces, kPackages, kRoadside, kCars, kPeople, kClients };

struct Turns {
    static constexpr int    kPatience = 6;        // frames a streamer with work waits at most
    static constexpr double kLeastMs = 0.25;      // a turn shorter than this is not worth starting
    struct Of { float urgent = 1e9f; int waited = 0; bool served = false; };
    std::array<Of, kClients> of{};
    double left = 0.0, total = 0.0;
    bool off = false;                             // (everybody takes what he asks for: to compare)

    // The frame's budget for all streamers together, by how the last frame went.
    // `hurry`: at start-up, and when the place the camera is in is not there yet (a jump). `unseen`: the picture is black, no frame is watched.
    static double budget_ms(double last_frame_ms, bool hurry, bool unseen = false) {
        if (unseen) return 18.0;
        if (hurry) return 6.0;
        return last_frame_ms > 23.0 ? 1.5 : last_frame_ms > 16.7 ? 2.5 : 3.5;
    }
    bool hurry = false, unseen = false;
    void begin(double last_frame_ms, bool in_a_hurry, bool black = false) {
        hurry = in_a_hurry; unseen = black;
        total = left = budget_ms(last_frame_ms, hurry, unseen);
        for (Of& o : of) { if (o.urgent < 1e8f && !o.served) ++o.waited; else o.waited = 0; o.served = false; }
    }
    // Work is waiting; its most urgent piece is this many metres (or seconds: all use the same) from being needed.
    void want(Client c, float how_far) { of[size_t(c)].urgent = std::max(how_far, 0.0f); }
    void idle(Client c) { of[size_t(c)].urgent = 1e9f; }
    // The milliseconds this streamer may use now, at most `most`; 0 = not this frame. Time is kept back for the more
    // urgent ones that have not had their turn yet.
    double turn(Client c, double most) {
        Of& me = of[size_t(c)];
        if (off) return most;
        double kept = 0.0;
        for (int k = 0; k < kClients; ++k)
            if (k != c && !of[size_t(k)].served && of[size_t(k)].urgent < me.urgent) kept += 0.5 * total;
        double ms = std::min(most, left - kept);
        if (ms < kLeastMs) ms = me.waited >= kPatience ? kLeastMs : 0.0;
        if (ms > 0.0) me.served = true;
        return ms;
    }
    void used(double ms) { left = std::max(left - ms, 0.0); }
};

// ---- is there room ----------------------------------------------------------------------------------------------------
struct Room {
    static constexpr uint64_t kReserve = uint64_t(384) << 20;           // never filled (the same as the textures' own)
    static constexpr uint64_t kTextureFloor = uint64_t(700) << 20;      // under this much for textures, geometry gives way
    static constexpr uint64_t kPlenty = uint64_t(1100) << 20;           // over this much it comes back
    static constexpr float kLeast = 0.45f, kDownPerS = 0.10f, kUpPerS = 0.03f;
    float scale = 1.0f;
    // A cinematic scene (the story's, the film camera) may have more than 1: its lenses are longer than the player's eye, and
    // nothing may come up in view. Only while there is plenty of memory; it goes up at once and is given back as it ends.
    static constexpr float kFilm = 2.0f, kFilmUpPerS = 2.0f;
    float most = 1.0f;

    // What would be left for the textures: the driver's budget less everything else.
    static uint64_t for_textures(uint64_t budget, uint64_t used, uint64_t textures) {
        const uint64_t others = used > textures ? used - textures : 0;
        return budget > others + kReserve ? budget - others - kReserve : 0;
    }
    void update(uint64_t budget, uint64_t used, uint64_t textures, float dt) {
        scale = std::min(scale, most);
        if (budget == 0) return;
        const uint64_t t = for_textures(budget, used, textures);
        if (t < kTextureFloor) scale = std::max(scale - (scale > 1.0f ? kFilmUpPerS : kDownPerS) * dt, kLeast);
        else if (t > kPlenty)  scale = std::min(scale + (most > 1.0f ? kFilmUpPerS : kUpPerS) * dt, most);
    }
};

// WHAT CAME IN STAYS A WHILE. The way ahead swings when the player turns: a thing 800 m down the old road is suddenly
// 1100 m off, and back within reach at the next bend. It is given back only after kStayS - unless memory is short.
constexpr double kStayS = 8.0;
inline bool may_leave(double in_for_s, float room_scale) { return in_for_s >= kStayS || room_scale < 1.0f; }

// THE SECOND EYE of a cinematic scene: where the next shot's lens will stand, from a few seconds before the cut. A streamer
// loads round both and lets go of nothing near either, so the shot that is on keeps its rocks and houses while the next
// one's come in. (Before 2026-12-26 the one eye was moved to the next shot, and rocks went out in plain view.)
struct Second {
    bool on = false;
    glm::vec3 at{0.0f};
    // A distance as the streamers should see it: `f(eye)` from the camera, or from the next shot's if that is less.
    template <class F> float nearest(glm::vec3 eye, F f) const { const float d = f(eye); return on ? std::min(d, float(f(at))) : d; }
    // Has it come, gone or moved since `was` (an eye remembered with `key`)?
    glm::vec4 key() const { return on ? glm::vec4(at, 1.0f) : glm::vec4(0.0f); }
};

struct Director {
    Second second;
    bool nothing_here = false; // the camera is in a place of which nothing can be drawn yet (its streamer sets it, for the next frame)
    bool unseen = false;       // the picture is black while a journey waits for its place (who does sets it, every frame: ui/ui_pause.cpp)
    bool cinema = false;       // a scene or the film camera had the picture in the last frame (who does sets it, every frame)
    Motion motion;
    Turns  turns;
    Room   room;
    glm::vec3 lead{0.0f};      // this frame's
};
// The one of this process (main thread only; one_of_each.cpp).
Director& the();

}  // namespace vibe::director
