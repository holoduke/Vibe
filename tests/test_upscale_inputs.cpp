// What the upscalers are told about the picture (engine/upscale_inputs.h): the direction of the motion, the
// sub-pixel offset, the camera cut. Until 2026-12-06 both FSR paths got the motion the wrong way round.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "engine/upscale_inputs.h"
#include "engine/upscale_plan.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/performance_budget.h"
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>

using namespace vibe;
using Catch::Approx;

TEST_CASE("display FPS uses measured generation and respects refresh and legacy settings", "[upscale]") {
    using namespace perf;
    CHECK(render_budget_ms(180, true, 180, 2.f) == Approx(1000.f / 90.f));
    CHECK(render_budget_ms(180, true, 180, 1.f) == Approx(1000.f / 180.f));
    CHECK(render_budget_ms(180, true, 120, 2.f) == Approx(1000.f / 60.f));
    CHECK(render_budget_ms(90, false, 180, 2.f) == Approx(1000.f / 90.f));
    CHECK(render_budget_ms(0, true, 180, 0.f) == 0.f);
    CHECK(render_budget_ms(60, true, 180, 10.f) == Approx(1000.f / 15.f));
}

TEST_CASE("lighting adapts before expensive resolution changes and recovers gradually", "[upscale]") {
    using namespace perf;
    for (int p : {0, 1, 2}) {
        const auto off = light_samples({0, 0, 0}, p);
        CHECK(off.sun + off.ao + off.gi == 0);
        const auto low = light_samples({1, 1, 1}, p);
        CHECK(low.sun + low.ao + low.gi == 3);
    }
    Controller c;
    upscale_plan::ScaleSteps steps{{0.5f, 9.f}, {0.75f, 8.f}};
    for (int i=0; i<5; ++i) CHECK(c.tick(.1f, 13.f, 11.f, true, steps) == 0.f);
    CHECK(c.pressure == 0);
    c.tick(.1f, 13.f, 11.f, true, steps);
    CHECK(c.pressure == 1);
    float changed = 0.f;
    for (int i=0; i<50; ++i) changed += c.tick(.1f, 13.f, 11.f, true, steps);
    CHECK(c.pressure == 2);
    CHECK(changed == Approx(.5f));
    for (int i=0; i<140; ++i) CHECK(c.tick(.1f, 8.f, 11.f, true, steps) == 0.f);
    CHECK(c.pressure == 0);
    for (int i=0; i<50; ++i) changed += c.tick(.1f, 8.f, 11.f, true, steps);
    CHECK(changed == Approx(1.25f));
    CHECK(light_samples({40, 8, 8}, 2).gi == 1);
    // under way a sharper picture waits; standing still, or after long enough, it comes
    Controller m;
    for (int i=0; i<300; ++i) CHECK(m.tick(.1f, 5.f, 11.f, true, steps, false) == 0.f);
    CHECK(m.tick(.1f, 5.f, 11.f, true, steps, true) == .75f);
    Controller n;
    float later = 0.f;
    for (int i=0; i<460; ++i) later += n.tick(.1f, 5.f, 11.f, true, steps, false);
    CHECK(later == Approx(.75f));
    // much room: straight to the size that fits, not one by one
    using namespace upscale_plan;
    CHECK(scale_steps({2560, 1440}, {1280, 720}, .5f, 6.f, 16.f).up.scale == .75f);
}

