#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/clipmap_scroll.h"
#include "engine/face_morph_cache.h"
#include "engine/stream_retire.h"
#include "engine/garden_stream.h"
#include "engine/vehicle_ground_patch.h"
#include "engine/footprint_bounds.h"
#include "engine/render_upload.h"
#include "engine/shelter_refresh.h"
#include "engine/veg_groups.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using namespace vibe;

// Compile the same pure functions used in compose and exposure fusion.
namespace display_response {
using glm::abs;
using glm::clamp;
using glm::dot;
using glm::max;
using glm::min;
using glm::smoothstep;
using glm::vec3;
using glm::mat3;
using glm::pow;
#include "../shaders/compose_response.glsl"
#include "../shaders/compose_hdr.glsl"

// A flat, neutral patch has identical average and centre luma. Evaluate
// the three exposures of ltm_lum.comp and their weights in ltm_base.comp
// with the standard settings, then add a constant veil across the ramp.
TEST_CASE("A shadow crossing a bright reflection keeps its tonal order", "[renderer]") {
    auto luma = [](float light) {
        return std::pow(glm::clamp(fitted_response(vec3(light)).x, 0.f, 1.f), 1.f / 2.2f);
    };
    REQUIRE(local_tone_weight(.3f, .3f) == 1.f);
    REQUIRE(local_tone_weight(0.f, .8f) == 0.f);
    for (float glow : {0.f, .3f, .75f, 1.f, 2.f}) {
        float previous = 0.f;
        for (float light = .01f; light < 16.f; light *= 1.05f) {
            float sum = 0.f, weight = 0.f;
            for (float ev : {-1.5f, 0.f, 1.5f}) {
                float y = luma(light * std::exp2(ev));
                float w = std::exp(-12.5f * (y - .5f) * (y - .5f)) + 1e-5f;
                sum += w * y;
                weight += w;
            }
            float gain = sum / (weight * luma(light));
            float strength = .5f * local_tone_weight(light, light + glow);
            float pixel = luma(light + glow) * std::pow(gain, strength);
            REQUIRE(pixel >= previous - 1e-5f);
            previous = pixel;
        }
    }
}

TEST_CASE("the picture's contrast: deeper shadows, brighter highlights, no tone lost or turned round", "[compose][contrast]") {
    for (float mid : { .03f, .1f, .2f }) for (float amount : { .5f, 1.f, 2.f }) {
        float last = 0.f;
        for (float y = 1e-5f; y <= 1.f; y *= 1.02f) {
            const float o = film_contrast(vec3(y), mid, amount, 1.f).x;
            CHECK(o >= last); CHECK(o <= 1.0001f);
            if (y < mid * .5f) CHECK(o < y);
            if (y > mid * 2.f) CHECK(o >= y);
            last = o;
        }
        CHECK(std::abs(film_contrast(vec3(mid), mid, amount, 1.f).x - mid) < 1e-4f);
    }
    CHECK(film_contrast(vec3(.004f), .02f, 1.f, 0.f).x == Catch::Approx(.004f));      // (a dark night: its shadows stay)
    CHECK(film_contrast(vec3(.02f, .2f, .5f), .1f, 0.f, 1.f) == vec3(.02f, .2f, .5f));
}

TEST_CASE("HDR10 preserves shadow steps, sky paper white and the display peak", "[renderer]") {
    auto encode10 = [](float nits) {
        return int(std::round(1023.f * hdr_encode_pq(vec3(nits)).x));
    };
    REQUIRE(encode10(0.f) == 0);
    REQUIRE(encode10(100.f) == 520);
    REQUIRE(encode10(1000.f) == 769);
    REQUIRE(encode10(10000.f) == 1023);
    REQUIRE(hdr_display_nits(vec3(1.f), 200.f, 1.f).x == Catch::Approx(200.f).margin(.01f));
    REQUIRE(hdr_display_nits(vec3(1.f), 200.f, 5.f).x == Catch::Approx(1000.f).margin(.01f));
    int previous = 0;
    for (float light : {.0001f, .001f, .002f, .01f, .18f, 1.f, 5.f, 16.f}) {
        auto nits = hdr_display_nits(fitted_response(vec3(light)), 200.f, 5.f);
        REQUIRE(glm::length(nits - vec3(nits.x)) < .001f);
        int code = encode10(nits.x);
        REQUIRE(code > previous);
        REQUIRE(code <= 769);
        previous = code;
    }
}

TEST_CASE("Fitted tone response resolves near-black stops and keeps the shoulder", "[renderer]") {
    REQUIRE(fitted_response(vec3(0.f)).x == 0.f);
    float previous = 0.f;
    for (float x = .00001f; x < 64.f; x *= 1.12f) {
        float value = fitted_response(vec3(x)).x;
        REQUIRE(value > previous);
        previous = value;
    }
    REQUIRE(fitted_response(vec3(.002f)).x > .0005f);
    REQUIRE(fitted_response(vec3(1.f)).x == Catch::Approx(.619f).margin(.005f));
    REQUIRE(fitted_response(vec3(4.f)).x == Catch::Approx(.91f).margin(.005f));
}

TEST_CASE("Colour grading preserves luma and hue as saturated channels approach the display limits", "[renderer]") {
    const vec3 luma(.2126f, .7152f, .0722f);
    const vec3 mild(.31f, .4f, .37f);
    REQUIRE(glm::length(grade_to_gamut(mild, dot(mild, luma)) - mild) < 1e-6f);
    for (vec3 rgb : {vec3(1.3f, .8f, .1f), vec3(.1f, .8f, -.34f), vec3(.04f, -.01f, .01f),
                     vec3(1.03f, .99f, .96f), vec3(0.f), vec3(1.f)}) {
        float y = dot(rgb, luma);
        vec3 out_rgb = grade_to_gamut(rgb, y);
        REQUIRE(min(out_rgb.r, min(out_rgb.g, out_rgb.b)) >= 0.f);
        REQUIRE(max(out_rgb.r, max(out_rgb.g, out_rgb.b)) <= 1.f);
        REQUIRE(dot(out_rgb, luma) == Catch::Approx(y).margin(2e-6f));
        REQUIRE(glm::length(glm::cross(rgb - y, out_rgb - y)) < 2e-6f);
        REQUIRE(dot(rgb - y, out_rgb - y) >= 0.f);
    }
}

TEST_CASE("Sharpening leaves fine ramps intact and attenuates isolated bright and dark pixels", "[renderer]") {
    REQUIRE(sharpen_gain(vec3(.2f), vec3(.8f), vec3(.15f), vec3(.25f)) == 1.f);
    REQUIRE(sharpen_gain(vec3(.9f), vec3(.4f), vec3(.1f), vec3(.9f)) < .05f);
    REQUIRE(sharpen_gain(vec3(.1f), vec3(3.6f), vec3(.1f), vec3(.9f)) < .05f);
}

TEST_CASE("Sun shafts grow monotonically as openings widen and account for volumetric fog", "[renderer]") {
    for (bool fog : {false, true}) {
        REQUIRE(shaft_scatter(0.f, fog) == 0.f);
        for (int i = 1; i <= 24; ++i)
            REQUIRE(shaft_scatter(i / 24.f, fog) > shaft_scatter((i - 1) / 24.f, fog));
    }
    REQUIRE(shaft_scatter(1.f, true) < shaft_scatter(1.f, false));
}
} // namespace display_response

