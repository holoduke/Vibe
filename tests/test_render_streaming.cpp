#include <catch2/catch_test_macros.hpp>

#include "engine/footprint_bounds.h"
#include "engine/render_upload.h"
#include "engine/shelter_refresh.h"
#include "engine/veg_groups.h"

#include <algorithm>
#include <vector>

using namespace vibe;

// Exercise the actual temporal shader helpers with both depth conventions.
namespace temporal {
using glm::abs;
using glm::length;
using glm::max;
using glm::smoothstep;
using glm::vec3;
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