TEST_CASE("upscale: DLSS clip history cancels both sample offsets and keeps real camera motion", "[upscale]") {
    using namespace upscale_inputs;
    DlssCameraHistory history;
    const glm::mat4 proj = glm::perspective(1.0f, 2.0f, 0.05f, 50000.0f);
    auto sample = [&](uint64_t frame, float x, glm::vec2 jitter, bool reset = false) {
        glm::mat4 p = proj;
        p[2][0] += jitter.x;
        p[2][1] += jitter.y;
        return history.advance(frame, unjittered_projection(p, jitter),
            glm::translate(glm::mat4(1.0f), glm::vec3(-x, 0.0f, 0.0f)), reset);
    };
    const glm::dvec4 point = glm::dmat4(proj) * glm::dvec4(0.0, 0.0, -4.0, 1.0);
    CHECK(sample(0, 10000.0f, {0.0005f, -0.001f}) == glm::dmat4(1.0));
    const auto still = sample(1, 10000.0f, {-0.0004f, 0.0009f}) * point;
    CHECK(still.x == Approx(0.0).margin(1e-8));
    CHECK(still.y == Approx(0.0).margin(1e-8));
    const auto moved = sample(2, 10001.0f, {0.0001f, 0.0008f}) * point;
    CHECK(moved.x == Approx(proj[0][0]));
    CHECK(moved.y == Approx(0.0).margin(1e-8));
    CHECK(sample(4, 10005.0f, {0, 0}) == glm::dmat4(1.0));
    CHECK(sample(5, 20000.0f, {0, 0}, true) == glm::dmat4(1.0));
}

TEST_CASE("upscale startup: automatic GPU selection applies before loading frame generation", "[upscale]") {
    using namespace upscale_plan;
    // A profile last saved with FSR must not block automatic DLSS-G.
    CHECK(request_dlss_fg(true, true, true, 1, 1));
    CHECK(request_dlss_fg(true, true, false, 0, 1));
    CHECK_FALSE(request_dlss_fg(true, true, true, 2, 0));
    CHECK_FALSE(request_dlss_fg(true, false, true, 2, 1));
    CHECK_FALSE(request_dlss_fg(false, true, true, 1, 1));
    CHECK_FALSE(request_dlss_fg(false, true, false, 2, 1));
    CHECK(request_dlss_fg(false, true, true, 2, 1));
    CHECK(automatic_backend(true, true) == 2);
    CHECK(automatic_backend(true, false) == 1);
    CHECK(automatic_backend(false, true) == 1);
    CHECK(render_scale(0.5f, true, automatic_backend(true, true), 0.77f) == Approx(0.5f));
    CHECK(render_scale(0.5f, true, automatic_backend(true, false), 0.77f) == Approx(0.77f));
}

TEST_CASE("upscale: automatic fallback preserves Ray Reconstruction on a round trip", "[upscale]") {
    for (bool requested : {false, true}) {
        RtSettings s;
        s.dlss_rr = requested;
        s.dlss_fg = 1;
        s.fg_enabled = false;
        s.fsr2_enabled = false;
        upscale_plan::apply_automatic(s, true, false);  // NVIDIA without the plugin
        CHECK(s.fsr2_enabled);
        CHECK(s.fsr_backend == 1);
        CHECK(s.fg_enabled);
        CHECK(s.dlss_rr == requested);
        upscale_plan::apply_automatic(s, false, false); // same profile on a different GPU
        CHECK(s.fsr_backend == 1);
        CHECK(s.dlss_rr == requested);
        upscale_plan::apply_automatic(s, true, true);
        CHECK(s.fsr_backend == 2);
        CHECK(s.dlss_rr == requested);
        CHECK(s.dlss_fg == 1);
    }
}

TEST_CASE("upscale: use timed present counts across focus and mode changes", "[upscale]") {
    upscale_plan::PresentRate rate;
    float ratio = 0.0f;
    CHECK_FALSE(rate.sample(0.0, 40, ratio));
    CHECK_FALSE(rate.sample(0.5, 2, ratio));
    CHECK(rate.fps == 0.0f);
    CHECK(rate.sample(1.0, 2, ratio));
    CHECK(rate.fps == Approx(4.0f));
    CHECK(ratio == Approx(2.0f));
    CHECK_FALSE(rate.sample(1.5, 1, ratio));
    CHECK(rate.sample(2.0, 1, ratio));
    CHECK(rate.fps == Approx(2.0f));
    CHECK(ratio == Approx(1.0f));
    rate = {};
    CHECK_FALSE(rate.sample(20.0, 400, ratio));
    CHECK(rate.fps == 0.0f);
    CHECK(rate.sample(21.25, 2, ratio));
    CHECK(rate.fps == Approx(1.6f));
}