// Exercise the actual temporal shader helpers with both depth conventions.
namespace temporal {
using glm::abs;
using glm::length;
using glm::max;
using glm::mix;
using glm::smoothstep;
using glm::vec3;
using glm::vec4;
namespace reversed {
constexpr float DZ_CLEAR = 0.f;
#include "../shaders/temporal_history.glsl"
}
namespace standard {
constexpr float DZ_CLEAR = 1.f;
#include "../shaders/temporal_history.glsl"
}
}

TEST_CASE("Temporal history distinguishes silhouettes from distant coplanar surfaces", "[renderer][taa]") {
    using namespace temporal;
    for (int i = 0; i <= 256; ++i) {
        float z = i / 256.f;
        CHECK(reversed::history_depth_gap(z, z) == 0.f);
        CHECK(reversed::history_depth_gap(z, .25f) == standard::history_depth_gap(1.f-z, .75f));
    }
    // The difference between these representable depths vanishes in 1 - z.
    CHECK(reversed::history_depth_gap(.00003f, .000030001f) > 0.f);
    CHECK(reversed::history_depth_gap(.5f, .01f) > .92f);
    CHECK(reversed::history_depth_gap(.01f, .012f) < .55f);
    const glm::vec3 lo(0.f), hi(1.f);
    CHECK(reversed::history_confidence(hi, hi, hi, hi) == 1.f);
    CHECK(reversed::history_confidence(hi, lo, lo, lo) < .16f);
    CHECK(reversed::history_confidence(hi, lo, lo, hi * 8.f) == 1.f);
}

