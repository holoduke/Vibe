#pragma once
// A HOSTED PLACE'S OWN ROADS (2026-12-28; docs/systems/hosting-a-sector.md "Its roads").
//
// Its maker writes the points a road runs through (`roads <file>` in place.pkg); `vibe_sectors roads <place>` makes ordinary files
// of it, once, on the maker's machine: the road's model in two details, the ground levelled under it (height tiles), where nothing
// grows, and `roads.ways` - its middle line as it lies, which is all the game reads of it (a few KB). So a road costs a player's
// machine what any other model costs, and nothing is worked out while the game runs.
//
//   road <name>                       metres in the place's own frame: x east, z south of its middle
//     via <x> <z>  <x> <z> ..         the points it runs through, in order (several lines go on)
//     loop                            it closes on itself (else it has two ends)
//     width <m>                       2.5 .. 12 (6; with cars at least 6: they drive on the right)
//     surface asphalt | dirt
//     marks none | middle | edges | both
//     turn                            a turning place at each end (with cars there is one anyway): 9.5 m round its last point
//     cars <n> [limit <km/h>]         so many cars are about on it (0 .. 12), and how fast they may (40). One road of a place has cars
//
// Pure: text and numbers in, text and numbers out. tests/test_sector_roads.cpp.
#include <glm/glm.hpp>

#include "engine/road_wear.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vibe::sector_roads {

struct Mouth { glm::vec3 at{0.0f}; glm::vec2 in{0.0f, 1.0f}; float half = 3.25f; };      // a tunnel's portal. at: the road's middle under it; in: the way into the mountain

constexpr int   kRoadsMost = 12, kPointsMost = 200, kCarsMost = 12;
constexpr float kLengthMost = 4000.0f;                 // m, all of a place's roads together
constexpr float kLane = 1.9f;                          // a car's middle from the road's (npc_impl.h kLane - keep in step)
constexpr float kTurnR = 6.0f, kTurnIn = 14.0f;        // the turning place: the course's circle, and how far before it the road widens
constexpr float kTurnOut = kTurnR + kLane + 1.6f;      // ... its edge
constexpr float kOver = 0.32f, kCrown = 0.03f;         // m: the surface over the bed made for it (the land has small bumps of its own, up to 20 cm: they came through a road 10 cm over it; and it settles by up to 10 cm); its middle over its edges
constexpr float kShoulder = 0.45f, kShoulderDrop = 0.05f;      // the gravel beside it ...
constexpr float kVerge = 1.2f, kVergeDrop = 0.50f;     // ... and from there the slope down into the ground, to this far from its edge
inline float verge_drop(float d) { return d <= 0.0f ? 0.0f : d < kShoulder ? kShoulderDrop * d / kShoulder : kShoulderDrop + (kVergeDrop - kShoulderDrop) * (d - kShoulder) / (kVerge - kShoulder); }
constexpr float kStep = 2.5f;                          // m between the points of a line

struct Road {
    std::string name;
    float width = 6.0f, limit = 40.0f / 3.6f;
    bool  dirt = false, loop = false, turn = false, middle = true, edges = true;
    int   cars = 0;
    bool  worn = true;                      // patched, cracked, settled and dented (road_wear.h); `wear none`: as new
    std::vector<glm::vec2> via;
};
bool parse(std::string_view text, std::vector<Road>& out, std::string* error = nullptr);
// `meets <folder>` in it: another place, seen from this one's folder, whose roads lie there already (sector_roads_make.cpp Neighbours).
std::vector<std::string> meets_of(std::string_view text);

// WHAT STANDS BESIDE A ROAD OVER A MOUNTAIN (sector_link.cpp says where; metres from the line's first point; side: 1 right of the way it runs, -1 left).
struct Rail  { float side = 1, a = 0, b = 0; bool ends_a = true, ends_b = true; };      // a guard rail; where it ends it goes down into the ground (else the next piece of road has the rest)
struct Board { float side = 1, at = 0; };                                                // a board with an arrow, on the outside of a sharp bend

// A STRETCH THROUGH THE MOUNTAIN (sector_tunnel.h): from, to; a portal stands at an end that is a mouth (else the next piece of road goes on in it).
struct Bore {
    float a = 0, b = 0; bool mouth_a = true, mouth_b = true;
    float before = 0, beyond = 0;      // m of the same tunnel in the pieces of road before and after this one
    std::string name;                  // over its portals: A-Z 0-9 - . and spaces
};

// A STRETCH OVER A RIVER (sector_bridge.h): from, to, and how high the water stands under it (as the line's own heights).
struct Bridge { float a = 0, b = 0, water = 0; };

