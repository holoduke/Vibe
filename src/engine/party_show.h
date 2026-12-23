#pragma once
// AFTERGLOW'S CLUB: ITS RECORDS AND ITS LIGHT SHOW (2026-12-22; the owner: "good techno ... super realistic lighting down the club, do
// variations, like stroboscope, uv lamp, colour, red, blue flashes, lasers, a bit of smoke"). Plain logic; tests/test_party_show.cpp [party].
// The engine side (lamps, beams, smoke, what glows) is vk_engine/places/party_centre.cpp.
//
//   THE RECORDS  each begins on its first beat and is a whole number of bars; a techno record says where its breakdown, the build into the
//                drop and the drop itself are (tools/party/techno_cut.py cuts them there and prints them).
//   THE SHOW     look_at(record, beats): one LOOK for eight bars, the next from the record's own running order; the breakdown is smoke and
//                black light, the build a strobe that quickens, the drop everything at once. All of it follows from the record's clock:
//                nothing is random from frame to frame.
//   THE STROBE   never more than four flashes a beat (about nine a second); `strobe` (the setting "strobe lights in the club", 0..1) scales
//                it, and under a quarter there are no flashes at all: a soft swell a beat instead.
#include "engine/party_centre.h"

namespace vibe::party {

struct Disc { const char* file; float bpm; int bars; int brk = 0, build = 0, drop = 0; };      // (bars; brk 0: no breakdown)
constexpr Disc kWarmUp[] = { { "club1", 122.0f, 0 }, { "club2", 126.0f, 0 }, { "club3", 128.18f, 0 } };
constexpr Disc kPeak[] = { { "techno1", 132.0f, 72, 36, 40, 44 }, { "techno3", 126.0f, 64, 40, 44, 48 }, { "techno2", 136.0f, 80, 48, 52, 56 }, { "techno4", 140.0f, 76, 56, 56, 60 } };
constexpr float kPeakFrom = 21.0f;                      // (the first hour is house, then techno until it shuts)
inline bool peak(float h) { return since(h, kPeakFrom) < since(kClubShut, kPeakFrom); }
inline const Disc& disc(bool techno, int i) { return techno ? kPeak[((i % 4) + 4) % 4] : kWarmUp[((i % 3) + 3) % 3]; }

enum class Look : uint8_t { Sweep, Red, Blue, Flash, Laser, Uv, Strobe, Smoke, Count };
enum class Part : uint8_t { Groove, Break, Build, Drop };
constexpr const char* kLook[] = { "sweep", "red", "blue", "flash", "laser", "uv", "strobe", "smoke" };
static_assert(sizeof(kLook) / sizeof(kLook[0]) == size_t(Look::Count));

struct Show {
    Look look = Look::Sweep; Part part = Part::Groove;
    float heads = 1.0f, pars = 1.0f, laser = 0.0f, uv = 0.0f, strobe = 0.0f, smoke = 0.25f;      // how strong each is now, 0..1 (strobe: the flash of this moment)
    float back = 0.0f;                                   // THE BACK LIGHT (2026-12-23, the owner: "make dark really dark .. more silhouette effect when dark and smoke"): the wall behind the booth, low through the smoke towards the crowd
    float still = 1.0f, floor = 1.0f;                    // the club's quiet lamps; the lit floor, the rings and the wall of light
    glm::vec3 a{ 1.0f }, b{ 1.0f };                      // the look's two colours
    int drop_bars = 1000;                                // bars since the drop (the floor's hands are up for the first eight)
    int form = 0;                                        // the lasers': 0 fans, 1 fans that cross, 2 tunnels, 3 a ceiling of light
};

// One look's running order a record; every second look is one with colour, so that the dark ones count.
inline Look order(int record, int step) {
    static constexpr Look o[4][8] = {
        { Look::Red, Look::Laser, Look::Sweep, Look::Uv, Look::Flash, Look::Laser, Look::Blue, Look::Strobe },
        { Look::Blue, Look::Uv, Look::Laser, Look::Sweep, Look::Red, Look::Laser, Look::Flash, Look::Smoke },
        { Look::Flash, Look::Laser, Look::Red, Look::Strobe, Look::Blue, Look::Uv, Look::Laser, Look::Sweep },
        { Look::Strobe, Look::Red, Look::Laser, Look::Uv, Look::Flash, Look::Blue, Look::Laser, Look::Smoke },
    };
    return o[((record % 4) + 4) % 4][((step % 8) + 8) % 8];
}

// The flash of a strobe at `rate` flashes a beat: alight for the first `duty` of each. strobe < .25: no flashes, a swell a beat.
inline float flash(double beats, int rate, float duty, float strobe) {
    if (strobe < 0.25f) { const float p = float(beats - std::floor(beats)); return 0.35f * strobe * 4.0f * std::exp(-3.0f * p) * std::min(1.0f, p * 8.0f); }
    const double x = beats * double(std::clamp(rate, 1, 4));
    return float(x - std::floor(x)) < duty ? strobe : 0.0f;
}

inline Show look_at(const Disc& d, int record, double beats, float strobe = 1.0f, int forced = -1) {
    Show s;
    const glm::vec3 red(1.0f, 0.02f, 0.03f), blue(0.03f, 0.16f, 1.0f), ice(0.50f, 0.80f, 1.0f), white(1.0f, 0.97f, 0.93f), violet(0.42f, 0.05f, 1.0f), green(0.04f, 1.0f, 0.12f), amber(1.0f, 0.34f, 0.04f);
    const int bar = int(std::floor(beats / 4.0)); const float ph = float(beats - std::floor(beats)); const long beat = long(std::floor(beats));
    const float in_bar = float(beats / 4.0 - std::floor(beats / 4.0)), kick = std::exp(-4.2f * ph);
    int step = bar / 8, in8 = bar % 8;
    if (d.brk > 0) {
        if (bar >= d.drop) { s.part = Part::Drop; s.drop_bars = bar - d.drop; step = 4 + (bar - d.drop) / 8; in8 = (bar - d.drop) % 8; }
        else if (bar >= d.build) s.part = Part::Build;
        else if (bar >= d.brk) s.part = Part::Break;
    }
    s.look = s.part == Part::Break ? Look::Smoke : s.part == Part::Build ? Look::Strobe : order(record, step);
    if (forced >= 0 && forced < int(Look::Count)) { s.look = Look(forced); s.part = Part::Groove; }
    s.form = (step + record) % 4;
    switch (s.look) {
    case Look::Sweep: s.a = colour(bar / 2); s.b = colour(bar / 2 + 1); s.heads = 0.55f + 0.45f * kick; s.pars = 0.4f + 0.6f * kick; break;
    case Look::Red: s.a = red; s.b = bar % 4 == 3 ? amber : red; s.heads = 0.25f + 0.75f * kick; s.pars = kick; s.still = 0.10f; s.floor = 0.45f; s.back = 0.30f * kick; s.smoke = 0.5f; break;
    case Look::Blue: s.a = blue; s.b = ice; s.heads = 0.75f; s.pars = 0.10f + 0.40f * kick; s.still = 0.10f; s.floor = 0.35f; s.back = 0.30f; s.smoke = 0.5f; break;
    case Look::Flash: {      // red, blue, red, blue: hard, a colour a beat, the off-beat dark
        const bool r = beat % 2 == 0; s.a = r ? red : blue; s.b = s.a; const float on = ph < 0.42f ? 1.0f : 0.06f; s.heads = on; s.pars = on; s.still = 0.05f; s.floor = 0.05f + 0.75f * on; s.back = 0.6f * on; break; }
    case Look::Laser: s.a = bar % 8 < 4 ? green : ice; s.b = record % 2 ? red : violet; s.heads = 0.10f; s.pars = 0.10f + 0.10f * kick; s.laser = 1.0f; s.still = 0.04f; s.floor = 0.06f; s.back = 0.10f; s.smoke = 0.6f; break;
    case Look::Uv: s.a = violet; s.b = blue; s.heads = 0.05f; s.pars = 0.0f; s.uv = 0.85f + 0.15f * kick; s.still = 0.03f; s.floor = 0.06f; s.smoke = 0.3f; break;
    case Look::Strobe: s.a = white; s.b = white; s.heads = 0.0f; s.pars = 0.0f; s.still = 0.02f; s.floor = 0.0f; s.smoke = 0.6f;
        s.strobe = in_bar < 0.5f || bar % 4 == 3 ? flash(beats, 4, 0.38f, strobe) : flash(beats, 1, 0.16f, strobe); s.back = s.strobe; break;
    case Look::Smoke: s.a = bar % 8 < 4 ? blue : violet; s.b = ice; s.heads = 0.22f; s.pars = 0.0f; s.still = 0.02f; s.floor = 0.0f; s.back = 0.62f - 0.38f * float(std::cos(beats * 0.78539816)); s.smoke = 1.0f; break;      // (the wall behind the booth breathes, eight beats; the floor before it is people cut out of black)
    default: break;
    }
    if (forced >= 0) return s;
    if (s.part == Part::Build) {      // the strobe quickens: one flash a beat, two, four; red comes up under it
        const float u = float((beats / 4.0 - d.build) / double(std::max(d.drop - d.build, 1)));
        s.strobe = flash(beats, u < 0.5f ? 1 : u < 0.75f ? 2 : 4, 0.34f, strobe) * (0.45f + 0.55f * u); s.a = red; s.heads = 0.15f + 0.5f * u; s.back = std::max(s.strobe, 0.25f * u); s.smoke = 0.7f;
        if (beats > 4.0 * d.drop - 0.5) { s.heads = s.strobe = s.pars = s.still = s.floor = s.back = 0.0f; }                 // half a beat of black before the drop
    } else if (s.part == Part::Drop && bar - d.drop < 4) {      // everything at once
        s.laser = 1.0f; s.form = 1; s.heads = std::max(s.heads, 0.4f + 0.6f * kick); s.smoke = 0.9f; s.floor = 1.0f; if (in_bar < 0.5f) s.strobe = flash(beats, 4, 0.34f, strobe) * 0.8f;
    } else if (s.part == Part::Groove && in8 == 7 && in_bar >= 0.5f && s.look != Look::Uv && s.look != Look::Smoke) s.strobe = std::max(s.strobe, flash(beats, 4, 0.34f, strobe) * 0.6f);      // (a fill: two beats of strobe into the next look)
    return s;
}

// Where moving head k of n points in a look: pan about the vertical (0: towards the floor's middle), tilt from straight down.
struct Aim { float pan, tilt; };
inline Aim head_aim(const Show& s, int k, int n, double beats) {
    const float side = (k & 1) ? -1.0f : 1.0f, f = n > 1 ? float(k % 4) / 3.0f - 0.5f : 0.0f; const double w = 6.283185307 / 16.0;
    switch (s.look) {
    case Look::Red: { const float nod = float(0.5 - 0.5 * std::cos(beats * 3.14159265)); return { f * 0.9f, 0.35f + 0.55f * nod }; }                                // nodding together, two beats a nod
    case Look::Blue: return { f * 0.6f + 0.5f * float(std::sin(beats * w * 0.5)), 0.22f + 0.12f * float(std::sin(beats * w + k)) };                                  // nearly straight down: pillars of light
    case Look::Flash: { const int b = int(std::floor(beats)) & 3; return { side * (0.3f + 0.35f * float(b)), 0.45f + 0.2f * float((b + k) & 1) }; }                 // a new place a beat
    case Look::Strobe: return { 0.0f, 0.4f };
    case Look::Smoke: return { f * 1.4f + 0.25f * float(std::sin(beats * w * 0.5 + k)), 0.95f };                                                                     // long low shafts through the smoke
    default: return { side * (0.35f + 0.75f * float(std::sin(beats * w + 0.9f * f))) + 0.5f * f, 0.75f + 0.36f * float(std::sin(beats * w * 2.0 + 1.3 + f)) };
    }
}
inline float head_level(const Show& s, int k, double beats) {      // which heads are alight: a chase in halves of a beat
    if (s.look == Look::Blue) return (int(std::floor(beats)) + k) % 4 == 0 ? 0.15f : 1.0f;
    if (s.look == Look::Red) return ((int(std::floor(beats * 2.0)) ^ k) & 1) ? 0.12f : 1.0f;
    return 1.0f;
}

// A laser's beam i of n in a form, in the frame of its box: x to its right, y up, z the way it looks. Unit. `level`: 0 when chopped.
struct Ray { glm::vec3 d; float level; };
constexpr int kLaserBeams[4] = { 11, 9, 18, 34 };
inline Ray laser_ray(int form, int box, int i, double beats) {
    const int n = kLaserBeams[form & 3]; const float u = n > 1 ? float(i) / float(n - 1) * 2.0f - 1.0f : 0.0f; const double w = 6.283185307 / 8.0; const float side = (box & 1) ? -1.0f : 1.0f;
    float yaw = 0.0f, pitch = 0.0f, level = 1.0f;
    switch (form & 3) {
    case 0: yaw = u * (0.35f + 0.35f * float(0.5 + 0.5 * std::sin(beats * w))); pitch = -0.10f + 0.24f * float(std::sin(beats * w * 2.0 + box)); level = ((int(std::floor(beats * 4.0)) + i) % 4) ? 1.0f : 0.15f; break;
    case 1: { const float a = side * (0.6f + 0.5f * float(std::sin(beats * w))), r = u * 0.62f; yaw = r * std::cos(a); pitch = -0.12f + r * std::sin(a); level = (int(std::floor(beats * 2.0)) + box) % 2 ? 1.0f : 0.35f; break; }
    case 2: { const float a = u * 3.14159265f + side * float(beats * w), r = 0.20f + 0.16f * float(0.5 + 0.5 * std::sin(beats * w * 0.5)); yaw = r * std::cos(a); pitch = -0.08f + r * std::sin(a); break; }
    default: yaw = u * 0.72f; pitch = 0.055f + 0.035f * float(std::sin(beats * w * 0.5 + 1.6 * box)) + 0.012f * float(std::sin(u * 5.0f + beats * w)); level = 0.42f; break;
    }
    const float cp = std::cos(pitch);
    return { glm::vec3(std::sin(yaw) * cp, std::sin(pitch), std::cos(yaw) * cp), level };
}
// How far a ray goes inside a box (from within it).
inline float room_hit(glm::vec3 p, glm::vec3 d, glm::vec3 lo, glm::vec3 hi) {
    float t = 1e9f;
    for (int k = 0; k < 3; ++k) if (std::abs(d[k]) > 1e-5f) t = std::min(t, ((d[k] > 0.0f ? hi[k] : lo[k]) - p[k]) / d[k]);
    return std::max(t, 0.0f);
}
}  // namespace vibe::party