// The built-in TAA with the sub-pixel offset on (taa.frag): the weight of the history as the shader
// multiplies it together - base (0.9 inside the box) x motion fade x confidence.
TEST_CASE("TAA history weighs 0.9 only inside the neighbourhood box and never in fast motion", "[renderer][taa]") {
    using namespace temporal::reversed;
    const glm::vec3 lo(0.f), hi(1.f);
    const float base = 0.306f, in_box = 0.9f;
    // a history `gap` half box diagonals outside the box (0 = inside), moving `px` pixels a frame
    auto weight = [&](float box_weight, float gap, float px) {
        const glm::vec3 clipped = hi;
        const glm::vec3 history = hi + glm::vec3(gap * 0.5f);      // (half the diagonal of the unit box is 0.866 = |(0.5, 0.5, 0.5)|)
        const float b = box_weight > 0.f ? history_base_weight(base, history_in_box_weight(box_weight, px), history, clipped, lo, hi) : base;
        return b * history_motion_fade(px) * history_confidence(history, clipped, lo, hi);
    };
    // standing still, the history inside this frame's neighbourhood: the high weight (edges add up)
    CHECK(weight(in_box, 0.f, 0.f) == Catch::Approx(0.9f));
    CHECK(history_base_weight(base, in_box, glm::vec3(0.4f), glm::vec3(0.4f), lo, hi) == Catch::Approx(0.9f));
    // half a box diagonal outside: no more than the plain weight ...
    CHECK(weight(in_box, 0.51f, 0.f) <= base + 1e-6f);
    // ... and from there on exactly what it was before the rule (a shadow that moved, the weapon in the hand)
    for (float g = 0.51f; g < 4.f; g += 0.25f)
        CHECK(weight(in_box, g, 0.f) == Catch::Approx(weight(0.f, g, 0.f)).margin(1e-6));
    CHECK(weight(in_box, 2.1f, 0.f) == Catch::Approx(base * 0.15f).margin(1e-4));
    // motion: the heavy weight only while the picture all but stands - all of it under a quarter pixel a
    // frame, from 1.25 pixels exactly the weight without the rule; no history at all from 3.5 pixels
    CHECK(weight(in_box, 0.f, 0.2f) == Catch::Approx(0.9f));
    CHECK(weight(in_box, 0.f, 0.75f) < 0.9f);
    CHECK(weight(in_box, 0.f, 0.75f) > weight(0.f, 0.f, 0.75f));
    for (float m = 1.25f; m < 4.f; m += 0.25f) CHECK(weight(in_box, 0.f, m) == Catch::Approx(weight(0.f, 0.f, m)).margin(1e-6));
    CHECK(history_in_box_weight(in_box, 0.f) == in_box);
    CHECK(history_in_box_weight(in_box, 1.25f) == 0.f);
    CHECK(weight(in_box, 0.f, 3.5f) == 0.f);
    CHECK(weight(in_box, 0.f, 20.f) == 0.f);
    // more gap or more motion never means more history
    float last = 1.f;
    for (float g = 0.f; g < 3.f; g += 0.1f) { const float a = weight(in_box, g, 0.f); CHECK(a <= last + 1e-6f); last = a; }
    last = 1.f;
    for (float m = 0.f; m < 5.f; m += 0.25f) { const float a = weight(in_box, 0.f, m); CHECK(a <= last + 1e-6f); last = a; }
    // a base above the box weight is never lowered by the rule
    CHECK(history_base_weight(0.95f, in_box, hi, hi, lo, hi) == Catch::Approx(0.95f));
    // The Catmull-Rom read of the history: at a texel centre it is that texel (a still picture is
    // not filtered at all), the weights always add up to 1, and half-way it is the symmetric cubic.
    const glm::vec4 w0 = history_cubic_weights(0.f);
    CHECK(w0.x == 0.f); CHECK(w0.y == 1.f); CHECK(w0.z == 0.f); CHECK(w0.w == 0.f);
    for (float f = 0.f; f <= 1.f; f += 0.125f) {
        const glm::vec4 w = history_cubic_weights(f);
        CHECK(w.x + w.y + w.z + w.w == Catch::Approx(1.f).margin(1e-6));
    }
    const glm::vec4 wh = history_cubic_weights(0.5f);
    CHECK(wh.x == Catch::Approx(-0.0625f)); CHECK(wh.y == Catch::Approx(0.5625f));
    CHECK(wh.z == Catch::Approx(0.5625f)); CHECK(wh.w == Catch::Approx(-0.0625f));
}

