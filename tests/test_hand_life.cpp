// The hands (anim/hand_sense.h, npc/hand_habits.h): a hand is told by where it is, its shapes go over into each other without a jump,
// and what people do with both hands stays before the belly, unhurried, with the hands where they belong to each other.
#include "anim/hand_sense.h"
#include "npc/hand_habits.h"

#include <catch2/catch_test_macros.hpp>

using namespace vibe;
namespace sn = vibe::anim::sense;
namespace hb = vibe::npc::habits;

namespace {
sn::Body standing() {
    sn::Body b; b.hips = { 0, 0.95f, 0 }; b.chest = { 0, 1.30f, 0 }; b.head = { 0, 1.60f, -0.02f };
    for (int s = 0; s < 2; ++s) { const float x = s ? 1.0f : -1.0f; b.shoulder[s] = { x * 0.18f, 1.42f, 0 }; b.elbow[s] = { x * 0.24f, 1.14f, 0.02f }; b.wrist[s] = { x * 0.26f, 0.88f, -0.04f }; b.hand[s] = { x * 0.26f, 0.80f, -0.05f }; }
    return b;
}
float most(const anim::HandPose& a, const anim::HandPose& b) { float m = 0; for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) m = std::max(m, std::abs(a.curl[f][j] - b.curl[f][j])); return m; }
}  // namespace

TEST_CASE("a hand is told by where it is", "[npc][hands]") {
    sn::Body b = standing();
    CHECK(sn::where(b, 0).w[sn::kAir] > 0.95f); CHECK(sn::where(b, 1).w[sn::kAir] > 0.95f);
    SECTION("on the hip") { b.hand[1] = { 0.17f, 1.00f, -0.03f }; b.wrist[1] = { 0.22f, 1.04f, 0.0f }; b.elbow[1] = { 0.40f, 1.16f, 0.08f }; CHECK(sn::where(b, 1).w[sn::kHip] > 0.8f); }
    SECTION("one in the other") { b.hand[0] = { -0.03f, 0.95f, -0.24f }; b.hand[1] = { 0.03f, 0.95f, -0.25f }; CHECK(sn::where(b, 0).w[sn::kOther] > 0.9f); CHECK(sn::where(b, 1).w[sn::kOther] > 0.9f); }
    SECTION("arms crossed") { b.elbow[1] = { 0.24f, 1.14f, -0.12f }; b.wrist[1] = { -0.02f, 1.16f, -0.24f }; b.hand[1] = { -0.14f, 1.18f, -0.20f }; b.hand[0] = { 0.20f, 1.18f, -0.12f }; CHECK(sn::where(b, 0).w[sn::kArm] > 0.8f); }
    SECTION("at the chin") { b.hand[1] = { 0.03f, 1.56f, -0.16f }; CHECK(sn::where(b, 1).w[sn::kChin] > 0.8f); }
    SECTION("on a thigh, seated") { b.seated = true; b.hand[0] = { -0.12f, 1.04f, -0.30f }; CHECK(sn::where(b, 0).w[sn::kThigh] > 0.8f); }
    SECTION("before the body, talking") { b.hand[0] = { -0.16f, 1.12f, -0.36f }; CHECK(sn::where(b, 0).w[sn::kAir] > 0.9f); }
}

TEST_CASE("hands that speak or rest never jump, and do something", "[npc][hands]") {
    sn::Body b = standing(); b.hand[0] = { -0.16f, 1.12f, -0.36f }; b.hand[1] = { 0.16f, 1.12f, -0.36f };
    for (uint32_t who : { 3u, 71u, 905u }) for (int place = 0; place < sn::kPlaces; ++place) for (int s = 0; s < 2; ++s) {
        sn::Where w; w.w[place] = 1.0f; anim::HandPose was{}; float fastest = 0, lo = 9, hi = -9; const float dt = 1.0f / 60.0f;
        for (int i = 0; i < 60 * 40; ++i) {
            const float t = float(i) * dt; const sn::Said h = sn::hand(b, w, who, s, t, 1.0f, anim::idle_hand(who, s, t, 1.0f));
            if (i) fastest = std::max(fastest, most(h.pose, was) / dt); was = h.pose; lo = std::min(lo, h.pose.curl[1][0]); hi = std::max(hi, h.pose.curl[1][0]);
            REQUIRE(std::abs(h.flex) < 0.4f); REQUIRE(std::abs(h.aside) < 0.3f);
        }
        INFO("person " << who << ", place " << place << ", side " << s << ": " << fastest << " rad/s, the middle finger " << lo << " .. " << hi);
        CHECK(fastest < 14.0f); CHECK(hi - lo > (place == sn::kAir ? 0.25f : 0.005f));
    }
}

