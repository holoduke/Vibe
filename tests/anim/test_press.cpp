// Pressing a lift button with a finger (engine/press_motion.h, the hold layer's hold_point; the tower's button anchors,
// engine/tower.h): on the soldier, standing where tower::press_spot puts him, the index fingertip reaches each anchor's
// button at the contact moment. Tag [press].
#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "engine/press_motion.h"
#include "engine/tower.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

using namespace vibe;
using namespace vibe::anim;

namespace {
bool load_soldier(AnimationSet& set) {
    std::string why;
    if (set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) return true;
    WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
    return false;
}
glm::vec3 index_tip(const CharacterAnimator& a, const AnimationSet& set, int side) {
    const AnimationSet::Hand& H = set.hand[side];
    const int j3 = H.finger[0][2];
    return glm::vec3(a.model()[size_t(j3)][3]) + glm::mat3(a.model()[size_t(j3)]) * H.tip[0];
}
}  // namespace

TEST_CASE("press: the index fingertip reaches each lift button at the contact", "[press][anim][asset]") {
    AnimationSet set;
    if (!load_soldier(set)) return;
    REQUIRE(set.hand[1].ok);
    std::ifstream f(std::string(VIBE_SOURCE_DIR) + "/levels/city/places/tower/tower.col", std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    const std::vector<tower::ButtonAnchor> B = tower::parse_button_anchors(ss.str(), glm::vec3(0.0f));
    REQUIRE(B.size() >= 6);
    const float dt = 1.0f / 60.0f, secs = press::kTime;
    for (const tower::ButtonAnchor& b : B) {
        float yaw = 0.0f;
        const glm::vec3 feet = tower::press_spot(b, b.p.y < 60.0f ? 0.22f : 132.22f, yaw);
        const glm::vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
        auto to_model = [&](glm::vec3 d) { return glm::vec3(glm::dot(d, right), d.y, -glm::dot(d, fwd)); };
        const glm::vec3 bm = to_model(b.p - feet), nm = to_model(b.n);
        CharacterAnimator a(set);
        const int side = press::side_of(bm);
        float at_contact = 1e9f, worst_hold = 0.0f;
        const int n0 = 90, n = int(secs / dt) + 1;
        for (int i = 0; i < n0 + n + 30; ++i) {
            CharacterAnimationInput in;
            in.dt = dt; in.held = HeldItem::None; in.aiming = false; in.grounded = true; in.face_travel = false;
            const float u = i < n0 ? -1.0f : float(i - n0) * dt / secs;
            press::apply(in, bm, nm, u, secs);
            a.update(in);
            const float d = glm::length(index_tip(a, set, side) - bm);
            const float uc = press::contact_u(secs), ur = press::release_u(secs);
            if (u >= uc && at_contact > 1e8f) at_contact = d;
            if (u >= uc && u <= ur) worst_hold = std::max(worst_hold, d);
        }
        INFO(b.name << ": " << (side ? "right" : "left") << " hand; the tip " << at_contact * 100.0f << " cm from the button at the contact, at most "
             << worst_hold * 100.0f << " cm while it rests there (button in model space " << bm.x << ", " << bm.y << ", " << bm.z << ")");
        CHECK(at_contact < 0.015f);
        CHECK(worst_hold < 0.015f);
    }
}