TEST_CASE("Shelter scrolling reuses the same physical cell and never leaves old stripes", "[renderer][terrain]") {
    using namespace vibe::shelter;
    struct Cell { glm::ivec2 world{0}; int frame = -100; };
    std::vector<Cell> image(side * side);
    glm::vec2 last(0);
    int next = 0, frame = 0;
    auto visit = [&](glm::ivec2 metres, bool reuse = true) {
        glm::vec2 corner(metres);
        const auto update = plan(corner, last, reuse, next);
        const auto offset = glm::ivec2(corner / texel);
        int rays = 0;
        // Simulate the dispatched rows, then verify every texel against
        // its absolute world coordinate, including negative corners.
        for (int row = 0; row < update.rows; ++row) {
            int y = row + (update.rows == side ? 0 : update.first);
            for (int x = 0; x < side; ++x) {
                glm::ivec2 p = (glm::ivec2(x, y) - update.origin) & (side - 1);
                const auto old = p + update.shift;
                bool scheduled = y >= update.first && y < update.first + band;
                if (!scheduled && unsigned(old.x) < side && unsigned(old.y) < side) continue;
                image[y * side + x] = {offset + p, frame};
                ++rays;
            }
        }
        int stale = 0;
        for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
            glm::ivec2 world = offset + glm::ivec2(x,y);
            auto wrap = [](int v) { return (v % side + side) % side; };
            const auto& cell = image[wrap(world.y) * side + wrap(world.x)];
            if (world != cell.world || frame - cell.frame > 3) ++stale;
        }
        REQUIRE(stale == 0);
        last = corner;
        next = update.next;
        ++frame;
        return rays;
    };
    REQUIRE(visit({-64,-64}, false) == side * side);
    REQUIRE(visit({-64,-64}) == side * band);
    REQUIRE(visit({-48,-64}) == side * band + 32 * (side - band));
    for (int i = 0; i < 16; ++i) {
        visit({-48 + i*16, -64 + i*16});
        visit({-64 + i*16, -64 + i*16});
    }
    REQUIRE(visit({-800, 880}) == side * side);
    REQUIRE(visit({-800, 880}, false) == side * side);
}

TEST_CASE("Async group reuse requires an unchanged view and clean slot", "[renderer][streaming]") {
    veggroups::AsyncView saved;
    saved.groups = 2;
    auto next = saved;
    render::InstanceChanges changes;
    auto reusable = [&] { return changes.empty() && next == saved; };
    REQUIRE(reusable());
    next.planes[4].w = 0.0001f;
    REQUIRE_FALSE(reusable());
    next = saved;
    next.eye_range.w = 1.0f;
    REQUIRE_FALSE(reusable());
    next = saved;
    ++next.groups;
    REQUIRE_FALSE(reusable());
    next = saved;
    changes.mark(1);
    REQUIRE_FALSE(reusable());
    changes.drain(2, [](uint32_t, uint32_t) {});
    REQUIRE(reusable());
}

