// What is in the player's hands (src/game/weapon_select.h): 2 / 3 / 4, empty hands with 0, the ring of the mouse
// wheel, the controller's tap and hold.
#include <catch2/catch_test_macros.hpp>

#include "game/weapon_select.h"

using namespace vibe::game;

TEST_CASE("station: picking up a gun unlocks just its slot, including on the wheel", "[weapon][police_station]") {
    Inventory inv{false};
    REQUIRE(inv.empty());
    CHECK_FALSE(inv.take(1));
    CHECK_FALSE(inv.take(5));
    REQUIRE(inv.take(3));
    CHECK_FALSE(inv.take(3));
    CHECK_FALSE(inv.starter);
    WeaponChoice pistol{3,false};
    CHECK(weapon_pick(pistol,1,inv) == pistol);
    CHECK(weapon_pick(pistol,2,inv) == pistol);
    CHECK(weapon_pick(pistol,4,inv) == pistol);
    CHECK(weapon_cycle(pistol,1,inv).away);
    CHECK(weapon_cycle(pistol,-1,inv).away);
    CHECK(weapon_cycle(pistol,2,inv) == pistol);
    REQUIRE(inv.take(4));
    CHECK(weapon_cycle(pistol,1,inv).weapon == 4);
    CHECK(weapon_cycle(pistol,-2,inv).weapon == 4);
    REQUIRE(inv.take(2));
    CHECK_FALSE(inv.has(1));
    CHECK(weapon_cycle(pistol,-1,inv).weapon == 2);
    inv = Inventory{false};
    CHECK(inv.empty());
    CHECK(inv.available(3));
}

TEST_CASE("weapons: a number takes that weapon, 0 puts it away and brings the same one back", "[weapon][holster]") {
    WeaponChoice c;
    REQUIRE(c.weapon == 2); REQUIRE_FALSE(c.away);
    REQUIRE(weapon_pick(c, 0) == c);
    c = weapon_pick(c, 2);
    REQUIRE(c.weapon == 2); REQUIRE_FALSE(c.away);
    c = weapon_toggle_away(c);
    REQUIRE(c.away); REQUIRE(c.weapon == 2);           // (the rifle is what comes back)
    c = weapon_toggle_away(c);
    REQUIRE_FALSE(c.away); REQUIRE(c.weapon == 2);
    c = weapon_toggle_away(c);
    c = weapon_pick(c, 1);                              // a number while the hands are empty: that one in the hand
    REQUIRE_FALSE(c.away); REQUIRE(c.weapon == 1);
    c = weapon_pick(c, 7);                              // no such weapon: nothing changes
    REQUIRE(c.weapon == 1);
}

TEST_CASE("weapons: wheel and pad skip the disabled laser in both directions", "[weapon][holster]") {
    WeaponChoice c;
    for (int step : {1, -1, 6, -6}) {
        c = WeaponChoice{};
        const int expected[] = {3, 4, 0, 1, 2};
        for (int i = 0; i < 5; ++i) {
            c = weapon_cycle(c, step);
            REQUIRE(c.weapon != 0);
            REQUIRE((c.away ? 0 : c.weapon) == expected[step > 0 ? i : (8 - i) % 5]);
            REQUIRE(weapon_pick(c, 0) == c);
        }
    }
}

TEST_CASE("weapons: the controller's button - a tap is the next, a hold puts away once", "[weapon][holster]") {
    PadTapHold p;
    const float dt = 1.0f / 60.0f;
    // a tap: down for 0.1 s, the release says 1
    int got = 0;
    for (int i = 0; i < 6; ++i) got += p.step(true, dt);
    REQUIRE(got == 0);
    REQUIRE(p.step(false, dt) == 1);
    REQUIRE(p.step(false, dt) == 0);
    // a hold: 2 at kPadHold, once, and nothing on the release
    int twos = 0, ones = 0;
    for (int i = 0; i < 60; ++i) { const int r = p.step(true, dt); twos += r == 2; ones += r == 1; }
    REQUIRE(twos == 1); REQUIRE(ones == 0);
    REQUIRE(p.step(false, dt) == 0);
    // the hold's moment: not before kPadHold
    PadTapHold q; float t = 0.0f; int at = -1;
    for (int i = 0; i < 60 && at < 0; ++i) { t += dt; if (q.step(true, dt) == 2) at = i; }
    REQUIRE(t >= kPadHold - 1e-4f);
    REQUIRE(t < kPadHold + 2.0f * dt);
}
