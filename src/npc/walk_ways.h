#pragma once
// HOW SOMEBODY WALKS (2026-12-28; the owner: "Continue improving animations of everything in the game"). A way of walking belongs
// to the person and never changes: npc.h `look % 8` says which kind and so how fast (kPace), the number, the sex and the build say
// which of that kind. Before there were four clips for everybody, their feet sliding 20 - 50 cm/s; now ten of our own
// (tools/anim/kimodo_walks.py -> assets/character/walk_motion.qanim), each made at the pace it is walked at. Slots 0, 6 and 7 are the
// plain walk: the motion matcher's. Used by vk_engine/npc_world.cpp; a clip that is not in the set falls back to `old`.
// Tests: tests/test_walk_ways.cpp.
#include "npc/stand_life.h"

#include <cstdint>

namespace vibe::npc::walkways {

enum Phone : uint8_t { NoPhone = 0, AtEar, Before };      // the phone, always in the right hand

struct Way {
    const char* clip = nullptr;      // none: the plain walk
    const char* old = nullptr;       // the capture it took the place of
    uint8_t free = 3;                // the hands that are free for something else: 1 the left, 2 the right
    Phone phone = NoPhone;
    bool sided = false;              // never left for right
};

constexpr Way kBrisk{ "kimodo_walk_brisk", "walk_brisk" }, kLight{ "kimodo_walk_light", "walk_brisk" }, kEasy{ "kimodo_walk_easy", "walk_relaxed" },
              kWide{ "kimodo_walk_wide", "walk_relaxed" }, kTired{ "kimodo_walk_tired", "walk_relaxed" }, kBehind{ "kimodo_walk_behind", "walk_relaxed", 0 },
              kPockets{ "kimodo_walk_pockets", "walk_pockets", 0 }, kPocket{ "kimodo_walk_pocket", "walk_pockets", 2 },
              kEar{ "kimodo_walk_phone", "walk_phone", 1, AtEar, true }, kText{ "kimodo_walk_text", "walk_phone", 1, Before, true };

// `tidy`: a uniform - no hands in the pockets, no trudging.
inline Way way_of(uint32_t who, int slot, bool woman, bool heavy, bool tidy) {
    const float c = standlife::chance(who, 901u);
    switch (slot & 7) {
    case 1: return woman && c < 0.6f ? kLight : kBrisk;
    case 2: return heavy ? kWide : woman && c < 0.4f ? kLight : kEasy;
    case 3: return tidy ? kBehind : c < 0.5f ? kPocket : kPockets;
    case 4: return c < 0.45f ? kEar : kText;
    case 5: return heavy ? kWide : c < 0.35f ? kBehind : c < 0.5f && !tidy ? kTired : kEasy;
    default: return {};
    }
}

}  // namespace vibe::npc::walkways