TEST_CASE("Sparse changes upload only the last value of a streamed tree slot", "[renderer][streaming]") {
    render::InstanceChanges changes;
    std::vector<uint32_t> cpu(180000), gpu(cpu.size());
    auto set = [&](uint32_t i, uint32_t v) {
        changes.mark(i);
        cpu[i] = v;
    };
    uint32_t copied = 0, last_end = 0;
    auto write = [&](uint32_t first, uint32_t n) {
        REQUIRE(first >= last_end);
        REQUIRE(n > 0);
        REQUIRE(first + n <= cpu.size());
        std::copy_n(cpu.begin() + first, n, gpu.begin() + first);
        copied += n;
        last_end = first + n;
    };
    set(179999, 1);
    set(0, 3);
    set(179999, 0);
    set(179999, 4);
    changes.drain(uint32_t(cpu.size()), write);
    REQUIRE(copied == 2);
    REQUIRE(gpu == cpu);
    changes.drain(uint32_t(cpu.size()), write);
    REQUIRE(copied == 2);

    // Dense runs cross 64-bit word boundaries. Leave an individual hole
    // and change the slot immediately before and after the boundary.
    copied = last_end = 0;
    for (uint32_t i = 0; i < cpu.size(); ++i)
        if (i != 65) set(i, i + 2);
    changes.drain(uint32_t(cpu.size()), write);
    REQUIRE(copied == cpu.size());
    REQUIRE(gpu == cpu);

    // A replacement pool can be smaller and can reuse all the indices.
    changes.mark(64);
    changes.mark(6261);
    last_end = copied = 0;
    changes.drain(64, write);
    REQUIRE(copied == 0);
    changes.mark(63);
    changes.reset();
    changes.drain(64, write);
    REQUIRE(copied == 0);
}

TEST_CASE("Vegetation bounds stay current per in-flight slot after missed frames", "[renderer][streaming]") {
    render::InstanceChanges changes[2];
    veggroups::Cache boxes;
    auto update = [&](uint32_t count) {
        boxes.refresh(count, [](veggroups::Box& b, uint32_t i) {
            b.add(glm::vec4(float(i), 2, 0, 1), 2, 1, 1);
        }, [&](uint32_t g) { for (auto& pending : changes) pending.mark(g); });
    };
    std::vector<veggroups::Box> mirror[2];
    auto consume = [&](int slot) {
        auto& dst = mirror[slot];
        dst.resize(boxes.boxes.size());
        uint32_t copied = 0;
        changes[slot].drain(uint32_t(dst.size()), [&](uint32_t first, uint32_t n) {
            std::copy_n(boxes.boxes.begin() + first, n, dst.begin() + first);
            copied += n;
        });
        for (size_t i = 0; i < dst.size(); ++i) {
            REQUIRE(dst[i].lo == boxes.boxes[i].lo);
            REQUIRE(dst[i].hi == boxes.boxes[i].hi);
        }
        return copied;
    };

    update(129);
    REQUIRE(consume(0) == 2);
    update(129);
    REQUIRE(consume(0) == 0);
    update(130);
    REQUIRE(consume(0) == 1);
    REQUIRE(consume(1) == 2);
    boxes.touch(9);
    update(130);
    REQUIRE(consume(1) == 1);
    update(129);
    REQUIRE(consume(0) == 2);
    REQUIRE(consume(1) == 1);
    REQUIRE(consume(0) == 0);
    boxes.reset();
    update(129);
    REQUIRE(consume(1) == 2);
}

TEST_CASE("Frame uploads split large transfers without overlapping pages", "[renderer][streaming]") {
    using namespace vibe::render;
    uint64_t used = 0, previous_end = 0;
    auto upload = [&](uint64_t size) {
        uint64_t total = 0;
        stage_chunks(used, size, [&](uint64_t page, uint64_t at, uint64_t done, uint64_t n) {
            CHECK(page * upload_page_bytes + at >= previous_end);
            CHECK(at % 16 == 0);
            CHECK(at + n <= upload_page_bytes);
            CHECK(n > 0);
            CHECK(done == total);
            total += n;
            previous_end = page * upload_page_bytes + at + n;
        });
        REQUIRE(total == size);
        REQUIRE(used == previous_end);
    };
    upload(0);
    upload(12);
    upload(upload_page_bytes - 32);
    upload(180000 * 32);
    upload(64);
    upload(0);
    REQUIRE(used > 3 * upload_page_bytes);
}

