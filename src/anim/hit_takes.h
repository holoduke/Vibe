#pragma once
// THE PERFORMANCES OF BEING SHOT (2026-12-22; the owner: "add a lot of animations on when someone is hit. body should move
// realistically"). Whole-body motions made from text (docs/animation/actions.md "Hit motions"), cooked into
// assets/character/hit_motion.qanim, beside the ten captures and 36 overlays of fall_reaction.h:
//   falls   from the hit until the physics takes the body, on the way down
//   stands  somebody who is hit and keeps his feet: staggers back, doubles over, drops to a knee and gets up
// Which one is a pure function of the hit and of who it is: every machine of a network game picks the same.
#include "anim/fall_reaction.h"

#include <cstdint>
#include <iterator>

namespace vibe::anim::hits {

using reaction::Group;
constexpr uint32_t bit(Group g) { return 1u << int(g); }

struct Take {
    const char* clip;
    uint32_t    groups;       // the hits it answers (bits of reaction::Group)
    int         side = 0;     // which side of the body is struck in it (-1 left, 1 right; 0 either): played left for right for the other
    bool        walk = false; // made of somebody who walks
};

inline constexpr uint32_t kFront = bit(Group::Chest), kGut = bit(Group::Belly), kBack = bit(Group::Back), kFlank = bit(Group::Flank),
    kArm = bit(Group::Shoulder) | bit(Group::Hand), kLeg = bit(Group::Thigh) | bit(Group::Shin), kHead = bit(Group::Head);

inline constexpr Take falls[] = {
    { "kimodo_die_back_sit", kFront },
    { "kimodo_die_clutch", kFront | kGut },
    { "kimodo_die_sink_back", kFront },
    { "kimodo_die_clutch_back", kFront | kGut },
    { "kimodo_die_knocked", kFront },
    { "kimodo_die_squat_back", kFront | kHead },
    { "kimodo_die_stiff_back", kFront | kHead },
    { "kimodo_die_limp", kHead | kBack },
    { "kimodo_die_limp_knees", kHead },
    { "kimodo_die_limp_sit", kHead },
    { "kimodo_die_gut_curl", kGut },
    { "kimodo_die_gut_kneel", kGut },
    { "kimodo_die_gut_slow", kGut },
    { "kimodo_die_back_kneel", kBack },
    { "kimodo_die_back_dive", kBack },
    { "kimodo_die_back_arch", kBack },
    { "kimodo_die_side_fold", kFlank, -1 },
    { "kimodo_die_side_knee", kFlank | kArm, -1 },
    { "kimodo_die_shoulder_turn", kArm, 1 },
    { "kimodo_die_shoulder_kneel", kArm | kFlank, 1 },
    { "kimodo_die_leg_kneel", kLeg, -1 },
    { "kimodo_die_leg_sit", kLeg, -1 },
    { "kimodo_die_leg_fold", kLeg, 1 },
    { "kimodo_die_leg_buckle", kLeg, 1 },
    { "kimodo_die_walk_trip", kFront | kBack | kLeg, 0, true },
    { "kimodo_die_walk_clutch", kFront | kGut | kFlank, 0, true },
};
inline constexpr Take stands[] = {
    { "kimodo_hit_chest_a", kFront },
    { "kimodo_hit_chest_b", kFront },
    { "kimodo_hit_chest_c", kFront },
    { "kimodo_hit_chest_d", kFront },
    { "kimodo_hit_chest_e", kFront },
    { "kimodo_hit_gut_a", kGut },
    { "kimodo_hit_gut_b", kGut },
    { "kimodo_hit_back_a", kBack },
    { "kimodo_hit_back_b", kBack },
    { "kimodo_hit_back_c", kBack },
    { "kimodo_hit_shoulder_a", kArm, -1 },
    { "kimodo_hit_shoulder_b", kArm, -1 },
    { "kimodo_hit_shoulder_c", kArm, -1 },
    { "kimodo_hit_arm_a", bit(Group::Hand), -1 },
    { "kimodo_hit_leg_a", kLeg, -1 },
    { "kimodo_hit_leg_b", kLeg, -1 },
    { "kimodo_hit_leg_c", kLeg, -1 },
    { "kimodo_hit_side_a", kFlank, -1 },
    { "kimodo_hit_side_b", kFlank, -1 },
};

struct Pick { const Take* take = nullptr; bool mirror = false; };

// `side`: which side of the body was struck (-1 left, 1 right).
template <size_t N>
inline Pick pick(const Take (&list)[N], Group g, float side, bool walks, uint32_t seed) {
    const uint32_t b = bit(g);
    int n = 0;
    for (const Take& t : list) if ((t.groups & b) && (!t.walk || walks)) n += t.walk ? 3 : 1;      // (somebody who walks: mostly a walker's)
    if (!n) return {};
    int k = int((seed >> 8) % uint32_t(n));
    for (const Take& t : list) if ((t.groups & b) && (!t.walk || walks))
        if ((k -= t.walk ? 3 : 1) < 0) return { &t, t.side ? float(t.side) * side < 0.0f : (seed >> 5 & 1u) != 0 };
    return {};
}
inline uint32_t seed_of(uint32_t id, bodyhit::Site site, uint32_t salt) {
    uint32_t s = id * 0x9e3779b9u + uint32_t(site.zone) * 0x85ebca6bu + (site.heavy ? 73u : 0u) + salt * 0xc2b2ae35u;
    s = (s ^ (s >> 16)) * 0x7feb352du;
    return s ^ (s >> 15);
}

// The fall for one of fall_reaction.h's `take`s (reaction::choose: which kind of hit this is); none for one in five, who keep
// that older take, and for who runs, sits or is low already.
inline Pick fall(int take, bodyhit::Site site, float side, float speed, uint32_t id) {
    const Group g = Group(take / 3);
    if (take < 0 || g == Group::Run || g == Group::Seat || g == Group::Low) return {};
    const uint32_t s = seed_of(id, site, 1);
    if (s % 5u == 0u) return {};
    return pick(falls, g, side, speed > 0.7f, s);
}
inline Pick stand(int take, bodyhit::Site site, float side, uint32_t id) {
    Group g = Group(take / 3);
    if (take < 0 || g == Group::Seat || g == Group::Low || g == Group::Head) return {};
    if (g == Group::Run) return {};
    return pick(stands, g, side, false, seed_of(id, site, 2));
}

// He is carried by the motion's own travel, then finds the way back to his place over this long (s).
constexpr float kReturn = 2.4f;
inline float left(float t) { const float u = std::clamp(t / kReturn, 0.0f, 1.0f); return 1.0f - u * u * (3.0f - 2.0f * u); }

} // namespace vibe::anim::hits