TEST_CASE("upscale inputs: the sub-pixel sequence covers the pixel and averages to its centre", "[upscale]") {
    using namespace upscale_inputs;
    const float w = 1280.0f, h = 720.0f;
    double sx = 0.0, sy = 0.0;
    int left = 0, top = 0;
    for (uint64_t f = 0; f < 16; ++f) {
        const V2 j = jitter_ndc(f, 16, 1.0f, w, h);
        const V2 p = jitter_pixels(j.x, j.y, w, h);       // in render pixels
        CHECK(std::abs(p.x) <= 0.5f);                     // never leaves the pixel
        CHECK(std::abs(p.y) <= 0.5f);
        sx += p.x; sy += p.y;
        left += p.x < 0.0f; top += p.y < 0.0f;
    }
    CHECK(std::abs(sx / 16.0) < 0.04);                    // the resolved picture does not shift
    CHECK(std::abs(sy / 16.0) < 0.04);
    CHECK(left >= 7); CHECK(left <= 9);                   // both halves of the pixel are sampled
    CHECK(top >= 6); CHECK(top <= 10);
    // the sequence repeats, strength scales it, strength 0 is no offset at all
    CHECK(jitter_ndc(3, 16, 1.0f, w, h).x == jitter_ndc(19, 16, 1.0f, w, h).x);
    CHECK(jitter_ndc(3, 16, 0.5f, w, h).y == Approx(0.5f * jitter_ndc(3, 16, 1.0f, w, h).y));
    CHECK(jitter_ndc(3, 16, 0.0f, w, h).x == 0.0f);
    // an SDK upscaler: longer the more it enlarges
    CHECK(jitter_phases(1280.0f, 1280.0f) == 8);
    CHECK(jitter_phases(2560.0f, 1280.0f) == 32);
    CHECK(jitter_phases(2560.0f, 100.0f) == 64);
    // the built-in TAA moves the projection only as the resolving pass, and only when asked
    CHECK(taa_jitter_on(true, 1.0f, true));
    CHECK_FALSE(taa_jitter_on(false, 1.0f, true));
    CHECK_FALSE(taa_jitter_on(true, 0.0f, true));
    CHECK_FALSE(taa_jitter_on(true, 1.0f, false));        // TAAU
}

TEST_CASE("upscale inputs: FSR finds a moving pixel's history where the pixel was", "[upscale]") {
    using namespace upscale_inputs;
    const float w = 1280.0f, h = 720.0f;
    // a point that was at pixel (100, 200) and is at (110, 195) now; the engine's motion is current - previous, in uv
    const V2 prev{ 100.0f / w, 200.0f / h }, cur{ 110.0f / w, 195.0f / h };
    const V2 motion{ cur.x - prev.x, cur.y - prev.y };
    const V2 hist = fsr_history_uv(cur, motion, fsr_motion_scale(w, h), w, h);
    CHECK(hist.x == Approx(prev.x).margin(1e-6));
    CHECK(hist.y == Approx(prev.y).margin(1e-6));
    // ... and the scale as it was (+size) looked on the other side, twice the motion away
    const V2 wrong = fsr_history_uv(cur, motion, V2{ w, h }, w, h);
    CHECK(wrong.x * w == Approx(120.0f).margin(1e-3));
    CHECK(wrong.y * h == Approx(190.0f).margin(1e-3));
    // DLSS takes the same direction, in parts of the picture
    CHECK(dlss_motion_scale().x == -1.0f);
    CHECK(dlss_motion_scale().y == -1.0f);
}

