#pragma once
// THE PLACES SEEN FROM FAR AWAY, AS THE GRAPHICS CARD READS THEM (2026-12-28; docs/systems/places.md "Places seen from far away").
//
// Out of the cards (engine/sector_card.h) of everything that may be in sight comes one block of bytes: the land round the player as a
// grid - which places lie in each cell of it - then the places, then their cells in all their sizes. shaders/far_sectors.glsl is its
// layout, keep in step. Made on a worker (vk_engine/places/far_sectors.cpp); the frame only says which block is the newest.
// No engine types: tests/test_sector_card.cpp looks up in it as the shader does.

#include "engine/sector_card.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vibe::far_window {

constexpr int    kSide = 256;                    // grid cells a side
constexpr int    kInCell = 15;                   // places in one of them
constexpr size_t kItemsMost = 6000;

// A place's card in all its sizes, the finest first, down to a single cell. Made once.
struct Sizes {
    std::vector<sector_card::Card> of;
    float half = 0.0f;                           // how far it reaches from its middle (m)
    float light = 0.0f;                          // all its light: m2 as good as lit panes
};
std::shared_ptr<const Sizes> sizes_of(sector_card::Card c, int finest = 0);      // (finest: so many of the finest left out - it will never be seen from near)

struct Item { std::shared_ptr<const Sizes> sizes; };

// Where one place's cells came to lie, for the simple model's draw.
struct Placed {
    std::string id;
    glm::dvec3 G{0.0, 1.0, 0.0}, E{1.0, 0.0, 0.0}, S{0.0, 0.0, 1.0};      // its middle on the planet, its east and south there
    float y = 0.0f, half = 0.0f, step = 0.0f, x0 = 0.0f, z0 = 0.0f, high = 0.0f;
    struct Size { uint32_t first = 0; uint8_t nx = 0, nz = 0; float cell = 0.0f; };      // (first: bytes from the block's start)
    std::vector<Size> sizes;
};

struct Block {
    std::vector<uint8_t> bytes;                  // empty: nothing in sight
    std::vector<Placed>  places;
    size_t left_out = 0;                         // no room for them
};

// `G`: the middle of the window, `radius` how far it reaches (m), `glow`: how far a place's light spreads on the ground as it is seen (m).
// The items come nearest first; what does not fit into `room` bytes is left out from the far end.
void pack(const glm::dvec3& G, double radius, float glow, const std::vector<Item>& items, size_t room, Block& out);

}  // namespace vibe::far_window
