#include "engine/range_alloc.h"

#include <catch2/catch_test_macros.hpp>

using vibe::RangeAlloc;

TEST_CASE("RangeAlloc: first fit, release merges neighbours", "[range_alloc]") {
    RangeAlloc a;
    a.reset(100);
    const uint32_t r0 = a.alloc(10), r1 = a.alloc(20), r2 = a.alloc(30);
    REQUIRE(r0 == 0);
    REQUIRE(r1 == 10);
    REQUIRE(r2 == 30);
    REQUIRE(a.used() == 60);
    REQUIRE(a.alloc(41) == RangeAlloc::kFail);      // 40 left
    a.release(r1, 20);
    REQUIRE(a.alloc(15) == 10);                       // first fit: the hole
    a.release(10, 15);
    a.release(r0, 10);
    a.release(r2, 30);
    REQUIRE(a.used() == 0);
    REQUIRE(a.free_ranges() == 1);                    // all merged back into one
    REQUIRE(a.alloc(100) == 0);
}

TEST_CASE("RangeAlloc: zero and failed ranges are no-ops", "[range_alloc]") {
    RangeAlloc a;
    a.reset(8);
    REQUIRE(a.alloc(0) == RangeAlloc::kFail);
    a.release(RangeAlloc::kFail, 4);
    REQUIRE(a.used() == 0);
    REQUIRE(a.alloc(8) == 0);
    REQUIRE(a.alloc(1) == RangeAlloc::kFail);
}

TEST_CASE("RangeAlloc: grow adds room at the end, joined to a free tail", "[range_alloc]") {
    RangeAlloc a;
    a.reset(100);
    const uint32_t r0 = a.alloc(60);
    REQUIRE(a.alloc(50) == RangeAlloc::kFail);        // 40 left
    a.grow(200);
    REQUIRE(a.capacity() == 200);
    REQUIRE(a.used() == 60);
    REQUIRE(a.free_ranges() == 1);                    // the old tail and the new room are one
    REQUIRE(a.alloc(140) == 60);
    a.grow(150);                                      // (never shrinks)
    REQUIRE(a.capacity() == 200);
    a.release(r0, 60);
    a.release(60, 140);
    REQUIRE(a.used() == 0);
    REQUIRE(a.free_ranges() == 1);
}

TEST_CASE("range_grow_capacity: a quarter more, room for the need, never past the maximum", "[range_alloc]") {
    using vibe::range_grow_capacity;
    REQUIRE(range_grow_capacity(1000, 10, 4000) == 1250);       // a quarter
    REQUIRE(range_grow_capacity(1000, 400, 4000) == 1800);      // twice the need when that is more
    REQUIRE(range_grow_capacity(3800, 10, 4000) == 4000);       // the maximum
    REQUIRE(range_grow_capacity(4000, 10, 4000) == 4000);       // already there: no growth
    REQUIRE(range_grow_capacity(2, 0, 100) == 3);               // always grows while it may
    REQUIRE(range_grow_capacity(0xF0000000u, 0x40000000u, 0xFFFFFFFFu) == 0xFFFFFFFFu);   // no 32-bit wrap
    // from the start size to what a forest view needed: never more than a quarter over the use
    uint32_t cap = 512u << 10, grows = 0;
    while (cap < 2412559u) { cap = range_grow_capacity(cap, 2000, 4u << 20); ++grows; }
    REQUIRE(cap <= 2412559u + 2412559u / 4u);
    REQUIRE(grows <= 8);
}