TEST_CASE("upscale inputs: the sub-pixel offset in render pixels", "[upscale]") {
    using namespace upscale_inputs;
    // the projection's offset j moves the picture by -j in NDC: half a pixel to the left is jitter = +1 / width
    const V2 j = jitter_pixels(1.0f / 1280.0f, -1.0f / 720.0f, 1280.0f, 720.0f);
    CHECK(j.x == Approx(-0.5f));
    CHECK(j.y == Approx(0.5f));
    CHECK(jitter_pixels(0.0f, 0.0f, 1280.0f, 720.0f).x == 0.0f);
}

TEST_CASE("upscale inputs: a camera cut starts the history again", "[upscale]") {
    using namespace upscale_inputs;
    const float dt = 1.0f / 60.0f;
    CHECK(camera_cut(false, 0.0f, 0.0f, 0.0f, dt));            // no frame before
    CHECK_FALSE(camera_cut(true, 0.0f, 0.0f, 0.0f, dt));       // standing still
    CHECK_FALSE(camera_cut(true, 1.0f, 0.0f, 0.5f, dt));       // a car at 240 km/h
    CHECK_FALSE(camera_cut(true, 12.0f, 0.0f, 0.0f, dt));      // an aircraft at 720 m/s
    CHECK_FALSE(camera_cut(true, 0.0f, 130.0f, 0.0f, dt));     // the rocket at 7.8 km/s
    CHECK_FALSE(camera_cut(true, 70.0f, 0.0f, 0.0f, 0.1f));    // the aircraft over one very slow frame
    CHECK(camera_cut(true, 900.0f, 0.0f, 400.0f, dt));         // travel to another place
    CHECK(camera_cut(true, 0.0f, 0.0f, 250.0f, dt));           // a respawn 250 m away
    CHECK_FALSE(camera_cut(true, 30.0f, 0.0f, 0.0f, dt));      // a short hop keeps most of the view
    // free flight high up (40 m/s x height / 60, three times that with the burst key): never a cut, at any frame rate
    for (float h : { 18000.0f, 37000.0f, 120000.0f, 1.0e6f })
        for (float fdt : { 1.0f / 180.0f, 1.0f / 60.0f, 1.0f / 20.0f }) {
            const float v = 120.0f * std::min(h / 60.0f, 2000.0f);
            CHECK_FALSE(camera_cut(true, 0.7f * v * fdt, 0.7f * v * fdt, 0.0f, fdt, h));
        }
    CHECK(camera_cut(true, 20000.0f, 0.0f, 0.0f, dt, 37000.0f));       // travel from up there to another place
}

TEST_CASE("compose reads only the selected ready output, including first-frame fallback", "[upscale]") {
    using namespace upscale_plan;
    for (int mask = 0; mask < 16; ++mask) {
        const bool dlss = mask & 1, fsr3 = mask & 2, fsr2 = mask & 4, taau = mask & 8;
        const Source local = taau ? Source::Taau : Source::Taa;
        const Source fallback = fsr2 ? Source::Fsr2 : local;
        for (int backend = 0; backend < 3; ++backend) {
            CAPTURE(mask, backend);
            CHECK(frame_source(false, backend, dlss, fsr3, fsr2, taau) == local);
            auto src = frame_source(true, backend, dlss, fsr3, fsr2, taau);
            CHECK(external(src) == (fsr2 || (dlss && backend == 2) || (fsr3 && backend == 1)));
            if (backend == 0) CHECK(src == fallback);
            if (backend == 1) CHECK(src == (fsr3 ? Source::Fsr3 : fallback));
            if (backend == 2) CHECK(src == (dlss ? Source::Dlss : fallback));
        }
    }
}