TEST_CASE("Packed winter footprints keep every overlapping sole and its depth", "[renderer][terrain]") {
    glm::vec4 src[32]{}, packed[32]{}, box[4]{};
    for (int count = 0; count <= 32; ++count) {
        if (count) {
            const int i = (count * 13) % 32;
            src[i] = glm::vec4(-11.0f + count * 0.19f, count % 3, 0.3f * count, count / 32.0f);
        }
        const auto bounds = render::pack_footprints(src, packed, box);
        CHECK(bounds.w == float(count));
        CHECK((bounds.z < 0.f) == (count == 0));
        int i = 0;
        for (auto f : src) {
            if (f.w <= 0) continue;
            REQUIRE(packed[i] == f);
            auto b = box[i++ / 8];
            for (auto axis : {glm::vec2(0.245f, 0), glm::vec2(-0.245f, 0),
                              glm::vec2(0, 0.245f), glm::vec2(0, -0.245f)}) {
                const auto p = glm::vec2(f) + axis;
                const auto v = p - glm::vec2(bounds);
                CHECK(glm::dot(v, v) <= bounds.z);
                CHECK((p.x >= b.x && p.y >= b.y && p.x <= b.z && p.y <= b.w));
            }
        }
        CHECK(i == count);
    }
    for (auto& f : src) f.w = 0.0f;
    const auto empty = render::pack_footprints(src, packed, box);
    CHECK(empty.z < 0);
    CHECK(empty.w == 0);
}

TEST_CASE("Scrolled light and terrain windows shade each exposed texel once", "[renderer][terrain]") {
    const glm::ivec2 old(-7, 3);
    const int n = 8;
    for (int dy = -10; dy <= 10; ++dy) for (int dx = -10; dx <= 10; ++dx) {
        const auto now = old + glm::ivec2(dx, dy);
        int hit[n][n]{};
        int count = 0;
        clipmap::exposed_strips(old, now, n, [&](glm::ivec4 r) {
            REQUIRE((r.x < r.z && r.y < r.w && r.x >= now.x && r.z <= now.x + n &&
                     r.y >= now.y && r.w <= now.y + n));
            ++count;
            for (int y = r.y; y < r.w; ++y) for (int x = r.x; x < r.z; ++x)
                ++hit[y - now.y][x - now.x];
        });
        REQUIRE(count <= 2);
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x)
            REQUIRE(hit[y][x] == int(x + dx < 0 || x + dx >= n || y + dy < 0 || y + dy >= n));
    }
}

TEST_CASE("Overlapping, wrapped and repeated updates have one writer per physical block", "[renderer][terrain]") {
    clipmap::Updates updates;
    std::mt19937 rand(711);
    constexpr int n = 64;
    for (int pass = 0; pass < 100; ++pass) {
        updates.clear();
        std::vector<int> expected(2 * n*n), actual(2 * n*n);
        for (int i = 0; i < 32; ++i) {
            const int layer = i % 2;
            const int x = 4 * (int(rand() % 80) - 40), y = 4 * (int(rand() % 80) - 40);
            const int w = 4 * int(rand() % 9), h = 4 * int(rand() % 9);
            updates.wrap(layer, n, {x,y,x+w,y+h});
            if (i % 3 == 0) updates.wrap(layer, n, {x,y,x+w,y+h});
            for (int j = y; j < y+h; ++j) for (int k = x; k < x+w; ++k)
                expected[layer*n*n + ((j+n*4) % n)*n + (k+n*4) % n] = 1;
        }
        if (pass % 2) {
            updates.forget(0);
            std::fill_n(expected.begin(), n*n, 0);
        }
        for (auto r : updates.rects()) {
            const auto b = r.box;
            REQUIRE((b.x >= 0 && b.y >= 0 && b.z <= n && b.w <= n && b.x < b.z && b.y < b.w));
            REQUIRE(((b.x | b.y | b.z | b.w) & 3) == 0);
            for (int j = b.y; j < b.w; ++j) for (int k = b.x; k < b.z; ++k)
                ++actual[r.level*n*n + j*n + k];
        }
        REQUIRE(actual == expected);
        REQUIRE(updates.texels() == std::count(expected.begin(), expected.end(), 1));
    }
}

TEST_CASE("Consecutive terrain fill tiles coalesce without expanding the area", "[renderer][terrain]") {
    clipmap::Updates updates;
    for (int i = 0; i < 16; ++i) {
        const int x = (i % 8) * 256, y = (i / 8) * 256;
        updates.add(3, {x,y,x+256,y+256});
    }
    REQUIRE(updates.rects().size() == 1);
    REQUIRE(updates.rects().front().box == glm::ivec4(0,0,2048,512));
    REQUIRE(updates.texels() == 2048 * 512);
}

