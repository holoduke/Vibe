#pragma once
// THE ROADS BETWEEN PLACES, as the rule for the rock beside a cutting reads them (2027-01-01, the owner: "also cuts through mountains. So algorithm must
// detect it"; vk_engine/nature/rock_cliffs.cpp, 3b). The home network's lines lie still and are asked for one by one (engine/highway.h). These come and go with
// the place packages round the player (engine/sector_roads.h Line, `ways`), in the chart he is in, and the rule runs on workers: so they are one set that is
// never changed once it is given out - whoever works with it holds it -, every line with its points the same distance apart.
#include "engine/sector_roads.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace vibe::cut_roads {

constexpr float kStep = 2.0f;          // m between two points
constexpr int   kBlock = 24;           // points the rule takes at a time
constexpr float kPortalFree = 16.0f;   // m before a tunnel's portal, and before a bridge's first stone: that is the masons' wall, or the bank of a river

struct Road {
    std::string id;                    // whose it is: the package's name
    std::vector<glm::vec3> p;
    std::vector<float>     half;       // to the asphalt's edge: a bend is wider
    std::vector<uint8_t>   shut;       // no rock there: in a tunnel, on a bridge, and just before either
};
struct Block { int line = 0, b = 0, i0 = 0, i1 = 0; };      // `line` < 0: of a Road, -1 - its number (else a line of the home network); b: a number its faces are drawn by lot with
struct Near {
    std::vector<Road> of;
    std::vector<std::string> ids;      // (theirs: a road's own clearing keeps rocks off - not the ones it was dug through)
    sector_roads::Field at;            // where a road is, of them all
    float cell = 64.0f;
    std::unordered_map<int64_t, std::vector<Block>> blocks;      // by the cell (of `cell` m) their first point lies in
    static int64_t key(float x, float z, float cell);
    const std::vector<Block>* in(float x, float z) const { const auto it = blocks.find(key(x, z, cell)); return it == blocks.end() ? nullptr : &it->second; }
};

// `to`: the line's frame -> the chart. Nothing for a loop or a line too short to be cut anywhere.
bool road_of(const sector_roads::Line& l, const std::string& id, const std::function<glm::vec3(glm::vec3)>& to, Road& out);
void add(Near& n, const sector_roads::Line& l, const std::string& id, const std::function<glm::vec3(glm::vec3)>& to);

}  // namespace vibe::cut_roads
