#pragma once
// THE TOWER'S INSIDE (2026-12-13; docs/ARCHITECTURE.md "The tower's inside"): the lobby's lifts, floor 33, Ritler's
// apartment. The place is DATA - the package assets/places/tower, made by tools/tower/make_tower.py +
// tower_inside.py. This header is what code reads of it: its ANCHORS, its LIFTS, and the rule of a ride.
//
// ANCHORS: lines of tower.col, `anchor <name> <x> <y> <z> <yaw>`, in the place's frame (from its `at`; x east, y up,
// z south), yaw in radians, forward = (sin yaw, ., -cos yaw). The names (tests/test_tower.cpp holds each to the model):
//   lobby_door        on the plaza before the entrance, facing in      lobby_inside   inside the doors
//   lobby_desk        before the reception desk                         lobby_mail     before the mail wall
//   lobby_lift        before the story's lift (shaft 3) in the lobby    lobby_lift_b   before the other (shaft 2)
//   lift_car          inside that lift's car at the lobby               lift_car_b
//   floor_car         inside its car at floor 33                        floor_car_b
//   floor_lift        on floor 33's landing before the lift             floor_lift_b
//   corridor_1 .. 3   the way from the landing to the apartment's door
//   apartment_door    in the corridor before Ritler's door, facing it   apartment_inside   a step inside
//   apartment_spawn   where the player stands when this is home         apartment_window   at the glass, looking out
//   apartment_bed     beside the bed    apartment_desk   at the desk's chair    apartment_sofa   before the sofa
//
// THE LIFT. Each working shaft has TWO CARS that never move: one at the lobby, one at floor 33, the same plan
// kRise apart (tower.col: `lift <shaft> <stop> x y z`, a car's middle on its floor). Whoever stands in a car while
// its doors have shut is CARRIED: after kRideSeconds the game puts him at the same spot of the shaft's other car and
// that car's doors open. Each machine does this for its own player only (two players in one car both go; nothing new
// goes over the wire: the doors are the door system's, a player's place is his own). `step` below is the whole rule;
// vk_engine/places/tower.cpp feeds it and does what it says.
//   A TRULY MOVING CAR would need what the engine does not have: a collider that moves and CARRIES - the level's
//   colliders are static boxes, platform_carry.h carries on vehicle bodies only -, for the player, for NPCs and for
//   bodies; a shaft 132 m high with landing doors per floor; the car's place shared between machines (a few bytes: a
//   protocol change). The two-car lift fakes none of that.
// No engine types: tests/test_tower.cpp.
#include <glm/glm.hpp>

#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace vibe::tower {

inline constexpr const char* kId = "tower";
inline constexpr glm::vec3 kAt{ 1768.0f, 66.0f, 4096.0f };        // the plot's middle on the terrace (home.places `tower`)
inline constexpr int   kFloor = 33;                                 // the apartment's floor
inline constexpr float kRise = 132.0f;                              // floor 33's slab over the lobby's
inline constexpr float kFloorOver = 0.22f;                          // a finished floor over its slab
inline constexpr int   kStoryShaft = 3;                             // the lift the story rides (lobby_lift / lift_car / floor_car / floor_lift)
inline constexpr float kRideSeconds = 6.0f;                         // doors shut .. the other car
inline constexpr float kShutWait = 0.6f;                            // the doors must have stood shut this long before the car "leaves"
inline constexpr float kOpenWait = 0.8f;                            // arrived: a press at the doors after this long shut (and again)
inline constexpr float kDoorReach = 1.6f;                           // a leaf belongs to a car when its doorway's middle is this near the car's front

struct Anchor {
    std::string name;
    glm::vec3 p{0.0f};
    float yaw = 0.0f;
    glm::vec2 fwd() const { return glm::vec2(std::sin(yaw), -std::cos(yaw)); }
};
struct Car {
    int shaft = 0, stop = 0;       // stop 0: the lobby, 1: floor 33
    glm::vec3 mid{0.0f};           // its middle, on its floor
    glm::vec3 front() const { return mid + glm::vec3(1.3f, 0.0f, 0.0f); }      // its doorway's middle (the doors face east)
};

