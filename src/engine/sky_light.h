#pragma once
// THE SKY'S LIGHT ON A SURFACE (2026-12-20, "rsky"; docs/systems/rendering.md "One sky light").
//
// Every lit shader takes the sky's fill light from ONE place: nine spherical-harmonic coefficients in the scene block
// (scene.sky_sh, shaders/sky_light.glsl sky_irradiance(N)), made here on the CPU from the same atmosphere model the
// visible sky is drawn with (shaders/atmosphere.glsl, atmosphere.comp - the constants and the integration are those,
// KEEP IN STEP). So the shade takes the sky's real colour: blue under a clear noon, warm toward a low sun, grey and
// even under cloud, and all surfaces sit in the same light.
//
// UNITS. The shaders' light is in "white-surface units": a white matte surface facing the sun shows
// sun_color x sun_intensity. In those units the sky's light on a surface with normal N is
//     (1 / pi) x integral of L(w) max(N.w, 0) dw,    L = the sky's radiance per unit of sun illuminance, x pi x sun
// which is what eval() returns: the brightness a white matte surface has under that sky alone. The table holds the
// upper hemisphere only - what comes from below the horizon is the land's bounce, not sky (ground_bounce()).
//
// Pure functions, no engine state: tests/test_sky_light.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>

namespace vibe::sky_light {

inline constexpr float kPi = 3.14159265358979f;
// (shaders/atmosphere.glsl)
inline constexpr float kBottomRadius = 6360.0f, kTopRadius = 6460.0f;      // km
inline const glm::vec3 kRayleighScattering = glm::vec3(5.802f, 13.558f, 33.1f) * 1e-3f;
inline constexpr float kRayleighScaleH = 8.0f;
inline const glm::vec3 kMieScattering = glm::vec3(3.996e-3f);
inline const glm::vec3 kMieExtinction = glm::vec3(4.440e-3f);
inline constexpr float kMieScaleH = 1.2f;
inline constexpr float kMieG = 0.8f;
inline const glm::vec3 kOzoneAbsorption = glm::vec3(0.650f, 1.881f, 0.085f) * 1e-3f;
inline const glm::vec3 kGroundAlbedo = glm::vec3(0.3f);

// NO LIGHT IN THE SKY, NO SHADOWS (2026-12-28; docs/systems/rendering.md of the same name). How much of a shadow the light of the
// sky still casts, by what is left of noon's direct light (environment.cpp `direct`, whose floor is 0.0003: a night without a moon,
// a pitch-black storm). 0: no shadow ray, map or march toward it at all - they cost the same at night as at noon. The least
// moon that counts as the night's light gives 0.0009, a full one 0.045.
inline float shade_share(float direct) { return glm::smoothstep(0.00035f, 0.002f, direct); }

struct Medium { glm::vec3 scat_r, scat_m, ext; };
inline Medium sample_medium(float h) {
    h = std::max(h, 0.0f);
    const float dr = std::exp(-h / kRayleighScaleH), dm = std::exp(-h / kMieScaleH);
    const float doz = std::max(0.0f, 1.0f - std::abs(h - 25.0f) / 15.0f);
    Medium m;
    m.scat_r = kRayleighScattering * dr;
    m.scat_m = kMieScattering * dm;
    m.ext = m.scat_r + kMieExtinction * dm + kOzoneAbsorption * doz;
    return m;
}
inline float phase_rayleigh(float c) { return 3.0f / (16.0f * kPi) * (1.0f + c * c); }
inline float phase_mie(float c) {
    const float g = kMieG, g2 = g * g;
    const float k = 3.0f / (8.0f * kPi) * (1.0f - g2) / (2.0f + g2);
    return k * (1.0f + c * c) / std::pow(std::max(1.0f + g2 - 2.0f * g * c, 1e-4f), 1.5f);
}
inline float ray_sphere(const glm::vec3& ro, const glm::vec3& rd, float r) {
    const float b = glm::dot(ro, rd), c = glm::dot(ro, ro) - r * r, d = b * b - c;
    if (d < 0.0f) return -1.0f;
    const float s = std::sqrt(d), t0 = -b - s, t1 = -b + s;
    return t0 > 0.0f ? t0 : t1 > 0.0f ? t1 : -1.0f;
}
inline float ray_length(const glm::vec3& ro, const glm::vec3& rd) {
    const float tg = ray_sphere(ro, rd, kBottomRadius);
    return tg > 0.0f ? tg : std::max(ray_sphere(ro, rd, kTopRadius), 0.0f);
}

// The two small tables the sky needs: how much of the sun's light reaches a point (by height and the sun's height
// there) and the light scattered more than once (Hillaire 2020, sec. 5.5). Built once, on first use (~5 ms).
struct Tables {
    static constexpr int kTmu = 96, kTh = 24, kMmu = 16, kMh = 8;
    std::array<glm::vec3, kTmu * kTh> trans;
    std::array<glm::vec3, kMmu * kMh> ms;

