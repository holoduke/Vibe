#pragma once
// THE POLICE STATION AND THE PRISON (2026-12-13; docs/ARCHITECTURE.md "The police station and the prison").
// The place is DATA: the package levels/city/places/police_station (made by tools/police_station/make_police_station.py),
// read by the one loader. This header is for whoever writes BEHAVIOUR there (police cars that park, an arrest, a
// release): where the place is, and its ANCHORS - named points with a facing, written by the model's script into the
// package's sidecar police.col:
//     anchor <name> <x> <y> <z> <yaw>      in the place's frame (from its `at`; x east, y up, z south),
//                                          yaw in radians, forward = (sin yaw, ., -cos yaw)
// THE NAMES (the script's list; tests/test_police_station.cpp holds every one of them to the model):
//   police_bay_0 .. 9        the police cars' bays in the fenced car park: the car's middle, nose in
//   garage_bay_0 .. 2        before the garage's three roller doors, nose to the door
//   entry_in, entry_out      the two lanes where the public road ends at the plot (the way each is driven)
//   spine_station, spine_prison, spine_yard   on the plot's spine road abreast of each turn off it, driving in
//   visitor_strip            the aisle before the visitors' bays (those are `bay` lines of parking.col: parked cars)
//   yard_gate_in, yard_gate_out   the car park's gateway, each lane, the way it is driven; yard_lane_in / _out 16 m inside
//   station_door             outside the entrance, facing in          station_lobby    inside it
//   booking_desk             before the desk's hatch, facing it       booking_officer  behind it, facing the public
//   station_cells_door       the start of the cells' corridor         station_cell_0 .. 2   in a holding cell, facing its door
//   station_release          on the plaza, facing away from the door
//   prison_gate, prison_gate_out   before the vehicle lock (the lane in / out)   prison_sally   inside the lock
//   prison_gate_inner        beyond the inner gate, in the compound
//   prison_block_door, prison_block_lobby   the cell block's door (outside), its lobby
//   prison_cell_0 .. 7       in a cell of the block's ground floor, facing its door
//   prison_yard              the middle of the exercise yard's court  prison_yard_gate   the gap in the court's fence
//   prison_visitors_door     before the gatehouse's door              release   where a freed prisoner stands, outside the wall
// The gates, the barriers and the cells' doors are MODELLED OPEN; moving ones are behaviour (as gates.cpp's booms).
// No engine types: tests/test_police_station.cpp.
#include <glm/glm.hpp>

#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace vibe::police_station {

inline constexpr const char* kId = "police_station";               // the package's id (places::home().find(kId))
inline constexpr const char* kRoad = "police_station/access";      // its road off the south highway (highway::road_line)
inline constexpr glm::vec3 kAt{ 1857.0f, 55.0f, 2355.0f };         // the plot's middle on the ground (police.places `at`)
inline constexpr float kHalfX = 55.0f, kHalfZ = 80.0f;             // the plot: 110 m east-west, 160 m north-south
inline constexpr float kPad = 0.06f;                               // the paving's top over the ground (asphalt: 3 cm more)
inline constexpr int kBays = 10, kGarageBays = 3, kStationCells = 3, kPrisonCells = 8;

// The four cabinets against the wall behind Reception (station() in the
// package generator). The same centres drive the sloping stands and Use.
inline constexpr float kCabinetTop = 1.375f;
struct WeaponStand {
    int slot;
    float z, width;
    const char* name;
    glm::vec2 hooks[2];   // lateral and vertical offsets on the sloping pad, in metres
    glm::vec3 centre() const { return {-4.29f, kCabinetTop + .188f, z}; }
};
inline constexpr WeaponStand stands[] = {
    {2, -49.13f, 1.10f, "MR-7 RIFLE",         {{-.22f, .039f},{.310f, .012f}}},
    {3, -47.83f,  .68f, "SERVICE PISTOL",     {{-.06f, .015f},{.077f,-.084f}}},
    {4, -46.54f, 1.16f, "ROOK DOUBLE BARREL", {{-.21f,-.004f},{.314f,-.052f}}},
};

// Station-local eye. Only the aisle behind the counter has access. Test the
// sight line at the stand rather than picking the nearest gun through a wall.
inline int aimed_weapon(glm::vec3 eye, glm::vec3 look) {
    if (eye.x < -6.24f || eye.x > -4.5f || eye.z < -49.99f || eye.z > -45.f ||
        eye.y < 1.f || eye.y > 2.2f || look.x < .25f) return 0;
    for (const auto& stand : stands) {
        const auto d = stand.centre() - eye;
        const float reach = d.x / look.x;
        if (reach <= 1.95f && std::abs(d.z - look.z * reach) <= stand.width * .5f &&
            std::abs(d.y - look.y * reach) <= .34f) return stand.slot;
    }
    return 0;
}

struct Anchor {
    std::string name;
    glm::vec3 p{0.0f};
    float yaw = 0.0f;
    glm::vec2 fwd() const { return glm::vec2(std::sin(yaw), -std::cos(yaw)); }
};

// Every `anchor` line of a sidecar's text, carried to `base` (the place's `at`: Place::at; kAt for home's).
inline std::vector<Anchor> parse_anchors(std::string_view text, glm::vec3 base) {
    std::vector<Anchor> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string_view::npos) e = text.size();
        const std::string line(text.substr(at, e - at));
        at = e + 1;
        if (line.compare(0, 7, "anchor ") != 0) continue;
        char name[64] = {};
        Anchor a; float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(line.c_str(), "anchor %63s %f %f %f %f", name, &x, &y, &z, &a.yaw) != 5) continue;
        a.name = name; a.p = base + glm::vec3(x, y, z);
        out.push_back(std::move(a));
    }
    return out;
}

// The anchor of that name, nullptr: none.
inline const Anchor* find(const std::vector<Anchor>& v, std::string_view name) {
    for (const Anchor& a : v) if (a.name == name) return &a;
    return nullptr;
}
// "<stem>_<i>": police_bay_3, prison_cell_0.
inline std::string numbered(std::string_view stem, int i) { return std::string(stem) + "_" + std::to_string(i); }

}  // namespace vibe::police_station
