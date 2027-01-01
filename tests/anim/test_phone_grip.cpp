// A PHONE IN A HAND (anim/phone_grip.h), on six hands of the cast: reading and scrolling, and taking a picture with two. "The thumb should be in front, and the other
// fingers behind the device" (the owner, 2027-01-01): so it is here, joint by joint, and no finger goes through it or hangs in the air beside it.
#include <catch2/catch_test_macros.hpp>

#include "anim/hand_wear.h"
#include "anim/phone_grip.h"

#include <glm/gtc/quaternion.hpp>

#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;
using namespace vibe::anim;

namespace {
struct Hands { std::string name; AnimationSet::Hand H[2]; glm::vec3 wrist[2], finger[2][4][4], thumb[2][4]; };
Hands hands_of(const char* name) {
    Hands h; h.name = name; std::ifstream f(std::string("assets/people_mh/") + name + "_body_lod1.qchar", std::ios::binary); std::stringstream ss; ss << f.rdbuf(); const std::string b = ss.str(); REQUIRE(b.size() > 64);
    uint32_t nb = 0; std::memcpy(&nb, b.data() + 4, 4);
    const auto joint = [&](const std::string& end) { for (uint32_t i = 0; i < nb; ++i) { const char* at = b.data() + 16 + size_t(i) * 60; const std::string n(at, strnlen(at, 32)); if (n.size() >= end.size() && n.compare(n.size() - end.size(), end.size(), end) == 0) { glm::vec3 p; std::memcpy(&p, at + 36, 12); return p; } } FAIL("no joint " << end); return glm::vec3(0.0f); };
    static const char* kF[4] = { "Index", "Middle", "Ring", "Pinky" };
    for (int s = 0; s < 2; ++s) {
        const std::string S = s ? "RightHand" : "LeftHand"; AnimationSet::Hand& H = h.H[s]; h.wrist[s] = joint(S);
        for (int k = 0; k < 4; ++k) { for (int j = 0; j < 3; ++j) h.finger[s][k][j] = joint(S + kF[k] + char('1' + j)); h.finger[s][k][3] = h.finger[s][k][2] + 0.8f * (h.finger[s][k][2] - h.finger[s][k][1]); }
        for (int j = 0; j < 3; ++j) h.thumb[s][j] = joint(S + "Thumb" + char('1' + j)); h.thumb[s][3] = h.thumb[s][2] + 0.8f * (h.thumb[s][2] - h.thumb[s][1]);
        // (as AnimationSet has it: character_animator.cpp)
        const glm::vec3 m = h.finger[s][1][0] - h.wrist[s], across = h.finger[s][0][0] - h.finger[s][3][0]; H.ok = true; H.palm = glm::length(m); H.a0 = m / H.palm; H.n0 = glm::normalize(glm::cross(H.a0, across)); if (H.n0.y > 0.0f) H.n0 = -H.n0;
        H.b0 = glm::cross(H.a0, H.n0); H.index_side = glm::dot(H.b0, across) < 0.0f ? 1.0f : -1.0f;
        for (int k = 0; k < 4; ++k) { const glm::vec3 w = h.finger[s][k][3] - h.finger[s][k][0]; H.splay[k] = std::atan2(glm::dot(w, H.b0), glm::dot(w, H.a0)); }
    }
    return h;
}
// the joints of that hand round the phone, in the phone's own frame: 4 fingers and the thumb, four points each
void round_it(const Hands& h, int s, const HandPose& p, glm::vec3 grip, glm::vec3 fingers, glm::vec3 palm, glm::vec3 out[5][4]) {
    const AnimationSet::Hand& H = h.H[s]; const glm::vec3 a1 = glm::normalize(fingers), n1 = glm::normalize(palm - a1 * glm::dot(palm, a1));
    const glm::quat R = glm::quat_cast(glm::mat3(a1, n1, glm::cross(a1, n1)) * glm::transpose(glm::mat3(H.a0, H.n0, H.b0))); const glm::vec3 w = grip - a1 * (H.palm * 0.80f) - n1 * 0.028f;
    for (int f = 0; f < 5; ++f) {
        const glm::vec3* g = f < 4 ? h.finger[s][f] : h.thumb[s]; glm::quat q = R; out[f][0] = w + R * (g[0] - h.wrist[s]);
        for (int j = 0; j < 3; ++j) { q = q * (f < 4 ? finger_turn(H, p, f, j) : thumb_turn(H, p, s, j)); out[f][j + 1] = out[f][j] + q * (g[j + 1] - g[j]); }
    }
}
float off_it(glm::vec3 p) { const glm::vec3 q = glm::abs(p) - 0.5f * glm::vec3(phone::kWide, phone::kHigh, phone::kThick); return glm::length(glm::max(q, glm::vec3(0.0f))) + std::min(std::max({ q.x, q.y, q.z }), 0.0f); }
}  // namespace

TEST_CASE("a phone is held with the thumb before it and the fingers behind it", "[anim][phone][hands]") {
    const float front = 0.5f * phone::kThick, kHalf[3] = { 0.0095f, 0.0085f, 0.0078f };      // (half a finger, at each of its bones)
    for (const char* n : { "mh_lukas", "mh_dominic", "mh_marta", "mh_sofia", "mh_walter", "mh_ava" }) {
        const Hands h = hands_of(n); glm::vec3 P[5][4];
        const auto clear = [&](float most) { for (int f = 0; f < 5; ++f) for (int j = 0; j < 3; ++j) for (const float u : { 0.25f, 0.5f, 0.75f, 1.0f }) { INFO(n << " finger " << f << " bone " << j << " at " << u); CHECK(off_it(glm::mix(P[f][j], P[f][j + 1], u)) > kHalf[j] - most); } };
        // reading, all the time he scrolls
        for (int i = 0; i < 400; ++i) {
            const HandPose p = phone::scrolling(uint32_t(i % 7), 0.05f * float(i)); round_it(h, 1, p, phone::kGrip, phone::kFingers, phone::kPalm, P); INFO("t " << 0.05f * float(i)); clear(0.005f);
            CHECK(P[4][3].z > front); CHECK(P[4][3].z < front + 0.034f); CHECK(std::abs(P[4][3].x) < 0.5f * phone::kWide + 0.006f);      // the thumb: over the glass
            for (int f = 0; f < 3; ++f) { CHECK(P[f][0].z < -front); CHECK(P[f][1].z < 0.0f); CHECK(P[f][3].x < -0.5f * phone::kWide); CHECK(off_it(P[f][3]) < 0.020f); }      // three behind it, their ends at the far edge
            CHECK(P[3][3].y < -0.5f * phone::kHigh); CHECK(off_it(P[3][3]) < 0.022f);      // the little one under it
        }
        // a picture, in two hands
        for (int s = 0; s < 2; ++s) {
            INFO((s ? "right" : "left")); round_it(h, s, phone::kSideHand[s], phone::kSideGrip[s], phone::kSideFingers[s], phone::kSidePalm[s], P); clear(0.005f);
            CHECK(P[4][3].z > front); CHECK(off_it(P[4][3]) < 0.022f);                       // the thumb on the glass
            for (int f = 0; f < 4; ++f) { CHECK(P[f][3].z < front); CHECK(P[f][1].z < 0.0f); } CHECK(off_it(P[1][3]) < 0.016f);      // no finger before it
            if (!s) for (int f = 0; f < 4; ++f) CHECK(!(P[f][3].x > 0.0f && P[f][3].y > 0.034f && P[f][3].z < 0.0f));             // none over the lenses
        }
    }
}
