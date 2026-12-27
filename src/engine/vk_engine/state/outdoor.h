#pragma once
// THE OPEN AIR'S OWN LIFE (2026-12-25): the sailing yachts, the hot-air balloons, the paragliders and kites, the butterflies. Each
// kind has rules of its own without engine types (engine/sailing.h, balloons.h, gliders.h, kites.h, butterflies.h) and a file of its own
// (vk_engine/places/yachts.cpp ..); this is what they share (places/outdoor.cpp): a model that is READ WHEN THE EYE IS NEAR AND GIVEN BACK
// WHEN IT HAS LEFT, and copies of it that move.
#include "engine/mesh_lod.h"
#include "engine/vk_engine.h"
#include "game/level.h"
#include "npc/npc.h"
#include <functional>
#include <future>
#include <string>
#include <vector>

namespace vibe {

// A material of a model: tex as LevelMesh's (-1 flat, -2 brushed, -3 glass, -4 polished, -6 gelcoat, -73 painted, -74 plastic, -75 cloth,
// -77 timber, 17 deck). glow: a lamp, burning at night (by day too: `day`).
struct OutdoorMat { const char* name; int tex; glm::vec3 tint; glm::vec3 glow{ 0.0f }; float tile = 1.0f; bool day = false; };

struct VulkanEngine::OutdoorState {
    using Mat = OutdoorMat;
    struct Part {
        CastleMeshGpu g; glm::vec3 lmin{ 0.0f }, lmax{ 0.0f }, glow{ 0.0f };
        std::string set, mat;
        uint8_t role = 0; bool big = true;                        // (yachts.cpp: worth drawing from afar)
        float near_m = 0.0f, far_m = 1e9f;      // drawn between these distances of the copy (sets `d<m>_..`, `f<m>_..`)
    };
    struct Model {
        const char* file; const Mat* mats; int mat_count;
        float in, out;                          // read when a copy is within `in` m of the eye, given back beyond `out`
        bool afloat = false;
        struct Read { std::vector<game::MeshGroup> groups; std::vector<MeshLods> lods; };
        std::vector<Part> parts;                // (the geometry is owned here)
        std::future<Read> loading; Read got; size_t next = 0;
        bool made = false, missing = false;
        uint32_t version = 0;                   // grows when it is made or given back: the copies are then made again
    };
    // One that is drawn: a record per part of its model, at its own place and in its own colours.
    struct Copy {
        std::vector<CastleMeshGpu> g; std::vector<uint8_t> show;
        uint32_t version = 0; bool placed = false;
        glm::vec3 at{ 0.0f };
    };
    // who is out: changed only while nobody can see it
    struct Out { bool on = false, set = false; };

    struct Yachts;   Yachts*   yachts = nullptr;
    struct Balloons; Balloons* balloons = nullptr;
    struct Gliders;  Gliders*  gliders = nullptr;
    struct Kites;    Kites*    kites = nullptr;
    struct Insects;  Insects*  insects = nullptr;
    struct Ducks;    Ducks*    ducks = nullptr;
    std::vector<const CastleMeshGpu*> draw;      // this frame's
    float age = 0.0f;                            // s since the start
    float cpu_ms = 0.0f, kind_ms[6]{}; int cpu_n = 0;          // (VIBE_LOG_OUTDOOR)

    // A copy's colours: the part's own tint unless the kind says otherwise.
    using Paint = std::function<void(const Part&, CastleMeshGpu&)>;
    static bool fresh(const Model& m, Copy& c, const Paint& paint);      // (made again when its model came or went; false: nothing to draw)
    // (test hooks: the player looks at a place)
    template <class P> static void look_at(P& pl, glm::vec3 at) { const glm::vec3 d = glm::normalize(at - pl.eye_position()); pl.yaw = std::atan2(d.x, -d.z); pl.pitch = std::asin(d.y); }
    static void put(const Model& m, Copy& c, size_t part, const glm::mat4& M, float away, float night);
};

// Everybody's people of the open air have fixed numbers after all other casts (hotel_cast.h limit): their faces and clothes stay theirs.
namespace outdoor_cast {
constexpr int yachts = 0, kites = yachts + 14, balloons = kites + 3, dogs = balloons + 3, count = dogs + 1;
}
} // namespace vibe
