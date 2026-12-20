#include "engine/part_blas_rule.h"

#include <catch2/catch_test_macros.hpp>

using namespace vibe::partblas;

TEST_CASE("part BLAS compaction: only structures of some size are asked", "[rt][part_blas]") {
    CHECK_FALSE(worth_asking(0));
    CHECK_FALSE(worth_asking(kAskBytes - 1));
    CHECK(worth_asking(kAskBytes));
    CHECK(worth_asking(4u << 20));
}

TEST_CASE("part BLAS compaction: a copy must give back a quarter and a few kilobytes", "[rt][part_blas]") {
    CHECK_FALSE(worth_copying(100000, 0));            // no answer
    CHECK_FALSE(worth_copying(100000, 100000));       // nothing saved
    CHECK_FALSE(worth_copying(100000, 120000));       // larger: never
    CHECK_FALSE(worth_copying(100000, 80000));        // a fifth: not worth a second structure
    CHECK(worth_copying(100000, 75000));              // a quarter
    CHECK(worth_copying(100000, 50000));
    CHECK_FALSE(worth_copying(20000, 14000));         // 30 %, but under kMinSavedBytes
    CHECK(worth_copying(40000, 30000));               // a quarter and 10 000 bytes
    // (no overflow at sizes far past any structure's)
    CHECK(worth_copying(1ull << 40, 1ull << 39));
}
