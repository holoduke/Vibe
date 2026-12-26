#ifndef VIBE_SHIP_WAKE_GLSL
#define VIBE_SHIP_WAKE_GLSL
// THE CARGO SHIP'S WAKE (engine/cargo_ship_wake.h): one file for the shaders and the C++ - what floats on the sea rides the waves that are
// drawn. Worked out from where she went, so it is there at any distance; the local solver (water_solver.comp ship_forcing) adds the small
// things round the eye.
//   THE WAVES are those of any ship in deep water: a pattern that stands still beside her, as long as her speed squared. At every place two
//   trains cross, the one that follows her and the one that spreads; they meet on the arms, 19.5 degrees off her course. Both have their
//   phase and slope in closed form, by how far behind the bow the place lies and how far aside.
//   THE FOAM: the roll at her bow, a line down her sides, the screws' white road astern that widens and fades, smooth water under it.
// [0] x how strong (0 none), y her speed, z g / speed^2, w points; [1] the box it lies in (x z, x z); [2 ..] her track from the bow back:
// x z, metres behind the bow, how much white she left there.
#ifdef __cplusplus
#include <glm/glm.hpp>
namespace vibe::cargo_ship::wake {
using glm::vec2; using glm::vec4; using std::sqrt; using std::exp; using std::cos; using std::sin; using std::abs; using std::pow;
using glm::clamp; using glm::mix; using glm::smoothstep; using glm::dot; using glm::normalize; using glm::min; using glm::max;
#define SH_A const vec4* shw,
#define SH_P shw,
#define SHW(i) shw[i]
#define SH_OUT vec2&
#define SH_FN inline
#else
#define SH_A
#define SH_P
#define SHW(i) scene.ship_wake[i]
#define SH_OUT out vec2
#define SH_FN
#endif
const int SH_TRACK = 2, SH_POINTS = 18;
const float SH_HALF = 48.f, SH_BEAM = 8.2f, SH_UP = 2.0f, SH_DOWN = 1.5f;      // (SH_UP, SH_DOWN: no wave of hers is higher, or deeper)

SH_FN bool sh_on(SH_A vec2 p) {
    return SHW(0).x > 0.f && p.x > SHW(1).x && p.y > SHW(1).y && p.x < SHW(1).z && p.y < SHW(1).w;
}
// The piece of her track nearest to `p`.
SH_FN int sh_pick(SH_A vec2 p) {
    int n = int(SHW(0).w), best = 0;
    float d = 1e12f;
    for (int i = 0; i + 1 < n; ++i) {
        vec2 a = vec2(SHW(SH_TRACK + i)), e = vec2(SHW(SH_TRACK + i + 1)) - a, r = p - a;
        r -= e * clamp(dot(r, e) / max(dot(e, e), 1e-4f), 0.f, 1.f);
        float q = dot(r, r);
        if (q < d) { d = q; best = i; }
    }
    return best;
}
// x metres behind the bow, y metres to starboard of her way, z how much white she left; `aft` the way back along the track.
SH_FN vec4 sh_frame(SH_A vec2 p, int i, SH_OUT aft) {
    int n = int(SHW(0).w);
    vec4 A = SHW(SH_TRACK + i), B = SHW(SH_TRACK + i + 1);
    vec2 a = vec2(A), e = vec2(B) - a;
    float t = dot(p - a, e) / max(dot(e, e), 1e-4f), u = clamp(t, 0.f, 1.f);
    vec2 d = normalize(e), da = i > 0 ? normalize(vec2(B) - vec2(SHW(SH_TRACK + i - 1))) : d;
    vec2 db = i + 2 < n ? normalize(vec2(SHW(SH_TRACK + i + 2)) - a) : d;
    aft = normalize(mix(da, db, u));      // (the way eased over the corners of the track)
    vec2 r = p - (a + e * u);
    return vec4(mix(A.z, B.z, u) + (t == u ? 0.f : dot(r, aft)), dot(r, vec2(aft.y, -aft.x)), mix(A.w, B.w, u), 0.f);
}
// Half her breadth at the waterline, `x` metres behind the bow: a fine entrance, a square stern.
SH_FN float sh_breadth(float x) { return SH_BEAM * (1.f - pow(clamp((34.f - x) / 29.f, 0.f, 1.f), 1.8f)); }

// The height of her waves at `p` (m), and their slope. `foot`: metres of water a pixel covers (waves finer than that are left out).
SH_FN float sh_waves(SH_A vec2 p, int i, float foot, SH_OUT slope) {
    vec2 aft;
    vec4 F = sh_frame(SH_P p, i, aft);
    slope = vec2(0.f);
    float x = F.x, y = abs(F.y), k0 = SHW(0).z;
    if (x < -6.f) return 0.f;
    vec2 aside = vec2(aft.y, -aft.x) * (F.y < 0.f ? -1.f : 1.f);
    float h = 0.f, sx = 0.f, sy = 0.f;
    if (x > 1.f) {
        float q = min(y / x, 0.353553f), s = sqrt(max(1.f - 8.f * q * q, 0.f));
        float over = max(y - 0.353553f * x, 0.f) / (4.f + 0.03f * x);
        float fade = SHW(0).x * smoothstep(4.f, 32.f, x) * exp(-x / 340.f) / sqrt(1.f + x / 30.f) * exp(-over * over);
        for (int j = 0; j < 2; ++j) {
            float T = j == 0 ? 2.f * q / (1.f + s) : (1.f + s) / (4.f * max(q, 0.02f));
            float sec = sqrt(1.f + T * T), k = k0 * sec, ph = k * (x - y * T);
            float a = fade * (j == 0 ? 0.55f : 1.45f * exp(-0.34f * (T * T - 0.5f))) * (1.f - smoothstep(0.16f, 0.42f, foot * k * sec * 0.159155f));
            h += a * cos(ph);
            sx -= a * k * sin(ph); sy += a * k * T * sin(ph);
        }
    }
    // the roll she pushes up along her bow
    float off = (y - sh_breadth(x) - 1.1f) / 1.6f;
    float roll = 0.80f * SHW(0).x * smoothstep(-3.f, 5.f, x) * exp(-max(x, 0.f) / 20.f) * exp(-off * off);
    h += roll; sy -= roll * 2.f * off / 1.6f;
    slope = aft * sx + aside * sy;
    return h;
}
// x: white water (0 .. 1), y: how smooth her road lies.
SH_FN vec2 sh_foam(SH_A vec2 p, int i) {
    vec2 aft;
    vec4 F = sh_frame(SH_P p, i, aft);
    float x = F.x, y = abs(F.y), on = min(SHW(0).x * 1.6f, 1.f), off = y - sh_breadth(x);
    float white = 0.f, smooth_ = 0.f;
    if (x < -2.f) return vec2(0.f);
    if (x < 2.f * SH_HALF + 4.f) {
        float lead = exp(-max(x - 8.f, 0.f) / 17.f);
        white = on * smoothstep(-0.8f, 0.1f, off) * ((1.f - smoothstep(0.6f + 2.4f * lead, 1.5f + 3.6f * lead, off)) * (0.30f + 0.75f * lead));
    }
    // the first crests of the arms break
    if (x > 6.f && x < 330.f && off > 0.f) {
        float q = min(y / x, 0.353553f), s = sqrt(max(1.f - 8.f * q * q, 0.f)), T = (1.f + s) / (4.f * max(q, 0.02f));
        float over = max(y - 0.353553f * x, 0.f) / 4.f;
        white = max(white, on * 0.80f * smoothstep(0.55f, 0.98f, cos(SHW(0).z * sqrt(1.f + T * T) * (x - y * T))) * exp(-over * over - 0.7f * (T * T - 0.5f)) * exp(-x / 130.f));
    }
    float a = x - 2.f * SH_HALF + 3.f;
    if (a > 0.f) {
        float w = 6.2f + 0.62f * sqrt(a), e = (y - w) / (0.9f + 0.012f * a);
        float core = 1.f - smoothstep(0.55f * w, w, y);
        white = max(white, F.z * smoothstep(0.f, 3.f, a) * (core * (0.62f * exp(-a / 45.f) + 0.36f * exp(-a / 260.f)) + 0.34f * exp(-e * e) * exp(-a / 300.f)));
        smooth_ = F.z * (1.f - smoothstep(0.8f * w, 1.25f * w, y)) * exp(-a / 520.f);
    }
    return vec2(white, smooth_);
}
#ifdef __cplusplus
#undef SH_A
#undef SH_P
#undef SHW
#undef SH_OUT
#undef SH_FN
} // namespace vibe::cargo_ship::wake
#endif
#endif
