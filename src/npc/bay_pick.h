#pragma once
// WHICH BAY SOMEBODY TAKES (2026-12-27; the owner: "people pick random parking spots, or close by the entrance like in real
// life, but not all at the same place"). Everybody has a habit of his own (by who he is, for good): nearly half drive on until
// they are near the door, most of the others take one of the first two they come by, and a few like a quiet corner. A driver
// looks at a handful of the free bays, never at all of them, so near the door it is busiest and nowhere is empty.
//   free bays -> `looks` of them by chance -> the one with the least cost (metres: the walk, a neighbour, a busy aisle).
// tests/test_bay_pick.cpp, tag [baypick]; commute.cpp pick_bay asks.
#include <cstdint>
#include <vector>

namespace vibe::npc::bay_pick {

struct Taste {
    int   looks = 3;          // how many free bays he looks at
    float walk = 1.0f;        // what a metre to the door is worth to him
    float elbow = 6.0f;       // metres he would walk to have one neighbour less
};
struct Spot { int bay = -1; float walk = 0.0f; int beside = 0; int busy = 0; };      // busy: the cars on their way into that aisle now

constexpr float kBusy = 12.0f;                 // metres a car ahead in the same aisle is worth

inline Taste taste(uint32_t who) {
    uint32_t h = (who + 11u) * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    const uint32_t u = h % 100u;
    if (u < 45u) return { 5, 1.0f, 5.0f };      // near the door
    if (u < 82u) return { 2, 1.0f, 12.0f };     // the first good one
    return { 4, 0.1f, 40.0f };                  // a quiet corner
}
inline float cost(const Taste& t, const Spot& s) { return t.walk * s.walk + t.elbow * float(s.beside) + kBusy * float(s.busy); }

// spots: the free bays he may take; chance(n): a number from 0 to n - 1. -1: none.
template <class Chance>
int pick(const std::vector<Spot>& spots, const Taste& t, Chance&& chance) {
    int best = -1; float least = 1e30f;
    for (int k = 0; k < t.looks && !spots.empty(); ++k) {
        const Spot& s = spots[size_t(chance(int(spots.size())))];
        const float c = cost(t, s);
        if (c < least) { least = c; best = s.bay; }
    }
    return best;
}

}  // namespace vibe::npc::bay_pick
