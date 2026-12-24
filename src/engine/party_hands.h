#pragma once
// THE DANCERS' HANDS (2026-12-24, the owner: "animations of hands and fingers ... people at the dancefloor ... improve that a lot").
// The dances come from bodies without fingers: every dancer had the same half-curled hand, still, all night. Here each hand has a
// shape of its own by the dance it does and the person, another every eight beats, and it lives on the beat: a fist that closes on the
// kick, fingers that open one after the other, a snap on two and four, the wrist giving after it. Plain logic: beat in, hand out;
// nothing remembered. Worn by the animator as CharacterAnimationInput::free_hand. Tests: tests/test_party_floor.cpp [party][hands].
#include "anim/hand_pose.h"
#include "engine/party_floor.h"

namespace vibe::party::hands {
enum Shape : uint8_t { kLoose = 0, kOpen, kHalf, kFist, kRing, kFlat, kSnapUp, kSnapDown, kShapes };
//                                index                  middle                 ring                   little                  fanned                         thumb                     what it touches
inline constexpr anim::HandPose kShape[kShapes] = {
    { { { 0.26f, 0.38f, 0.22f }, { 0.38f, 0.48f, 0.28f }, { 0.50f, 0.56f, 0.32f }, { 0.54f, 0.52f, 0.30f } }, { 0.05f, 0.00f, 0.03f, 0.08f }, { 0.10f, 0.12f, 0.16f }, { 0.0f, 0.0f, 0.0f, 0.65f } },      // hanging easy
    { { { 0.02f, 0.14f, 0.08f }, { 0.10f, 0.18f, 0.10f }, { 0.17f, 0.24f, 0.14f }, { 0.14f, 0.22f, 0.12f } }, { 0.15f, 0.00f, 0.10f, 0.24f }, { -0.10f, 0.02f, 0.05f }, { 0.0f, 0.0f, 0.0f, 0.20f } },     // open, fanned a little
    { { { 0.58f, 0.86f, 0.46f }, { 0.72f, 0.98f, 0.52f }, { 0.86f, 1.06f, 0.56f }, { 0.92f, 1.04f, 0.54f } }, { 0.04f, 0.00f, 0.02f, 0.05f }, { 0.10f, 0.20f, 0.30f }, { 0.30f, 0.0f, 0.55f, 0.0f } },      // half closed
    { { { 1.18f, 1.46f, 0.80f }, { 1.28f, 1.52f, 0.84f }, { 1.34f, 1.52f, 0.84f }, { 1.38f, 1.46f, 0.80f } }, { 0.00f, 0.00f, 0.00f, 0.00f }, { 0.10f, 0.20f, 0.60f }, { 0.0f, 0.0f, 1.0f, 0.0f } },      // a fist, the thumb over it
    { { { 0.62f, 0.86f, 0.44f }, { 0.34f, 0.46f, 0.24f }, { 0.20f, 0.32f, 0.18f }, { 0.08f, 0.22f, 0.12f } }, { 0.02f, 0.00f, 0.08f, 0.20f }, { 0.10f, 0.15f, 0.25f }, { 1.0f, 0.0f, 0.0f, 0.0f } },      // thumb to the first finger, the rest open
    { { { 0.06f, 0.10f, 0.05f }, { 0.08f, 0.11f, 0.06f }, { 0.10f, 0.13f, 0.07f }, { 0.12f, 0.15f, 0.08f } }, { 0.03f, 0.00f, 0.02f, 0.04f }, { 0.02f, 0.05f, 0.06f }, { 0.0f, 0.0f, 0.0f, 0.80f } },      // flat, to clap with
    { { { 0.34f, 0.50f, 0.28f }, { 0.62f, 0.72f, 0.36f }, { 1.10f, 1.20f, 0.64f }, { 1.20f, 1.22f, 0.64f } }, { 0.03f, 0.00f, 0.00f, 0.00f }, { 0.10f, 0.15f, 0.25f }, { 0.0f, 1.0f, 0.0f, 0.0f } },      // a snap: the middle finger on the thumb
    { { { 0.28f, 0.44f, 0.24f }, { 1.24f, 1.36f, 0.72f }, { 1.22f, 1.32f, 0.70f }, { 1.28f, 1.28f, 0.68f } }, { 0.06f, 0.00f, 0.00f, 0.00f }, { 0.10f, 0.12f, 0.20f }, { 0.3f, 0.0f, 0.4f, 0.0f } } };    // ... and let go into the palm
// flex: the wrist bent towards the palm; aside: towards the little finger; radians
struct Hand { anim::HandPose pose = kShape[kLoose]; float flex = 0.0f, aside = 0.0f; };

inline float beat_hit(double beats, float fall) { const float p = float(beats - std::floor(beats)); return std::max(std::exp(-fall * p), ease(0.86f, 1.0f, p)); }      // 1 on the beat, falling after it, drawn up just before
// what a hand goes between during one stretch of eight beats
struct Set { Shape a = kLoose, b = kOpen; };
inline Set set_of(Kind k, float h) {
    switch (k) {
    case Kind::Clap: return { kFlat, kOpen };
    case Kind::Techno: return h < 0.42f ? Set{ kHalf, kFist } : h < 0.66f ? Set{ kLoose, kHalf } : h < 0.84f ? Set{ kLoose, kOpen } : Set{ kRing, kLoose };
    case Kind::Hard: return h < 0.40f ? Set{ kHalf, kFist } : h < 0.75f ? Set{ kLoose, kHalf } : Set{ kLoose, kOpen };
    case Kind::Jump: return h < 0.55f ? Set{ kHalf, kFist } : Set{ kLoose, kOpen };
    case Kind::Hands: return h < 0.75f ? Set{ kLoose, kOpen } : Set{ kHalf, kFist };
    case Kind::Trance: return h < 0.60f ? Set{ kLoose, kOpen } : h < 0.85f ? Set{ kRing, kOpen } : Set{ kHalf, kLoose };
    case Kind::Groove: return h < 0.34f ? Set{ kSnapUp, kSnapDown } : h < 0.60f ? Set{ kLoose, kHalf } : h < 0.85f ? Set{ kLoose, kOpen } : Set{ kRing, kLoose };
    default: return h < 0.60f ? Set{ kLoose, kOpen } : h < 0.85f ? Set{ kLoose, kHalf } : Set{ kRing, kLoose };
    }
}
inline Hand in_slot(uint32_t who, int side, Kind kind, long slot, double beats) {
    // (most of the time both hands do the same thing, one a little less than the other)
    const uint32_t s = uint32_t(slot & 0xFFFF); const bool alike = hash01(who * 131u + s, 161u) < 0.65f || kind == Kind::Clap;
    const uint32_t key = who * 131u + s + (alike ? 0u : uint32_t(side) * 7919u);
    const Set q = set_of(kind, hash01(key, 162u)); const float own = 0.80f + 0.40f * hash01(who + uint32_t(side) * 977u, 163u);
    const double at = beats + 0.10 * double(hash01(who, 164u) - 0.5f) + (alike ? 0.0 : 0.5 * double(side));
    Hand h; const float tau = 6.2831853f;
    const bool snaps = q.a == kSnapUp, slow = kind == Kind::Trance || kind == Kind::Calm || kind == Kind::Drink || kind == Kind::Spin;
    if (snaps) {      // (on two and four: the hand cocked, the finger off the thumb, back)
        const double two = 0.5 * (at + 1.0); const float p = float(two - std::floor(two)), k = ease(0.94f, 1.0f, p) + (p < 0.5f ? 1.0f - ease(0.16f, 0.42f, p) : 0.0f);
        h.pose = anim::mix(kShape[q.a], kShape[q.b], std::min(k, 1.0f)); h.flex = own * (-0.22f * ease(0.55f, 0.92f, p) * (1.0f - ease(0.93f, 1.0f, p)) + 0.24f * std::min(k, 1.0f));
    } else if (slow) {      // (the fingers open and close one after the other, the little one first, over four beats; the wrist goes round with them)
        const float x = float(std::fmod(at * 0.25 + double(hash01(key, 165u)), 1.0)) * tau;
        for (int f = 0; f < 4; ++f) {
            const float k = std::clamp(0.5f + 0.5f * own * std::sin(x - 0.55f * float(3 - f)), 0.0f, 1.0f); const anim::HandPose m = anim::mix(kShape[q.a], kShape[q.b], k);
            for (int j = 0; j < 3; ++j) h.pose.curl[f][j] = m.curl[f][j]; h.pose.spread[f] = m.spread[f]; if (f == 0) { for (int j = 0; j < 3; ++j) h.pose.thumb[j] = m.thumb[j]; for (int j = 0; j < 4; ++j) h.pose.touch[j] = m.touch[j]; }
        }
        const float a = own * (kind == Kind::Trance ? 0.26f : 0.13f); h.flex = a * std::sin(x + 0.9f); h.aside = 0.6f * a * std::cos(x + 0.9f);
    } else {      // (it closes - or opens - on the kick, the fingers a little after one another, and lets go)
        for (int f = 0; f < 4; ++f) {
            const float k = std::min(1.0f, own * beat_hit(at - 0.035 * double(f), 2.6f)); const anim::HandPose m = anim::mix(kShape[q.a], kShape[q.b], k);
            for (int j = 0; j < 3; ++j) h.pose.curl[f][j] = m.curl[f][j]; h.pose.spread[f] = m.spread[f]; if (f == 0) { for (int j = 0; j < 3; ++j) h.pose.thumb[j] = m.thumb[j]; for (int j = 0; j < 4; ++j) h.pose.touch[j] = m.touch[j]; }
        }
        const float a = own * (kind == Kind::Clap ? 0.05f : 0.17f); h.flex = a * (beat_hit(at, 3.0f) - 0.4f); h.aside = 0.5f * a * float(std::sin(at * 3.14159265));
    }
    // (nobody's hand is quite another's: a finger that bends a little more, one that hangs back)
    for (int f = 0; f < 4; ++f) { const float w = 0.13f * (hash01(who * 31u + uint32_t(side * 4 + f), 166u) - 0.5f); h.pose.curl[f][0] += w; h.pose.curl[f][1] += 0.7f * w; }
    return h;
}
// the hand of dancer `who` (side 0 left) doing `kind` on this beat; another shape every eight beats, eased over one
inline Hand dancing(uint32_t who, int side, Kind kind, double beats) {
    const double c = beats + own_beat(who) + 3.0 * double(hash01(who, 167u)) + (side ? 0.6 : 0.0); const long slot = long(std::floor(c / 8.0)); const float in = float(c - 8.0 * double(slot));
    const Hand b = in_slot(who, side, kind, slot, beats); if (in >= 1.0f) return b;
    const Hand a = in_slot(who, side, kind, slot - 1, beats); const float k = ease(0.0f, 1.0f, in);
    return { anim::mix(a.pose, b.pose, k), a.flex + (b.flex - a.flex) * k, a.aside + (b.aside - a.aside) * k };
}
}  // namespace vibe::party::hands