TEST_CASE("the hands stay before the belly of somebody who leans back or turns", "[npc][hands]") {
    for (float lean : { -0.35f, 0.0f, 0.5f }) for (float yaw : { 0.0f, 1.2f, -2.5f }) {      // (radians back, to the left)
        const glm::mat3 Y(std::cos(yaw), 0, -std::sin(yaw), 0, 1, 0, std::sin(yaw), 0, std::cos(yaw)), X(1, 0, 0, 0, std::cos(lean), std::sin(lean), 0, -std::sin(lean), std::cos(lean));
        const glm::mat3 R = Y * X, T = hb::chest_frame(R, R * glm::vec3(0, 0.35f, 0));
        CHECK(std::abs(glm::determinant(T) - 1.0f) < 1e-3f);
        const glm::vec3 hand = T * glm::vec3(0, -0.235f, -0.30f), out = R * glm::vec3(0, 0, -1);
        CHECK(glm::dot(hand, out) > 0.28f); CHECK(std::abs(glm::dot(hand, R * glm::vec3(1, 0, 0))) < 0.01f);
    }
}

TEST_CASE("what people do with both hands: before the belly, unhurried, now and then", "[npc][hands]") {
    for (int k = 1; k < hb::kKinds; ++k) for (uint32_t who : { 1u, 20u, 333u }) {
        glm::vec3 was[2]; bool have = false; const float dt = 1.0f / 60.0f; float fastest = 0; int on = 0;
        for (float t = 0; t < hb::kTakes[k]; t += dt) {
            const hb::Hands h = hb::hands(hb::Kind(k), t, who); if (!h.on) continue; ++on;
            for (int s = 0; s < 2; ++s) {
                if (s && h.on_finger >= 0.0f) { REQUIRE(glm::length(h.grip[1]) < 0.09f); REQUIRE(h.on_finger <= 3.0f); continue; }
                REQUIRE(std::abs(glm::length(h.fingers[s]) - 1.0f) < 0.05f); REQUIRE(std::abs(glm::dot(glm::normalize(h.fingers[s]), glm::normalize(h.palm[s]))) < 0.80f);
                REQUIRE(std::abs(h.grip[s].x) < 0.24f); REQUIRE(h.grip[s].y < 0.06f); REQUIRE(h.grip[s].y > -0.36f); REQUIRE(h.grip[s].z < -0.17f); REQUIRE(h.grip[s].z > -0.46f);
                if (have) fastest = std::max(fastest, glm::distance(h.grip[s], was[s]) / dt); was[s] = h.grip[s];
            }
            have = true; if (h.on_finger < 0.0f) REQUIRE(glm::distance(h.grip[0], h.grip[1]) < 0.30f);
        }
        INFO("kind " << k << ", person " << who << ": " << fastest << " m/s"); CHECK(on > 90); CHECK(fastest < 0.65f);
    }
    int busy = 0, cold = 0, all = 0;
    for (uint32_t who = 1; who < 200; ++who) for (double t = 0; t < 400; t += 1.3) { ++all; busy += hb::idle(who, t, false, false).kind != hb::None; cold += hb::idle(who, t, false, true).kind == hb::Rub; }
    CHECK(busy == 0); CHECK(float(cold) / float(all) > 0.02f); CHECK(float(cold) / float(all) < 0.08f);      // (palms are rubbed in the cold; what idle hands do else is a posture: npc/stand_pick.h)
}