TEST_CASE("real output dimensions gate SDK dispatch and fallback images", "[upscale]") {
    using namespace upscale_plan;
    constexpr Size screen{1919, 1079};
    CHECK(resolve(2, true, false, false) == 1);
    CHECK(render_scale(1.25f, true, kNone, 0.77f) == 1.25f);
    CHECK(render_scale(0.4f, true, 2, 0.77f) == 0.5f);
    CHECK(render_scale(0.4f, false, 2, 0.77f) == 0.4f);
    CHECK((scaled({1, 1}, 0.1f) == Size{1, 1}));
    const Size half = scaled(screen, 0.5f);
    CHECK((half == Size{960, 540}));
    CHECK(dlss_size(half, screen));
    CHECK_FALSE(dlss_size({959, 540}, screen));
    CHECK_FALSE(dlss_size({960, 539}, screen));
    auto pending = frame_plan({959, 540}, screen, true, 2, true);
    CHECK(pending.needs_fsr2(true, true));
    CHECK(pending.source(true, true, true) == Source::Fsr2);
    CHECK(pending.source(true, true, false) == Source::Taau);

    for (int backend : {0, 1, 2}) {
        for (Size input : {scaled(screen, 1.25f), Size{1920, 1079}, Size{1919, 1080}}) {
            const auto plan = frame_plan(input, screen, true, backend, true);
            CHECK_FALSE(plan.needs_fsr2(true, true));
            CHECK(plan.source(true, true, true) == Source::Taa);
        }
        for (Size input : {half, screen}) {
            for (int mask = 0; mask < 32; ++mask) {
                bool enabled = mask & 1, dlss = mask & 2, fsr3 = mask & 4, fsr2 = mask & 8, taau = mask & 16;
                const auto plan = frame_plan(input, screen, enabled, backend, taau);
                const auto expected = frame_source(enabled, backend, dlss, fsr3, fsr2, taau);
                CAPTURE(backend, mask);
                CHECK(plan.source(dlss, fsr3, fsr2) == expected);
                CHECK(plan.needs_fsr2(dlss, fsr3) ==
                      (frame_source(enabled, backend, dlss, fsr3, true, taau) == Source::Fsr2));
            }
        }
    }
}

TEST_CASE("auto resolution budgets actual pixels and skips duplicate steps", "[upscale]") {
    using namespace upscale_plan;
    constexpr Size out{3440, 1440};
    constexpr float floor = render_scale(0.5f, true, 1, 0.77f);
    const auto at_floor = scale_steps(out, scaled(out, floor), floor, 28.f, 16.f);
    CHECK(at_floor.down.scale == 0.f);
    CHECK(at_floor.up.scale == 0.85f);
    const auto over = scale_steps(out, out, floor, 24.f, 16.f);
    CHECK(over.down.scale == floor);
    CHECK(over.up.scale == 0.f);
    const auto fit = scale_steps(out, out, floor, 19.f, 16.f);
    CHECK(fit.down.scale == 0.85f);
    CHECK(fit.down.ms == Approx(19.f * (0.25f + 0.75f * 0.85f * 0.85f)));
    CHECK(scale_steps(out, scaled(out, 1.25f), floor, 19.f, 16.f).down.scale == 1.f);
    CHECK(scale_steps(out, scaled(out, .4f), .5f, 10.f, 16.f).up.scale == .5f);
    CHECK(scale_steps(out, out, 1.f, 40.f, 16.f).down.scale == 0.f);

    for (Size screen : {Size{1, 1}, Size{7, 3}, Size{1279, 719}, Size{3840, 2160}}) {
        for (float minimum : {.5f, .66f, .77f, 1.f}) {
            for (int pct = 40; pct <= 200; ++pct) {
                const auto input = scaled(screen, std::max(minimum, pct / 100.f));
                const auto steps = scale_steps(screen, input, minimum, 30.f, 16.f);
                if (steps.up.scale) {
                    CHECK(steps.up.scale >= minimum);
                    CHECK(scaled(screen, steps.up.scale).pixels() > input.pixels());
                }
                if (steps.down.scale) {
                    CHECK(steps.down.scale >= minimum);
                    CHECK(scaled(screen, steps.down.scale).pixels() < input.pixels());
                }
            }
        }
    }
}

