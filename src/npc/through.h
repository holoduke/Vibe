#pragma once
// THROUGH TRAFFIC: the cars on the roads between places (2026-12-28; docs/systems/hosting-a-sector.md "Its traffic";
// npc_through.cpp has the driving, vk_engine/places/through_traffic.cpp finds the road; tests/test_through.cpp).
//
// A road from one place to another is tens of kilometres long and comes in pieces, of which a player has the few round him. What of it
// hangs together there is made into one middle line (through_road), and a handful of cars drives it: they come toward him from far off,
// go by, and are taken away far behind. Where the road ends they do what a driver does: round at a turning place, round in the road at
// a dead end, or off it into the traffic of the course it meets.
#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <vector>

namespace vibe::npc {

struct ThroughRoad {
    enum End : uint8_t { Open,        // it goes on beyond what is loaded
                         Dead,        // nothing goes on from there
                         Turns,       // a turning place (engine/sector_roads.h: its line runs kTurnOut past the middle of it)
                         Joins };     // it meets the course (World::set_road)
    std::vector<glm::vec3> p;         // its middle line, and the metres along it (over the ground)
    std::vector<float>     s;
    End   first = Open, last = Open;
    float mouth_first = 0.0f, mouth_last = 0.0f;      // m before such an end where one waits for a gap in the course's traffic
    float limit = 19.0f;              // m/s

    float length() const { return s.empty() ? 0.0f : s.back(); }
    glm::vec3 at(float u, glm::vec2& dir) const;                       // dir: the way the line runs there
    glm::vec3 lane(float u, int way) const;                            // the middle of the right-hand lane for who drives `way` (1: up the metres, -1: down)
    bool  find(glm::vec3 q, float& u, float& off) const;               // the nearest place on it, and how far from it
    float stop(int way) const;                                         // the metre cars go to that way: short of the course, the middle of the turning place
    // The lane from u on, a point every 4 m, for `metres` or as far as it goes; round the turning place and back along the other lane.
    std::vector<glm::vec3> ahead(float u, int way, float metres) const;
};

// A piece of road as a place has it: its middle line in the world. `turns`: there is a turning place at each end. `link`: a piece of
// a road between places (the others are gone along when such a road leads into them).
struct RoadPiece { std::vector<glm::vec3> p; bool turns = false, link = false; };

// What hangs together with the link's piece nearest to `at` (within `reach`; none: empty), end to end, straight on where there is a choice.
// `joins`: how far the end of a road is from the course's middle (more than 12 m: it does not meet it).
ThroughRoad through_road(const std::vector<RoadPiece>& pieces, glm::vec3 at, float reach, const std::function<float(glm::vec3)>& joins = {});

} // namespace vibe::npc