inline void each_line(std::string_view text, const char* word, const auto& fn) {
    const size_t wl = std::char_traits<char>::length(word);
    size_t at = 0;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string_view::npos) e = text.size();
        const std::string line(text.substr(at, e - at));
        at = e + 1;
        if (line.compare(0, wl, word) == 0 && line.size() > wl && line[wl] == ' ') fn(line);
    }
}
// Every `anchor` line of the sidecar's text, carried to `base` (the place's `at`).
inline std::vector<Anchor> parse_anchors(std::string_view text, glm::vec3 base) {
    std::vector<Anchor> out;
    each_line(text, "anchor", [&](const std::string& line) {
        char name[64] = {};
        Anchor a; float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(line.c_str(), "anchor %63s %f %f %f %f", name, &x, &y, &z, &a.yaw) != 5) return;
        a.name = name; a.p = base + glm::vec3(x, y, z);
        out.push_back(std::move(a));
    });
    return out;
}
inline const Anchor* find(const std::vector<Anchor>& v, std::string_view name) {
    for (const Anchor& a : v) if (a.name == name) return &a;
    return nullptr;
}
// Every `lift` line: the cars.
inline std::vector<Car> parse_cars(std::string_view text, glm::vec3 base) {
    std::vector<Car> out;
    each_line(text, "lift", [&](const std::string& line) {
        Car c; float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(line.c_str(), "lift %d %d %f %f %f", &c.shaft, &c.stop, &x, &y, &z) != 5) return;
        c.mid = base + glm::vec3(x, y, z);
        out.push_back(c);
    });
    return out;
}
// The car these feet stand in (-1: none): 2.5 m deep, 2.1 m wide, its floor a hand under or over the feet.
inline int car_of(const std::vector<Car>& cars, glm::vec3 feet) {
    for (size_t i = 0; i < cars.size(); ++i) {
        const glm::vec3 d = feet - cars[i].mid;
        if (std::abs(d.x) < 1.2f && std::abs(d.z) < 1.02f && d.y > -0.3f && d.y < 1.0f) return int(i);
    }
    return -1;
}
// The shaft's other car (-1: none).
inline int other_car(const std::vector<Car>& cars, int i) {
    if (i < 0 || size_t(i) >= cars.size()) return -1;
    for (size_t k = 0; k < cars.size(); ++k) if (int(k) != i && cars[k].shaft == cars[size_t(i)].shaft) return int(k);
    return -1;
}
// Where a rider at `feet` in car `from` stands in car `to`: the same spot.
inline glm::vec3 hop(const Car& from, const Car& to, glm::vec3 feet) { return feet + (to.mid - from.mid); }

// ONE RIDER'S RIDE (each machine: its own player).
struct Ride {
    enum Phase : int { Out = 0, In = 1, Riding = 2, Arrived = 3 };
    int   phase = Out;
    int   car = -1;         // the car he is in (Riding: the one he left from)
    bool  armed = false;    // he has seen this car's doors open while in it: when they shut, it leaves
    float t = 0.0f;
};
enum class Act : int { None = 0, Hop = 1, Press = 2 };      // Hop: put him in the other car now; Press: the key at this car's doors
// car: the car his feet are in now (-1 none); doors: how far that car's doors stand open (0 shut .. 1, the widest leaf).
inline Act step(Ride& r, int car, float doors, float dt) {
    if (r.phase == Ride::Riding) {                       // (a ride goes on whatever he does: he is in a shut car)
        r.t += dt;
        if (r.t < kRideSeconds) return Act::None;
        if (car != r.car) { r = Ride{}; return Act::None; }      // (he got out all the same - a door forced, a fall: no hop)
        r.phase = Ride::Arrived; r.t = 0.0f; r.armed = false;
        return Act::Hop;
    }
    if (car < 0) { r = Ride{}; return Act::None; }
    if (r.phase == Ride::Out || (r.phase == Ride::In && car != r.car)) { r.phase = Ride::In; r.car = car; r.armed = doors > 0.5f; r.t = 0.0f; return Act::None; }
    if (r.phase == Ride::Arrived) {
        r.car = car;
        if (doors > 0.5f) { r.phase = Ride::In; r.armed = true; r.t = 0.0f; return Act::None; }
        r.t += dt;
        if (doors <= 0.02f && r.t >= kOpenWait) { r.t = 0.0f; return Act::Press; }
        return Act::None;
    }
    // In: wait for the doors to have opened once, then to stand shut
    if (doors > 0.5f) { r.armed = true; r.t = 0.0f; return Act::None; }
    if (!r.armed || doors > 0.02f) { r.t = 0.0f; return Act::None; }
    r.t += dt;
    if (r.t >= kShutWait) { r.phase = Ride::Riding; r.t = 0.0f; }
    return Act::None;
}

}  // namespace vibe::tower
