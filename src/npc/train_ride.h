#pragma once
// ABOARD A TRAIN THAT RUNS BY THE CLOCK (2026-12-30; no engine types; tests/test_train_ride.cpp; who does it: npc/npc_train_ride.cpp)
//
// Neo City's train follows from the time alone (engine/sector_logic.h `track`), and so does everybody in it: a place in the car's own
// metres at a moment, carried by where the car is at that moment. So a passenger never slides on his seat, however fast it goes.
//
// THE CAR'S OWN METRES: x to its right, y up from the rails, z BACK, so that a heading of 0 looks the way it drives (npc::View::yaw).
// The measures are tools/planet/neo_line.py's: keep in step.
//
//   seats      along the walls, faces to the aisle: 0 .. 7 on the right between the doors, 8 .. 15 on the left, then two beyond each
//              door on each side (16, 17 right front, 18, 19 left front, 20, 21 right back, 22, 23 left back)
//   way_in     from where somebody stands on the platform through the doorway, along the aisle, a turn, and down on his seat
//   way_out    up, along the aisle, out, and clear of the next one
#include "npc/seat_trip.h"

#include <cstdint>
#include <functional>

namespace vibe::npc::trainride {

constexpr int   kSeats = 24, kCarsMost = 8, kTrainsMost = 8;
constexpr float kFloor = .92f, kCushion = kFloor + .45f;      // m over the rails (the platform lies as high)
constexpr float kDoor = 3.1f, kSide = 1.28f, kWall = 1.84f;   // a doorway's middle before and behind the car's; the car's side; the platform's wall of glass
constexpr float kSeatX = .90f, kBefore = .32f;                // a cushion's middle; the feet of somebody about to sit down, before it
constexpr float kApart = 1.15f;                               // s between two people in a doorway

enum class Car : uint8_t { Middle, Head, Tail };              // (where its cab is: none, at its front, at its back)

inline bool  seat_there(int k, Car c) { return k >= 0 && k < kSeats && !(c == Car::Head && k >= 16 && k < 20) && !(c == Car::Tail && k >= 20); }
inline float seat_x(int k) { return (k < 16 ? k < 8 : (k & 2) == 0) ? kSeatX : -kSeatX; }
inline float seat_z(int k) { return k < 16 ? -1.96f + .56f * float(k & 7) : k < 20 ? -4.20f - .56f * float(k & 1) : 4.20f + .56f * float(k & 1); }
inline float door_z(int d) { return d ? kDoor : -kDoor; }     // (0 the front one)
inline int   near_door(int k) { return seat_z(k) > 0 ? 1 : 0; }

inline Passenger seated(int k) {
    Passenger r{{seat_x(k), kFloor, seat_z(k)}, seat_x(k) > 0 ? -.5f * SeatTrip::pi : .5f * SeatTrip::pi, 0, true, kCushion - kFloor};
    r.own_floor = r.aboard = true;
    return r;
}
inline glm::vec3 before_seat(int k) { const float x = seat_x(k); return {x - std::copysign(kBefore, x), kFloor, seat_z(k)}; }

// door: the moment he is in the doorway; clear: he is out of the next one's way.
struct Ride { SeatTrip trip; float door = 0, clear = 0; };

// side: where the platform is, 1 to the car's right, -1 to its left. from: in the car's metres.
inline Ride way_in(int k, int d, int side, glm::vec3 from) {
    Ride o; const float s = float(side), z = door_z(d);
    o.trip.start = {0, 0}; o.trip.to = seated(k);
    auto& w = o.trip.way;
    w.begin({from.x, kFloor, from.z});
    w.to({s * (kWall + .12f), kFloor, z}, 1.15f);
    w.to({s * kSide, kFloor, z}, 1.05f); const int in_door = w.n - 1;
    w.to({s * .38f, kFloor, z}, .95f);
    const glm::vec3 feet = before_seat(k);
    w.to({0, kFloor, feet.z}, 1.f);
    w.to(feet, .8f);
    o.door = o.trip.passes(in_door); o.clear = o.trip.passes(in_door + 1);
    return o;
}
inline Ride way_out(int k, int d, int side) {
    Ride o; const float s = float(side), z = door_z(d);
    o.trip.end = {0, 0}; o.trip.from = seated(k);
    const glm::vec3 feet = before_seat(k);
    auto& w = o.trip.way;
    w.begin(feet);
    w.to({0, kFloor, feet.z}, .8f);
    w.to({s * .38f, kFloor, z}, 1.05f);
    w.to({s * kSide, kFloor, z}, 1.1f); const int in_door = w.n - 1;
    w.to({s * (kWall + .5f), kFloor, z}, 1.15f);
    w.to({s * (kWall + 1.35f), kFloor, z - std::copysign(.25f, z)}, 1.2f);
    o.door = o.trip.passes(in_door); o.clear = o.trip.passes(in_door + 1);
    return o;
}

// -1: it is full. `taken`: a bit a seat; `salt`: whoever asks. Not right beside somebody while there is room, and not far from his door.
inline int pick_seat(uint32_t taken, uint32_t salt, Car c, int d) {
    int best = -1; float most = -1e9f;
    for (int k = 0; k < kSeats; ++k) {
        if (!seat_there(k, c) || (taken >> k & 1u)) continue;
        const auto by = [&](int q) { return q >= 0 && q < kSeats && (q < 16) == (k < 16) && (k < 16 ? q / 8 == k / 8 : q / 2 == k / 2) && (taken >> q & 1u); };
        uint32_t h = (salt * 2654435761u) ^ (uint32_t(k) * 40503u); h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
        const float score = 2.f * float(h & 1023u) / 1023.f - (by(k - 1) ? 2.2f : 0.f) - (by(k + 1) ? 2.2f : 0.f) - .35f * std::abs(seat_z(k) - door_z(d));
        if (score > most) { most = score; best = k; }
    }
    return best;
}

// WHAT A WORLD IS TOLD OF THE LINE (the engine's half: vk_engine/places/sector_people.cpp). Both are asked for any moment on the line's own clock.
struct Standing { int stop = -1; double since = 0, left = 0; int side = 0; float doors = 0; };      // (sector_logic Track::Stand; side: 1 the platform is to the train's right)
struct Line {
    int trains = 0, cars = 0;
    std::function<Standing(int train, double t)> stand;
    std::function<glm::mat4(int train, int car, double t)> car;      // (in the world: x forward, y up from the rails, z to its right)
    explicit operator bool() const { return trains > 0 && cars > 0 && stand && car; }
    Car kind(int c) const { return cars < 2 ? Car::Middle : c == 0 ? Car::Head : c == cars - 1 ? Car::Tail : Car::Middle; }
};
inline glm::vec3 from_car(const glm::mat4& M, glm::vec3 p) { return glm::vec3(M * glm::vec4(-p.z, p.y, p.x, 1.f)); }
inline glm::vec3 to_car(const glm::mat4& M, glm::vec3 p) {
    const glm::vec3 d = p - glm::vec3(M[3]);
    return {glm::dot(d, glm::vec3(M[2])), glm::dot(d, glm::vec3(M[1])), -glm::dot(d, glm::vec3(M[0]))};
}
inline float yaw_of(const glm::mat4& M) { return std::atan2(M[0].x, -M[0].z); }

}  // namespace vibe::npc::trainride