TEST_CASE("the first display-sized colour pass handles spatial scaling exactly once", "[upscale]") {
    using namespace upscale_plan;
    using Stage = SpatialResolve;
    constexpr Size screen{1919, 1079};
    for (int mask = 0; mask < 8; ++mask) {
        const bool dof = mask & 1, blur = mask & 2, glare = mask & 4;
        const Stage first = dof ? Stage::DepthOfField : blur ? Stage::MotionBlur :
                            glare ? Stage::GlareCopy : Stage::Compose;
        for (auto source : {Source::Taa, Source::Taau, Source::Fsr2, Source::Fsr3, Source::Dlss}) {
            for (float scale : {0.5f, 0.77f, 1.f, 1.25f, 2.5f}) {
                CAPTURE(mask, scale);
                const auto stage = spatial_resolve(source, scaled(screen, scale), screen, dof, blur, glare);
                CHECK(stage == (source == Source::Taa && scale != 1.f ? first : Stage::None));
            }
        }
    }
}

// FSR 3's masks (shaders/upscale_mask.glsl, compiled here as it stands): what counts as "drawn without
// motion" by comparing the picture before and after the effects pass, and how strongly water is marked.
#include <glm/glm.hpp>
namespace upscale_mask_glsl {
using glm::abs;
using glm::clamp;
using glm::max;
using glm::vec3;
#include "../shaders/upscale_mask.glsl"
}

TEST_CASE("upscale masks: an effect marks its pixel by how much of it changed, never fully", "[upscale]") {
    using namespace upscale_mask_glsl;
    const float scale = 2.0f, cap = 0.9f;
    const glm::vec3 wall(0.2f, 0.18f, 0.15f);
    // nothing drawn: nothing marked - on a dark, a bright and a black pixel
    CHECK(upscale_mask_reactive(wall, wall, scale, cap) == 0.0f);
    CHECK(upscale_mask_reactive(glm::vec3(30.0f), glm::vec3(30.0f), scale, cap) == 0.0f);
    CHECK(upscale_mask_reactive(glm::vec3(0.0f), glm::vec3(0.0f), scale, cap) == 0.0f);
    // a flame of 40 and thick smoke over the wall are both at the cap, and the cap is under 1
    CHECK(upscale_mask_reactive(wall, glm::vec3(40.0f, 20.0f, 5.0f), scale, cap) == cap);
    CHECK(upscale_mask_reactive(wall, glm::vec3(0.02f), scale, cap) == cap);
    CHECK(cap < 1.0f);
    // thin smoke (a tenth of the way to grey 0.5) marks a little; more smoke marks more
    auto smoke = [&](float a) { return upscale_mask_reactive(wall, glm::mix(wall, glm::vec3(0.5f), a), scale, cap); };
    CHECK(smoke(0.1f) > 0.02f);
    CHECK(smoke(0.1f) < 0.35f);
    for (float a = 0.0f; a < 0.95f; a += 0.05f) CHECK(smoke(a + 0.05f) >= smoke(a));
    // the same effect over a pixel 50 times brighter marks about as much (the colours are brought under 1 first)
    CHECK(upscale_mask_reactive(glm::vec3(0.5f), glm::vec3(1.0f), scale, cap) > 0.3f);
    CHECK(upscale_mask_reactive(glm::vec3(25.0f), glm::vec3(50.0f), scale, cap) < 0.1f);      // (both are "white": hardly a change to see)
    // a black pixel's rounding noise marks nothing worth the name
    CHECK(upscale_mask_reactive(glm::vec3(0.0f), glm::vec3(0.0005f), scale, cap) < 0.03f);
    // water: strongest at the eye, falling with distance, never above the strength, off at 0
    CHECK(upscale_mask_water(0.0f, 0.5f) == 0.5f);
    CHECK(upscale_mask_water(30.0f, 0.5f) < upscale_mask_water(10.0f, 0.5f));
    CHECK(upscale_mask_water(300.0f, 0.5f) < 0.01f);
    CHECK(upscale_mask_water(5.0f, 0.0f) == 0.0f);
}
