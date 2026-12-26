#pragma once
// THE HIKERS' CAMPS (2026-12-26; docs/systems/terrain.md "Walking trails"): tents round a fire, a little off the walking trails.
// tools/trails/make_trails.py finds the spots and writes `camp` and `seat` lines among home.trailthings; the models stand there
// through places/trail_things.cpp. Here: the places read, for the fire (places/camp_fire.cpp) and those who sit round it
// (npc.h set_camps). No engine types: tests/test_trails.cpp.
#include <sstream>
#include <string>
#include <vector>

namespace vibe::camps {

inline constexpr float kSeatTop = 0.45f;                        // a log's top over the ground (tools/trails/make_things.py camp_seat_)
struct Seat { float x = 0, z = 0, yaw = 0; };                   // yaw: 0 looks at -z, as everybody's
struct Camp { float x = 0, z = 0; std::vector<Seat> seats; };   // the fire's middle

inline std::vector<Camp> read(const std::string& text) {
    std::vector<Camp> out;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        std::istringstream is(l);
        std::string k;
        if (!(is >> k)) continue;
        if (k == "camp") { Camp c; if (is >> c.x >> c.z) out.push_back(c); }
        else if (Seat s; k == "seat" && !out.empty() && is >> s.x >> s.z >> s.yaw) out.back().seats.push_back(s);
    }
    return out;
}
inline constexpr float kClear = 6.9f;                           // no trunk, bush or boulder nearer to the fire: the tents stand there
inline bool within(const std::vector<Camp>& all, float x, float z, float r) {
    for (const Camp& c : all) if ((x - c.x) * (x - c.x) + (z - c.z) * (z - c.z) < r * r) return true;
    return false;
}
const std::vector<Camp>& home();      // home's, read once (trails.cpp). VIBE_NO_TRAILS=1: none

}  // namespace vibe::camps
