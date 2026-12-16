#include <catch2/catch_test_macros.hpp>

#include "engine/footprint_bounds.h"
#include "engine/render_upload.h"
#include "engine/veg_groups.h"

#include <algorithm>
#include <vector>

using namespace vibe;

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
