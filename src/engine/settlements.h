#pragma once
// THE PLANET'S OWN VILLAGES (2026-12-27; docs/systems/places.md "Sectors").
//
// Where nobody made anything, the world does: every sector of kLevel (about 19 km across) is asked whether a village
// stands in it - a mud-brick oasis in dry country, a fishing village on a coast, farms in green country, cabins in the
// hills - and if so where, on what ground, and which pieces of the village kit stand how (assets/kits/village/kit.txt). It
// is a rule and nothing is stored: the same sector gives the same village on every machine and at every visit.
//
// What comes out is an ORDINARY PLACE PACKAGE (write_package: a manifest, its ground, its paths, its logic), so everything
// a hand-made place has - levels of detail, colliders, lamps, cleared woods - a generated one has as well, and the loader
// knows no difference. And that is how a hand-made or a hosted place takes its place: the sector register
// (engine/sector_register.h) is asked first, and only a sector it says nothing about is left to this rule.
//
// Pure functions of the sector; any thread. No engine types: tests/test_settlements.cpp.

#include "engine/sector.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vibe::settlements {

constexpr int    kLevel = 9;             // the sector that holds at most one village (19.5 km across)
constexpr double kHomeClear = 24000.0;   // none this near home (m): that land has its own places
constexpr int    kVersion = 4;           // of what is written: raise it when a village's files would come out differently (where it stands does not hang on it)

enum class Kind : uint8_t { None, Oasis, Coast, Farm, Mountain };
inline const char* kind_word(Kind k) { constexpr const char* w[] = { "none", "oasis", "coast", "farm", "mountain" }; return w[int(k)]; }
inline Kind kind_of(std::string_view w) { for (int k = 1; k <= 4; ++k) if (w == kind_word(Kind(k))) return Kind(k); return Kind::None; }

// ---- The kit ----
struct Piece {
    std::string name, kinds, role;
    glm::vec4   box{0.0f};              // the ground it takes in its own frame: x0 z0 x1 z1
    // Its people (kit.txt "THE PEOPLE"; settlement_people.cpp): from before the door to the room, seats, places to stand.
    struct Sit { glm::vec3 p{0.0f}; float yaw = 0.0f; glm::vec3 node{0.0f}; };
    struct Stand { std::string kind; glm::vec3 p{0.0f}; float yaw = 0.0f; glm::vec3 aim{0.0f}; };
    bool home = false;
    std::vector<glm::vec3> way;
    std::vector<glm::vec4> solids;
    std::vector<Sit> sits;
    std::vector<Stand> stands;
};
struct Kit {
    std::vector<Piece> pieces;
    std::string        manifest;        // its materials, colours and distances, as they go into a village's manifest
    bool ok() const { return !pieces.empty(); }
};
Kit parse_kit(std::string_view text);

// ---- A village ----
struct Plot { int piece = 0; bool mirror = false; int colours = 0, turns = 0; glm::vec3 at{0.0f}; int number = 0; };
struct Path { std::vector<glm::vec2> pts; float width = 3.0f; };
struct Rail { glm::vec2 a{0.0f}, b{0.0f}; bool stone = false; };
struct Village {
    sector::Id  sector;
    Kind        kind = Kind::None;
    std::string id, name;
    glm::dvec3  G{0.0, 1.0, 0.0};       // its middle on the planet
    glm::dvec2  home{0.0};              // ... in home coordinates
    float       y = 0.0f;               // the ground there
    glm::vec2   grade{0.0f};            // how the village's ground runs: metres up a metre east, a metre south
    glm::vec4   ground{0.0f};           // what is levelled, in the village's frame (x east, z south from its middle): x0 z0 x1 z1
    int         turns = 0;              // which way its front lies (quarter turns: 0 south)
    std::vector<Plot> plots;
    std::vector<Path> paths;
    std::vector<Rail> rails;
    float height_at(glm::vec2 p) const { return grade.x * p.x + grade.y * p.y; }      // over y
};

// What the register or its maker says of a sector whose village is still laid out by the rule.
struct Wish { Kind kind = Kind::None; std::string name; int houses = 0; bool must = false; };      // (must: a village stands there whatever the dice say)

// The village of a sector. False: none. About a millisecond of land read (a worker's call).
bool find(sector::Id cell, float water_level, const Kit& kit, Village& out, const Wish& wish = {});

// ... and one where its maker wants it (`vibe_sectors new <folder> <x> <z>`), whatever stands near: `home` its middle, `turns` quarter turns of its
// front. False: water there, or a kind that has to find its own spot (a coast).
bool find_at(glm::dvec2 home, Kind kind, int turns, float water_level, const Kit& kit, Village& out, const Wish& wish = {});

// The point of the planet at (x, z) of a village's frame.
glm::dvec3 at(const Village& v, glm::vec2 p);

// ---- As a package ----
std::string manifest(const Village& v, const Kit& kit);
std::string places_text(const Village& v);
std::string logic_text(const Village& v);
std::string people_text(const Village& v, const Kit& kit);      // who lives there: a .nav (settlement_people.cpp; empty: nobody)
std::vector<glm::vec2> curve(const Path& p);                    // a path as it is laid: a point every 2 m
// Its paths and fences: a .mesh (sets s near, l2 far) and the .col beside it.
void        ground_files(const Village& v, std::string& mesh, std::string& col);
// All of it into `folder` (made when it is not there; a folder already holding this version is left). False: not written.
bool        write_package(const Village& v, const Kit& kit, const std::string& folder, std::string* error = nullptr);

}  // namespace vibe::settlements