    glm::vec3 transmittance(float r, float mu) const {
        // (the shader's mapping: more texels near the horizon, and near the ground)
        const float x = 0.5f + 0.5f * (mu < 0.0f ? -1.0f : 1.0f) * std::sqrt(std::abs(mu));
        const float y = std::sqrt(std::clamp((r - kBottomRadius) / (kTopRadius - kBottomRadius), 0.0f, 1.0f));
        return bilinear(trans.data(), kTmu, kTh, x, y);
    }
    glm::vec3 multi(float r, float mu_s) const {
        return bilinear(ms.data(), kMmu, kMh, std::clamp(0.5f + 0.5f * mu_s, 0.0f, 1.0f),
                        std::clamp((r - kBottomRadius) / (kTopRadius - kBottomRadius), 0.0f, 1.0f));
    }
    static glm::vec3 bilinear(const glm::vec3* t, int w, int h, float x, float y) {
        const float fx = std::clamp(x * float(w) - 0.5f, 0.0f, float(w - 1)), fy = std::clamp(y * float(h) - 0.5f, 0.0f, float(h - 1));
        const int x0 = int(fx), y0 = int(fy), x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
        const float ax = fx - float(x0), ay = fy - float(y0);
        return glm::mix(glm::mix(t[y0 * w + x0], t[y0 * w + x1], ax), glm::mix(t[y1 * w + x0], t[y1 * w + x1], ax), ay);
    }
};

inline float sun_visibility(float r, float mu) {      // (shaders/sky_math.glsl sky_sun_visibility)
    const float horizon = -std::sqrt(std::max((r - kBottomRadius) * (r + kBottomRadius), 0.0f)) / r;
    return glm::smoothstep(-0.00465f, 0.00465f, mu - horizon);
}

inline Tables build_tables() {
    Tables t{};
    for (int y = 0; y < Tables::kTh; ++y)
        for (int x = 0; x < Tables::kTmu; ++x) {
            const float m = (float(x) + 0.5f) / float(Tables::kTmu) * 2.0f - 1.0f, v = (float(y) + 0.5f) / float(Tables::kTh);
            const float mu = (m < 0.0f ? -1.0f : 1.0f) * m * m;
            const float r = kBottomRadius + v * v * (kTopRadius - kBottomRadius);
            const glm::vec3 ro(0.0f, r, 0.0f), rd(std::sqrt(std::max(0.0f, 1.0f - mu * mu)), mu, 0.0f);
            const float tmax = std::max(ray_sphere(ro, rd, kTopRadius), 0.0f);
            const int N = 32;
            const float dt = tmax / float(N);
            glm::vec3 od(0.0f);
            for (int i = 0; i < N; ++i) od += sample_medium(glm::length(ro + rd * ((float(i) + 0.5f) * dt)) - kBottomRadius).ext * dt;
            t.trans[size_t(y * Tables::kTmu + x)] = glm::exp(-od);
        }
    for (int y = 0; y < Tables::kMh; ++y)
        for (int x = 0; x < Tables::kMmu; ++x) {
            const float mu_s = (float(x) + 0.5f) / float(Tables::kMmu) * 2.0f - 1.0f;
            const float r = kBottomRadius + (float(y) + 0.5f) / float(Tables::kMh) * (kTopRadius - kBottomRadius);
            const glm::vec3 ro(0.0f, r, 0.0f), sun(std::sqrt(std::max(0.0f, 1.0f - mu_s * mu_s)), mu_s, 0.0f);
            glm::vec3 L2(0.0f), fms(0.0f);
            const int SQ = 6;
            for (int a = 0; a < SQ; ++a)
                for (int b = 0; b < SQ; ++b) {
                    const float th = kPi * (float(a) + 0.5f) / float(SQ);
                    const float ph = std::acos(1.0f - 2.0f * (float(b) + 0.5f) / float(SQ));
                    const glm::vec3 rd(std::cos(th) * std::sin(ph), std::cos(ph), std::sin(th) * std::sin(ph));
                    const float tmax = ray_length(ro, rd);
                    const int N = 16;
                    const float dt = tmax / float(N);
                    glm::vec3 T(1.0f), L(0.0f), F(0.0f);
                    for (int i = 0; i < N; ++i) {
                        const glm::vec3 p = ro + rd * ((float(i) + 0.3f) * dt);
                        const float pr = glm::length(p);
                        const Medium m = sample_medium(pr - kBottomRadius);
                        const glm::vec3 ts = t.transmittance(pr, glm::dot(p / pr, sun));
                        const float sh = ray_sphere(p, sun, kBottomRadius) > 0.0f ? 0.0f : 1.0f;
                        const glm::vec3 scat = m.scat_r + m.scat_m;
                        const glm::vec3 st = glm::exp(-m.ext * dt);
                        const glm::vec3 ie = (glm::vec3(1.0f) - st) / glm::max(m.ext, glm::vec3(1e-7f));
                        L += T * scat * (1.0f / (4.0f * kPi)) * ts * sh * ie;
                        F += T * scat * ie;
                        T *= st;
                    }
                    if (const float tg = ray_sphere(ro, rd, kBottomRadius); tg > 0.0f) {
                        const float nl = std::max(glm::dot(glm::normalize(ro + rd * tg), sun), 0.0f);
                        L += T * t.transmittance(kBottomRadius, nl) * nl * kGroundAlbedo / kPi;
                    }
                    L2 += L; fms += F;
                }
            const float inv = 1.0f / float(SQ * SQ);
            t.ms[size_t(y * Tables::kMmu + x)] = (L2 * inv) / glm::max(glm::vec3(1.0f) - fms * inv, glm::vec3(1e-3f));
        }
    return t;
}
inline const Tables& tables() { static const Tables t = build_tables(); return t; }

// The clear sky's radiance (per unit of sun illuminance) from near the ground, toward `rd`, the sun at `sun`
// (unit vectors, y up).
inline glm::vec3 sky_radiance(const glm::vec3& rd, const glm::vec3& sun, const Tables& t = tables()) {
    const glm::vec3 ro(0.0f, kBottomRadius + 0.2f, 0.0f);
    const float tmax = ray_length(ro, rd);
    const float c = glm::dot(rd, sun);
    const float pr = phase_rayleigh(c), pm = phase_mie(c);
    const int N = 20;
    glm::vec3 L(0.0f), T(1.0f);
    float start = 0.0f;
    for (int i = 0; i < N; ++i) {
        // (short steps first: near the ground most of the air is in the first kilometres - sky_slice, bend 1)
        const float u = float(i + 1) / float(N);
        const float end = tmax * (u * u), dt = end - start;
        const glm::vec3 p = ro + rd * (0.5f * (start + end));
        start = end;
        const float r = glm::length(p), mu_s = glm::dot(p / r, sun);
        const Medium m = sample_medium(r - kBottomRadius);
        const glm::vec3 S = (m.scat_r * pr + m.scat_m * pm) * t.transmittance(r, mu_s) * sun_visibility(r, mu_s) +
                            (m.scat_r + m.scat_m) * t.multi(r, mu_s);
        const glm::vec3 st = glm::exp(-m.ext * dt);
        L += T * (S - S * st) / glm::max(m.ext, glm::vec3(1e-7f));
        T *= st;
    }
    return L;
}

// Nine coefficients, each already times its basis constant and the cosine lobe's factor / pi, so that
// eval(n) = c0 + c1 n.y + c2 n.z + c3 n.x + c4 n.x n.y + c5 n.y n.z + c6 (3 n.z^2 - 1) + c7 n.x n.z + c8 (n.x^2 - n.y^2)
// (shaders/sky_light.glsl sky_irradiance is the same line).
struct SH9 { std::array<glm::vec3, 9> c{}; };

inline glm::vec3 eval(const SH9& s, const glm::vec3& n) {
    const glm::vec3 e = s.c[0] + s.c[1] * n.y + s.c[2] * n.z + s.c[3] * n.x + s.c[4] * (n.x * n.y) + s.c[5] * (n.y * n.z) +
                        s.c[6] * (3.0f * n.z * n.z - 1.0f) + s.c[7] * (n.x * n.z) + s.c[8] * (n.x * n.x - n.y * n.y);
    return glm::max(e, glm::vec3(0.0f));
}

// Adds radiance `L` arriving from direction `w` over the solid angle `dw` (white-surface units: see the top).
inline void add(SH9& s, const glm::vec3& w, const glm::vec3& L, float dw) {
    // basis constant squared x (cosine lobe's factor / pi): band 0: 1, band 1: 2/3, band 2: 1/4
    constexpr float k0 = 0.282095f * 0.282095f, k1 = 0.488603f * 0.488603f * (2.0f / 3.0f);
    constexpr float k2a = 1.092548f * 1.092548f * 0.25f, k20 = 0.315392f * 0.315392f * 0.25f, k22 = 0.546274f * 0.546274f * 0.25f;
    const glm::vec3 v = L * dw;
    s.c[0] += v * k0;
    s.c[1] += v * (k1 * w.y); s.c[2] += v * (k1 * w.z); s.c[3] += v * (k1 * w.x);
    s.c[4] += v * (k2a * w.x * w.y); s.c[5] += v * (k2a * w.y * w.z);
    s.c[6] += v * (k20 * (3.0f * w.z * w.z - 1.0f));
    s.c[7] += v * (k2a * w.x * w.z); s.c[8] += v * (k22 * (w.x * w.x - w.y * w.y));
}

// The clear sky's light for every facing, for a sun of light 1 (multiply by sun colour x intensity x the sky's gain).
// 8 x 12 directions (mirrored about the sun's azimuth) x 20 steps: ~0.3 ms - the caller keeps the result while the
// sun stands where it stood.
inline SH9 project_clear(const glm::vec3& sun_dir, const Tables& t = tables()) {
    SH9 s;
    constexpr int kEl = 8, kAz = 12;
    const glm::vec2 sh(sun_dir.x, sun_dir.z);
    const float shl = glm::length(sh);
    const glm::vec2 fwd = shl > 1e-4f ? sh / shl : glm::vec2(1.0f, 0.0f), side(-fwd.y, fwd.x);
    const float se = std::clamp(sun_dir.y, -1.0f, 1.0f), ce = std::sqrt(std::max(0.0f, 1.0f - se * se));
    const glm::vec3 sun_local(ce, se, 0.0f);
    const float dw = 2.0f * kPi / float(kEl * kAz * 2);      // (equal solid angles: uniform in sin(elevation) and azimuth)
    for (int e = 0; e < kEl; ++e) {
        const float y = (float(e) + 0.5f) / float(kEl), c = std::sqrt(1.0f - y * y);
        for (int a = 0; a < kAz; ++a) {
            const float az = kPi * (float(a) + 0.5f) / float(kAz), ca = std::cos(az), sa = std::sin(az);
            const glm::vec3 L = sky_radiance(glm::vec3(c * ca, y, c * sa), sun_local, t) * kPi;
            for (int m = 0; m < 2; ++m) {
                const glm::vec2 h = fwd * (c * ca) + side * (c * sa * (m ? -1.0f : 1.0f));
                add(s, glm::vec3(h.x, y, h.y), L, dw);
            }
        }
    }
    return s;
}

// A closed cloud deck: grey, the same from every side, a little brighter overhead than at the horizon
// (1 + 2 sin(elevation), the CIE overcast sky). `level_up`: what level ground gets under it.
// In closed form: radiance (3/7)(1 + 2 y) level_up over the upper hemisphere.
inline SH9 deck_sky(const glm::vec3& level_up) {
    SH9 s;
    constexpr int kEl = 16;
    for (int e = 0; e < kEl; ++e) {
        const float y = (float(e) + 0.5f) / float(kEl), c = std::sqrt(1.0f - y * y);
        const glm::vec3 L = level_up * ((1.0f + 2.0f * y) * (3.0f / 7.0f));
        // (even in azimuth: four directions a ring carry it exactly for these bands)
        for (int a = 0; a < 4; ++a) {
            const float az = 0.5f * kPi * (float(a) + 0.5f);
            add(s, glm::vec3(c * std::cos(az), y, c * std::sin(az)), L, 2.0f * kPi / float(kEl * 4));
        }
    }
    return s;
}

inline SH9 scaled(const SH9& a, const glm::vec3& k) { SH9 s; for (size_t i = 0; i < 9; ++i) s.c[i] = a.c[i] * k; return s; }
inline SH9 sum(const SH9& a, const SH9& b) { SH9 s; for (size_t i = 0; i < 9; ++i) s.c[i] = a.c[i] + b.c[i]; return s; }
// Keeps the share `keep` of each coefficient's colour about its luminance (linear, so eval() of the result is eval()
// desaturated the same way). The model's air is very clean - Rayleigh blue with little haze to whiten it: its sky
// light came out three and a half times as blue as red, and shade under it read steel-blue (the old fill mixed 12 % of
// the sun's colour in for the same reason). A summer day's haze and the light off the land round about make it ~two.
inline SH9 desaturated(const SH9& a, float keep) {
    SH9 s;
    for (size_t i = 0; i < 9; ++i) {
        const float l = glm::dot(a.c[i], glm::vec3(0.2126f, 0.7152f, 0.0722f));
        s.c[i] = glm::vec3(l) + (a.c[i] - glm::vec3(l)) * keep;
    }
    return s;
}

// With a low sun the shade falls faster than the light beside it: long shadows over a hill were nearly black at 18 h (2026-12-30, lighter
// evening shadows). The sky's fill is lifted from a sun 35 degrees up on, by `most` at 8 degrees; as the sun goes down half of
// that goes again, so that dusk is dusk. A high sun changes nothing.
inline float low_sun_fill(float sun_y, float most = 1.2f) {
    const float t = std::clamp((0.58f - sun_y) / 0.44f, 0.0f, 1.0f), u = std::clamp((sun_y + 0.05f) / 0.15f, 0.0f, 1.0f);
    return 1.0f + most * t * t * (3.0f - 2.0f * t) * (0.5f + 0.5f * u * u * (3.0f - 2.0f * u));
}

struct In {
    glm::vec3 sun_light{ 1.0f };             // sun colour x intensity (what a white surface facing it shows)
    float     sky_gain = 1.0f;               // the sky's level against the sun: 1 = as the atmosphere gives it
    float     sky_chroma = 1.0f;             // the share of the clear sky's colour kept (desaturated(); 1 = as the model has it)
    float     overcast = 0.0f;               // 0 clear .. 1 a closed deck
    glm::vec3 deck_light{ 0.0f };            // level ground's light under the closed deck (white-surface units)
    float     night = 0.0f;                  // 0 day .. 1 night: the even fill below takes over
    glm::vec3 night_light{ 0.0f };           // level ground's light from the night sky
};
// The day's sky (clear, from `clear` = project_clear(sun), and the deck by the overcast), eased into the night's even fill.
inline SH9 combine(const SH9& clear, const In& in) {
    const float ov = std::clamp(in.overcast, 0.0f, 1.0f);
    SH9 day = sum(scaled(desaturated(clear, in.sky_chroma),in.sun_light * (in.sky_gain * (1.0f - ov))), deck_sky(in.deck_light * ov));
    SH9 night;
    night.c[0] = in.night_light * 0.5f; night.c[1] = in.night_light * 0.5f;      // (an even upper hemisphere: 1/2 + 1/2 n.y)
    SH9 s;
    const float k = std::clamp(in.night, 0.0f, 1.0f);
    for (size_t i = 0; i < 9; ++i) s.c[i] = glm::mix(day.c[i], night.c[i], k);
    return s;
}

// The land's light on a face turned down (white-surface units): open ground of the land's mean colour, lit by the
// sun and the sky. A face with normal N sees (1 - N.y) / 2 of it (sky_light.glsl land_light). Used where no bounce
// ray is traced (the lawn, small plants, far tree cards, the ground's own slopes).
inline glm::vec3 ground_bounce(const glm::vec3& sun_dir, const glm::vec3& sun_light, const glm::vec3& sky_up,
                               const glm::vec3& albedo = glm::vec3(0.20f, 0.23f, 0.14f)) {
    return albedo * (sun_light * std::max(sun_dir.y, 0.0f) + sky_up);
}

// The light under leaves (white-surface units). The part of the sky that FOLIAGE hides is not dark: leaves let
// through and scatter down a share of what falls on the canopy - the sun on its top and the sky - and what
// arrives is leaf-coloured. A place whose sky is all hidden by leaves gets this; one that sees the share `v` of
// the sky gets (1 - v) of it (sky_light.glsl canopy_light). 0.30: a closed broadleaf canopy passes 2 - 5 % as
// direct flecks (the sun's own shadow rays) and a tenth or more as scattered green light, and the lit leaves and
// trunks round a place in a wood throw theirs on as well (at 0.12 and 0.20 the inside of a wood read near black:
// 2026-12-20 pictures).
// `snow` (0..1, how much lies): on the leaves and on the wood's floor it is snow that throws the light on, and snow has
// no colour. (The snow under the trees was mint green, 2026-12-29.) As bright as it was.
inline glm::vec3 canopy_fill(const glm::vec3& sun_dir, const glm::vec3& sun_light, const glm::vec3& sky_up, float snow = 0.0f) {
    return glm::mix(glm::vec3(0.80f, 1.0f, 0.45f), glm::vec3(0.88f, 0.92f, 1.0f), 0.9f * snow) * 0.30f * (sun_light * (0.5f * std::max(sun_dir.y, 0.0f)) + sky_up);
}
// What the land throws back: grass and soil, or the snow on it (a share of it: the woods and the rock faces stay dark).
inline glm::vec3 land_albedo(float snow) { return glm::mix(glm::vec3(0.20f, 0.23f, 0.14f), glm::vec3(0.44f, 0.46f, 0.49f), snow); }

}  // namespace vibe::sky_light
