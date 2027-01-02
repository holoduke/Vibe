// Who stands keeps standing while he is told to walk at a pace of nothing (src/npc/still_hold.h).
#include <catch2/catch_test_macros.hpp>

#include "npc/still_hold.h"

using namespace vibe::npc;

namespace {
View person(Pose pose, float speed, uint8_t style = 0) { View v; v.id = 7; v.kind = Kind::Person; v.pose = pose; v.speed = speed; v.style = style; return v; }
}  // namespace

TEST_CASE("still hold: a few frames of walking at no pace are not shown, a real step is at once", "[stillhold]") {
    StillHold h; const float dt = 1.0f / 60.0f;
    for (int i = 0; i < 60; ++i) { View v = person(Pose::Stand, 0.0f, 9); CHECK_FALSE(h.update(v, dt)); }
    for (int i = 0; i < 6; ++i) { View v = person(Pose::Walk, 0.0f); CHECK(h.update(v, dt)); CHECK(v.pose == Pose::Stand); CHECK(v.style == 9); }
    { View v = person(Pose::Stand, 0.144f, 9); CHECK_FALSE(h.update(v, dt)); CHECK(v.pose == Pose::Stand); }
    { View v = person(Pose::Walk, 0.6f); CHECK_FALSE(h.update(v, dt)); CHECK(v.pose == Pose::Walk); }
    { View v = person(Pose::Walk, 0.0f); CHECK_FALSE(h.update(v, dt)); CHECK(v.pose == Pose::Walk); }      // (on his way: a stop in it is his own)
}

TEST_CASE("still hold: told to walk for longer, turning or moved he walks; something to do is never held", "[stillhold]") {
    const float dt = 1.0f / 60.0f; const auto stood = [&] { StillHold h; for (int i = 0; i < 60; ++i) { View v = person(Pose::Stand, 0.0f); h.update(v, dt); } return h; };
    { StillHold h = stood(); int held = 0; for (int i = 0; i < 120; ++i) { View v = person(Pose::Walk, 0.05f); held += h.update(v, dt); } CHECK(held >= 34); CHECK(held <= 37); }
    { StillHold h = stood(); View v = person(Pose::Walk, 0.0f); v.yaw = 0.3f; CHECK_FALSE(h.update(v, dt)); }
    { StillHold h = stood(); View v = person(Pose::Walk, 0.1f); v.pos.x = 0.1f; CHECK_FALSE(h.update(v, dt)); }
    { StillHold h = stood(); View v = person(Pose::Run, 0.0f); CHECK_FALSE(h.update(v, dt)); }
    { StillHold h = stood(); View v = person(Pose::Walk, 0.0f); v.act = Act::PickUp; CHECK_FALSE(h.update(v, dt)); }
    { StillHold h = stood(); View v = person(Pose::Walk, 0.0f); v.id = 8; CHECK_FALSE(h.update(v, dt)); }      // (somebody else in his place)
}
