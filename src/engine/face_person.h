#pragma once
// A FACE THAT IS SOMEBODY'S (2027-01-01, the owner: "facial expressions must be realistic"). On top of the weights the
// expression gives (face_morph_data.h emotion_weights):
//   - personal(): nobody's face is the same left and right. A smile pulls one corner higher, one brow goes up further, each person always
//     the same way; the eyes' lids nearly alike. `one` makes it a one-sided face: scorn is one corner drawn in and up, the other at rest;
//   - at_rest(): a face is never quite still: slow small shifts of the brows and the mouth, and every ten to thirty seconds one of the
//     things people do without knowing - the lips pressed, rolled in, pushed aside, the nose wrinkled, the brows up for a moment;
//   - speech(): lips that speak: the jaw opens less than one thinks, the lower lip does the rest, they round and spread, and between two
//     syllables they meet.
// All of it from the person's number and a clock: the same for everybody who looks. Measures and where they are from: docs/systems/characters.md
// "Faces". Used by vk_engine/people/face_morph.cpp; tests: tests/test_face_morph.cpp [face].
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "engine/face_morph_data.h"

namespace vibe::facemorph {

inline float face_chance(uint32_t who, uint32_t n) {      // 0..1
    uint32_t h = who * 2654435761u ^ (n + 0x9E37u) * 2246822519u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
    return float(h >> 8) / 16777216.0f;
}

// What somebody does with his face this frame besides the expression (npc_world.cpp -> FacesSys::face_live).
struct Live {
    float open = 0.0f, wide = 0.0f;       // speaking: how far the mouth is open (0..1), spread / round (-1..1)
    bool  speaks = false;
    float one = 0.0f;                     // 0..1: a one-sided face
    float calm = 1.0f;                    // how much of at_rest() shows (0: he speaks, screams, is dead)
    double clock = 0.0;
};

inline void personal(uint32_t who, float one, float w[kWeights]) {
    const auto side = [who](uint32_t n, float most) { const float u = 2.0f * face_chance(who, 900u + n) - 1.0f; return most * (0.35f + 0.65f * std::fabs(u)) * (u < 0.0f ? -1.0f : 1.0f); };
    const float mouth = side(1, 0.20f), brow = side(2, 0.26f), nose = side(3, 0.22f), eye = side(4, 0.10f);
    const auto lean = [&](int left, float a) {
        const int r = right_of(left);
        w[left] *= 1.0f + a; w[r] *= 1.0f - a;
    };
    for (int k : { MouthSmileLeft, MouthFrownLeft, MouthDimpleLeft, MouthStretchLeft, MouthPressLeft, MouthLowerDownLeft }) lean(k, mouth);
    for (int k : { BrowDownLeft, BrowOuterUpLeft }) lean(k, brow);
    for (int k : { NoseSneerLeft, MouthUpperUpLeft }) lean(k, nose);
    for (int k : { CheekSquintLeft, EyeSquintLeft }) lean(k, 0.5f * mouth + eye);
    if (one > 0.0f) {
        const bool left = mouth > 0.0f;
        const float o = std::min(one, 1.0f);
        for (int k : { MouthSmileLeft, MouthDimpleLeft, MouthUpperUpLeft, NoseSneerLeft, CheekSquintLeft, BrowOuterUpLeft }) w[left ? right_of(k) : k] *= 1.0f - 0.85f * o;
    }
}

inline void at_rest(uint32_t who, double clock, float calm, float w[kWeights]) {
    if (calm <= 0.0f) return;
    const auto wave = [&](uint32_t n, double period) {      // -1..1, slow: two periods that never meet again
        const double a = clock / (period * (0.8 + 0.4 * double(face_chance(who, n)))) + double(face_chance(who, n + 50u));
        return float(0.6 * std::sin(6.283185307 * a) + 0.4 * std::sin(6.283185307 * (a * 1.618 + 0.37)));
    };
    const float up = wave(911, 9.0), in = wave(912, 13.0), mouth = wave(913, 11.0), lips = wave(914, 7.0);
    w[BrowInnerUp] += calm * 0.07f * std::max(up, 0.0f);
    w[BrowDownLeft] += calm * 0.06f * std::max(in, 0.0f); w[BrowDownRight] += calm * 0.06f * std::max(in, 0.0f);
    w[MouthLeft] += calm * 0.06f * std::max(mouth, 0.0f); w[MouthRight] += calm * 0.06f * std::max(-mouth, 0.0f);
    w[MouthPressLeft] += calm * 0.08f * std::max(lips, 0.0f); w[MouthPressRight] += calm * 0.08f * std::max(lips, 0.0f);
    w[JawOpen] += calm * 0.035f * std::max(-lips, 0.0f);
    // the habits: one every 10 - 30 s, a second or so long
    const double period = 10.0 + 20.0 * double(face_chance(who, 920u)), x = clock / period + double(face_chance(who, 921u));
    const uint32_t n = uint32_t(int64_t(std::floor(x)));
    const float from = float(period) * 0.6f * face_chance(who, n ^ 0xA1u), t = float((x - std::floor(x)) * period) - from, len = 0.7f + 0.9f * face_chance(who, n ^ 0xA2u);
    if (t <= 0.0f || t >= len) return;
    const auto sm = [](float a, float b, float v) { v = std::clamp((v - a) / (b - a), 0.0f, 1.0f); return v * v * (3.0f - 2.0f * v); };
    const float k = calm * sm(0.0f, 0.30f, t) * (1.0f - sm(len - 0.34f, len, t)) * (0.55f + 0.45f * face_chance(who, n ^ 0xA3u));
    const auto both = [&](int left, float v) { w[left] += v * k; w[right_of(left)] += v * k; };
    switch (uint32_t(7.0f * face_chance(who, n ^ 0xA4u))) {
    case 0: case 1: both(MouthPressLeft, 0.55f); w[MouthRollLower] += 0.25f * k; w[MouthShrugLower] += 0.25f * k; break;      // (the lips pressed)
    case 2: w[MouthRollLower] += 0.60f * k; w[MouthRollUpper] += 0.35f * k; break;                                            // (rolled in: dry lips)
    case 3: w[face_chance(who, n ^ 0xA5u) < 0.5f ? MouthLeft : MouthRight] += 0.45f * k; w[MouthPucker] += 0.22f * k; break;   // (pushed aside)
    case 4: both(BrowOuterUpLeft, 0.30f); w[BrowInnerUp] += 0.35f * k; break;                                                 // (the brows, for a moment)
    case 5: both(NoseSneerLeft, 0.35f); both(CheekSquintLeft, 0.25f); both(EyeSquintLeft, 0.20f); break;                     // (the nose wrinkled)
    default: w[MouthShrugLower] += 0.45f * k; both(MouthFrownLeft, 0.18f); w[MouthShrugUpper] += 0.15f * k; break;             // (the chin up: well, well)
    }
}

inline void speech(float open, float wide, float w[kWeights]) {
    open = std::clamp(open, 0.0f, 1.0f); wide = std::clamp(wide, -1.0f, 1.0f);
    const float meet = std::max(1.0f - open / 0.22f, 0.0f);      // (the lips together between the syllables)
    w[JawOpen] += 0.45f * open;
    w[MouthLowerDownLeft] += 0.46f * open; w[MouthLowerDownRight] += 0.46f * open;
    w[MouthUpperUpLeft] += 0.13f * open; w[MouthUpperUpRight] += 0.13f * open;
    if (wide > 0.0f) { w[MouthStretchLeft] += 0.30f * wide; w[MouthStretchRight] += 0.30f * wide; w[MouthSmileLeft] += 0.12f * wide; w[MouthSmileRight] += 0.12f * wide; }
    else { w[MouthFunnel] += -0.50f * wide; w[MouthPucker] += -0.34f * wide; }
    w[MouthPressLeft] += 0.16f * meet; w[MouthPressRight] += 0.16f * meet; w[MouthRollLower] += 0.08f * meet;
}

}  // namespace vibe::facemorph
