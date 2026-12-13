#pragma once
// A STORY SCENE CLEARS ITS PICTURE (2026-12-13, agent "pkg2"; docs/ARCHITECTURE.md "A scene's clear"). A scene filmed
// where the game's world goes on - a car park whose bays the package loader fills with parked cars, a plaza people of
// the NPC world walk over - says what it wants out of the picture while it plays (game/story_seq.h):
//
//   clear package <id> [cars] [people]
//   clear box <x> <y> <z> <hx> <hy> <hz> [cars] [people]
//
// `package`: that place package - its loader-placed parked cars (the sidecar's `bay` lines, the manifest's `parked`),
// and the NPC world's people and cars on its plot. `box`: a box in the WORLD (home coordinates: its middle and its
// half sizes) - whatever package's parked cars stand in it, and the NPC world's people and cars in it. `cars` /
// `people`: only those (neither word: both). `cars` are the parked cars AND the NPC world's cars; `people` its walkers.
//
// NOTHING IS REMOVED: a cleared parked car is not drawn and not in the vehicles' space (nothing collides with it); a
// cleared person or car of the NPC world is HIDDEN in what the world shows (npc::World::set_scene_clear, honoured in
// views()) - it goes on living, its number and its id on the network stay. When the scene ends (or is skipped) the
// list is emptied and everything is there again, where it is by then. A scene plays on the machine that runs the
// world (scenes are solo): nothing of this is told to another machine.
//
// This header is the rule, free of the engine: which box a statement means and what lies in it (tests/test_scene_clear.cpp).
// The engine's side: vk_engine/places/package_stream.cpp (scene_clear_set, the parked cars), npc/npc.cpp (views).
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

namespace vibe::scene_clear {

struct Box {
    std::string package;              // "": a box given outright; else the package (its parked cars by id; lo / hi: its plot, for the NPC world)
    glm::vec3 lo{0.0f}, hi{0.0f};     // world (home coordinates)
    bool cars = true, people = true;
};

inline bool inside(const Box& b, glm::vec3 p) {
    return p.x >= b.lo.x && p.x <= b.hi.x && p.y >= b.lo.y && p.y <= b.hi.y && p.z >= b.lo.z && p.z <= b.hi.z;
}
// A package's parked car at `pos`: out of the picture? (Its own package named, or it stands in a box.)
inline bool parked_car_cleared(const std::vector<Box>& boxes, std::string_view package, glm::vec3 pos) {
    for (const Box& b : boxes) {
        if (!b.cars) continue;
        if (!b.package.empty() ? b.package == package : inside(b, pos)) return true;
    }
    return false;
}
// Somebody (or a car) of the NPC world at `pos`: hidden?
inline bool npc_cleared(const std::vector<Box>& boxes, bool is_car, glm::vec3 pos) {
    for (const Box& b : boxes) if ((is_car ? b.cars : b.people) && inside(b, pos)) return true;
    return false;
}
// A package's plot as a box for the NPC world: its outline (x0, z0, x1, z1 in the world) and everything from 30 m
// under its `at` to 400 m over it (a tower's lobby and its roof are the same plot).
inline void plot_box(Box& b, glm::vec4 rect, float at_y) {
    b.lo = glm::vec3(rect.x, at_y - 30.0f, rect.y); b.hi = glm::vec3(rect.z, at_y + 400.0f, rect.w);
}

}  // namespace vibe::scene_clear
