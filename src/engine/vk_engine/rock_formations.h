#pragma once
// Rock formations: large rock pieces with real gaps (an arch, a cleft wall, an overhang, a
// stack of slabs, leaning pillars, a boulder pile, a cliff buttress, a low outcrop) stood
// about the landscape by rule (rock_formations.cpp) - and a family of sheer CLIFF FACES that
// stand side by side as one wall (four variants, a headland, a sea stack): white chalk along
// the sea, the dark rock as crag bands inland.
//
// THE KIT is laid together from photo-scanned blocks by tools/rocks/scan_boulders.py (assets/rocks/boulders.rockf):
// every piece at three levels of detail, with ambient occlusion and curvature per vertex and
// a coarse grid of its solid cells (collision is the mesh itself: collision_triangles).
//
// WHERE they stand is a list made once from the ground and the roads (place()): along every
// narrow road (the castle lane) and on the steepest cliffs of the home tile. A formation is
// a piece, a place, a turn about the vertical and a size - nothing else; the same on every
// PC. What is drawn, traced and collided with is chosen from that list around the player by
// the engine (rock_formations_gpu.cpp) and given back out of sight.
//
// A piece's own axes: x its width, y up (0 = where the ground is meant to be; it has a root
// below), z toward its FRONT. Its back is what is sunk into a slope.

