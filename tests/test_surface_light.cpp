// The light on a surface (shaders/surface_light.glsl): the formulas the raymarched ground and the deferred pass share,
// compiled here as they stand, against the copies each pass had before (2026-12-20, "rground"). A formula that both
// passes need lives in that file once; these tests pin that the move changed nothing where the copies agreed, and the
// one rule that was unified (the mesh road's sky under a near shadow takes the ground's blocker-distance rule).
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

using Catch::Approx;

namespace surface_light {
// GLSL's types and built-ins, non-template, so the shader's double literals convert as GLSL reads them: as float.
struct vec3 {
    float x = 0, y = 0, z = 0;
    vec3() = default;
    explicit vec3(float s) : x(s), y(s), z(s) {}
    vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
};
inline vec3 operator+(vec3 a, vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline vec3 operator-(vec3 a, vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline vec3 operator*(vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline vec3 operator*(float s, vec3 a) { return a * s; }
inline float max(float a, float b) { return std::max(a, b); }
inline float min(float a, float b) { return std::min(a, b); }
inline float abs(float a) { return std::fabs(a); }
inline float sqrt(float a) { return std::sqrt(a); }
inline float pow(float a, float b) { return std::pow(a, b); }
inline float clamp(float x, float a, float b) { return std::clamp(x, a, b); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline vec3 mix(vec3 a, vec3 b, float t) { return a + (b - a) * t; }
inline float smoothstep(float e0, float e1, float x) { float t = clamp((x - e0) / (e1 - e0), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
inline float dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline vec3 normalize(vec3 a) { return a * (1.0f / std::sqrt(dot(a, a))); }
inline vec3 max(vec3 a, vec3 b) { return {max(a.x, b.x), max(a.y, b.y), max(a.z, b.z)}; }
// The scene block's fields the file reads (scene_ubo.glsl), as .rgb / .a / .xyzw.
struct S4 { vec3 rgb{}; float a = 0, x = 0, y = 0, z = 0, w = 0; };
struct Scene {
    S4 sun_color, sky_color, rt_params2, terrain_extra, terrain_rt_extra, grass_rm_params2, crater_info, sky_canopy, sky_ground;
    S4 sky_sh[9];
} scene;
#include "../shaders/surface_light.glsl"
}  // namespace surface_light

namespace {
using namespace surface_light;
void defaults() {
    scene = Scene{};
    scene.sun_color.rgb = vec3(1.0f, 0.95f, 0.9f); scene.sun_color.a = 4.0f;
    scene.sky_color.rgb = vec3(0.3f, 0.4f, 0.6f);
    scene.rt_params2.w = 0.5f;
    scene.terrain_extra.x = 1.0f;
    scene.terrain_rt_extra.z = 0.0f;
    scene.grass_rm_params2.w = 1.0f;
    scene.sky_canopy.rgb = vec3(0.05f, 0.08f, 0.03f);
    scene.sky_sh[0].rgb = vec3(0.3f, 0.35f, 0.45f);
}
}  // namespace

TEST_CASE("the sun's penumbra is the cone both passes traced before", "[surface_light]") {
    defaults();
    for (float curve : {0.0f, 0.5f, 1.0f}) {
        scene.rt_params2.w = curve;
        for (float soft : {0.004f, 0.016f, 0.05f})
            for (float t : {0.0f, 0.5f, 3.0f, 11.0f, 20.0f, 31.0f, 50.0f, 200.0f}) {
                // (dl_vis.glsl as it was)
                float scale = std::pow(std::max(t * 0.1f, 0.0f), 1.0f + 2.0f * curve);
                float pen_hi = soft * mix(6.0f, 1.5f, smoothstep(12.0f, 30.0f, t));
                float old = std::clamp(soft * scale * 0.6f, soft * 0.25f, std::max(pen_hi, soft * 0.25f));
                CHECK(sl_sun_penumbra(soft, t) == Approx(old).epsilon(1e-5));
            }
    }
}

TEST_CASE("the ground's sun cosine is the ground's and the mesh road's old formula", "[surface_light]") {
    defaults();
    const vec3 nm = normalize(vec3(0.1f, 1.0f, 0.05f));
    const vec3 nf = normalize(vec3(-0.3f, 1.0f, 0.2f));
    for (float contrast : {1.0f, 1.3f, 2.0f})
        for (float ly : {0.05f, 0.2f, 0.6f})
            for (float d : {5.0f, 80.0f, 300.0f}) {
                scene.terrain_extra.x = contrast;
                const vec3 L = normalize(vec3(0.6f, ly, -0.3f));
                // (deferred_lighting.frag's mesh road as it was)
                float wf = smoothstep(0.08f, 0.45f, L.y) * (1.0f - smoothstep(40.0f, 160.0f, d));
                vec3 ns = normalize(mix(nm, nf, wf));
                float rdif = clamp((dot(ns, L) + 0.12f) / 1.12f, 0.0f, 1.0f) * smoothstep(-0.03f, 0.05f, dot(nm, L));
                rdif = std::pow(rdif, std::max(0.25f, contrast));
                CHECK(sl_ground_cos(nf, nm, L, d) == Approx(rdif).margin(1e-5));
            }
    // turned from the sun at the landscape's scale: no sun, whatever the fine relief does
    CHECK(sl_ground_cos(vec3(0, 1, 0), normalize(vec3(-1, 0.2f, 0)), normalize(vec3(1, 0.1f, 0)), 10.0f) == 0.0f);
}

TEST_CASE("a near shadow takes the sky by the ground's rule, facing the sun or turned away", "[surface_light]") {
    defaults();
    // facing the sun: a blocker counts in full within 10 m, not at all beyond 40 m
    CHECK(sl_shadow_sky_k(5.0f, 0.8f) == Approx(1.0f));
    CHECK(sl_shadow_sky_k(25.0f, 0.8f) > 0.2f);
    CHECK(sl_shadow_sky_k(45.0f, 0.8f) == Approx(0.0f));
    // turned away: 3 .. 10 m (a face turned away cannot see the part of the sky the blocker stands in)
    CHECK(sl_shadow_sky_k(2.0f, -0.4f) == Approx(1.0f));
    CHECK(sl_shadow_sky_k(12.0f, -0.4f) == Approx(0.0f));
    // nothing found (the deferred pass's 1e9): no sky taken
    CHECK(sl_shadow_sky_k(1e9f, 0.8f) == Approx(0.0f));
    // the open share: up to 70 % gone under the shadow, the bounce rays' floor 0.25, the smaller of the two
    CHECK(sl_ground_sky_open(0.0f, 1.0f) == Approx(1.0f));
    CHECK(sl_ground_sky_open(1.0f, 1.0f) == Approx(0.30f));
    CHECK(sl_ground_sky_open(0.0f, 0.0f) == Approx(0.25f));
    // what the sky hides under leaves comes back as the canopy's light; in the open none of it
    const vec3 sky(0.3f, 0.35f, 0.45f);
    CHECK(sl_ground_sky(sky, 1.0f, 1.0f, 1.0f).y == Approx(0.35f));
    CHECK(sl_ground_sky(sky, 0.5f, 0.30f, 1.0f).y == Approx(0.35f * 0.15f + 0.08f * 0.70f * 0.5f));
    CHECK(sl_ground_sky(sky, 0.5f, 0.30f, 0.0f).y == Approx(0.35f * 0.15f));      // (the mesh road: no leaves' light under a roof)
}

TEST_CASE("the contrast curve and the wet film are the ground's and the mesh road's old text", "[surface_light]") {
    defaults();
    CHECK(sl_ground_contrast_k(0.3f, 0.1f, 1.0f) == 1.0f);      // (slider at 1: no curve)
    scene.grass_rm_params2.w = 1.25f;
    const float piv = 0.12f * dot(scene.sun_color.rgb * scene.sun_color.a * 0.45f + scene.sky_color.rgb * 0.35f, vec3(0.2126f, 0.7152f, 0.0722f));
    for (float lum : {0.01f, 0.1f, 0.4f, 1.5f})
        for (float alb : {0.05f, 0.15f, 0.8f}) {
            // (the mesh road as it was: asphalt's brightness under the same light)
            float rel = std::max(lum, 1e-5f) * std::min(1.0f, 0.15f / std::max(alb, 1e-4f)) / piv;
            float old = std::clamp(std::pow(rel, 0.25f * (rel < 1.0f ? 0.3f : 1.0f)), 0.15f, 4.0f);
            CHECK(sl_ground_contrast_k(lum, alb, 1.0f) == Approx(old).epsilon(1e-5));
        }
    // water's Fresnel: 0.02 head on, 1 at grazing
    CHECK(sl_wet_fresnel(1.0f) == Approx(0.02f));
    CHECK(sl_wet_fresnel(0.0f) == Approx(1.0f));
    // the mirrored sky near a hidden sun is dimmed to a tenth; away from it untouched
    const vec3 L(0, 1, 0);
    CHECK(sl_wet_sky(vec3(1.0f), L, L, 0.0f).x == Approx(0.1f));
    CHECK(sl_wet_sky(vec3(1.0f), vec3(1, 0, 0), L, 0.0f).x == Approx(1.0f));
    CHECK(sl_shadow_union(0.5f, 0.5f) == Approx(0.75f));
    CHECK(sl_ao_final(0.2f) == Approx(1.0f));      // ('AO final strength' 0: the default since "rsky")
}
