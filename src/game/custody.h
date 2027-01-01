#pragma once
// BUSTED (2026-12-13; the owner: an arrest as in the reference game - a moment with the caption, a fade, hours pass, the
// player stands outside the police station; his weapons are gone, some of his money, his car). The rules without an
// engine (tests/test_custody.cpp "[custody]"); the game's side - the fade, where he is put, the HUD, the network - is
// vk_engine/people/custody_world.cpp; the place's points are the anchors of the police station's package
// (engine/police_station.h).
//
//   THE VERDICT (decide - the host's, at the arrest): where he wakes up. The police station (`station_release`, on its
//     plaza) - or, arrested with kPrisonStars or more, outside the prison's wall (`release`). Nobody is kept: he walks
//     away from either as from anywhere.
//   WHAT IT COSTS (on his own machine, at the release):
//     THE STARS    gone (at the arrest: game/wanted.h).
//     THE INVENTORY  emptied at arrest and still empty on release.
//     THE MONEY    fine_of: kFinePct per cent of what he has, kFineCap at most - shown on the screen.
//     HIS CAR      is not with him: left in a lane it is towed to the tow yard (levels/city/code/tow_yard.cpp).
//     THE TIME     kHoursPass hours later (a game alone; with others the clock is everybody's and stays).
//   THE RUN (Run - the same on every machine: the same verdict and the same seconds give the same phases):
//     HELD      with an officer near on foot: hands up, turned away, the cuffs (game/arrest_scene.h), the keys taken; it ends with the cuffs
//               on (cuffed()), kHeldMaxS at most. Nobody near: not at all.
//     BUSTED    kBustS: he stands where he was arrested, the keys taken, the picture dimmed, the caption.
//     FADE OUT  kFadeS to black; at its end he is put before the booking desk (Step::to_desk).
//     BOOKING   a short look through the fade, kBookingS: before the desk, facing the officer behind it, his line
//               (Step::say); black for kBlackS first (the place loads), and black again at its end.
//     OUT       put at the release point (Step::to_release: the weapons, the money, the hours), black for kBlackS, the
//               picture back over kFadeS; then FREE (Step::done).
#include <algorithm>
#include <cstdint>

namespace vibe::game::custody {

enum class Where : uint8_t { None = 0, Station = 1, Prison = 2 };
enum class Phase : uint8_t { Free = 0, Held, Busted, FadeOut, Booking, Out };
inline const char* phase_name(Phase p) {
    switch (p) { case Phase::Free: return "free"; case Phase::Held: return "held"; case Phase::Busted: return "busted"; case Phase::FadeOut: return "fade out"; case Phase::Booking: return "booking"; case Phase::Out: return "out"; }
    return "?";
}

constexpr float kHeldMaxS = 14.0f;      // the cuffs are on by then, whatever happened
constexpr float kBustS = 2.6f;          // the moment with the caption
constexpr float kFadeS = 0.7f;          // a fade to black, or back
constexpr float kBlackS = 1.0f;         // black held after he was moved (the place streams in)
constexpr float kBookingS = 5.2f;       // the look at the booking desk (kBlackS + kFadeS of it without a picture, kFadeS at its end)
constexpr int   kPrisonStars = 4;       // arrested with this many stars: he wakes up outside the prison
constexpr int   kFinePct = 10;          // per cent of his money
constexpr long long kFineCap = 1000;    // ... at most
constexpr float kHoursPass = 6.0f;      // hours later

struct Verdict {
    Where where = Where::None;
    int   stars = 0;
};
inline Verdict decide(int stars) {
    Verdict v;
    v.stars = std::clamp(stars, 1, 5);
    v.where = v.stars >= kPrisonStars ? Where::Prison : Where::Station;
    return v;
}
// What is taken of his money.
inline long long fine_of(long long cash) { return std::clamp(cash * kFinePct / 100, 0LL, kFineCap); }
// The hour it is when he is let go.
inline float hour_after(float hour) { float h = hour + kHoursPass; while (h >= 24.0f) h -= 24.0f; return h; }

// What a step of the run asks of the game (each true once).
struct Step { bool to_desk = false, say = false, to_release = false, done = false; };

struct Run {
    Phase   ph = Phase::Free;
    Verdict v;
    float   t = 0.0f;           // seconds in this phase
    bool    said = false;

    bool  active() const { return ph != Phase::Free; }
    // The keys are taken (he does not walk, fire or pick a weapon): until the picture is back at the release.
    bool  held() const { return ph != Phase::Free && !(ph == Phase::Out && t >= kBlackS + 0.5f * kFadeS); }
    // The caption's moment: how far the picture is dimmed, 0..1.
    float dim() const { return ph == Phase::Busted ? std::clamp(t / 0.35f, 0.0f, 1.0f) : ph == Phase::FadeOut ? 1.0f : 0.0f; }
    // How black the picture is, 0..1.
    float black() const {
        switch (ph) {
        case Phase::FadeOut: return std::clamp(t / kFadeS, 0.0f, 1.0f);
        case Phase::Booking: {
            const float in = 1.0f - std::clamp((t - kBlackS) / kFadeS, 0.0f, 1.0f);
            const float out = std::clamp((t - (kBookingS - kFadeS)) / kFadeS, 0.0f, 1.0f);
            return std::max(in, out); }
        case Phase::Out: return 1.0f - std::clamp((t - kBlackS) / kFadeS, 0.0f, 1.0f);
        default: return 0.0f;
        }
    }

    void begin(const Verdict& verdict, bool scene = false) { *this = Run(); v = verdict; ph = v.where == Where::None ? Phase::Free : scene ? Phase::Held : Phase::Busted; }
    void cuffed() { if (ph == Phase::Held) go(Phase::Busted); }
    void clear() { *this = Run(); }

    Step tick(float dt) {
        Step s;
        if (ph == Phase::Free) return s;
        dt = std::clamp(dt, 0.0f, 0.25f);
        t += dt;
        switch (ph) {
        case Phase::Held:    if (t >= kHeldMaxS) go(Phase::Busted); break;
        case Phase::Busted:  if (t >= kBustS) go(Phase::FadeOut); break;
        case Phase::FadeOut: if (t >= kFadeS) { go(Phase::Booking); s.to_desk = true; } break;
        case Phase::Booking:
            if (!said && t >= kBlackS) { said = true; s.say = true; }
            if (t >= kBookingS) { go(Phase::Out); s.to_release = true; }
            break;
        case Phase::Out:     if (t >= kBlackS + kFadeS) { s.done = true; clear(); } break;
        default: break;
        }
        return s;
    }

private:
    void go(Phase p) { ph = p; t = 0.0f; }
};

}  // namespace vibe::game::custody