#include "engine/packed_mesh.h"
#include "game/level.h"
#include "game/collision.h"
#include "game/tri_collision.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace vibe::cut_roads { struct Near; }
namespace vibe::rockf {

constexpr int kLevels = 3;

// A level of detail in main memory: what the card has not asked for yet, or gave back when nobody stood near.
struct Lod {
    game::LevelMesh look;                   // its material and box; no vertices
    PackedMesh      mesh;                   // uv = (ambient occlusion, curvature)
    void set(game::LevelMesh&& m);
    game::LevelMesh whole() const;          // unpacked (~1 ms for a big one; any thread)
};

struct Piece {
    std::string     name;
    Lod             lod[kLevels];
    glm::vec3       bmin{0.0f}, bmax{0.0f};
    float           uv_per_m = 0.0f;        // how densely its bake and its photograph lie on it (engine/mesh_uv.h)
    // the solid cells: `cell` metres a side from `org`, x fastest, then y, then z
    glm::vec3       org{0.0f};
    float           cell = 1.0f;
    glm::ivec3      n{0};
    std::vector<uint8_t> solid;
};

inline const glm::vec3 kWallOut{ 0.0f, 0.42261826f, 0.90630779f };      // straight out of a cliff wall's own plane (it leans back 25 degrees)
struct Inst {
    int       piece = 0;
    glm::vec3 pos{0.0f};                    // the piece's origin (its ground line)
    float     yaw = 0.0f;                   // its front (+z) points along (sin yaw, 0, cos yaw)
    float     tilt = 0.0f;                  // then turned about its own x: + brings its top forward (the cliff walls: from their 65-degree slope to the ground's)
    float     roll = 0.0f;                  // a cliff wall: turned on the face it lies on (kWallOut its axis), + = its right side up - its beds run along the rock's (engine/rock_folds.h)
    float     scale = 1.0f;
    glm::vec3 lo{0.0f}, hi{0.0f};           // its box in the world
    int       why = 0;                      // (15: the river's bluff) 0 a cut beside the road, 1 the foot of a slope, 2 beside the road, 3 a gate, 4 a cliff, 5 the test row, 6 the sea cliff, 7 a crag band, 8 in the water, 9 a river boulder (place_river_boulders), 10 the shore kit, 11 a cliff wall (rock_cliffs.cpp), 12 white sandstone (rock_sandstone.cpp)
    int       look = 0;                     // (6: the river's bluff, its colour in the bake: rf_bank_colour) 0 the landscape's dark rock, 1 white chalk, 2 white sandstone - its colour in the bake (rock_form.glsl), 3 white sandstone by level strata (a cliff wall / scree there: rock_cliffs.cpp)
    float     reach = 1.0f;                 // its levels of detail are held this many times further out (tall pieces)
    float     wall_far = 0.f;               // streamed wall or scree, in metres from the box
};

// The ground as it is drawn at (x, z), home coordinates.
using Ground = std::function<float(float, float)>;
struct Env {
    Ground ground;
    // true where nothing may stand: a circle of radius r round (x, z) touches a building, a
    // paved place, the castle (roads and water are asked for here).
    std::function<bool(float x, float z, float r)> blocked;
    float water = 0.0f;
    // The water's level at (x, z) where it is not the datum `water` (the sea 1 m under it, the river
    // falling to it: water_fx.cpp water_level_off); empty: `water` everywhere.
    std::function<float(float x, float z)> level;
    // The roads between places round here (engine/cut_roads.h; none: the home network alone), and `blocked` for what stands beside one: a road's own clearing is no reason.
    std::shared_ptr<const cut_roads::Near> roads;
    std::function<bool(float x, float z, float r)> beside;
};

// The kit (once). False when the file is missing or not understood. `append`: a second kit
// (the shore kit, assets/shore/shore.rockf) whose pieces follow the first's - its bake's layers
// follow the first's the same way (rock_bake.cpp). Its first piece's index: shore_base().
bool load_kit(const char* path, bool append = false, int* base = nullptr);   // (base: where an appended kit's first piece is - else it is the shore kit's)
void drop_kit(size_t from);                  // the pieces from there on away again
int  shore_base();                          // -1: no shore kit
// The river's bluff below the race circuit (assets/river/banks.rockf, the last kit; engine/river_bluff.h: the rule), and whether
// a circle touches its footprint (thread-safe once place() has run).
bool load_bluff_kit(const char* path);
bool bluff_covers(float x, float z, float r);

// THE CLIFF WALLS (rock_cliffs.cpp): a third kit, photo-scanned (engine/cliff_assets.h; walls made for
// a 65-degree slope: tools/rocks/make_scan_cliffs.py), laid over the ground wherever it
// is steeper than 55 degrees round the camera. See rock_lod.h for the 64 m cells' load and
// release distances. Each formation (why 11, tilted: Inst::tilt) lives in a SLOT; an empty slot has
// piece -1; a slot's generation changes whenever it is emptied or filled again.
// THE ROCK'S BEDS at (x, z) (engine/rock_folds.h; shaders/rock_structure.glsl is its twin): x their strike
// (radians), y their dip (radians), z how massive the rock is (0 .. 1, by regions of ~600 m).
glm::vec3 structure_at(float x, float z);
bool load_cliff_kit(const char* path);
int  cliff_base();                          // -1: no cliff kit
bool cliff_vary_loaded();                  // the mountains' walls came with it (cliff_assets.h kVaryKit)
bool cliff_cut_loaded();                   // ... and the faces cut for a road after those
// Their files are there, the meshes AND the bakes. rock_bake.cpp reads the bakes seconds before the meshes come: it asked whether those were loaded, was told
// no every time, and every kit behind them wore another rock's relief (a day of it, 2027-01-01). Both readers ask this now.
bool cliff_vary_there();
bool cliff_cut_there();
bool cliff_wall_piece(int piece);           // one of that kit's
bool scanned(int piece);                    // a photo scan: one of those or of the boulders (engine/cliff_assets.h)
// tan of the slope over which the cliff walls own the ground (VIBE_CLIFF_SLOPE degrees, default 55):
// the formations (rock_formations.cpp) and the scattered rocks (world_props.cpp) keep off it.
float cliff_steep_tan();
// A worker makes up to four adjacent cells. `env_for(lo, hi)` is asked (on the main thread)
// for an Env whose callbacks may run there, for the area lo..hi (x, z); the walls are taken into
// slots when the worker is done. cliff_wait() waits for a cell still being made (before shutdown).
using CliffEnvFor = std::function<Env(glm::vec2 lo, glm::vec2 hi)>;
bool cliff_stream(const CliffEnvFor& env_for, glm::vec3 eye);     // true when the slots changed
void cliff_ground_changed(float x0, float z0, float x1, float z1);   // a height tile came / went there: its cells are made again (chart x, z)
// The roads between places in the chart, all of them (package_stream.cpp pkg_lists_sync): beside one that was not there before the cells are made again. Main thread.
void cliff_roads(std::shared_ptr<const cut_roads::Near> roads);
std::shared_ptr<const cut_roads::Near> cliff_roads();
void cliff_wait();
void cliff_leave();                         // the engine left the chart: a cell being made is thrown away when it comes; nobody waits
// The chart changed: by whole tiles (`tiles` > 0 in x or z: the new coordinates are that much smaller) the walls stay where they are on the
// planet, their cells with them; `drop`: the new one has nothing to do with the old, they go. The guests (below) are moved or left.
void cliff_rechart(glm::ivec2 tiles, bool drop);
// WHAT A PLACE'S SIDECAR BRINGS (`rock` lines: docs/systems/hosting-a-sector.md; home coordinates): its rocks stand in slots of the same list,
// drawn, traced and collided with as the walls are, until the owner is given an empty list. Main thread, once the kits are in.
struct Guest { std::string piece; glm::vec3 pos{0.0f}; float yaw = 0.0f, tilt = 0.0f, size = 1.0f; };
size_t guests_set(const std::string& owner, const std::vector<Guest>& rocks);      // how many of them there is a piece for
const std::vector<Inst>& cliff_slots();
const std::vector<uint32_t>& cliff_slot_gen();
// The shore kit's piece `in.piece` is small enough to have no collider (cobbles s / m, sticks).
bool no_collider(const Inst& in);
const std::vector<Piece>& kit();

// The list (once; needs highway::ready() and the kit).
void place(const Env& env);
bool placed();
const std::vector<Inst>& instances();
// Takes formations of the list away for this session (a crater under them): piece -1 from now on, as an empty slot. How many.
size_t take_out(const std::function<bool(const Inst&)>& gone);

glm::mat4 transform(const Inst& in);
// THE KEEP-CLEAR TEST - the last word for EVERY rock placer (the fixed list's try_add / add_fixed /
// the shore kit, the cliff walls and their scree): false when a point of the piece's box (a grid
// over it, through its own turn and tilt) stands within a road's asphalt + verge + `margin` metres
// of ANY line of the road system (the coast highway, side roads and junction mouths, the castle
// lane - each by its own width), from just under its surface to 5 m over it; on a bridge's deck;
// or on the airfield's paving. `where`: the first point in the way. Thread-safe (the road system
// is only read). VIBE_ROCK_NO_ROAD_GATE=1 switches it off (to see what it keeps away).
bool clear_of_roads(const Inst& in, float margin = 1.0f, glm::vec3* where = nullptr);
// Collision is the rock's own surface: the triangles of its middle level of detail.
constexpr int kCollisionLevel = 1;
// A piece's collision triangles in its own axes, three corners each (the physics world's
// shared mesh: PhysicsWorld::mesh_pieces_build_async).
void collision_triangles(int piece, std::vector<glm::vec3>& out);
// A formation's collision triangles in the world, with their grid (the walker: tri_collision.h).
void collision_mesh(const Inst& in, tricol::Mesh& out);

}  // namespace vibe::rockf