TEST_CASE("Shadow restore merges runs without dropping edge tiles or copying twice", "[renderer][shadow]") {
    for (const int n : { 31, 64, 127, 128, 161 }) {
        const int ts = (n + 63) / 64;
        std::vector<glm::ivec4> dirty{ {-8,-4,4,9}, {3,5,7,18}, {4,9,5,14},
            {9,1,n-1,13}, {n-1,n-2,n+4,n}, {n+4,0,n+8,8}, {0,20,n,23}, {6,1,6,9} };
        std::vector<int> expected(n*n), seen(n*n);
        for (const auto& r : dirty) {
            for (int y = std::max(0,r.y); y < std::min(n,r.w); ++y)
                for (int x = std::max(0,r.x); x < std::min(n,r.z); ++x)
                    expected[(y / ts)*n + x / ts] = 1;
        }
        clipmap::restore_tiles(n, dirty, [&](glm::ivec4 r) {
            REQUIRE((r.x >= 0 && r.y >= 0 && r.z <= n && r.w <= n && r.z > r.x && r.w > r.y));
            for (int y = r.y; y < r.w; ++y) for (int x = r.x; x < r.z; ++x) ++seen[y*n+x];
        });
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x)
            REQUIRE(seen[y*n+x] == expected[(y / ts)*n + x / ts]);
        dirty = { {0,0,n,n} };
        int count = 0;
        clipmap::restore_tiles(n, dirty, [&](glm::ivec4 r) {
            REQUIRE(r == glm::ivec4(0,0,n,n));
            ++count;
        });
        REQUIRE(count == 1);
    }
}

TEST_CASE("Morph selection considers the entire crowd and preserves speaker priority", "[renderer][face]") {
    struct Person { float d2; int id; };
    Person picked[4]{};
    int count = 0;
    for (int i = 99; i >= 1; --i) facemorph::consider(picked, count, Person{float(i / 2), i});
    facemorph::consider(picked, count, Person{-1.0f, 900});
    facemorph::consider(picked, count, Person{999.0f, 901});
    REQUIRE(count == 4);
    REQUIRE(picked[0].id == 900);
    for (int i = 1; i < 4; ++i) REQUIRE(picked[i].id == i);
}

TEST_CASE("Face morph output reuse includes scale, previous pose and physical region", "[renderer][face]") {
    facemorph::Region slots[2];
    float w[facemorph::kWeights]{}, prev[facemorph::kWeights]{};
    REQUIRE(slots[0].update(0, 1, w, prev));
    REQUIRE(slots[1].update(0, 1, w, prev));
    REQUIRE_FALSE(slots[0].update(0, 1, w, prev));
    w[71] = 0.3f;
    REQUIRE(slots[0].update(0, 1, w, prev));
    prev[71] = w[71];
    REQUIRE(slots[0].update(0, 1, w, prev));
    REQUIRE_FALSE(slots[0].update(0, 1, w, prev));
    REQUIRE(slots[0].update(0, 2, w, prev));
    REQUIRE(slots[0].update(1, 2, w, prev));
    REQUIRE(slots[1].update(0, 1, w, prev));
}

TEST_CASE("Late planters occupy stable slots before the woods pool", "[streaming]") {
    garden::LateSlots slots;
    CHECK(slots.claim(1) == UINT32_MAX);
    slots.reset(44000);
    CHECK(slots.claim(152) == 44000);
    CHECK(slots.claim(70) == 44152);
    CHECK(slots.claim(garden::LateSlots::capacity) == UINT32_MAX);
    CHECK(slots.claim(garden::LateSlots::capacity - 222) == 44222);
    CHECK(slots.claim(1) == UINT32_MAX);
    slots.reset(44222); // a manual replant includes all previous sidecars
    CHECK(slots.claim(1) == 44222);
}

TEST_CASE("Vehicle ground refresh tracks local edits separately from wheel coverage", "[streaming]") {
    using namespace vehicle_ground;
    const Source want{{-256.f,64.f},7,13.f,4,43,9};
    auto pending = want;
    pending.edited(-128.f,0.f,0.f,128.f);
    pending.edited(-300.f,-100.f,-230.f,-64.f);
    CHECK(pending.matches(want)); // outside by one metre
    pending.edited(-256.f,-63.f,-250.f,-63.f);
    CHECK_FALSE(pending.current(want)); // touches the outer row
    CHECK(covers(pending.centre, {-142.f,178.f}));
    CHECK_FALSE(covers(pending.centre, {-141.f,64.f}));
    CHECK_FALSE(covers(pending.centre, {-256.f,-51.f}));

    auto pre = want;
    pre.centre.x += 16.f;
    CHECK(pre.current(want));
    CHECK_FALSE(pre.matches(want));
    pre = want; ++pre.lists;
    CHECK_FALSE(pre.matches(want)); // same number of pads but different heights
    pre = want; ++pre.pads;
    CHECK_FALSE(pre.matches(want));
    pre = want; ++pre.chart;
    CHECK_FALSE(pre.matches(want));
    pre = want; ++pre.line;
    CHECK_FALSE(pre.matches(want)); // under a bridge instead of on it
    pre = want; pre.water += 1.f;
    CHECK_FALSE(pre.matches(want));
}

