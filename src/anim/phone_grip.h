#pragma once
// HOW A HAND HAS A PHONE (2027-01-01; the thing itself: engine/vk_engine/people/phone_prop.h): reading, phoning, taking a picture - always the thumb on the glass and the
// other fingers behind it or round its far edge. Each grip was worked out on the game's hand against the slab: every finger touches, none goes in. Tests: tests/anim/test_phone_grip.cpp.
#include "anim/hand_pose.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::phone {

constexpr float kWide = 0.073f, kHigh = 0.153f, kThick = 0.0086f;      // (x to its right, y up, z out of the screen; the origin its middle)
// The right hand, in the phone's own frame: the palm's middle, where its fingers point, where its palm looks.
constexpr glm::vec3 kGrip{ 0.0170f, -0.0420f, -0.0290f }, kFingers{ -0.637f, 0.688f, -0.347f }, kPalm{ -0.613f, -0.180f, 0.769f };
inline constexpr anim::HandPose kHand = { { { 0.294f, 0.395f, 0.264f }, { 0.538f, 0.664f, 0.429f }, { 0.833f, 0.524f, 0.336f }, { 1.229f, 0.325f, 0.119f } },
                                         { -0.277f, 0.100f, -0.089f, -0.232f }, { 0.310f, -0.670f, 0.010f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
// The thumb over the glass: it lies there, and every few seconds strokes down it a few times - on the glass going, off it coming back - as one who reads does.
inline anim::HandPose scrolling(uint32_t who, float t) {
    constexpr float kUp[3] = { 0.135f, -0.627f, 0.007f }, kDown[3] = { 0.640f, -0.795f, 0.020f };
    const auto part = [&](uint32_t k) { uint32_t h = (who + 1u) * 0x9E3779B1u ^ k * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; return float(h >> 8) * (1.0f / 16777216.0f); };
    const float round = 3.6f + 3.4f * part(1u), x = t / round + part(2u), n = std::floor(x), at = (x - n) * round; const int strokes = 1 + int(2.99f * part(7u + uint32_t(int64_t(n))));
    anim::HandPose p = kHand; const auto ease = [](float a) { a = std::clamp(a, 0.0f, 1.0f); return a * a * (3.0f - 2.0f * a); };
    float down = 0.42f, lift = 0.0f;      // (where on its way down, and how far off the glass)
    for (int k = 0; k < strokes; ++k) {
        const float s = at - 0.85f * float(k); if (s < 0.0f || s > 0.85f) continue;
        const float from = k ? 1.0f : 0.42f;
        down = s < 0.38f ? glm::mix(from, 0.0f, ease(s / 0.38f)) : glm::mix(0.0f, 1.0f, ease((s - 0.38f) / 0.34f)); lift = s < 0.38f ? std::sin(3.14159265f * ease(s / 0.38f)) : 0.0f;
    }
    if (const float s = at - 0.85f * float(strokes); s > 0.0f) { down = glm::mix(1.0f, 0.42f, ease(s / 0.5f)); lift = s < 0.5f ? 0.6f * std::sin(3.14159265f * ease(s / 0.5f)) : 0.0f; }
    for (int i = 0; i < 3; ++i) p.thumb[i] = glm::mix(kUp[i], kDown[i], down);
    p.thumb[1] += 0.10f * lift; p.thumb[2] += 0.16f * lift;
    return p;
}
// Where it is read: from the chest (Spine2, model space), and how far its top leans away.
constexpr glm::vec3 kRead{ 0.030f, 0.085f, -0.325f }; constexpr float kLean = -0.80f;
constexpr glm::vec3 kElbow{ 0.30f, -1.0f, 0.12f };      // (the elbow down by the ribs)

// TAKING A PICTURE, the phone on its side in two hands (2027-01-01, the owner: "the thumb should be in front, and the other fingers behind the device"): the thumbs on the
// glass, low; the right index finger on the upper edge, the others flat behind it; the left hand lower, clear of the lenses. Worked out as the grip above.
constexpr glm::vec3 kSideGrip[2] = { { -0.044f, 0.106f, -0.022f }, { -0.014f, -0.103f, -0.021f } }, kSideFingers[2] = { { 0.292f, -0.499f, -0.816f }, { 0.723f, 0.308f, -0.619f } }, kSidePalm[2] = { { 0.083f, -0.837f, 0.542f }, { 0.021f, 0.885f, 0.465f } };
inline constexpr anim::HandPose kSideHand[2] = {
    { { { 0.914f, 0.020f, 0.000f }, { 0.823f, 0.232f, 0.143f }, { 0.992f, 0.074f, 0.033f }, { 0.913f, 0.010f, 0.000f } }, { -0.275f, 0.120f, -0.272f, 0.022f }, { 0.820f, -0.282f, 0.204f }, { 0.0f, 0.0f, 0.0f, 0.0f } },
    { { { 0.712f, 0.073f, 0.052f }, { 0.780f, 0.266f, 0.163f }, { 0.997f, 0.086f, 0.030f }, { 1.160f, 0.235f, 0.119f } }, { 0.009f, 0.120f, -0.272f, -0.271f }, { 0.920f, -0.250f, 0.248f }, { 0.0f, 0.0f, 0.0f, 0.0f } } };

// At the ear, in the head's own frame (its joint): the upper end at the ear, the glass along the cheek, the lower end toward the corner of the mouth.
inline glm::mat4 at_ear() {
    const glm::vec3 up = glm::normalize(glm::vec3(0.17f, 0.78f, 0.60f)), in = glm::normalize(glm::vec3(-1.0f, 0.0f, 0.0f) + up * up.x), side = glm::cross(up, in);
    glm::mat4 M{ glm::mat3(side, up, in) }; M[3] = glm::vec4(glm::vec3(0.0965f, 0.046f, 0.006f) - up * (0.5f * kHigh - 0.014f) - in * (0.5f * kThick), 1.0f);
    return M;
}

}  // namespace vibe::phone
