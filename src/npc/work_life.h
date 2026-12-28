#pragma once
// WHAT PEOPLE DO WITH THEIR HANDS (2026-12-28; the owner: "Continue improving animations of everything in the game"). A sweeper,
// a welder, a fitter, a painter, a mechanic at a machine, a bartender, an aircraft's marshal, a squad at its exercise, and those
// round somebody who lies hurt. Before: single takes of a capture studio - one leg out to the side like a tripod, the feet never
// moving, the arms hanging at the end of each round. Now loops of their own (tools/anim/acts_work.py -> assets/character/
// work_motion.qanim), the hands where the tool is. What is done when follows from who and the clock alone. Used by
// vk_engine/npc_world.cpp; a clip that is not in the set is skipped there. Tests: tests/test_work_life.cpp.
#include "npc/stand_life.h"

#include <cstdint>
#include <string_view>

namespace vibe::npc::worklife {

constexpr const char* kSweep = "kimodo_work_sweep";
constexpr const char* kRake = "kimodo_work_rake";
constexpr const char* kWeld = "kimodo_work_weld";
constexpr const char* kFit = "kimodo_work_fit";
constexpr const char* kPaint = "kimodo_work_paint";
constexpr const char* kSignal = "kimodo_work_signal";
constexpr const char* kLookAbout = "kimodo_work_look";
constexpr const char* kTend = "kimodo_work_tend";          // on one knee beside somebody who lies there
constexpr const char* kShaken = "kimodo_work_shaken";      // a hand over the mouth
constexpr const char* kCall = "kimodo_work_call";          // calling for help, a hand on the forehead
constexpr const char* kDuck = "kimodo_work_duck";          // a bang: low, the hands by the head

// What is in the hands with a clip (npc_world.cpp carry::): 0 nothing, 1 a broom, 2 a rake.
constexpr uint8_t shaft(std::string_view clip) { return clip == kSweep ? uint8_t(1) : clip == kRake ? uint8_t(2) : uint8_t(0); }

// Somebody at a machine, an aircraft, a tank: at its panel, both hands in it, down on a knee under it, up into it - each for as
// long as it takes to be done well, the next by his own number, never one twice in a row.
constexpr int kSees = 4;
constexpr const char* kSee[kSees] = { "till", "kimodo_work_check", "kimodo_work_under", "kimodo_work_reach" };
constexpr double kSeeFor = 16.0;
inline const char* seeing_to(uint32_t who, double clock) {
    const uint32_t slot = uint32_t(int64_t(std::floor(clock / kSeeFor + double(standlife::chance(who, 811u)))));
    const uint32_t stride = 1u + 2u * (standlife::mix(who, 812u) & 1u);      // (1 or 3: all four in turn, one way or the other)
    return kSee[(standlife::mix(who, 813u) + slot * stride) % uint32_t(kSees)];
}

// Behind a bar: stirring, slicing, at the till.
inline const char* tending_bar(uint32_t who, double clock) {
    static constexpr const char* kBar[] = { "kimodo_work_mix", "kimodo_work_slice", "till", "kimodo_work_mix" };
    return kBar[(uint32_t(int64_t(clock / 11.0 + double(standlife::chance(who, 821u)))) + who) & 3u];
}

// The squad at its exercise: everybody the same one, all changing together (the world's clock, not the person's).
constexpr int kDrills = 4;
constexpr const char* kDrill[kDrills] = { "kimodo_work_twist", "kimodo_work_squat", "kimodo_work_knees", "kimodo_work_lunge" };
constexpr double kDrillFor = 30.0;
inline const char* drill(double clock) { return kDrill[uint32_t(int64_t(clock / kDrillFor)) % uint32_t(kDrills)]; }

}  // namespace vibe::npc::worklife