TEST_CASE("A vehicle patch keeps the kerb apron and ignores distant pad changes", "[streaming]") {
    using namespace vehicle_ground;
    struct Pad { float x0,z0,x1,z1,h0,h1; };
    std::vector<Pad> all{{5,5,50,50,2,4}, {130.5f,-50,182,40,4,8}, {-20,-145,8,-131,1,1}};
    Source want{{0,0},-1,12.f,0,all.size(),3};
    CachedSource<Pad> patch;
    patch.capture(want,all);
    REQUIRE(patch.local.size() == 2);
    CHECK(patch.local[0].h0 == 2);
    CHECK(patch.local[1].h1 == 8);
    all.push_back({500,501,600,601,12,12});
    ++want.lists;
    ++want.pads;
    patch.check_pads(want,all);
    CHECK(patch.matches(want));
    all[0].h1 += .25f;
    ++want.lists;
    patch.check_pads(want,all);
    CHECK_FALSE(patch.matches(want));
    patch.capture(want,all);
    CHECK(patch.matches(want));
    CHECK(patch.local[0].h1 == 4.25f);
}

TEST_CASE("Texture retirement observes upload completion and descriptor lifetime", "[renderer][streaming]") {
    auto signal = std::make_shared<std::atomic<bool>>(false);
    texstream::Retirement pending{0, signal}, bound{104};
    REQUIRE_FALSE(pending.ready(10000));
    signal->store(true);
    REQUIRE(pending.ready(101));
    REQUIRE_FALSE(bound.ready(103));
    REQUIRE(bound.ready(104));
}

TEST_CASE("Replaced texture reads release ready staging without waiting for older reads", "[renderer][streaming]") {
    std::promise<int> a, b, c;
    std::vector<std::future<int>> pending;
    for (auto* p : {&a, &b, &c}) pending.push_back(p->get_future());
    std::vector<int> discarded;
    auto discard = [&](int v) { discarded.push_back(v); };
    b.set_value(2);
    c.set_value(3);
    texstream::reap_reads(pending, false, discard);
    REQUIRE(pending.size() == 1);
    REQUIRE(discarded == std::vector<int>{2,3});
    a.set_value(1);
    texstream::reap_reads(pending, true, discard);
    REQUIRE(pending.empty());
    REQUIRE(discarded == std::vector<int>{2,3,1});
}

TEST_CASE("Colour fades from what is dark at night, lamps keep theirs", "[render][nighteyes]") {
    using namespace display_response;
    const glm::vec3 red(0.002f, 0.0002f, 0.0002f), lamp(3.0f, 1.5f, 0.5f);
    CHECK(night_eyes(red, 0.05f, 1.0f, 1.0f) == red);                    // (by day nothing changes)
    const auto dim = night_eyes(red, 0.0004f, 1.0f, 1.0f);
    CHECK(night_eyes(red, 0.0004f, 1.0f, 0.0f) == red);            // (nor in the deep shade of a wood by day, however dark it is metered)
    CHECK(dim.r / dim.b < 0.6f * red.r / red.b);
    CHECK(dim.r < red.r);                                          // (a red car goes dark first)
    CHECK(glm::distance(night_eyes(lamp, 0.0004f, 1.0f, 1.0f), lamp) < 1e-5f);
    const auto halo = film_halation(glm::vec3(0.5f), 0.05f);
    CHECK(halo.r > 2.0f * halo.g);
    CHECK(film_halation(glm::vec3(0.0f), 0.1f) == glm::vec3(0.0f));
    CHECK(film_halation(glm::vec3(0.5f), 2.0f) == glm::vec3(0.0f));      // (none on the lamp itself)
}
