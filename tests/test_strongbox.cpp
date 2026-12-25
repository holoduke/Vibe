// The metal box in the old cabin (game/strongbox.h; the pistol in it: game/inventory.h).
#include <catch2/catch_test_macros.hpp>
#include "game/inventory.h"
#include "game/strongbox.h"
#include <cmath>
using vibe::game::Strongbox;
using Did = Strongbox::Did;

namespace { bool run(Strongbox& b, float s, bool away = false) { bool shut = false; for (float t = 0; t < s; t += 1.f/60) shut |= b.step(1.f/60, away); return shut; } }

TEST_CASE("the metal box: opened, seen from above, the pistol taken", "[strongbox]") {
    Strongbox b;
    CHECK(b.lid_deg() == 0.f); CHECK(std::abs(b.latch_deg()) < .01f); CHECK_FALSE(b.busy());
    CHECK(b.use(true) == Did::Opened);
    CHECK(b.busy());
    CHECK(b.use(true) == Did::Nothing);            // nothing is taken through a shut lid
    run(b, Strongbox::kLatch * .9f);
    CHECK(b.lid_deg() == 0.f); CHECK(b.latch_deg() > 100.f);      // the latches first
    run(b, 1.6f);
    CHECK(b.view() == 1.f); CHECK(std::abs(b.lid_deg() - Strongbox::kOpenDeg) < 1.f);
    CHECK(b.use(true) == Did::Took);
    CHECK(b.use(true) == Did::Nothing);            // not twice
    run(b, .5f); CHECK(b.view() == 1.f);           // the empty cloth is seen for a moment
    run(b, 1.5f); CHECK_FALSE(b.busy());
    CHECK(b.use(false) == Did::Shut);
    CHECK(run(b, 1.f)); CHECK(b.lid_deg() == 0.f); CHECK(std::abs(b.latch_deg()) < .01f);
}

TEST_CASE("the metal box: walking on ends the look, the lid moves without a jump", "[strongbox]") {
    Strongbox b;
    b.use(true); run(b, 2.f);
    b.step(1.f/60, true); run(b, 1.f);
    CHECK_FALSE(b.busy()); CHECK(b.open);
    CHECK(b.use(true) == Did::Looked);
    Strongbox c; c.use(true);
    float last = 0.f, most = 0.f;
    for (int i = 0; i < 300; ++i) { c.step(1.f/120, false); most = std::max(most, std::abs(c.lid_deg() - last)); last = c.lid_deg(); }
    CHECK(most < 2.6f);                            // degrees in 1/120 s
}

TEST_CASE("the metal box's pistol is its own, saved with the others", "[strongbox]") {
    vibe::game::Inventory i;
    CHECK(i.box_pistol()); CHECK(i.take_box_pistol()); CHECK_FALSE(i.box_pistol()); CHECK_FALSE(i.take_box_pistol());
    CHECK_FALSE(i.taken & ~vibe::game::Inventory::stands);
    CHECK(i.available(3)); CHECK(i.available(3, true));      // the station's and the range's still lie there
    vibe::game::Inventory lost{false};
    CHECK(lost.empty()); lost.take_box_pistol(); CHECK(lost.has(3)); CHECK_FALSE(lost.has(2));
}