// A road as it lies: its middle line (y: over the place's origin; a loop's last point is its first), half as wide as `w` there.
struct Line {
    std::string name;
    bool  dirt = false, loop = false, turn = false, middle = true, edges = true;
    int   cars = 0;
    float limit = 11.0f, half = 3.0f;
    std::vector<glm::vec3> p;
    std::vector<float>     w;
    std::optional<glm::vec3> before, after;      // (a piece of a longer road, sector_link.h: the next point beyond its ends, so that the two cuts at a joint are one)
    float s0 = 0.0f;                             // the metre it starts at: its paint, its patches and its dents go by it
    bool  worn = false;                          // (road_wear.h)
    std::vector<float> calm;                     // ... the metres where other roads meet it: as it was laid there
    float crown_a = kCrown, crown_b = kCrown;    // how much higher its middle lies than its edges at its two ends (a road of the level's own has more: it is level with that there)
    std::vector<Rail>  rails;
    std::vector<Board> boards;
    std::vector<Bore>  bores;
    std::vector<Bridge> bridges;
    float posts = 0.0f;                          // a white post either side every so many metres (0: none)
    float crown(float u, float len) const;       // ... at `u` metres of `len`
    float length() const;
};
// `land`: the ground's height over the place's origin at (x, z) of its frame, without the roads. `said`: what its maker should know.
bool build(const std::vector<Road>& roads, const std::function<float(glm::vec2)>& land, std::vector<Line>& out, std::vector<std::string>& said, std::string* error = nullptr,
           const std::vector<Line>* laid = nullptr);      // `laid`: roads that lie there already, met at their heights

// What the game reads (`ways <file>`): `source` the number of the text it was made of (source_of).
std::string ways_text(const std::vector<Line>& lines, uint64_t source);
bool        parse_ways(std::string_view text, std::vector<Line>& out, uint64_t* source = nullptr, std::string* error = nullptr);
uint64_t    source_of(std::string_view roads_text);

std::string mesh_text(const std::vector<Line>& lines);      // sets s (near), l2 (far); materials r_asphalt r_dirt r_verge r_paint
// ... and out of a `ways` file: `stream roads <file>.ways` - the game makes the model where it reads it (game/mesh_pack.h), so that a kilometre
// of road is 15 KB to host and to fetch, not 1.2 MB. kModelMade: counts up when mesh_text makes another model of the same line.
constexpr int kModelMade = 13;
std::string mesh_of_ways(const std::string& file);
std::string col_text(const std::vector<Line>& lines);       // `deck` strips: no grass on it

road_wear::Wear wear_of(const Line& l);                     // how it has settled, and its dents

// WHERE A ROAD IS, quickly: the lines' pieces in cells of 16 m. The floor cars and feet stand on, and the ground made under it.
class Field {
public:
    bool blend = false;      // several legs of one road lie close: the ground between them goes from the one to the other (y: of them all, the near ones most)
    std::vector<Mouth> mouths;      // portals: the ground behind one goes up from its wall (ground_delta)
    void clear() { mouths.clear(); seg_.clear(); wear_.clear(); grid_.clear(); all_ = glm::vec4(1e9f, 1e9f, -1e9f, -1e9f); }
    void add(const Line& l, float reach, const std::function<glm::vec3(glm::vec3)>& to = {});      // (`to`: its frame -> the caller's; none: as it is)
    bool empty() const { return seg_.empty(); }
    // The nearest road within `reach` of its edge: how far outside its edge (negative: on it), its height there.
    bool near_edge(float x, float z, float& out, float& y) const {
        if (x < all_.x || x > all_.z || z < all_.y || z > all_.w) return false;
        return find(x, z, out, y, nullptr, nullptr);
    }
    // The surface as it is drawn, its verges too; false: no road there.
    bool floor(float x, float z, float& h, bool* dirt = nullptr) const;
private:
    struct Seg { glm::vec2 a, b; float ya, yb, wa, wb; bool dirt; float sa, sb; uint32_t line; bool bore = false, bridge = false; };
    struct Spot { float s = 0, x = 0; uint32_t line = 0; bool bore = false, bridge = false; };      // (where on which road: metres along and to the right of its middle)
    bool find(float x, float z, float& out, float& y, bool* dirt, Spot* spot) const;
    static uint64_t key(int cx, int cz) { return (uint64_t(uint32_t(cx)) << 32) | uint32_t(cz); }
    std::vector<Seg> seg_;
    std::vector<road_wear::Wear> wear_;      // a road each
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid_;
    float reach_ = 0.0f;
    glm::vec4 all_{1e9f, 1e9f, -1e9f, -1e9f};
};
// What is added to the ground at (x, z) so that the roads lie on it (`land` there as `build` had it).
float ground_delta(const Field& f, float x, float z, float land);
constexpr float kGroundReach = 26.0f;      // m from a road's edge its ground may reach

// THE COURSE its cars drive (npc::Road): a loop as it is; a road with two ends there, round, back and round again. Closed.
std::vector<glm::vec3> course(const Line& l);

// The surface as triangles (three points each, facing up), for the physics.
void triangles(const Line& l, const std::function<glm::vec3(glm::vec3)>& to, std::vector<glm::vec3>& out);

}  // namespace vibe::sector_roads
