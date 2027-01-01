#pragma once
// PLANTS THAT HANG OVER THE ROCK (2027-01-01): grass that leans over the edge of a wall and falls down its face, ferns on its
// small ledges, creepers down its high parts. This is the rule - where one is rooted and how the face under it runs - on a picture
// of the land from above (the rocks and the ground together, the higher of the two). Where the ground over a cutting ends at the
// rock, a ledge half-way up a cliff, a boulder's flat top: all the same thing there, level behind and a drop in front, and nothing is
// ever rooted inside another rock. Who makes the picture and draws the plants: vk_engine/nature/rock_plants.cpp; the shapes:
// scatter_rock_meshes.inl; how one is bent over its edge: shaders/rock_plants.glsl. Tests `[rock_plants]`. No engine types.
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <vector>

namespace vibe::rock_plants {

constexpr int   kKinds = 3;                 // 0 hanging grass, 1 creeper, 2 fern
constexpr float kLength[kKinds] = { 0.95f, 2.20f, 0.52f };      // how far each reaches from its root at size 1 (m; the meshes' own length)
constexpr float kLipMax = 0.34f;            // m from a root to the edge at the most
constexpr float kLeanMax = 1.15f;           // the face under it: metres out for a metre down at the most (41 degrees from upright)

enum Under : uint8_t { kBare = 0, kSoil = 1, kRock = 2 };        // what is on top at a texel: nothing grows there, the ground, a rock plants may root on

// The land from above: n x n texels of `cell` metres from `org` (the first texel's middle half a cell in).
struct Land {
    int       n = 0;
    float     cell = 0.125f;
    glm::vec2 org{0.0f};
    std::vector<float>   h;
    std::vector<uint8_t> under;
    int   at(glm::vec2 p) const {
        const int x = int((p.x - org.x) / cell), z = int((p.y - org.y) / cell);
        return (x < 0 || z < 0 || x >= n || z >= n || p.x < org.x || p.y < org.y) ? -1 : z * n + x;
    }
};

struct Plant {
    glm::vec3 root{0.0f};
    uint8_t   kind = 0;
    float     size = 1.0f;
    float     yaw = 0.0f;                   // the mesh's +z turned to the way it hangs: (-sin yaw, 0, cos yaw)
    float     lip = 0.0f;                   // metres from the root to where the face begins
    float     lean = 0.0f;                  // the face under it: metres out for a metre down (0: upright or overhanging - it hangs free)
    float     seed = 0.0f;                  // 0 .. 1, its own
};

// The plants rooted in lo <= (x, z) < hi; the picture must reach kMargin further on every side. `grows` 0 .. 1: how much grows here
// at all (height, drought). The same place gives the same plants, seen from
// the next chart as well: it all repeats once in kRepeat metres, a chart's whole tile (globe::kTile).
constexpr float kRepeat = 6400.0f;
constexpr float kMargin = 1.25f;
void find(const Land& land, glm::vec2 lo, glm::vec2 hi, float grows, std::vector<Plant>& out);

// For a test, and for whoever wants to know why one stands there: the edge at p. False: no edge a plant could hang over.
struct Edge { glm::vec2 out{0.0f}; float lip = 0.0f, lean = 0.0f, drop = 0.0f, rich = 0.0f; };
bool edge_at(const Land& land, glm::vec2 p, Edge& e);

} // namespace vibe::rock_plants
