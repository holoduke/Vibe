// engine/surf_wave.h - THE SURF'S WAVES on the CPU (2026-12-08, agent "water"): the twin of shaders/water_surf.glsl su_at's
// HEIGHT (fronts that shoal and break near a sea beach, the swash's sheet) for the swimmer and the wader in the surf zone
// (water_fx.cpp surf_eta -> water_surface_y) and for the tests (tests/test_surf.cpp, tag [water]). KEEP IN STEP with
// water_surf.glsl: the constants, the clock, the noises (scene_ubo.glsl tile_h21 / tile_noise2) and su_wave / su_deep_k.
// Header only, no engine types: glm and the standard library.
#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::surf {

// scene_ubo.glsl tile_h21: a hash of a 2D point, 0..1
inline float h21(glm::vec2 p) {
    auto fr = [](float v) { return v - std::floor(v); };
    glm::vec3 p3(fr(p.x * 0.1031f), fr(p.y * 0.1031f), fr(p.x * 0.1031f));
    const float d = glm::dot(p3, glm::vec3(p3.y, p3.z, p3.x) + 19.19f);
    p3 += d;
    return fr((p3.x + p3.y) * p3.z);
}
// scene_ubo.glsl tile_noise2: value noise at about k cells a metre (+ off, in cells), the same in every 6.4 km tile
inline float noise(glm::vec2 wp, float k, glm::vec2 off) {
    constexpr float kTile = 6400.0f;
    const float n = std::max(std::round(kTile * k), 1.0f);
    const glm::vec2 p = wp * (n / kTile) + off;
    const glm::vec2 i = glm::floor(p), f = p - i;
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    auto wrap = [n](glm::vec2 id) { return id - n * glm::floor(id / n + 0.5f); };
    const glm::vec2 i0 = wrap(i), i1 = wrap(i + 1.0f);
    const float a = h21(i0), b = h21(glm::vec2(i1.x, i0.y)), c = h21(glm::vec2(i0.x, i1.y)), d = h21(i1);
    return a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y;
}
inline float smooth(float a, float b, float v) { const float t = std::clamp((v - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

constexpr float kIn = 11.0f;      // s: a front's run from the surf zone's outer edge to the shoreline
constexpr float kUp = 0.42f;      // the share of the swash that is its run-up
inline float run(float hv) { return 2.5f + 3.6f * hv; }      // how far up the sand a wave of height hv runs (m along the beach; water_surf.glsl su_run)
// how high (m): on a bank steeper than sand can lie only its foot (water_surf.glsl su_run_up)
inline float run_up(float hv, float b) {
    const float t = std::clamp((b - 0.35f) / 0.50f, 0.0f, 1.0f);
    return std::min(1.1f * hv, b * run(hv)) * (1.0f - 0.80f * t * t * (3.0f - 2.0f * t));
}
constexpr float kSwash = 9.0f;    // s: the swash's run-up and backwash; the cycle is 20 s, four fronts 5 s apart
inline float h0(float W) { return std::clamp(0.0245f * W * W, 0.60f, 2.6f); }     // the waves' height reaching the surf zone (m)
inline float reach(float W) { return 20.0f + 2.0f * W; }                         // the surf zone's width (m)

// The wave's set: 0 (a lull) .. 1 (the big ones). m = 4 n - j: one wave every 5 s, in groups of seven.
inline float set_of(float m) {
    return std::clamp(0.5f + 0.5f * std::cos(6.2831853f * m / 7.0f) + 0.35f * (h21(glm::vec2(m, 3.0f)) - 0.5f), 0.0f, 1.0f);
}
// water_surf.glsl su_wave: x the wave's height factor at xz (its set x its own crest along the coast), y its outer edge's factor
inline glm::vec2 wave(float n, int j, glm::vec2 xz) {
    const float m = 4.0f * n - float(j);
    const float setk = set_of(m);
    const glm::vec2 off = glm::vec2(h21(glm::vec2(m, 31.0f)), h21(glm::vec2(m, 43.0f))) * 97.0f;
    const float lo = 0.58f + (0.15f - 0.58f) * setk;
    const float env = smooth(lo, lo + 0.30f, noise(xz, 0.011f, off));
    return glm::vec2((0.55f + 0.60f * setk) * (0.30f + 0.70f * env), 0.8f + 0.4f * noise(xz, 0.017f, glm::vec2(off.y, off.x) + 5.3f));
}
// water_surf.glsl su_deep_k: the deep water's limit for the fronts, wandering along the coast (0.7 .. 1.3)
inline float deep_k(glm::vec2 xz) { return 0.7f + 0.6f * noise(xz, 0.035f, glm::vec2(11.3f, 4.1f)); }

// Arrival offset in cycles, matching water_surf.glsl su_place.
inline float phase(glm::vec2 p) {
    return (noise(p, 0.021f, glm::vec2(3.7f)) - 0.5f) * 0.25f
         + (noise(p, 0.082f, glm::vec2(6.7f, 2.4f)) - 0.5f) * 0.038f
         + (noise(p, 0.36f, glm::vec2(2.9f, 8.3f)) - 0.5f) * 0.011f;
}
// How far this strip of beach lets the swash run: lobes some metres wide with a finer scallop (0.70 .. 1.30).
inline float lobe(glm::vec2 p) {
    return 0.70f + 0.44f * noise(p, 0.13f, glm::vec2(8.1f, 2.7f)) + 0.16f * noise(p, 0.52f, glm::vec2(1.7f, 6.9f));
}
// The speed of a front (m/s) at D metres from the shoreline: the slope of D_f = R (1 - u)^2.
inline float front_speed(float D, float R) { return 2.0f * std::sqrt(std::max(D, 0.0f) * R) / kIn; }

// The surf's height over the sea's level at xz (m): z0 the ground's height over the level (< 0 under water), beta its slope,
// t the water's clock (anim_time_), W the open sea's wind (m/s), drift the wind summed over time (EnvState::water_drift).
// brk (optional): 0..1, how hard a front breaks here now (the spray's emitter).
inline float eta(glm::vec2 xz, float z0, float beta, float t, float W, glm::vec2 drift, float* brk = nullptr) {
    if (brk) *brk = 0.0f;
    const float H0 = h0(W), R = reach(W);
    const float b = std::max(beta, 0.004f);
    const float D = -z0 / b, h = std::max(-z0, 0.0f);
    if (D > 1.2f * R + 12.0f) return 0.0f;
    const float dk = deep_k(xz);
    const float kd = 1.0f - smooth((3.0f * H0 + 1.0f) * dk, (6.0f * H0 + 2.0f) * dk, h);
    if (kd <= 0.0f) return 0.0f;
    const float plx = noise(xz, 0.0225f, drift * 0.03f), ply = phase(xz), lb = lobe(xz);
    float e = 0.0f;
    for (int j = 0; j < 4; ++j) {
        const float c = (float(j) + 0.5f) * 0.25f;
        const float msk = 0.6f + 0.4f * (1.0f - smooth(0.03f, 0.25f, std::abs(plx - c)));
        const float cyc = 0.05f * t + ply + c, n = std::floor(cyc), tau = 20.0f * (cyc - n);
        const glm::vec2 wv = wave(n, j, xz);
        const float hv = msk * H0 * (0.75f + 0.5f * h21(glm::vec2(n, float(j) + 17.0f))) * wv.x;
        const float Rw = R * wv.y;
        const float Rv = run_up(hv, b) * lb;
        if (tau < kIn + 1.6f && h > 0.0f) {
            const float u = std::min(tau / kIn, 1.0f), Df = Rw * (1.0f - u) * (1.0f - u), d = D - Df;
            if (d >= -6.0f && d <= 16.0f) {
                const float k_in = smooth(Rw, 0.8f * Rw, Df) * (1.0f - smooth(kIn, kIn + 1.6f, tau));
                const float Hs = hv * std::clamp(std::pow(3.0f * hv / std::max(h, 0.05f), 0.25f), 1.0f, 1.5f);
                const float hb = Hs / 0.78f;
                const float bk = smooth(1.15f * hb, 0.85f * hb, h);
                const float sp = smooth(0.45f, 1.0f, hb / std::max(h, 0.01f));
                const float wb = std::clamp(1.0f + 1.2f * h, 1.0f, 5.0f), wf = wb * (0.9f + (0.16f - 0.9f) * sp);
                const float yu = std::exp(-(d * d) / (d >= 0.0f ? wb * wb : wf * wf));
                const float lt = std::clamp(0.8f + 1.5f * h, 0.8f, 3.0f);
                const float yb = smooth(-0.15f, 0.32f, d) * std::exp(-std::max(d - 0.22f, 0.0f) / lt);
                const float head = std::min(0.24f, 0.30f * hv) * smooth(0.0f, 0.13f, h);
                const float Hc = Hs + (std::min(Hs, std::max(head, h * (0.55f + 0.23f * h / hb))) - Hs) * bk;
                e = std::max(e, k_in * Hc * (yu + (yb - yu) * bk));
                // (breaking: the crest at the break and the bore's face, in its first metres)
                if (brk) *brk = std::max(*brk, k_in * smooth(0.7f, 1.05f, hb / std::max(h, 0.01f)) * std::exp(-std::abs(d) / 0.8f) * std::min(Hc / 0.4f, 1.0f));
            }
        }
        if (tau >= kIn) {
            const float v = (tau - kIn) / kSwash;
            float ze = 0.0f;
            if (v < kUp)       { const float a = 1.0f - v / kUp; ze = Rv * (1.0f - a * a); }
            else if (v < 1.0f) { const float a = (v - kUp) / (1.0f - kUp); ze = Rv * (1.0f - a * a); }
            if (ze > 0.0f && z0 < ze && z0 > -0.5f) {
                float th = std::min((0.28f + (0.12f - 0.28f) * std::clamp((v - kUp) / (1.0f - kUp), 0.0f, 1.0f)) * (ze - std::max(z0, 0.0f)), 0.18f);
                const float xe = (ze - z0) / b;
                const float push = smooth(0.0f, 0.035f, v) * (1.0f - smooth(0.05f, 0.46f, v));
                th += std::min(0.16f, 0.22f * hv) * push * smooth(0.0f, 0.30f, xe) * (1.0f - smooth(0.30f, 1.45f, xe));
                e = std::max(e, z0 >= 0.0f ? z0 + th : th * std::clamp(1.0f + z0 / 0.5f, 0.0f, 1.0f));
            }
        }
    }
    return e * kd;
}

}  // namespace vibe::surf
