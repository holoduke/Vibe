#pragma once
// A PLACE AS IT LOOKS FROM FAR AWAY (2026-12-28; docs/systems/places.md "Places seen from far away"; the owner: "from a certain
// distance we would be able to see multiple sectors at the same time, in lower lod level depending on distance .. the lowest lod
// level is just a super simple model, almost a texture, visible from space").
//
// A CARD is that: the place seen from above on a grid of cells a few metres wide - for each the colour of what is seen, how much
// of the cell it fills, how high it stands, the colour of its walls and the light it gives at night. A few KB a place. Out of
// one card come both far pictures: blocks as high as the houses (from 3.8 km on, where the real models end) and, from high up
// and from space, patches of colour on the land with their lights (vk_engine/places/far_sectors.cpp; shaders/far_sectors.glsl).
//
// NOBODY DRAWS A CARD: `vibe_sectors overview <folder>` makes one out of a place's own coarsest model (of_package), all of a
// register's in one file beside it, `<name>.cards`, which the register names (`overview <file>`): one small answer of the
// central register for hundreds of places. The planet's own villages need no file: theirs is made from the kit (of_village).
//
// A cards file comes from anybody: read() takes nothing on trust. No engine types; any thread: tests/test_sector_card.cpp.

#include "engine/settlements.h"
#include "engine/world_places.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vibe::sector_card {

constexpr int    kFormat = 1;
constexpr int    kSideMost = 96;                  // cells a side
constexpr size_t kCardsMost = 4096;               // in a file
constexpr size_t kBytesMost = 12u << 20;
constexpr float  kCellLeast = 2.5f, kCellGrid = 32.0f;      // metres; a place is about kCellGrid cells wide

struct Cell {
    uint8_t top[3] = { 0, 0, 0 };                 // the colour seen from above (the root of the linear value, 0 .. 255)
    uint8_t cover = 0;                            // how much of the cell it fills
    uint8_t wall[3] = { 0, 0, 0 };                // the colour of what stands upright in it (0 0 0: as the top)
    uint8_t high = 0;                             // over the place's middle, in Card::step
    uint8_t light = 0;                            // at night (the root)
    bool operator==(const Cell&) const = default;
};
struct Card {
    std::string id;
    int         version = 0;
    glm::dvec3  G{0.0, 1.0, 0.0};                 // the place's middle on the planet
    float       y = 0.0f;                         // ... and how high the ground is there
    float       cell = 4.0f, step = 0.25f;        // metres
    float       x0 = 0.0f, z0 = 0.0f;             // the grid's corner from the middle: metres east and south (home's axes there)
    int         nx = 0, nz = 0;
    std::vector<Cell> cells;                      // nz rows of nx
    const Cell& at(int i, int j) const { return cells[size_t(j) * size_t(nx) + size_t(i)]; }
    float half() const;                           // how far its furthest corner lies from the middle
};

// What a card is made of: triangles, looked at from above.
class Sheet {
public:
    void triangle(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 colour, float light);      // (x east, y over the middle, z south; colour linear)
    bool empty() const { return tris_.empty(); }
    Card make() const;
private:
    struct Tri { glm::vec3 p[3]; glm::vec3 colour; float light; };
    std::vector<Tri> tris_;
};

// The mean colour (linear) of a texture slot of a manifest's `material` line; a negative slot is paint: white.
glm::vec3 slot_colour(int slot);

// The card of a place package's folder (a local path): its last level's models, its plots' far ones. `level`: where a place of a level
// stands that has no list of its own (levels/city/world/home.places). false with no error: a road between places, which has none.
bool of_package(const std::string& folder, Card& out, std::string* error = nullptr, const places::Registry* level = nullptr);

// The planet's own villages: the kit's far models, read once.
struct KitPieces { struct Tri { glm::vec3 p[3]; int material = 0; }; std::vector<std::vector<Tri>> pieces; std::vector<std::string> materials; std::string manifest; };
bool read_kit(const settlements::Kit& kit, KitPieces& out);      // (its models are at pkg:village_kit/)
bool of_village(const settlements::Village& v, const settlements::Kit& kit, const KitPieces& pieces, Card& out);

// The same card with cells twice as wide.
Card coarser(const Card& c);

// The file.
std::string write(const std::vector<Card>& cards);
bool read(std::string_view bytes, std::vector<Card>& out, std::string* error = nullptr);

}  // namespace vibe::sector_card
