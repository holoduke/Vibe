// THE STREAMED PLACE PACKAGES in the game (2026-12-09; engine/place_package.h format 2 says the manifest,
// engine/package_levels.h the rules of what is drawn when; docs/ARCHITECTURE.md "Places as data").
//
// A place in several detail levels is DATA: its manifest names model files (`stream`), what of them is drawn at
// which distance (`level`, `detail`), its parked cars, its lamps and what the night does to its materials. This
// file is the one loader of all of them - it names no place. (It was the shopping centre's own loader, mall.cpp;
// the centre is levels/city/places/mall now.)
//
//   pkg_stream_init    at start-up (from place_packages), per package from its sidecar - a few kilobytes: colliders
//                      (into the level's own list: a walker, a car and the server find the place solid at any
//                      distance - COLLISION BEFORE THE PICTURE), lamps, roofs, pads, planting, no-grass boxes, and
//                      which bays have a car
//   pkg_stream_poll    every frame. NOTHING OF THE MODELS IS MADE AT START-UP: each `stream` file is read on a
//                      worker when the eye comes within its `read` distance and given back beyond its `free`.
//                      WHAT IS DRAWN goes by the distance to the plot (pkg_levels::pick_level, slack both ways);
//                      a level whose files are not in yet is stood in for by the nearest coarser one that is. What
//                      is not drawn is not in the ray-tracing structure either.
//   pkg_stream_parts / pkg_stream_lamps_near / pkg_stream_room_lights
//                      drawn and traced; the `light` lamps at night; the `lightin` lamps (day and night, fading)
//   THE PARKED CARS    (`parked`) the game's own car models on the sidecar's bays: copies of a kind's parts
//                      (residential.cpp reads a kind), solid, and standing in the one space of all vehicles
//                      (npc/vehicle_space.h) as parked while their level's file is in; `carboxes`: two boxes each
//                      merged by paint for a coarser level
//
// A group of a model is "<set>.<material>[@<metres>]": the material is the manifest's (`<set>.<material>` first),
// the suffix is LevelMesh::show_m (fine detail, drawn only that near).
// Hooks (each takes ids with commas, or `all`): VIBE_NO_PLACE (engine/place_package.cpp: the package is not there at
// all), VIBE_LOG_PLACE, VIBE_PLACE_LOD=<id>:<n>, VIBE_PLACE_NO_DETAIL, VIBE_PLACE_NO_CARS.
#include "npc/shop_hours.h"
#include "engine/vk_engine/internal.h"
#include "engine/buried.h"
#include "engine/facade_glass.h"
#include "engine/vk_engine/systems/live_screens.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/heath.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/systems/cargo_ship.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/doors.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/systems/speedboats.h"
#include "engine/stream_director.h"
#include "engine/chunk_store.h"
#include "engine/vk_engine/state/package_whole.h"
#include "engine/vk_engine/state/post_fx.h"
#include "engine/vk_engine/state/chunk_view.h"
#include "engine/vk_engine/state/tier_pool.h"
#include "engine/cpu_prof.h"
#include "engine/cache_dir.h"
#include "engine/vk_engine/part_lod.h"
#include "engine/vk_engine/state/part_blas.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/physics_world.h"
#include "engine/resource.h"
#include "engine/jobs.h"
#include "engine/frame_budget.h"
#include "engine/harbor_crane.h"
#include "engine/gallery_damage_mesh.h"
#include "engine/gallery_drop.h"
#include "engine/world_sound.h"
#include "engine/gannet_boats.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/ar_focus.h"
#include "npc/car_kinds.h"
#include "engine/blast_solids.h"
#include "engine/ground_cover.h"
#include "engine/highway.h"
#include "engine/garden.h"
#include "engine/mesh_lod.h"
#include "engine/world_places.h"
#include "engine/place_package.h"
#include "engine/scene_clear.h"
#include "game/story_seq.h"
#include "npc/npc.h"
#include "npc/through.h"
#include "engine/package_levels.h"
#include "engine/place_index.h"
#include "engine/place_frame.h"
#include "engine/place_fetch.h"
#include "engine/place_plots.h"
#include "engine/sector_tunnel.h"
#include "engine/sector_bridge.h"
#include "engine/cut_roads.h"
#include "engine/vk_engine/rock_formations.h"
#include "engine/place_poles.h"
#include "engine/lamp_strength.h"
#include "engine/prop_break.h"
#include "engine/vk_engine/roadside_props.h"
#include "engine/vk_engine/road_join_fit.h"
#include "engine/log.h"
#include "engine/globe.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/lights.h"      // (light_static_from_mesh: a lit window's, a sign's light at night)
#include "game/level.h"
#include "game/mesh_pack.h"
#include "game/collision.h"
#include "npc/vehicle_space.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "engine/sector_logic.h"
#include "engine/sector_roads.h"
#include "engine/road_walk.h"
#include "engine/vk_engine/systems/sectors.h"
#include "engine/vk_engine/systems/far_sectors.h"
#include "engine/region_tile.h"
#include "engine/sector_check.h"
#include <cstring>
#include <filesystem>
#include <future>
#include <iterator>
#include <map>
#include <unordered_set>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace vibe {

npc::VehicleSpace* vspace_ptr();        // (vehicle_space_world.cpp)
// (residential.cpp: a car kind whole in its own frame - body and wheels, one dressed mesh a material)
int   resi_car_kinds();
float resi_car_half_length(int kind);
void  resi_read_car_parts(int kind, std::vector<std::pair<std::string, game::LevelMesh>>& out);
// (places/residential.cpp, behaviour by a place's id: a bay that is kept free of the package's own parked cars)
bool  place_bay_reserved(const std::string& id, glm::vec3 base, glm::vec3 bay);

namespace {
using place_package::Material;
using place_package::Package;

std::set<std::string>& whole_now() { static std::set<std::string> s; return s; }      // the packages that are all there (package_whole)
bool p_log(const Package& p) { return place_package::hook_names(std::getenv("VIBE_LOG_PLACE"), p.id); }               // VIBE_LOG_PLACE=<id>[,<id>..]: those streamed place packages' streaming and every change of what is drawn of them, with part and triangle counts (`all`: every one)
bool p_no_detail(const Package& p) { return place_package::hook_names(std::getenv("VIBE_PLACE_NO_DETAIL"), p.id); }   // VIBE_PLACE_NO_DETAIL=<id>[,<id>..]: those packages' `detail` files (a building's dressing) are never read
bool p_no_cars(const Package& p) { return place_package::hook_names(std::getenv("VIBE_PLACE_NO_CARS"), p.id); }       // VIBE_PLACE_NO_CARS=<id>[,<id>..]: no parked cars in those packages' bays
int  p_plot_force(const Package& p) { return place_package::hook_value(std::getenv("VIBE_PLACE_PLOT_LOD"), p.id, -1); }  // VIBE_PLACE_PLOT_LOD=<id>:<n>[,..]: every plot of that package's designs at level n whatever the distance (0 shell + props, 1 plain, 2 box)
int  p_force(const Package& p) { return place_package::hook_value(std::getenv("VIBE_PLACE_LOD"), p.id, -1); }         // VIBE_PLACE_LOD=<id>:<n>[,..]: that package at its level n whatever the distance (0 = the nearest)

// The parked cars' paints (every package's: a car park is the same mix of colours anywhere).
const glm::vec3 kPaints[] = { { 0.30f, 0.32f, 0.34f }, { 0.62f, 0.63f, 0.64f }, { 0.035f, 0.035f, 0.04f }, { 0.05f, 0.10f, 0.24f }, { 0.36f, 0.04f, 0.035f },
                              { 0.74f, 0.74f, 0.70f }, { 0.07f, 0.16f, 0.12f }, { 0.44f, 0.36f, 0.26f } };

struct PItem {
    game::LevelMesh mesh;
    std::string set, mat;
    int car = -1;
    int pole = -1;                          // (a lamp post's: place_poles.h)
    bool carbox = false;
    const Material* mt = nullptr;
    vibe::MeshLods lods;
    bool has_lods = false;
    // DESIGNS ON PLOTS: a design's part in the design's own frame (design >= 0; role: kShell ..), or a part of the
    // plots' one far model (merged) with what the night does to it (night >= 0: not the material's)
    int design = -1, mirror = 0, role = -1;
    bool merged = false;
    int night = -1;
    glm::vec3 night_v{0.0f};
    // ITS TIERS (engine/chunk_store.h): its block in the model's file, the tier it comes in with, and that tier's arrays when it is not the block itself
    int chunk = -1, tier = 0;
    std::shared_ptr<chunks::Store> store;
    std::shared_ptr<chunks::Arrays> up;
    std::shared_ptr<void> glass;            // (glass, material -3, of a file of the nearest level: its sheets and panes, found on the reading worker - render/glass.cpp)
};
// What was read of a file is given back on a worker: a shopping centre's few hundred meshes were 7 - 12 ms of the frame it
// came in (2026-12-29).
void p_items_free(std::vector<PItem>& items) {
    if (items.empty()) return;
    static jobs::Group freeing;
    jobs::run_long(freeing, [old = std::make_shared<std::vector<PItem>>(std::move(items))] { std::vector<PItem>().swap(*old); });
    items = {};
}
// Whose triangles are whose in the bombs' solids (engine/blast_solids.h): a place's stream.
int p_blast_key(int slot, size_t stream) { return ((slot + 1) << 10) + int(stream); }
enum PlotRole : int { kShell = 0, kProps = 1, kPlain = 2, kBox = 3, kRooms = 4, kRoles = 5 };

// The place's n-th film (`film <file>`): its number in the game, -1 none.
int film_slot(const Package& pk, int n) {
    const std::vector<std::string> f = pk.files_of("film");
    return n >= 0 && size_t(n) < f.size() ? live_screens::slot_of(pk.uri(f[size_t(n)])) : -1;
}
// A group "<set>.<material>[@<metres>]": its set, its material, its place in the world.
void p_dress(const Package& pk, PItem& it, const std::string& name, glm::vec3 base) {
    const size_t dot = name.find('.');
    it.set = dot == std::string::npos ? std::string() : name.substr(0, dot);
    std::string mat = dot == std::string::npos ? name : name.substr(dot + 1);
    float show = 0.0f;
    const size_t at = mat.find('@'); if (at != std::string::npos) { show = float(std::atof(mat.c_str() + at + 1)); mat.resize(at); }
    else if (it.set.size() > 2 && it.set[0] == 'd' && it.set[1] >= '0' && it.set[1] <= '9') show = float(std::atof(it.set.c_str() + 1));      // (the older spelling: a zone `d<metres>_<name>` is fine detail)
    // A material `sway_<material>` is cloth that moves in the wind (a parasol's hanging edge, a flag): cube.vert sways it
    // by the weight in its uv, so it has no texture - the cloth's colour as paint (a textured material's tint is its
    // texture's multiplier: toned down) - and its uv is left as the model has it.
    const bool sway = mat.rfind("sway_", 0) == 0;
    if (sway) mat = mat.substr(5);
    it.mat = mat;
    static const Material kDefault{ "", -1, glm::vec3(0.5f), glm::vec3(0.0f), 1.0f };
    const Material* mt = pk.material(it.set, mat);
    it.mt = mt;
    if (!mt) mt = &kDefault;
    game::LevelMesh& m = it.mesh;
    m.untraced = mt->untraced; m.buried = sector_roads::tunnel_material(mat);
    m.tex_albedo = mt->tex;
    if (facade::film_wall(mt->tex)) {      // (the place's n-th film -> its number in the game; none left, or no such film: liquid light)
        const int slot = film_slot(pk, facade::kFilm - mt->tex);
        m.tex_albedo = slot < 0 ? facade::kMedia : facade::kFilm - slot;
    }
    // The roadside prints use albedo[54]. Normal[54] belongs to clothing.
    m.tex_normal = mt->tex == 54 ? -1 : m.tex_albedo < -99 ? m.tex_albedo : mt->tex;
    m.tint = mt->tint; m.fallback = mt->tex >= 0 ? mt->tint * 0.5f : mt->tint;
    if (mt->bedrock && !sway) {
        // Same world-space scan as the landscape formations. No kit atlas
        // layer for a hand-built cliff (rock_piece stays at -1).
        m.tex_normal = -13;
        m.triplanar = true;
        m.uv_scale = 0.30f;
        m.fallback = glm::vec3(0.34f, 0.32f, 0.29f) * m.tint;
    }
    m.emissive = mt->glow; m.full_emissive = mt->full; m.lit_by_day = mt->by_day;
    // A FAR STAND-IN'S LIGHTS ARE LAMPS (2026-12-10, agent "terr2"; the tour: the service station's canopy panels,
    // far.g_light, glowed white by day from a kilometre). Close by a `glow .. day` panel is lit in the shade of its
    // canopy; from far the canopy's shade is not there and the panel reads as a lamp left on in the sun. In the far
    // set such a material is a lamp: dark by day, lit at night (the manifest's `night lamp 0 1`).
    if (it.set == "far" && mt->full && mt->by_day && mt->night == Material::kNone) {
        m.lit_by_day = false;
        it.night = Material::kLamp; it.night_v = glm::vec3(0.0f, 1.0f, 0.0f);
    }
    if (sway) {
        m.sway = true; m.tex_albedo = m.tex_normal = -1;
        m.tint = m.fallback = mt->tex >= 0 ? glm::min(mt->tint * 0.46f, glm::vec3(0.86f)) : mt->tint;
        if (mt->tex == -33) m.tex_albedo = m.tex_normal = -32;      // (thatch on a course -> its hanging stalks: the pair of finishes of shaders/thatch_finish.glsl)
    }
    if (show <= 0.0f && mt->near_m > 0.0f) show = mt->near_m;      // (the material's `near`: fine detail)
    if (mt->point > 0.0f) m.point_lamp = mt->point;
    m.relief = mt->relief; m.ssdm = mt->ssdm; m.show_m = show;      // (`relief` / `ssdm`: a stone wall's depth - place_package.h Material)
    m.clean = mt->clean || pk.slab;                             // (the manifest's `slab` / the material's `clean`: no paste into the ground)
    m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
    const float tile = sway ? 1.0f : mt->tile;
    for (auto& v : m.verts) { v.p += base; v.u /= tile; v.v /= tile; m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
}
// FINE DETAIL OVER A WIDE AREA (a material's `near`, a group's `@<m>`; the airfield's fence, the furniture of all its
// rooms): a group wider than 256 m is cut into 128 m tiles, so that a tile far off is left out by its own distance and
// one off screen is culled - a material's one group spans the whole place.
void p_cut_tiles(PItem&& it, std::vector<PItem>& out) {
    const glm::vec3 ext = it.mesh.bmax - it.mesh.bmin;
    if (it.mesh.show_m <= 0.0f || it.mesh.sway || (ext.x <= 256.0f && ext.z <= 256.0f)) { out.push_back(std::move(it)); return; }
    const std::vector<game::LevelVertex> verts = std::move(it.mesh.verts);
    const std::vector<uint32_t> idx = std::move(it.mesh.idx);
    it.mesh.verts.clear(); it.mesh.idx.clear();
    std::map<std::pair<int, int>, PItem> tiles;
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const glm::vec3 c = (verts[idx[t]].p + verts[idx[t + 1]].p + verts[idx[t + 2]].p) / 3.0f;
        auto ins = tiles.try_emplace({ int(std::floor(c.x / 128.0f)), int(std::floor(c.z / 128.0f)) }, it);
        game::LevelMesh& m = ins.first->second.mesh;
        for (size_t k = 0; k < 3; ++k) { m.idx.push_back(uint32_t(m.verts.size())); m.verts.push_back(verts[idx[t + k]]); }
    }
    for (auto& kv : tiles) {
        game::LevelMesh& m = kv.second.mesh;
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
        for (const auto& v : m.verts) { m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
        out.push_back(std::move(kv.second));
    }
}
// A HEAVY GROUP IS CUT INTO ROOM-SIZED BLOCKS (2026-12-23). A model's groups are its materials, and one material's furniture
// spans the whole building. Whoever stood in it stood INSIDE that group's box: distance 0, so drawn whole down to the
// last chair behind four walls, never found hidden, never a coarser level - the cellar club drew 1.57 million triangles, twice,
// for a picture of 1.2 million pixels. Its ray-tracing structure was one wide box that every ray in the building entered.
// Halved across its longest side until a block is small in triangles or in metres; a block has its own box, levels and structure.
// Left whole: glass (its sheets are found by group), cloth, what moves (the rigs' sets). VIBE_NO_BLOCK_CUT=1: as before.
void p_cut_blocks(PItem&& it, std::vector<PItem>& out) {
    static const bool off = std::getenv("VIBE_NO_BLOCK_CUT") != nullptr;      // VIBE_NO_BLOCK_CUT=1: a place's heavy material groups are not cut into room-sized blocks
    constexpr size_t kBlockTris = 6000;
    constexpr float  kBlockM = 10.0f;
    const auto wide = [](glm::vec3 e) { return std::max(e.x, std::max(e.y, e.z)); };
    static const char* const kMoves[] = { "lift", "pallet", "trolley", "hoist", "freight" };
    bool keep = off || it.mesh.sway || it.mesh.tex_albedo == -3 || it.mesh.idx.size() / 3 < 2 * kBlockTris || wide(it.mesh.bmax - it.mesh.bmin) < 2.0f * kBlockM;
    for (const char* s : kMoves) keep = keep || it.set.rfind(s, 0) == 0;
    if (keep) { out.push_back(std::move(it)); return; }
    const std::vector<game::LevelVertex> verts = std::move(it.mesh.verts);
    const std::vector<uint32_t> idx = std::move(it.mesh.idx);
    it.mesh.verts.clear(); it.mesh.idx.clear();
    // (every halving keeps the triangles in the model's own order, which was made for the vertex cache, and walks one row of
    //  centres: picked apart in place and sorted again after, a tower of 890 000 triangles took a worker a quarter of a second)
    struct Tri { glm::vec3 c; uint32_t t; };
    std::vector<Tri> tri(idx.size() / 3), other(tri.size());
    std::vector<uint32_t> slot(verts.size(), ~0u);
    for (uint32_t t = 0; t < tri.size(); ++t) tri[t] = { (verts[idx[3 * t]].p + verts[idx[3 * t + 1]].p + verts[idx[3 * t + 2]].p) / 3.0f, t };
    std::vector<std::pair<size_t, size_t>> todo{ { 0, tri.size() } };
    while (!todo.empty()) {
        const auto [a, b] = todo.back(); todo.pop_back();
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (size_t k = a; k < b; ++k) { lo = glm::min(lo, tri[k].c); hi = glm::max(hi, tri[k].c); }
        const glm::vec3 e = hi - lo;
        if (b - a > kBlockTris && wide(e) > kBlockM) {
            const int ax = e.x >= e.y && e.x >= e.z ? 0 : e.y >= e.z ? 1 : 2;
            const float mid = 0.5f * (lo[ax] + hi[ax]);
            size_t m = a, n = 0;
            for (size_t k = a; k < b; ++k) if (tri[k].c[ax] < mid) tri[m++] = tri[k]; else other[n++] = tri[k];
            std::copy_n(other.begin(), n, tri.begin() + ptrdiff_t(m));
            if (m > a && m < b) { todo.push_back({ a, m }); todo.push_back({ m, b }); continue; }
        }
        PItem B = it;
        game::LevelMesh& m = B.mesh;
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
        m.idx.reserve(3 * (b - a)); m.verts.reserve(2 * (b - a));
        for (size_t k = a; k < b; ++k)
            for (size_t c = 0; c < 3; ++c) {
                const uint32_t v = idx[3 * size_t(tri[k].t) + c];
                if (slot[v] == ~0u) { slot[v] = uint32_t(m.verts.size()); m.verts.push_back(verts[v]); m.bmin = glm::min(m.bmin, verts[v].p); m.bmax = glm::max(m.bmax, verts[v].p); }
                m.idx.push_back(slot[v]);
            }
        for (size_t k = a; k < b; ++k) for (size_t c = 0; c < 3; ++c) slot[idx[3 * size_t(tri[k].t) + c]] = ~0u;
        out.push_back(std::move(B));
    }
}
// The levels of detail on the reading worker (as residential.cpp r_make_lods: not on the frame thread).
void p_make_lods(std::vector<PItem>& items) {
    static const bool no_lod = std::getenv("VIBE_NO_MESH_LOD") != nullptr;
    if (no_lod) return;
    for (PItem& it : items) {
        // (no levels handed on: 10 cm strips - a simplifier folds them away at the first level; their own distance cuts them. Before the size test,
        //  2026-12-30: a small part without an answer has its levels made later on, and a wall's lettering lost its strokes)
        if (it.mt && it.mt->nolod) { it.has_lods = true; continue; }
        if (it.mesh.idx.size() < 600 || it.mesh.sway || it.mesh.tex_albedo == -3 || facade::draws_itself(it.mesh.tex_albedo) || it.mesh.full_emissive) continue;
        it.lods = vibe::build_mesh_lods_cached(reinterpret_cast<const vibe::Vertex*>(it.mesh.verts.data()), it.mesh.verts.size(), it.mesh.idx.data(), it.mesh.idx.size());
        it.has_lods = true;
    }
}
// THE PARKED CARS OF A COARSER LEVEL (`carboxes`): every car as two boxes (body, cabin) where it stands, merged by
// paint - nine parts for a whole car park. A car park seen from 300 m is a field of coloured dots, not empty asphalt.
struct CarBox { glm::vec3 pos; float yaw, half_l; int paint; glm::vec3 colour; };
void p_obox(game::LevelMesh& m, glm::vec3 c, glm::vec3 f, glm::vec3 s, float hl, float hw, float y0, float y1) {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    auto face = [&](glm::vec3 a, glm::vec3 b, glm::vec3 cc, glm::vec3 d, glm::vec3 n) {
        const uint32_t i0 = uint32_t(m.verts.size());
        for (glm::vec3 p : { a, b, cc, d }) m.verts.push_back({ p, n, 0.0f, 0.0f });
        if (glm::dot(glm::cross(b - a, cc - a), n) < 0.0f) for (uint32_t k : { 0u, 2u, 1u, 0u, 3u, 2u }) m.idx.push_back(i0 + k);
        else for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) m.idx.push_back(i0 + k);
    };
    auto P = [&](float a, float b, float y) { return c + f * (a * hl) + s * (b * hw) + up * y; };
    face(P(-1, -1, y1), P(1, -1, y1), P(1, 1, y1), P(-1, 1, y1), up);
    face(P(1, -1, y0), P(1, 1, y0), P(1, 1, y1), P(1, -1, y1), f); face(P(-1, -1, y0), P(-1, 1, y0), P(-1, 1, y1), P(-1, -1, y1), -f);
    face(P(-1, 1, y0), P(1, 1, y0), P(1, 1, y1), P(-1, 1, y1), s); face(P(-1, -1, y0), P(1, -1, y0), P(1, -1, y1), P(-1, -1, y1), -s);
}
void p_car_boxes(const std::vector<CarBox>& cars, std::vector<PItem>& out) {
    if (cars.empty()) return;
    std::vector<PItem> by(9);
    for (const CarBox& c : cars) {
        const glm::vec3 f(std::sin(c.yaw), 0.0f, -std::cos(c.yaw)), s(-f.z, 0.0f, f.x);
        PItem& B = by[size_t(std::clamp(c.paint, 0, 7))];
        B.mesh.tint = B.mesh.fallback = c.colour;
        p_obox(B.mesh, c.pos, f, s, c.half_l, 0.9f, 0.28f, 0.92f);
        p_obox(by[8].mesh, c.pos - f * (0.12f * c.half_l), f, s, 0.52f * c.half_l, 0.78f, 0.92f, 1.42f);
    }
    by[8].mesh.tint = by[8].mesh.fallback = glm::vec3(0.045f, 0.06f, 0.07f);
    for (PItem& B : by) {
        if (B.mesh.idx.empty()) continue;
        B.carbox = true; B.mat = "carbox";
        B.mesh.tex_albedo = B.mesh.tex_normal = -1; B.mesh.relief = 0.0f;
        for (const auto& v : B.mesh.verts) { B.mesh.bmin = glm::min(B.mesh.bmin, v.p); B.mesh.bmax = glm::max(B.mesh.bmax, v.p); }
        B.has_lods = true;                              // (boxes: no coarser levels)
        out.push_back(std::move(B));
    }
}
// DESIGNS ON PLOTS, read and dressed (a worker): every design in use - and its mirror image where a plot wants it
// (made here: x turned over, and the triangles' winding with it) - as parts in the design's own frame; with the
// models (not the rooms) the ONE FAR MODEL of all plots: each design's box where each of its plots stands, in the
// plot's colours, merged by material, colour and lit window tone.
// `kind` (place_package.h Stream): the far models of all of them, their rooms, or `only`'s shell or props.
std::vector<PItem> p_read_designs(const Package* pk, int kind, glm::vec3 base, bool skyline=false, int only=-1, bool props=false) {
    using Of = place_package::Stream;
    const bool rooms = kind == Of::kDesignRooms;
    std::vector<PItem> out;
    const place_package::PlotRules& R = pk->plot_rules;
    const auto role_of = [&](std::string_view set) { return rooms ? kRooms : set == R.props ? kProps : set == R.plain ? kPlain : set == R.box ? kBox : kShell; };
    const auto keep = [&](const char* name) {
        const std::string_view n(name);
        const int role = role_of(n.substr(0, n.find('.') == std::string_view::npos ? 0 : n.find('.')));
        return rooms || skyline || (kind == Of::kDesigns ? role == kPlain || role == kBox : role == (props ? kProps : kShell));
    };
    std::map<std::string, PItem> far_model;
    for (size_t di = 0; di < pk->designs.size(); ++di) {
        if (only >= 0 && int(di) != only) continue;
        const place_package::Design& D = pk->designs[di];
        const std::string& file = skyline ? D.skyline : rooms ? D.rooms : D.model;
        bool use[2] = { false, false };
        for (const auto& q : pk->plots) if (q.design == int(di)) use[q.mirror ? 1 : 0] = true;
        if ((!use[0] && !use[1]) || file.empty()) continue;
        if (std::string err; pk->sealed() && !place_package::verify_file(*pk, file, &err)) { log::warnf("[packages] %s: refused - %s", pk->id.c_str(), err.c_str()); continue; }
        const std::vector<game::MeshGroup> groups = game::load_mesh_groups(res::resolve(pk->uri(file)).c_str(), keep);
        for (int mi = 0; mi < 2; ++mi) {
            if (!use[mi]) continue;
            for (const auto& g : groups) {
                if (g.mesh.idx.empty()) continue;
                PItem it; it.mesh = g.mesh;
                if (mi) {
                    for (auto& v : it.mesh.verts) { v.p.x = -v.p.x; v.n.x = -v.n.x; }
                    for (size_t t = 0; t + 2 < it.mesh.idx.size(); t += 3) std::swap(it.mesh.idx[t + 1], it.mesh.idx[t + 2]);
                }
                p_dress(*pk, it, g.name, glm::vec3(0.0f));
                it.design = int(di); it.mirror = mi;
                it.role = role_of(it.set);
                it.mesh.untraced |= it.role == kProps && !R.props_traced;
                if (it.role == kBox && (skyline || D.skyline.empty()))
                    for (size_t pi = 0; pi < pk->plots.size(); ++pi) {
                        const place_package::Plot& q = pk->plots[pi];
                        if (q.design != int(di) || (q.mirror ? 1 : 0) != mi) continue;
                        const bool win = it.mt && it.mt->night == Material::kPlotWindow;
                        const int group = win ? int(it.mt->night_v.x) : 0;
                        const bool lit = win && plots::window_lit(int(pi), group);
                        const int tone = lit ? plots::window_tone(int(pi), group) : 0;
                        const place_package::Colour* c = pk->colour(plots::finish_set(q.colours, pk->colour_sets, q.number, it.mat), it.mat);
                        const std::string key = it.mat + (c ? std::string(1, char('0' + c->set)) : std::string()) + (lit ? std::string("*") + char('a' + tone) : std::string());
                        PItem& F = far_model[key];
                        if (F.mat.empty()) {
                            F.mat = it.mat; F.merged = true; F.night = lit ? int(Material::kWindow) : int(Material::kNone);
                            if (lit) F.night_v = plots::window_colour(tone) * it.mt->night_v.y;
                            game::LevelMesh& d = F.mesh; const game::LevelMesh& s = it.mesh;
                            d.tex_albedo = s.tex_albedo; d.tex_normal = s.tex_normal; d.tint = s.tint; d.fallback = s.fallback;
                            d.emissive = s.emissive; d.full_emissive = s.full_emissive; d.lit_by_day = s.lit_by_day; d.relief = s.relief; d.clean = s.clean;
                            if (c) { d.tint = c->tint; d.tex_albedo = d.tex_normal = c->tex; d.fallback = c->tex >= 0 ? c->tint * 0.5f : c->tint; }
                        }
                        const uint32_t i0 = uint32_t(F.mesh.verts.size());
                        for (auto v : it.mesh.verts) { v.p = base + q.at + plots::turned(v.p, q.turns); v.n = plots::turned(v.n, q.turns); F.mesh.verts.push_back(v); }
                        for (uint32_t ix : it.mesh.idx) F.mesh.idx.push_back(i0 + ix);
                    }
                if (!skyline) out.push_back(std::move(it));
            }
        }
    }
    for (auto& kv : far_model) {
        game::LevelMesh& m = kv.second.mesh;
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
        for (const auto& v : m.verts) { m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
        out.push_back(std::move(kv.second));
    }
    if (!skyline) p_make_lods(out);
    return out;
}
// One file, read and dressed (a worker); `car_kinds`: the car kinds read with it (bits), `boxes`: the parked cars
// for a `carboxes` level; `joins`: its paving fitted at the road joins it reaches (the ground as drawn: sea level, octaves).
// Every heavy block of a model that only stands there goes in the model's chunk file; it comes in with the tier its distance asks for.
void p_make_tiers(const Package& pk, const std::string& file, std::vector<PItem>& items, const PView& view) {
    static const bool off = std::getenv("VIBE_NO_CHUNK_TIERS") != nullptr;      // VIBE_NO_CHUNK_TIERS=1: a place's blocks are held whole, as before the chunk store
    if (off || pk.id == "gallery") return;      // (the shooting range changes its targets' meshes itself)
    std::vector<chunks::Source> src;
    size_t n = 0;
    for (const PItem& it : items) {
        const bool can = it.design < 0 && !it.merged && !it.carbox && it.has_lods && it.lods.levels > 0 && !it.mesh.sway && it.mesh.tex_albedo != -3 &&
                         it.mesh.tex_albedo != -7 && !it.mesh.full_emissive && it.set != "hawser" && it.mesh.idx.size() >= chunks::kLeastTris * 3;
        n += can;
        src.push_back({ reinterpret_cast<const vibe::Vertex*>(it.mesh.verts.data()), it.mesh.verts.size(), it.mesh.idx.data(), it.mesh.idx.size(), can ? &it.lods : nullptr });
    }
    if (!n) return;
    std::string name = pk.id + "_" + file;
    for (char& c : name) if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
    auto store = std::make_shared<chunks::Store>();
    if (!chunks::open_or_make(cache_path("chunks"), name, src, *store)) return;
    for (size_t i = 0; i < items.size(); ++i) {
        const chunks::Chunk& c = store->chunks[i];
        if (!c.tiers) continue;
        PItem& it = items[i];
        it.chunk = int(i); it.store = store;
        const float d = it.car >= 0 ? view.kind_d[size_t(it.car) % view.kind_d.size()] : glm::distance(view.eye, glm::clamp(view.eye, it.mesh.bmin, it.mesh.bmax));      // (a car kind's model: by its nearest car)
        it.tier = p_tier_at(c, -1, it.mesh.ssdm, it.mesh.bmin, it.mesh.bmax, d, view);
        if (it.tier <= 0) continue;
        it.up = std::make_shared<chunks::Arrays>();
        if (!chunks::make_tier(src[i], it.tier, *it.up)) { it.up.reset(); it.tier = 0; }
    }
}
// (a road's model is made of its line where it is read: engine/sector_roads.h)
[[maybe_unused]] const bool g_roads_made = (game::meshpack::made_from(".ways", &sector_roads::mesh_of_ways, sector_roads::kModelMade), true);
std::vector<PItem> p_read(const Package* pk, std::string file, std::string path, glm::vec3 base, unsigned car_kinds, std::vector<CarBox> boxes, bool joins, float water_level, int octaves, bool glass, PView view, std::vector<place_poles::Pole> poles = {}) {
    std::vector<PItem> out;
    // (a sealed package's model is checked here, by the worker that reads it - not at start-up: place_package.h verify_file)
    if (std::string err; pk->sealed() && !place_package::verify_file(*pk, file, &err)) { log::warnf("[packages] %s: refused - %s", pk->id.c_str(), err.c_str()); return out; }
    auto groups = game::load_mesh_groups(path.c_str());
    const auto posts = place_poles::split(groups, poles);
    for (auto& g : groups) {
        if (g.mesh.idx.empty()) continue;
        PItem it; it.mesh = std::move(g.mesh);
        // KEPT FROM THE PACKAGE'S OWN BASE, from the file to the GPU (2026-12-10): the model is never moved to where it
        // stands - a float 200 km out holds 1.6 cm, and a corner moved there and back had lost that. Only the road joins
        // are fitted where the model stands (home coordinates: roads are near home), and taken back.
        p_dress(*pk, it, g.name, glm::vec3(0.0f));
        if (joins) {
            for (auto& v : it.mesh.verts) v.p += base;
            road_joins::fit_mesh(it.mesh, water_level, octaves);
            it.mesh.bmin = glm::vec3(1e9f); it.mesh.bmax = glm::vec3(-1e9f);
            for (auto& v : it.mesh.verts) { v.p -= base; it.mesh.bmin = glm::min(it.mesh.bmin, v.p); it.mesh.bmax = glm::max(it.mesh.bmax, v.p); }
        }
        std::vector<PItem> tiles;
        p_cut_tiles(std::move(it), tiles);
        for (PItem& t : tiles) p_cut_blocks(std::move(t), out);
    }
    for (const auto& p : posts) {      // (each lamp post by itself: it can be taken out of the picture)
        PItem it; it.mesh = p.mesh; it.pole = p.pole;
        p_dress(*pk, it, groups[size_t(p.group)].name, glm::vec3(0.0f));
        out.push_back(std::move(it));
    }
    if (out.empty()) return out;
    // Keep the batched distant model resident while the full designs stream independently.
    if (!pk->designs.empty() && !pk->designs.front().skyline.empty())
        for (const auto& level:pk->levels) {
            if (!level.merged || level.draw.empty() || pk->streams[level.draw.front().stream].file!=file) continue;
            for (auto& group:p_read_designs(pk,place_package::Stream::kDesigns,glm::vec3(0),true)) out.push_back(std::move(group));
            break;
        }
    for (int k = 0; k < resi_car_kinds(); ++k) {
        if (!(car_kinds & (1u << k))) continue;
        std::vector<std::pair<std::string, game::LevelMesh>> parts;
        resi_read_car_parts(k, parts);
        for (auto& p : parts) { PItem it; it.car = k; it.mat = p.first; it.mesh = std::move(p.second); out.push_back(std::move(it)); }
    }
    // BREAKABLE GLASS (render/glass.cpp): a glass group of a file the nearest level draws - its sheets, the bars the
    // file's other triangles lay over them, its panes - found here, on the worker, as glass_adopt finds a level part's
    if (glass)
        for (PItem& g : out) {
            if (g.mesh.tex_albedo != -3 || g.mesh.idx.empty() || g.car >= 0) continue;
            const glm::vec3 lo = g.mesh.bmin - glm::vec3(0.3f), hi = g.mesh.bmax + glm::vec3(0.3f);
            std::vector<glm::vec3> near_tris;
            for (const PItem& o : out) {
                if (&o == &g || o.mesh.tex_albedo == -3 || o.car >= 0 || o.mesh.idx.empty()) continue;
                if (o.mesh.bmax.x < lo.x || o.mesh.bmin.x > hi.x || o.mesh.bmax.y < lo.y || o.mesh.bmin.y > hi.y || o.mesh.bmax.z < lo.z || o.mesh.bmin.z > hi.z) continue;
                for (size_t t = 0; t + 2 < o.mesh.idx.size(); t += 3) {
                    const glm::vec3 a = o.mesh.verts[o.mesh.idx[t]].p, b = o.mesh.verts[o.mesh.idx[t + 1]].p, c = o.mesh.verts[o.mesh.idx[t + 2]].p;
                    if (std::max({ a.x, b.x, c.x }) < lo.x || std::min({ a.x, b.x, c.x }) > hi.x || std::max({ a.z, b.z, c.z }) < lo.z || std::min({ a.z, b.z, c.z }) > hi.z ||
                        std::max({ a.y, b.y, c.y }) < lo.y || std::min({ a.y, b.y, c.y }) > hi.y) continue;
                    near_tris.insert(near_tris.end(), { a, b, c });
                }
            }
            g.glass = VulkanEngine::glass_prep_package(g.mesh, std::move(near_tris));
        }
    // (what is drawn is placed by its part's transform - the package's frame in the chart the engine is in: "Places in any chart")
    p_make_lods(out);
    p_make_tiers(*pk, file, out, view);
    p_car_boxes(boxes, out);
    return out;
}
}  // namespace

namespace {
// A package's sidecars as numbers in the world (p_side_read makes it on a worker; pkg_side_apply hands it to the engine).
struct SideData {
    const Package* pk = nullptr;
    bool col_ok = false;
    // (a package of a remote - engine/place_fetch.h: whether its fetch failed and why; what of it is here; which of its
    //  streams' files are here)
    bool fetch_failed = false;
    std::shared_ptr<sector_logic::Program> logic;          // (its rules, and which boxes stand where its props do)
    std::vector<std::pair<uint32_t, int>> prop_boxes, prop_lights;
    int  fetch_why = 0, have = 2;
    std::vector<uint8_t> here;
    size_t boxes = 0;
    std::vector<collision::AABB> cols;
    std::vector<uint32_t> see;                          // (which of cols are see-through: the sidecar's `box .. see` - a fence's mesh; sight passes, nothing else)
    std::vector<glm::vec3> lamps;
    std::vector<float> lamp_power, room_power;            // (their strength, and that of the rooms' lamps where those are lanterns at night: lamp_strength.h)
    std::vector<place_poles::Pole> poles;                 // (the posts that carry them, in the package's frame)
    std::vector<glm::vec4> room_lights;
    std::vector<int> room_light_plot;
    std::vector<glm::vec4> room_spots;
    struct RoomCone {
        float inner, reach;
        uint8_t kind;
        bool warm, glow;
        glm::vec3 colour;
        int film;                                         // (>= 0: in the colours of that film, live_screens::slot_of)
        explicit RoomCone(const place_package::RoomLamp& l, int film_ = -1)
            : inner(l.cos_inner), reach(l.reach > 0.f ? l.reach : kRoomSpotReach),
              kind(l.wash ? 3 : l.sky ? (l.cast ? 4 : 2) : l.night_only ? 1 : 0), warm(l.warm), glow(l.glow), colour(l.colour), film(film_) {}      // (4: `sky cast`, a sky light with a shadow)
    };
    std::vector<RoomCone> room_cones;
    struct Zone { std::string set; glm::vec3 lo, hi; float show; };
    std::vector<Zone> zones;
    struct Roof { glm::vec2 lo, hi; float top, clear; };
    std::vector<Roof> roofs;
    struct Pad { float x0, z0, x1, z1, h0, h1; };
    std::vector<Pad> pads;
    std::vector<glm::vec4> cuts;
    std::vector<near_ground::Lawn> mown;
    struct Bed { glm::vec3 a, b; float w; };
    std::vector<Bed> beds;
    std::vector<std::string> garden;        // planter / pot / plant lines, in the package's frame
    bool far_garden = false;                // (further out than home's own planting reaches: read here into spots - a city has 7000 lines, 18 ms)
    std::vector<garden::Spot> spots;
    int plants = 0;
    std::vector<rockf::Guest> rocks;        // `rock` lines
    std::vector<cover::Strip> decks;
    std::shared_ptr<const std::vector<sector_roads::Line>> roads;      // (`ways`: a hosted place's roads as they lie - engine/sector_roads.h)
    std::shared_ptr<const std::vector<glm::vec3>> road_floor;             // (... their surfaces as triangles in the place's frame)
    struct Bay { glm::vec3 pos; float yaw, toward; };
    std::vector<Bay> bays;                  // the sidecar's, then each plot's `park`
    struct Plot { plots::Placement pl; glm::vec3 lo{0.0f}, hi{0.0f}, rlo{0.0f}, rhi{0.0f}; };
    std::vector<Plot> plots;
};
}  // namespace

struct VulkanEngine::PackageStreamState {
    std::array<gallery_targets::Drop,gallery_targets::count> drops;
    enum Stage { Out, Reading, Building, In };
    // mask: bit i = drawn at level i; bit 8 + j = drawn with detail j; bit 16 = the plots' one far model (a level's `merged`)
    struct Part { CastleMeshGpu g; uint32_t mask; int car; bool paint; int glow; glm::vec3 own, night_v; int design = -1, mirror = 0, role = -1; std::string mat; int zone = -1; int pole = -1; glm::vec3 lmin{0.0f}, lmax{0.0f}; harbor_crane::Part rig = harbor_crane::Part::Fixed;
                  int vessel=-1; bool hawser=false; int prop=-1;
                  int chunk=-1, tier=0; bool coming=false; };      // (its block in the model's chunk file, the tier it has, another one under way: pkg_tiers_tick)
    // A ZONE of the sidecar: the groups of that set are drawn only within `show` of its box (out 15 % beyond).
    struct Zone { std::string set; glm::vec3 lo{0.0f}, hi{0.0f}; float show = 60.0f; bool on = false; };
    // DESIGNS ON PLOTS. A plot's copy of a part of its design: the design's buffers, its own matrix, colours and
    // night. The records are KEPT while the designs are in (made when they arrive, not each frame: a record made
    // again would start its cross-fade again), and only what is drawn of a plot is handed to the frame.
    struct Inst { CastleMeshGpu g; int night = 0; glm::vec3 own{0.0f}, night_v{0.0f}; glm::mat4 lx{1.0f}; glm::vec3 lmin{0.0f}, lmax{0.0f}; };      // (lx, lmin / lmax: in the package's own frame)
    struct PlotSt {
        plots::Placement pl;
        glm::vec3 lo{0.0f}, hi{0.0f}, rlo{0.0f}, rhi{0.0f};      // its box in the world (its level goes by the distance to it), and its building's under its roofs (its rooms)
        int level = -1; bool props = false, rooms = false; unsigned units = 0;
        int previous = -1;
        int pole = -1;                                            // (its design is a lamp post: P.poles, drawn while it stands)
        uint64_t transition = 0;
        uint32_t first[kRoles] = {}, count[kRoles] = {};          // per role: its run in insts (kRooms: in room_insts; kShell, kProps: in its design's near stream's)
    };
    // THE BLOCKS' TIERS UNDER WAY: asked of the worker, read, and on the card but not shown yet (its ray-tracing structure is being built)
    struct TierAsk { uint32_t slot, stream, part, epoch; int tier; float d; std::shared_ptr<chunks::Store> store; int chunk; chunks::Arrays a; bool ok = false; };
    struct TierComing { uint32_t slot, stream, part, epoch; int tier; CastleMeshGpu g; };
    std::future<std::vector<TierAsk>> tier_job;
    std::vector<TierAsk> tier_ready;            // (the nearest last: taken from the back)
    std::vector<TierComing> tier_coming;
    size_t tier_swaps = 0;
    struct TargetPart {
        size_t index;
        int id;
        bool sling;
        uint32_t mask;
        std::string material;
        game::LevelMesh clean;
        unsigned revision = 0;
    };
    struct Stream {
        std::vector<TargetPart> targets;
        std::string path;
        Stage stage = Out;
        std::future<std::vector<PItem>> job;
        std::vector<PItem> items;
        size_t next = 0;
        std::vector<Part> parts, building;
        std::vector<CastleMeshGpu> moorings; // instances of the stream's single rope segment
        bool floating=false;
        // Only directly drawn parts have a mask. Plot and vehicle templates
        // are drawn through their instances and can outnumber these by thousands.
        std::vector<uint32_t> direct;
        std::vector<Inst> insts;                    // (a design's shell or props: its plots' copies of them - Stream::kDesignNear)
        size_t tris = 0;
        bool warned = false, blast = false;         // (blast: it put triangles into the bombs' solids - taken out with it)
        bool here = true;                           // (its file is on this machine; a remote package's near files come when they are wanted: place_fetch.h step 2)
        struct GlassWait { size_t first; std::shared_ptr<void> second; const place_package::Material* mt = nullptr; };
        std::vector<GlassWait> glass_wait;      // (building: its glass parts, taken when the file is in; mt: its material row - `inside ..`)
        std::vector<const CastleMeshGpu*> glass;    // (in: its parts that are breakable glass - render/glass.cpp)
        double t_asked = 0.0, t_in = -1e9;
        float dist = 1e9f;                          // (as it was last looked at)
        std::shared_ptr<chunks::Store> store;       // (its blocks' file, when it has any)
        bool reread = false; int rereads = 0;       // (a block of its file could not be read: given back and read again, twice at most)
        uint32_t epoch = 0;                         // (counts its comings: a tier read for the one before is not for this one)
    };
    struct Car { glm::vec3 pos; float yaw; int kind; glm::vec3 paint; glm::vec3 lo, hi; bool on; uint32_t first, count; int paint_i;
                 bool cleared = false, in_space = false, taken = false; };      // (cleared: a story scene keeps it out of the picture - scene_clear_set; in_space: it stands in the vehicles' space)
    enum Side : int { kSideOut = 0, kSideReading = 1, kSideIn = 2, kSideFailed = 3 };
    struct Pkg {
        const Package* p = nullptr;                     // its manifest: there once its sidecar is in (side == kSideIn)
        std::string id;
        // ITS SIDECAR: read when the eye first comes within the package's reach (a worker), or at start-up for the ones
        // within reach of where the game begins. Until it is in, nothing of the package is stepped.
        int side = kSideOut;
        std::future<SideData> side_job;
        glm::vec4 plot_box{0.0f};                       // its plot in the world (the record's `box plot`, else the place's outline)
        glm::vec3 base{0.0f};
        bool col_ok = false, log = false, no_detail = false;
        int force = -1;
        bool arrived = false;                           // (it came while the game runs: pkg_arrive_poll - its doors are hung when its sidecar is in)
        std::vector<glm::vec4> boxes;                   // the manifest's boxes in the world: x0, z0, x1, z1 ([0] the plot)
        std::vector<glm::vec3> lamps;                   // `light`: night
        std::vector<float> lamp_power, room_power;      // (how strong: lamp_strength.h)
        std::vector<place_poles::Pole> poles;           // the posts that carry them; which are down (poles_step)
        std::vector<char> pole_down, lamp_off;
        size_t col0 = 0;                                // (where its colliders begin in the packages' set)
        uint32_t pole_gen = ~0u;
        std::vector<glm::vec4> room_lights;             // `lightin` (position, strength)
        std::vector<int> room_light_plot;               // ... and whose it is (-1: the package's own)
        std::vector<glm::vec4> room_spots;              // ... its spot's axis (xyz) and cos of its outer cone (w; < -1: all round) - place_package.h RoomLamp
        std::vector<SideData::RoomCone> room_cones;
        std::vector<int> room_light_zone;               // ... and the `zone` it lies in (-1: none): lit only while that zone is drawn
        bool room_light_shown(size_t li) const { return li >= room_light_zone.size() || room_light_zone[li] < 0 || zones[size_t(room_light_zone[li])].on; }
        std::vector<Zone> zones;                        // the sidecar's `zone` lines
        // WHAT HAPPENS IN IT (engine/sector_logic.h; run by places/sector_events.cpp): its rules, the parts and boxes they move.
        std::unique_ptr<sector_logic::Place> logic;
        std::vector<std::pair<uint32_t, int>> prop_boxes;      // (a collider of this package, its prop)
        std::vector<int> light_prop;                           // (per room lamp the prop it goes with, -1 none; empty: none does)
        std::vector<char> prop_shown, prop_solid;       // (as drawn; whether its boxes stand: not while it moves or is hidden)
        std::vector<glm::mat4> prop_pose;
        int index_at = -1;                              // (its record in the index: pkg_slot_drop)
        std::vector<collision::AABB> cols;              // its colliders (a copy of what it put into the level's list: place_colliders)
        // WHAT ELSE ITS SIDECAR HOLDS, in its own terms (home coordinates near its base): carried into the chart the engine
        // is in by pkg_lists_sync - the engine's lists of roofs, pads, grass cuts, lawns, beds and walks are the CHART's.
        std::vector<SideData::Roof> roofs;
        std::vector<SideData::Pad> pads;
        std::vector<glm::vec4> cuts;
        std::vector<near_ground::Lawn> mown;
        std::vector<SideData::Bed> beds;
        std::vector<cover::Strip> decks;
        bool rocks = false;                             // (it brought rocks: RocksSys::rocks_of)
        std::shared_ptr<const std::vector<sector_roads::Line>> roads;      // (`ways`: a hosted place's roads as they lie - engine/sector_roads.h)
        std::shared_ptr<const std::vector<glm::vec3>> road_floor;             // (... their surfaces as triangles in the place's frame)
        bool far_garden = false;                        // (its planting stands in the streamed woods' cells: wv_plants_set)
        int slot = 0;
        std::vector<PlotSt> plots;
        std::vector<Inst> insts, room_insts;
        int plots_stream = -1, rooms_stream = -1, plot_force = -1;
        std::vector<std::array<int, 2>> near_stream;    // (per design: the stream of its shell, of its props; -1 none)
        bool near_in(int design, bool props) const { const int s = near_stream[size_t(design)][props]; return s >= 0 && streams[size_t(s)].stage == In; }
        std::vector<Car> cars;
        std::vector<CastleMeshGpu> car_insts;           // the parked cars' copies of their kind's parts (own nothing)
        bool cars_in_space = false; uint32_t clear_gen = 0;
        uint32_t car_key = 0;
        size_t bays = 0;
        std::vector<Stream> streams;
        int  level = -1, drawn = -1;                    // the level the distance asks for; the one drawn (-1: nothing is in)
        uint32_t details_on = 0;
        float night = -1.0f;
        std::vector<const CastleMeshGpu*> now;          // what is drawn of it (made again when something changed)
        // ITS FRAME IN THE CHART THE ENGINE IS IN (2026-12-10): X takes a point of its model - kept from `base` - into the
        // chart; Xi the chart back into the package's frame. In home's chart X is a translation by `base` (as before);
        // elsewhere the package's base is carried over the planet (globe::to_planet / to_chart) and its axes turned into
        // the chart's. Made again when the chart changes (`serial`).
        glm::mat4 X{1.0f}, Xi{1.0f};
        std::string root;                               // its folder (a remote's: in the cache, filled in on demand)
        bool remote = false, fetching = false;
        int  version = 0, have = 2;                     // (the record's version; what of its folder is here: place_fetch::Have)
        std::vector<std::string> far_files;             // (the index's: its stand-in's files)
        place_fetch::Retry retry;                       // (a fetch that failed is tried again, with a back-off)
        std::future<int> rest_job;                      // (step 2: the rest of its files - 0, or why it failed)
        bool want_rest = false;
        uint32_t serial = ~0u;
        glm::vec3 to_home(glm::vec3 c) const { return base + glm::vec3(Xi * glm::vec4(c, 1.0f)); }      // a chart point, in home coordinates near the package
        glm::vec3 to_chart(glm::vec3 h) const { return glm::vec3(X * glm::vec4(h - base, 1.0f)); }      // ... and back
    };
    std::vector<Pkg> pkgs;
    // THE PACKAGES' COLLIDERS, of those whose sidecars are in: one list for everything that asks what is solid
    // (pkg_colliders); `cols_gen` counts its changes, `phys_gen` the one the physics' static cells were made from.
    std::vector<collision::AABB> cols;
    std::vector<uint8_t> cols_glass;
    std::vector<uint32_t> cols_see;                     // (the see-through ones among cols: pkg_see_through - sight passes them, armed.h line_seen)
    std::vector<std::pair<size_t, size_t>> holes;       // (runs of cols a place that went left: first, how many)
    std::vector<uint32_t> free_slots;                   // (slots of pkgs that hold nothing: pkg_slot_drop)
    std::vector<std::string> gone;                      // (late places whose ground leaves the level with the next arrival)
    double tidy_at = 0.0;
    std::vector<uint32_t> cols_owner;                   // (each collider's slot: the chart's copy is carried by its package's frame)
    std::vector<collision::AABB> cols_chart;            // (the colliders in a chart that is not home's: made when the chart or the set changed)
    uint64_t chart_gen = 0;                    // (1: a glass sheet's box - not in the physics' group: bolts fly through glass)
    uint64_t lists_near = 0;      // (what the lists have within 700 m of the eye, summed: pkg_lists_sync)
    uint64_t cols_gen = 1, phys_gen = 0, prop_gen = 0;      // (prop_gen: boxes of props put or taken - a gate a car stands before)
    // THE SIDECARS' LISTS IN THE CHART (pkg_lists_sync): which packages' sidecars are in, where this loader's block lies in
    // each of the engine's lists (roofs, pads, grass cuts, lawns), home's own entries set aside while the engine is in
    // another chart, and a count of every change (pkg_lists_gen: who keeps something made from the lists asks it).
    std::vector<uint32_t> side_in;
    std::vector<RoadSurface> road_surface;      // (the hosted places' roads, triangles in each place's frame, and that frame)
    std::vector<npc::RoadPiece> road_pieces;      // (the middle lines of the roads that are in, in the chart: pkg_road_pieces)
    std::vector<glm::dvec3> road_cars;    // (those with traffic: where, home coordinates, and how far their road goes)
    size_t blk_at[4] = {}, blk_n[4] = {};
    std::vector<Shelter> keep_roofs;
    std::vector<DrivePad> keep_pads;
    std::vector<glm::vec4> keep_cuts;
    std::vector<near_ground::Lawn> keep_mown;
    bool away = false, lists_dirty = true, far_decks = false;
    uint32_t lists_serial = ~0u;
    uint64_t lists_gen = 1;
    bool started = false;                               // (start-up is over: a sidecar applied from now on came late)
    bool first_set = false;                             // (the first active set at the player's own place has been read at once)
    // WHICH OF THEM ARE POLLED: the ones the index (engine/place_index.h: by sector) says are within reach of the
    // eye - asked again when the eye has moved kStride. Everything a frame costs goes over `active`, never `pkgs`.
    place_index::Index index;
    size_t upload_start=0;
    std::vector<float> design_d, need;                  // (a frame's: how far the nearest plot of each design is; each stream's distance over its reach)
    std::vector<uint32_t> order;                        // (a frame's: the order a package's streams are served in)
    std::vector<uint32_t> active, was_active;           // slots of pkgs
    uint32_t heath_slot = UINT32_MAX;                   // (whose `heath` lines are in heath::place_rows: pkg_heath)
    glm::vec3 asked_at{1e9f};
    uint32_t asked_serial = ~0u;
    int fetching = 0;                                   // (remote packages being fetched now: place_fetch.h)
    struct Arrival;                                     // (a package that arrives while the game runs: pkg_arrive_poll)
    std::vector<std::string> arriving;
    std::future<std::unique_ptr<Arrival>> arrival;
    Package ghost;                                      // (VIBE_BENCH_PLACES: the made-up packages' one manifest)
    bool cost_log = false;
    double cost_ns = 0.0; int cost_frames = 0; size_t cost_active = 0;
    std::vector<scene_clear::Box> clear;                // a story scene's `clear` lines while it plays (scene_clear_set)
    uint32_t clear_gen = 0;
    uint32_t next_car_key = 0x810000u;                  // (Shoreside's are from 0x800000)
    std::vector<std::pair<int, std::vector<CastleMeshGpu>>> retired;

    // A part placed: its transform and its bounds in the chart (lmin / lmax: its box in the package's own frame, carried by `box_xf`).
    static void place_part(CastleMeshGpu& g, const glm::mat4& xf, const glm::mat4& box_xf, glm::vec3 lmin, glm::vec3 lmax) {
        g.xf = xf; g.xf_prev = xf;
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 p = glm::vec3(box_xf * glm::vec4((k & 1) ? lmax.x : lmin.x, (k & 2) ? lmax.y : lmin.y, (k & 4) ? lmax.z : lmin.z, 1.0f));
            lo = glm::min(lo, p); hi = glm::max(hi, p);
        }
        g.bmin = lo; g.bmax = hi;
    }
    static void place_car(CastleMeshGpu& g, const Pkg& P, const Car& c) {
        place_part(g, P.X * glm::rotate(glm::translate(glm::mat4(1.0f), c.pos - P.base), -c.yaw, glm::vec3(0.0f, 1.0f, 0.0f)), P.X, c.lo - P.base, c.hi - P.base);
    }
    // ITS FRAME IN THE CHART (2026-12-10): made when the chart changed, and every part, plot copy and parked car placed
    // again by it - a matrix each, no file read, no buffer touched.
    static void frame(Pkg& P) {
        const globe::Chart& c = globe::current();
        P.serial = globe::chart_serial();
        P.X = c.home ? glm::translate(glm::mat4(1.0f), P.base) : glm::mat4(place_frame::to_chart(c, glm::dvec3(P.base)));      // (engine/place_frame.h)
        P.Xi = glm::inverse(P.X);
        for (auto& T : P.streams)
            for (auto* v : { &T.parts, &T.building }) for (auto& p : *v) if (p.design < 0 && p.car < 0) place_part(p.g, P.X, P.X, p.lmin, p.lmax);
        const auto again = [&](std::vector<Inst>& v) { for (auto& I : v) place_part(I.g, P.X * I.lx, P.X, I.lmin, I.lmax); };
        again(P.insts); again(P.room_insts);
        for (auto& T : P.streams) again(T.insts);
        for (const auto& c2 : P.cars) for (uint32_t i = 0; i < c2.count && c2.first + i < P.car_insts.size(); ++i) place_car(P.car_insts[c2.first + i], P, c2);
    }
    static float box_distance(const Pkg& P, int box, glm::vec3 eye) {
        const glm::vec4 b = P.boxes[size_t(box)];
        const float d = pkg_levels::rect_distance(eye.x, eye.z, b.x, b.y, b.z, b.w);
        const place_package::Box& B = P.p->boxes[size_t(box)];
        return B.has_top || B.has_foot ? glm::length(glm::vec2(d, std::max({ B.has_top ? eye.y - (P.base.y + B.top) : 0.0f, B.has_foot ? P.base.y + B.foot - eye.y : 0.0f, 0.0f }))) : d;
    }
};

// A PACKAGE'S SIDECARS, READ AND PARSED (a worker, or start-up for the packages within reach of where the game begins):
// its manifest opened if it was not (place_package::open), every line of its sidecars - and of its designs', carried to
// each plot - as numbers in the world. Nothing of the engine is touched here; pkg_side_apply hands it over.
namespace {
constexpr size_t kRocksMost = 600;      // `rock` lines of one place
void p_far_garden(SideData& D, glm::vec3 b) {
    D.far_garden = glm::length(glm::dvec2(b.x, b.z)) > 12000.0;
    if (D.far_garden) for (const std::string& g : D.garden) if (g[0] == 'p' && garden::parse_line(g.c_str(), b, D.spots)) ++D.plants;
}

SideData p_side_read(const std::string& id, glm::vec3 b, bool remote = false) {
    SideData D;
    const Package* pkp = place_package::open(id);
    if (!pkp || !pkp->streamed()) return D;
    const Package& pk = *pkp;
    D.pk = pkp;
    if (remote) {      // (which of its model files are here: the stand-in only, until the rest is wanted)
        std::error_code ec;
        const auto there = [&](const std::string& f) { return f.empty() || Package::foreign(f) ||      // (a kit's file: the game's own)
 std::filesystem::is_regular_file(std::filesystem::u8path(pk.root + "/" + f), ec); };
        for (const place_package::Stream& s : pk.streams) {
            bool h = true;
            if (s.kind == place_package::Stream::kFile) h = there(s.file);
            else if (s.kind == place_package::Stream::kDesignNear) h = there(pk.designs[size_t(s.design)].model);
            else for (const place_package::Design& d : pk.designs) h = h && there(s.kind == place_package::Stream::kDesigns ? d.model : d.rooms);
            D.here.push_back(h ? 1 : 0);
        }
    }
    // WHAT HAPPENS IN IT (engine/sector_logic.h): its rules read into steps here, on the worker. A mistake in them costs the logic, not the place.
    if (const std::string lf = pk.file_of("logic"); !lf.empty()) {
        const res::Blob blob = res::read(pk.uri(lf));
        auto L = std::make_shared<sector_logic::Program>();
        std::string err = blob.ok ? std::string() : blob.error;
        if (blob.ok && sector_logic::parse(blob.text(), *L, &err)) D.logic = std::move(L);
        else log::warnf("[logic] %s: %s is not used - %s", pk.id.c_str(), lf.c_str(), err.c_str());
    }
    if (const std::string wf = pk.file_of("ways"); !wf.empty()) {
        const res::Blob blob = res::read(pk.uri(wf));
        auto L = std::make_shared<std::vector<sector_roads::Line>>();
        std::string err = blob.ok ? std::string() : blob.error;
        if (blob.ok && sector_roads::parse_ways(blob.text(), *L, nullptr, &err)) {
            auto tri = std::make_shared<std::vector<glm::vec3>>();      // (the physics' floor, its dents too, made here on the worker)
            for (const sector_roads::Line& l : *L) sector_roads::triangles(l, {}, *tri);
            D.road_floor = std::move(tri); D.roads = std::move(L);
        }
        else log::warnf("[roads] %s: %s is not used - %s", pk.id.c_str(), wf.c_str(), err.c_str());
    }
    for (const std::string& c : pk.cols) {
        const res::Blob blob = res::read(pk.uri(c));
        if (!blob.ok) { log::warnf("[packages] %s: %s", pk.id.c_str(), blob.error.c_str()); continue; }
        D.col_ok = true;
        const std::string_view t = blob.text();
        size_t a = 0;
        while (a < t.size()) {
            size_t e = t.find('\n', a);
            if (e == std::string_view::npos) e = t.size();
            const std::string ln(t.substr(a, e - a));
            a = e + 1;
            const char* line = ln.c_str(); char rock_name[24];
            glm::vec3 p, q; float h0 = 0.0f, h1 = 0.0f, yaw = 0.0f, toward = 0.0f, clear = 0.0f; char zn[48] = {};
            if (std::sscanf(line, "zone %47s %f %f %f %f %f %f %f", zn, &p.x, &p.y, &p.z, &q.x, &q.y, &q.z, &h0) == 8) D.zones.push_back({ zn, b + glm::min(p, q), b + glm::max(p, q), h0 });
            else if (std::strstr(line, " timber_panel")) { /* garden_panels owns the live collider */ }
            else if (std::strstr(line, " wheelie_bins")) { /* and loose_bins these */ }
            else if (std::sscanf(line, "box %f %f %f %f %f %f", &p.x, &p.y, &p.z, &q.x, &q.y, &q.z) == 6) {
                // These rest boxes are for the bake. A stationary copy would stop
                // a round in midair once the target has swung away or fallen.
                if (pk.id=="gallery" && std::strstr(line," target")) continue;
                if (std::strstr(line, " see")) D.see.push_back(uint32_t(D.cols.size()));
                if (const char* pr = std::strstr(line, " prop "); pr && D.logic) {      // (`box .. prop <name>`: solid where the logic's prop stands)
                    char pn[72] = {};
                    if (std::sscanf(pr, " prop %71s", pn) == 1) if (const int k = D.logic->prop_at(pn); k >= 0) D.prop_boxes.push_back({ uint32_t(D.cols.size()), k });
                }
                D.cols.push_back({ b + glm::min(p, q), b + glm::max(p, q) });
                ++D.boxes;
            }
            else if (place_package::RoomLamp rl; !std::strncmp(line, "lightin ", 8) && place_package::parse_lightin(ln.substr(0, ln.find(" prop ")), rl)) {
                // (`lightin .. prop <name>`: it goes with that part - a lamp in a train's ceiling)
                if (char pn[72] = {}; D.logic && ln.find(" prop ") != std::string::npos && std::sscanf(line + ln.find(" prop "), " prop %71s", pn) == 1)
                    if (const int k = D.logic->prop_at(pn); k >= 0) D.prop_lights.push_back({ uint32_t(D.room_lights.size()), k });
                D.room_lights.push_back(glm::vec4(b + rl.pos, rl.strength));
                D.room_light_plot.push_back(-1);
                D.room_spots.push_back(glm::vec4(rl.dir, rl.cos_outer));
                D.room_cones.emplace_back(rl, rl.film < 0 ? -1 : film_slot(pk, rl.film));
            }
            else if (std::sscanf(line, "mown %f %f %f %f", &p.x, &p.z, &q.x, &q.z) == 4 ||
                     std::sscanf(line, "lawn %f %f %f %f", &p.x, &p.z, &q.x, &q.z) == 4)
                D.mown.push_back({{b.x + p.x, b.z + p.z, b.x + q.x, b.z + q.z}, line[0] == 'l'});
            else if (std::sscanf(line, "bed %f %f %f %f %f %f %f", &p.x, &p.y, &p.z, &q.x, &q.y, &q.z, &h0) == 7) D.beds.push_back({ b + p, b + q, h0 });      // (where a player lies down: player/sleep.cpp)
            else if (std::sscanf(line, "light %f %f %f", &p.x, &p.y, &p.z) == 3) { if (!pk.lamps_code) D.lamps.push_back(b + p); }      // (`lamps code`: the place's own code lights them - the beach's lamps are small lights of their kinds)
            else if (std::sscanf(line, "shelter %f %f %f %f %f %f", &p.x, &p.z, &q.x, &q.z, &h0, &clear) >= 5) { D.roofs.push_back({ glm::vec2(b.x + p.x, b.z + p.z), glm::vec2(b.x + q.x, b.z + q.z), b.y + h0, clear }); }
            else if (std::sscanf(line, "pad %f %f %f %f %f %f", &p.x, &p.z, &q.x, &q.z, &h0, &h1) == 6) {
                D.pads.push_back({ b.x + p.x, b.z + p.z, b.x + q.x, b.z + q.z, b.y + h0, b.y + h1 });
                // (the paving is solid: rocket.cpp paved_colliders. `pad .. open`: not made solid here - its solid is the sidecar's own
                //  boxes, as deep and as high as its author gave them: a slab whose edge dives under a road - 2026-12-13)
                if (!std::strstr(line, " open")) paved_colliders(D.cols, b, p.x, p.z, q.x, q.z, h0, h1, -0.7f);
            }
            else if (std::sscanf(line, "nograss %f %f %f %f", &p.x, &p.z, &q.x, &q.z) == 4) { D.cuts.push_back(glm::vec4(b.x + p.x, b.z + p.z, b.x + q.x, b.z + q.z)); }
            else if (std::sscanf(line, "bay %f %f %f %f %f", &p.x, &p.y, &p.z, &yaw, &toward) == 5) D.bays.push_back({ b + p, yaw, toward });
            else if (!std::strncmp(line, "planter ", 8) || !std::strncmp(line, "pot ", 4) || !std::strncmp(line, "plant ", 6)) D.garden.push_back(ln);        // (trees in islands, planters: handed to garden_world.cpp when it is applied)
            // rock <piece> <x> <y> <z> <turn> <lean> <size>: a rock of the landscape's kits (rock_formations.h)
            else if (rockf::Guest g; std::sscanf(line, "rock %23s %f %f %f %f %f %f", rock_name, &g.pos.x, &g.pos.y, &g.pos.z, &g.yaw, &g.tilt, &g.size) == 7) {
                if (g.size > 0.05f && g.size < 6.0f && D.rocks.size() < kRocksMost) { g.piece = rock_name; g.pos += b; D.rocks.push_back(std::move(g)); }
            }
            else if (cover::Strip st; cover::parse_line(line, b, st)) D.decks.push_back(st);
        }
    }
    // PAVING ON A ROAD'S VERGE (2026-12-27): tufts come back through a verge's gravel (near_ground.h verge) - not through the slabs of
    // a pavement laid there, which no sidecar tells of, the verge having been bare. Its solids are what a walker stands on: low
    // boxes about a stride wide, let into the ground.
    if (highway::ready())
        for (const auto& s : D.cols) {
            const glm::vec3 z = s.max - s.min;
            float d, h, along; int ln = 0;
            if (z.x < 0.8f || z.z < 0.8f || z.x > 6.0f || z.z > 6.0f || z.y > 1.5f) continue;
            const glm::vec2 m(0.5f * (s.min.x + s.max.x), 0.5f * (s.min.z + s.max.z));
            if (!highway::nearest(m.x, m.y, 14.0f, d, h, along, ln) || std::abs(d) > highway::kVerge + 1.0f || s.min.y > h || s.max.y < h - 1.0f || s.max.y > h + 0.6f) continue;
            D.decks.push_back({ glm::vec2(s.min.x, m.y), glm::vec2(s.max.x, m.y), 0.5f * z.z });
        }
    if (std::getenv("VIBE_NO_BREAK") == nullptr) {
        D.poles = place_poles::find(D.cols, D.lamps);
        for (auto& p : D.poles) p.foot -= b;
    }
    // DESIGNS ON PLOTS: every plot, and carried to it by its quarter turns everything of its design's sidecar -
    // colliders, lamps, roofs, pads, grass cuts, lawns, planting, beds, the bay on its drive (engine/place_plots.h).
    std::vector<std::string> design_cols(pk.designs.size());
    for (size_t di = 0; di < pk.designs.size() && !pk.plots.empty(); ++di) {
        if (pk.designs[di].col.empty()) continue;
        const res::Blob blob = res::read(pk.uri(pk.designs[di].col));
        if (!blob.ok) { log::warnf("[packages] %s: %s", pk.id.c_str(), blob.error.c_str()); continue; }
        design_cols[di] = std::string(blob.text());
    }
    for (size_t pi = 0; pi < pk.plots.size(); ++pi) {
        const place_package::Plot& pp = pk.plots[pi];
        SideData::Plot Q;
        Q.pl = { pp.at, pp.turns, pp.mirror };
        const plots::Placement& L = Q.pl;
        glm::vec3 lo(1e9f), hi(-1e9f), rlo(1e9f), rhi(-1e9f);
        const std::string& t = design_cols[size_t(pp.design)];
        size_t a = 0;
        const size_t cols0 = D.cols.size(), lamps0 = D.lamps.size();
        while (a < t.size()) {
            size_t e = t.find('\n', a);
            if (e == std::string::npos) e = t.size();
            const std::string ln = t.substr(a, e - a);
            a = e + 1;
            const char* line = ln.c_str();
            glm::vec3 p, q, s0, s1; float h0 = 0.0f, h1 = 0.0f, k = 0.0f, clear = 0.0f; char kind[24] = {}, where[8] = {}, what[16] = {};
            if (std::strstr(line, " wheelie_bins")) { /* loose: roadside_break.cpp loose_bins */ }
            else if (std::sscanf(line, "box %f %f %f %f %f %f", &p.x, &p.y, &p.z, &q.x, &q.y, &q.z) == 6) {
                plots::box_to_site(L, p, q, s0, s1);
                D.cols.push_back({ b + s0, b + s1 }); ++D.boxes;
                lo = glm::min(lo, b + s0); hi = glm::max(hi, b + s1);
            }
            else if (place_package::RoomLamp rl; !std::strncmp(line, "lightin ", 8) && place_package::parse_lightin(line, rl)) {
                D.room_lights.push_back(glm::vec4(b + plots::to_site(L, rl.pos), rl.strength)); D.room_light_plot.push_back(int(pi));
                const glm::vec3 sd = plots::to_site(L, rl.pos + rl.dir) - plots::to_site(L, rl.pos);      // (the axis turned with the plot)
                D.room_spots.push_back(glm::vec4(rl.spot() ? glm::normalize(sd) : rl.dir, rl.cos_outer));
                D.room_cones.emplace_back(rl, rl.film < 0 ? -1 : film_slot(pk, rl.film));
            }
            else if (std::sscanf(line, "bed %f %f %f %f %f %f %f", &p.x, &p.y, &p.z, &q.x, &q.y, &q.z, &k) == 7) D.beds.push_back({ b + plots::to_site(L, p), b + plots::to_site(L, q), k });
            else if (std::sscanf(line, "light %f %f %f", &p.x, &p.y, &p.z) == 3) { if (!pk.lamps_code) D.lamps.push_back(b + plots::to_site(L, p)); }
            else if (std::sscanf(line, "shelter %f %f %f %f %f %f", &p.x, &p.z, &q.x, &q.z, &h0, &clear) >= 5) {
                p.y = q.y = 0.0f; plots::box_to_site(L, p, q, s0, s1);
                D.roofs.push_back({ glm::vec2(b.x + s0.x, b.z + s0.z), glm::vec2(b.x + s1.x, b.z + s1.z), b.y + h0, clear });
                rlo = glm::min(rlo, b + glm::vec3(s0.x, 0.0f, s0.z)); rhi = glm::max(rhi, b + glm::vec3(s1.x, h0, s1.z));
            }
            else if (std::sscanf(line, "nograss %f %f %f %f", &p.x, &p.z, &q.x, &q.z) == 4) {
                p.y = q.y = 0.0f; plots::box_to_site(L, p, q, s0, s1);
                D.cuts.push_back(glm::vec4(b.x + s0.x, b.z + s0.z, b.x + s1.x, b.z + s1.z));
            }
            else if (std::sscanf(line, "mown %f %f %f %f", &p.x, &p.z, &q.x, &q.z) == 4 ||
                     std::sscanf(line, "lawn %f %f %f %f", &p.x, &p.z, &q.x, &q.z) == 4) {
                p.y = q.y = 0.0f; plots::box_to_site(L, p, q, s0, s1);
                D.mown.push_back({{b.x + s0.x, b.z + s0.z, b.x + s1.x, b.z + s1.z}, line[0] == 'l'});
            }
            else if (std::sscanf(line, "pad %f %f %f %f %f %f", &p.x, &p.z, &q.x, &q.z, &h0, &h1) == 6) {
                p.y = q.y = 0.0f; plots::box_to_site(L, p, q, s0, s1);
                const float h = std::max(h0, h1) + pp.at.y;           // (a design's pads are level: a quarter turn keeps them so)
                D.pads.push_back({ b.x + s0.x, b.z + s0.z, b.x + s1.x, b.z + s1.z, b.y + h, b.y + h });
                paved_colliders(D.cols, b, s0.x, s0.z, s1.x, s1.z, h, h, -0.7f);
            }
            else if (std::sscanf(line, "park %f %f %f", &p.x, &p.y, &p.z) == 3) {
                const glm::vec3 f = -plots::front(L);                 // (a car on the drive stands nose to the building: away from the street)
                D.bays.push_back({ b + plots::to_site(L, p), std::atan2(f.x, -f.z), 1.0f });
            }
            // the garden: its lines carried to the package's frame, then read as any sidecar's (garden_world.cpp)
            else if (std::sscanf(line, "planter %f %f %f %f %f %7s %15s", &p.x, &p.z, &q.x, &q.z, &k, where, what) >= 6) {
                p.y = q.y = 0.0f; plots::box_to_site(L, p, q, s0, s1);
                char buf[200]; std::snprintf(buf, sizeof(buf), "planter %.3f %.3f %.3f %.3f %.3f %s %s", double(s0.x), double(s0.z), double(s1.x), double(s1.z), double(k), where, what);
                D.garden.push_back(buf);
            }
            else if (std::sscanf(line, "pot %23s %f %f %f %f %7s", kind, &p.x, &p.y, &p.z, &k, where) == 6 || (what[0] = '\0', std::sscanf(line, "plant %23s %f %f %f %f %7s %15s", kind, &p.x, &p.y, &p.z, &k, where, what)) >= 6) {
                s0 = plots::to_site(L, p);
                char buf[200]; std::snprintf(buf, sizeof(buf), "%s %s %.3f %.3f %.3f %.3f %s %s", line[1] == 'o' ? "pot" : "plant", kind, double(s0.x), double(s0.y), double(s0.z), double(k), where, line[1] == 'o' ? "" : what);
                D.garden.push_back(buf);
            }
        }
        // (a design that is a lamp post and nothing else: this copy of it can be knocked down)
        if (static const bool stand = std::getenv("VIBE_NO_BREAK") != nullptr; !stand && D.poles.size() < place_poles::kMost)
            if (const std::vector<collision::AABB> bx(D.cols.begin() + std::ptrdiff_t(cols0), D.cols.end()); bx.size() == 1)
                if (const std::vector<glm::vec3> lm(D.lamps.begin() + std::ptrdiff_t(lamps0), D.lamps.end()); place_poles::one_post(bx, lm)) {
                    place_poles::Pole q = place_poles::find(bx, lm).front();
                    q.foot -= b; q.box = int(cols0); q.lights = { int(lamps0) }; q.plot = int(pi);
                    D.poles.push_back(std::move(q));
                }
        if (lo.x > hi.x) { lo = b + pp.at - glm::vec3(9.0f); hi = b + pp.at + glm::vec3(9.0f); }
        if (rlo.x > rhi.x) { rlo = lo; rhi = hi; }
        Q.lo = lo; Q.hi = hi; Q.rlo = rlo; Q.rhi = rhi;
        D.plots.push_back(Q);
    }
    p_far_garden(D, b);
    D.lamp_power = lamp_strength::all(D.lamps, D.cols, D.poles, b);
    if (pk.room_night) for (const glm::vec4& l : D.room_lights) D.room_power.push_back(lamp_strength::of_height(lamp_strength::height_of(glm::vec3(l), D.cols, b.y)));
    return D;
}
}  // namespace

// A slot for a package of this run (its record: place_package.h): where it stands and its plot, from the level's
// registry - nothing of its folder is read. False: it has no place to stand on.
bool PackagesSys::pkg_slot_add(const void* record) {
    PackageStreamState& S = *eng.pkgs_;
    const place_package::Record& r = *static_cast<const place_package::Record*>(record);
    const places::Place* pl = places::home().find(r.id);
    if (!pl || !pl->has_at || (!r.has_box && pl->shape != places::Shape::Rect && pl->shape != places::Shape::Disc)) {
        log::warnf("[packages] %s: no place `%s` with an `at` and a rect or disc outline (or a `box plot` in the manifest) - not placed", r.id.c_str(), r.id.c_str());
        return false;
    }
    PackageStreamState::Pkg P;
    P.id = r.id; P.base = pl->at; P.slot = S.free_slots.empty() ? int(S.pkgs.size()) : int(S.free_slots.back());
    if (pl->at_stored) P.base.y = eng.sample_terrain_height(P.base.x, P.base.z);      // (`at <x> stored <z>`: it stands on the level's stored heights - the home tile's; world_places.h)
    PackageStreamState::frame(P);
    P.root = r.root; P.remote = place_fetch::remote_package(r.root);
    P.version = r.version; if (P.remote) P.far_files = r.far_files;
    P.force = place_package::hook_value(std::getenv("VIBE_PLACE_LOD"), r.id, -1);
    const glm::vec3 b = P.base;
    P.plot_box = r.has_box ? glm::vec4(b.x + r.box.x, b.z + r.box.y, b.x + r.box.z, b.z + r.box.w)
               : pl->shape == places::Shape::Rect ? pl->a : glm::vec4(pl->a.x - pl->a.z, pl->a.y - pl->a.z, pl->a.x + pl->a.z, pl->a.y + pl->a.z);
    P.boxes.push_back(P.plot_box);
    P.index_at = int(S.index.add({ r.id, P.plot_box, r.reach, P.slot }));
    if (S.free_slots.empty()) S.pkgs.push_back(std::move(P));
    else { S.free_slots.pop_back(); const size_t at = size_t(P.slot); S.pkgs[at] = std::move(P); }
    return true;
}

// A PLACE THAT CAME WHILE THE GAME RAN AND LIES FAR BEHIND GIVES EVERYTHING BACK (2026-12-27): its boxes, its lists, its planting, its
// slot and its number in the index; its ground leaves the level with the next arrival. A flight round a planet of villages
// costs what the few in reach cost. False: something of it is still under way (or it has doors or posts other parts of the
// game hold by number: such a place stays, without its models) - asked again later.
bool PackagesSys::pkg_slot_drop(uint32_t slot) {
    PackageStreamState& S = *eng.pkgs_;
    PackageStreamState::Pkg& P = S.pkgs[slot];
    if (!P.arrived || P.side == PackageStreamState::kSideReading || P.rest_job.valid() || P.fetching || !P.cars.empty() || !P.poles.empty()) return false;
    if (std::binary_search(S.active.begin(), S.active.end(), slot) || std::find(S.was_active.begin(), S.was_active.end(), slot) != S.was_active.end()) return false;
    for (const auto& T : P.streams) if (T.stage != PackageStreamState::Out || T.job.valid()) return false;
    if (P.side == PackageStreamState::kSideIn) {
        if (!P.p->file_of("doors").empty()) return false;
        for (const place_package::Design& d : P.p->designs) if (!d.doors.empty()) return false;
        const size_t a = P.col0, n = P.cols.size();
        for (size_t i = a; i < a + n; ++i) { S.cols[i].min = S.cols[i].max = glm::vec3(0.0f, -9000.0f, 0.0f); if (i < S.cols_glass.size()) S.cols_glass[i] = 0; }
        std::erase_if(S.cols_see, [&](uint32_t k) { return k >= a && k < a + n; });
        if (n) { S.holes.push_back({ a, n }); ++S.cols_gen; }
        std::erase(S.side_in, slot);
        S.lists_dirty = true;
        if (P.far_garden) eng.sys<PlantsSys>().wv_plants_set(P.id, {});
        if (std::exchange(P.rocks, false)) eng.sys<RocksSys>().rocks_of(P.id, {});
        if (!P.decks.empty()) cover::home().set(P.id, {});
        if (P.logic) eng.sys<SectorsSys>().logic_left(P.id, *P.logic);
        pkg_ground(slot, false);
    }
    S.index.remove(uint32_t(P.index_at));
    S.gone.push_back(P.id);
    whole_now().erase(P.id);
    log::infof("[packages] %s left: far behind (%zu places in the level)", P.id.c_str(), S.index.size());
    PackageStreamState::Pkg empty;
    empty.side = PackageStreamState::kSideFailed;
    P = std::move(empty);
    S.free_slots.push_back(slot);
    return true;
}
// (a journey's black screen waits for this: ui/ui_pause.cpp. What failed for good, or belongs to a remote's folder that is
//  still being fetched, is not waited for)
bool PackagesSys::pkg_near_waits(float within) const {
    if (!eng.pkgs_) return false;
    using Stage = PackageStreamState::Stage;
    const glm::vec3 eye = eng.player_.eye_position();
    for (const uint32_t slot : eng.pkgs_->active) {
        const auto& P = eng.pkgs_->pkgs[slot];
        if (P.side != PackageStreamState::kSideIn) {
            const glm::vec3 pe = P.to_home(eye);
            if (!P.remote && pkg_levels::rect_distance(pe.x, pe.z, P.plot_box.x, P.plot_box.y, P.plot_box.z, P.plot_box.w) < within) return true;
            continue;
        }
        for (size_t i = 0; i < P.streams.size() && i < P.p->streams.size(); ++i) {
            const auto& T = P.streams[i];
            if (T.dist >= within || T.stage == Stage::In) continue;
            if (T.stage != Stage::Out || (T.here && !T.warned && T.dist < P.p->streams[i].read)) return true;
        }
    }
    return false;
}

bool PackagesSys::pkg_arriving() const { return eng.pkgs_ && (eng.pkgs_->arrival.valid() || !eng.pkgs_->arriving.empty()); }
int PackagesSys::pkg_slot_of(std::string_view id) const {
    if (eng.pkgs_) for (size_t i = 0; i < eng.pkgs_->pkgs.size(); ++i) if (eng.pkgs_->pkgs[i].id == id) return int(i);
    return -1;
}
// The places within reach whose rules are read (places/sector_events.cpp runs them).
void PackagesSys::pkg_logic_list(std::vector<PkgLogic>& out) const {
    if (!eng.pkgs_) return;
    for (const uint32_t slot : eng.pkgs_->active) {
        const auto& P = eng.pkgs_->pkgs[slot];
        if (P.side == PackageStreamState::kSideIn && P.logic && P.serial == globe::chart_serial()) out.push_back({ &P.id, P.logic.get(), P.X, P.Xi });
    }
}

void PackagesSys::pkg_near_list(std::vector<PkgNear>& out) const {
    if (!eng.pkgs_) return;
    for (const uint32_t slot : eng.pkgs_->active) {
        const auto& P = eng.pkgs_->pkgs[slot];
        if (P.side == PackageStreamState::kSideIn && P.p && P.serial == globe::chart_serial()) out.push_back({ &P.id, P.p, P.X, P.Xi });
    }
}

// The light in the air at night (`air` lines) of the nearest place that has any: scene.air_light - for each its middle and radius, its colour and height.
void PackagesSys::pkg_air_light(glm::vec4 (&out)[2 * place_package::kAirLights]) const {
    for (glm::vec4& v : out) v = glm::vec4(0.0f);
    const float night = eng.env_ ? glm::clamp(eng.env_->night, 0.0f, 1.0f) : 0.0f;
    if (!eng.pkgs_ || night <= 0.0f) return;
    static const bool off = std::getenv("VIBE_NO_AIR_LIGHT") != nullptr;      // VIBE_NO_AIR_LIGHT=1: the air over a city at night as dark as everywhere (to compare, to measure)
    if (off) return;
    constexpr float kFrom = 3800.0f, kTo = 5300.0f;      // m: it comes up as somebody comes near, before the place's files are given back
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    float best = kTo;
    for (const uint32_t slot : eng.pkgs_->active) {
        const auto& P = eng.pkgs_->pkgs[slot];
        if (P.side != PackageStreamState::kSideIn || !P.p || P.p->air.empty() || P.serial != globe::chart_serial()) continue;
        const float d = glm::distance(eye, glm::vec3(P.X[3]));
        if (d >= best) continue;
        best = d;
        const float k = night * (1.0f - glm::smoothstep(kFrom, kTo, d));
        for (size_t i = 0; i < place_package::kAirLights; ++i) {
            const bool is = i < P.p->air.size();
            out[2 * i]     = is ? glm::vec4(glm::vec3(P.X * glm::vec4(P.p->air[i].at, 1.0f)), P.p->air[i].radius) : glm::vec4(0.0f);
            out[2 * i + 1] = is ? glm::vec4(P.p->air[i].colour * k, P.p->air[i].height) : glm::vec4(0.0f);
        }
    }
}

// THE HEATH A PLACE HAS OF ITS OWN (place.pkg `heath`): the nearest such place's, for the grass (plant_gpu.cpp) and the ground (heath_region.glsl). It goes
// by the manifest, so it is there long before anybody can make it out; when it changes, the ground's kept picture is drawn again under it, nowhere else.
void PackagesSys::pkg_heath() {
    if (!eng.pkgs_) return;
    PackageStreamState& S = *eng.pkgs_;
    constexpr double kFrom = 9000.0, kUntil = 10000.0;      // m from its middle
    const glm::dvec2 eye(eng.current_frame_view_.eye_pos.x, eng.current_frame_view_.eye_pos.z);
    uint32_t best = UINT32_MAX; double near_d = kFrom;
    if (globe::current().home && !heath::hook_off()) for (const uint32_t slot : S.active) {
        const auto& P = S.pkgs[slot];
        if (!P.p || P.p->heath.empty()) continue;
        const double d = glm::distance(eye, glm::dvec2(P.base.x, P.base.z)) - (slot == S.heath_slot ? kUntil - kFrom : 0.0);
        if (d < near_d) { near_d = d; best = slot; }
    }
    if (best == S.heath_slot) return;
    S.heath_slot = best;
    heath::PlaceRows& R = heath::place_rows();
    const auto redraw = [&](glm::vec4 d) { if (d.z > 0.0f && eng.rg_) eng.sys<TerrainDataSys>().regions_box_changed(d.x - d.z, d.y - d.z, d.x + d.z, d.y + d.z); };
    const glm::vec4 was = R[0];
    heath::place_set(R, best == UINT32_MAX ? std::vector<std::array<glm::vec4, 2>>{} : S.pkgs[best].p->heath, best == UINT32_MAX ? glm::vec2(0.0f) : glm::vec2(S.pkgs[best].base.x, S.pkgs[best].base.z));
    redraw(was); redraw(R[0]);
    log::infof("[packages] heath: %d stands of %s", int(R[0].w), best == UINT32_MAX ? "no place" : S.pkgs[best].id.c_str());
}

// The places that came while the game runs - from a host, by the villages' rule - and have people (the level's own packages' are home's: npc_world.cpp).
void PackagesSys::pkg_people_list(std::vector<PkgPeople>& out) const {
    if (!eng.pkgs_) return;
    for (const uint32_t slot : eng.pkgs_->active) {
        const auto& P = eng.pkgs_->pkgs[slot];
        if (!P.arrived || P.side != PackageStreamState::kSideIn || !P.p) continue;
        const std::vector<std::string> navs = P.p->files_of("nav");
        const bool cars = P.roads && std::any_of(P.roads->begin(), P.roads->end(), [](const sector_roads::Line& l) { return l.cars > 0; });
        if (navs.empty() && !cars) continue;
        const std::string town = P.p->city.empty() && navs.size() > 1 ? P.id : P.p->city;
        float r = 0.0f;
        if (cars) for (const sector_roads::Line& l : *P.roads) if (l.cars > 0) for (const glm::vec3& p : l.p) r = std::max(r, glm::length(glm::vec2(p.x, p.z)));
        for (const float x : { P.plot_box.x, P.plot_box.z }) for (const float z : { P.plot_box.y, P.plot_box.w }) r = std::max(r, glm::length(glm::vec2(x - P.base.x, z - P.base.z)));
        out.push_back({ P.id, town, navs.empty() ? std::string() : P.p->uri(navs[0]), glm::dvec3(P.base), r, cars ? P.roads : nullptr, P.logic ? P.logic->shared() : nullptr });
        // (several `nav` files: parts of it nobody walks between - a line's platforms. Each has people of its own)
        for (size_t i = 1; i < navs.size(); ++i) out.push_back({ P.id + "#" + std::to_string(i), town, P.p->uri(navs[i]), glm::dvec3(P.base), r, nullptr, nullptr });
    }
}

// ITS OWN GROUND (place.pkg `heights`): the tiles of it that are on the disk, for the stored ground (terrain/regions.cpp).
void PackagesSys::pkg_ground(uint32_t slot, bool here) {
    const PackageStreamState::Pkg& P = eng.pkgs_->pkgs[slot];
    if (!P.p || P.p->heights.empty()) return;
    region::Guest g;
    g.id = P.id; g.dir = P.root;
    g.G = globe::to_planet(globe::Chart{}, double(P.base.x), double(P.base.z));
    if (P.arrived) g.reach = double(sector_check::kGroundMost);      // (a sector's place speaks for the land round it, the level's own for all of it)
    g.green_m = P.p->green_m; g.green_y = P.p->green_y;
    if (here) for (const Package::Heights& h : P.p->heights) if (!h.fine || !P.remote || P.have == 2) g.tiles.push_back({ sector::Id{ h.tile }, h.file });
    eng.sys<TerrainDataSys>().ground_guest(std::move(g));
}

// What p_side_read made, handed to the engine (the frame thread): the package's colliders into the packages' own set,
// its roofs, pads, grass cuts, lawns, beds, planting and walks into the lists every package's go into, which bays have a
// car. `side`: a SideData. A package whose sidecars arrive after start-up asks for a replant when it has planting.
void PackagesSys::pkg_side_apply(uint32_t slot, void* side) {
    PackageStreamState& S = *eng.pkgs_;
    PackageStreamState::Pkg& P = S.pkgs[slot];
    SideData& D = *static_cast<SideData*>(side);
    if (!D.pk) { P.side = PackageStreamState::kSideFailed; return; }
    const Package& pk = *D.pk;
    P.p = D.pk;
    if (pk.id=="harbor" && pk.version>=2 && !eng.env_->yachts) {
        eng.env_->yachts=std::make_shared<gannet::Fleet>(P.base,gannet::Port::Shoreside);
        if (pk.version>=3) eng.env_->yachts->ship.emplace();
    }
    P.log = p_log(pk); P.no_detail = p_no_detail(pk);
    if (P.force >= int(pk.levels.size())) P.force = int(pk.levels.size()) - 1;
    const glm::vec3 b = P.base;
    P.boxes.clear();
    for (const place_package::Box& B : pk.boxes) P.boxes.push_back(glm::vec4(b.x + B.x0, b.z + B.z0, b.x + B.x1, b.z + B.z1));
    P.boxes[0] = P.plot_box;
    P.streams.clear();
    P.streams.resize(pk.streams.size());
    P.near_stream.assign(pk.designs.size(), { -1, -1 });
    for (size_t i = 0; i < pk.streams.size(); ++i) {
        const int kind = pk.streams[i].kind;
        P.streams[i].path = kind == place_package::Stream::kFile ? res::resolve(pk.uri(pk.streams[i].file)) : std::string("(the designs)");
        if (kind == place_package::Stream::kDesigns) P.plots_stream = int(i);
        if (kind == place_package::Stream::kDesignRooms) P.rooms_stream = int(i);
        if (kind == place_package::Stream::kDesignNear) P.near_stream[size_t(pk.streams[i].design)][pk.streams[i].props] = int(i);
    }
    P.have = D.have;
    for (size_t i = 0; i < P.streams.size() && i < D.here.size(); ++i) P.streams[i].here = D.here[i] != 0;      // (a remote's package: its stand-in is here, the rest comes when wanted)
    pkg_ground(slot, true);
    P.plot_force = p_plot_force(pk);
    P.col_ok = D.col_ok;
    P.lamps = std::move(D.lamps); P.lamp_power = std::move(D.lamp_power); P.room_power = std::move(D.room_power); P.room_lights = std::move(D.room_lights); P.room_light_plot = std::move(D.room_light_plot);
    if (D.logic) {
        P.logic = std::make_unique<sector_logic::Place>(D.logic);
        P.prop_boxes = std::move(D.prop_boxes);
        P.light_prop.clear();
        if (!D.prop_lights.empty()) { P.light_prop.assign(P.room_lights.size(), -1); for (const auto& [li, k] : D.prop_lights) P.light_prop[li] = k; }
        const auto& pr = P.logic->program().props;
        P.prop_shown.clear(); for (const auto& q : pr) P.prop_shown.push_back(!q.hidden);
        P.prop_solid.assign(pr.size(), 1); P.prop_pose.assign(pr.size(), glm::mat4(1.0f));
        eng.sys<SectorsSys>().logic_arrived(P.id, *P.logic);
    }
    P.room_spots = std::move(D.room_spots);
    P.room_cones = std::move(D.room_cones);
    for (const SideData::Zone& z : D.zones) P.zones.push_back({ z.set, z.lo, z.hi, z.show, false });
    // (a room lamp inside a `zone` box is lit only while that zone is drawn - tower3b, 2026-12-14: the tower's floor-33 lamps were
    //  in the lamp list from the whole plot, 110 m round, though the rooms they light are drawn within 60 - 90 m)
    P.room_light_zone.assign(P.room_lights.size(), -1);
    for (size_t li = 0; li < P.room_lights.size(); ++li)
        for (size_t z = 0; z < P.zones.size(); ++z)
            if (glm::all(glm::greaterThanEqual(glm::vec3(P.room_lights[li]), P.zones[z].lo - 0.5f)) && glm::all(glm::lessThanEqual(glm::vec3(P.room_lights[li]), P.zones[z].hi + 0.5f))) { P.room_light_zone[li] = int(z); break; }
    for (const SideData::Plot& q : D.plots) { PackageStreamState::PlotSt Q; Q.pl = q.pl; Q.lo = q.lo; Q.hi = q.hi; Q.rlo = q.rlo; Q.rhi = q.rhi; P.plots.push_back(Q); }
    // ITS ROOFS, PADS, GRASS CUTS, LAWNS, BEDS AND WALKS are kept here in its own terms and go into the engine's lists
    // through pkg_lists_sync - carried into the chart the engine is in (2026-12-10: a package far out has them too).
    P.roofs = D.roofs; P.pads = D.pads; P.cuts = D.cuts; P.mown = D.mown; P.beds = D.beds; P.decks = D.decks; P.roads = D.roads; P.road_floor = D.road_floor;
    S.side_in.push_back(slot);
    S.lists_dirty = true;
    // ITS PLANTING. Near home (within 12 km of it) it is home's vegetation, planted with
    // it (garden_world.cpp). FURTHER OUT it stands in the streamed woods' cells, which are pieces of the planet and are
    // drawn from every chart (veg_stream.cpp wv_plants_set) - home's planting is drawn in home's chart only.
    int plants = 0;
    P.far_garden = D.far_garden;
    if (P.far_garden) {
        plants = D.plants;
        if (!D.spots.empty()) eng.sys<PlantsSys>().wv_plants_set(pk.id, D.spots);
    } else {
        for (const std::string& g : D.garden) if (eng.sys<TownLifeSys>().garden_line(g.c_str(), b)) ++plants;     // (trees in islands, planters: garden_world.cpp)
    }
    if ((P.rocks = !D.rocks.empty())) eng.sys<RocksSys>().rocks_of(pk.id, D.rocks);
    if (!D.decks.empty()) cover::home().set(pk.id, D.decks);          // (in home coordinates: what home's chart asks; another chart's copy is pkg_lists_sync's)
    // A bay (the sidecar's `bay`, a design's `park` on each of its plots): has it a car, and which.
    const bool no_cars = !pk.parked.on || p_no_cars(pk);
    for (const SideData::Bay& bay : D.bays) {
        const int i = int(P.bays++) + pk.parked.seed;
        if (no_cars || !pkg_levels::bay_taken(i, bay.toward, pk.parked.take_far, pk.parked.take_near)) continue;
        if (place_bay_reserved(pk.id, b, bay.pos)) continue;      // (behaviour by the place's id: bays somebody else parks in)
        const pkg_levels::BayCar bc = pkg_levels::bay_car(i, resi_car_kinds(), int(std::size(kPaints)));
        PackageStreamState::Car c{};
        c.pos = bay.pos; c.yaw = bay.yaw + (bc.backed ? 3.14159265f : 0.0f);
        c.kind = bc.kind; c.paint_i = bc.paint; c.paint = kPaints[bc.paint];
        const glm::vec3 f(std::sin(c.yaw), 0.0f, -std::cos(c.yaw));
        const glm::vec3 half = glm::abs(f) * resi_car_half_length(c.kind) + glm::abs(glm::vec3(f.z, 0.0f, -f.x)) * 0.92f;
        c.lo = c.pos - half; c.hi = c.pos + half + glm::vec3(0.0f, 1.5f, 0.0f);
        D.cols.push_back({ c.lo + glm::vec3(0.0f, 0.15f, 0.0f), c.hi });
        P.cars.push_back(c);
    }
    P.car_key = S.next_car_key; S.next_car_key += uint32_t(P.cars.size());
    // THE COLLIDERS: the packages' own set (pkg_colliders) - not the level's list, whose tail is the vegetation's and is
    // written again at every replant: a set of its own can take a package's boxes whenever its sidecar comes.
    P.col0 = S.cols.size();
    for (size_t h = 0; h < S.holes.size(); ++h) if (S.holes[h].second >= D.cols.size() && !D.cols.empty()) {
        P.col0 = S.holes[h].first;
        S.holes[h].first += D.cols.size(); S.holes[h].second -= D.cols.size();
        if (!S.holes[h].second) S.holes.erase(S.holes.begin() + ptrdiff_t(h));
        break;
    }
    for (const uint32_t k : D.see) S.cols_see.push_back(uint32_t(P.col0) + k);
    P.cols = std::move(D.cols);
    P.poles = std::move(D.poles);
    P.pole_down.assign(P.poles.size(), 0); P.lamp_off.assign(P.lamps.size(), 0);
    for (size_t k = 0; k < P.poles.size(); ++k) {
        const auto& q = P.poles[k];
        if (q.plot >= 0) P.plots[size_t(q.plot)].pole = int(k);
        roadside::pole_set(place_poles::id(P.id, k), P.base + q.foot, q.light, q.half, q.height);
    }
    if (P.col0 == S.cols.size()) {
        S.cols.insert(S.cols.end(), P.cols.begin(), P.cols.end());
        S.cols_owner.insert(S.cols_owner.end(), P.cols.size(), slot);
    } else for (size_t k = 0; k < P.cols.size(); ++k) { S.cols[P.col0 + k] = P.cols[k]; S.cols_owner[P.col0 + k] = slot; }
    for (const auto& [ci, prop] : P.prop_boxes) if (!P.prop_shown[size_t(prop)]) { S.cols[P.col0 + ci].min = S.cols[P.col0 + ci].max = glm::vec3(0.0f, -9000.0f, 0.0f); P.prop_solid[size_t(prop)] = 0; }
    ++S.cols_gen;
    if (P.arrived) {      // (a package that arrived while the game runs: the doors of its designs, hung now - places/doors.cpp)
        bool doors = !pk.file_of("doors").empty();
        for (const place_package::Plot& q : pk.plots) doors = doors || !pk.designs[size_t(q.design)].doors.empty();
        if (doors) eng.sys<DoorsSys>().wdoor_package_arrived(pk.id);
    }
    P.side = PackageStreamState::kSideIn;
    if (!P.plots.empty()) log::infof("[packages] %s: %zu plots of %zu designs, each with its design's sidecar", pk.id.c_str(), P.plots.size(), pk.designs.size());
    log::infof("[packages] %s at (%.0f, %.1f, %.0f), streamed in %zu levels from %zu files%s: %zu colliders, %zu lamps outside, %zu inside, %zu roofs, %zu pads, %d garden lines, %zu walks, %zu no-grass boxes, %zu bays with %zu parked cars",
               pk.id.c_str(), double(b.x), double(b.y), double(b.z), pk.levels.size(), pk.streams.size(), S.started ? " (its sidecar read when it came within reach)" : "", D.boxes, P.lamps.size(), P.room_lights.size(), D.roofs.size(), D.pads.size(), plants, D.decks.size(), D.cuts.size(), P.bays, P.cars.size());
    if (pk.implicit) log::infof("[packages] %s: no far stand-in - beyond %.0f m it is not drawn (vibe_placepack %s writes one)", pk.id.c_str(), double(place_package::kModelFree), pk.root.c_str());
}

// THE SIDECARS' LISTS IN THE CHART THE ENGINE IS IN (2026-12-10, "a far package carries the rest of its sidecar").
// The engine's lists of roofs (shelters_), paved pads (drive_pads_), grass cuts and lawns (home_grass_cuts_ / _mown_),
// beds (player/sleep.cpp) and walks (engine/ground_cover.h) are asked in the coordinates of the chart the engine is in.
// They were home coordinates only: a package 100 km out had none of them, and home's own entries stood - as numbers -
// in every other chart too. Now, whenever the chart changes or a sidecar comes:
//   * this loader's block is taken out of each list and written again - every package whose sidecar is in, each box
//     carried by its package's frame (PackageStreamState::frame: engine/place_frame.h). In home's chart that is the
//     numbers as the sidecar has them (as before); in another chart only the packages within kCarry of the eye;
//   * home's own entries (what code laid: the launch pad, the airfield's aprons) are set aside while the engine is in
//     another chart and put back in home's.
// A turned box is carried as the box round it (a chart's axes are turned against home's by under a degree a hundred
// kilometres out); a sloping pad keeps its slope along x. pkg_lists_gen() counts the changes: what is made FROM the
// lists (the physics' ramp triangles, the car's ground patch, the soil's paving) asks it.
// A STORY SCENE'S `clear` LINES (game/story_seq.h; engine/scene_clear.h), from the scene's start to its end (story.cpp;
// an empty list: none). The parked cars the loader put on a named package's bays, or that stand in a box, are not
// drawn and not in the vehicles' space (pkg_stream_poll sees to both at its next turn); the NPC world is handed the
// boxes and hides its people and cars in them (npc::World::set_scene_clear). A package's box for the NPC world is its
// plot: the manifest's `box plot` or the level's outline of the place.
void PackagesSys::scene_clear_set(const std::vector<game::story::Clear>& clears) {
    std::vector<scene_clear::Box> boxes;
    std::vector<npc::World::SceneClear> for_npc;
    for (const auto& c : clears) {
        scene_clear::Box b;
        b.package = c.package; b.cars = c.cars; b.people = c.people;
        bool has_box = true;
        if (c.package.empty()) { b.lo = c.c - c.h; b.hi = c.c + c.h; }
        else {
            const places::Place* pl = places::home().find(c.package);
            const place_package::Record* rec = place_package::record(c.package);
            if (!rec) log::warnf("[story] clear package %s: no such place package - its line clears nothing", c.package.c_str());
            if (pl && pl->has_at && rec && rec->has_box) scene_clear::plot_box(b, glm::vec4(pl->at.x + rec->box.x, pl->at.z + rec->box.y, pl->at.x + rec->box.z, pl->at.z + rec->box.w), pl->at.y);
            else if (pl && pl->shape == places::Shape::Rect) scene_clear::plot_box(b, pl->a, pl->has_at ? pl->at.y : 0.0f);
            else if (pl && pl->shape == places::Shape::Disc) scene_clear::plot_box(b, glm::vec4(pl->a.x - pl->a.z, pl->a.y - pl->a.z, pl->a.x + pl->a.z, pl->a.y + pl->a.z), pl->has_at ? pl->at.y : 0.0f);
            else has_box = false;      // (no outline the level knows: its parked cars by its id, nobody of the NPC world)
        }
        boxes.push_back(b);
        if (has_box) for_npc.push_back({ b.lo, b.hi, b.cars, b.people });
    }
    if (eng.pkgs_) { eng.pkgs_->clear = std::move(boxes); ++eng.pkgs_->clear_gen; }
    if (eng.npc_) eng.npc_->set_scene_clear(for_npc);
    if (!clears.empty()) log::infof("[story] the scene clears %zu places of parked cars and the NPC world's people (%zu boxes to the NPC world)", clears.size(), for_npc.size());
}

void PackagesSys::pkg_lists_sync() {

    if (!eng.pkgs_) return;
    CPU_SCOPE("+pkg-lists");
    PackageStreamState& S = *eng.pkgs_;
    constexpr double kCarry = 24000.0;      // (beyond a near chart's reach: globe::kFarReach)
    const globe::Chart& C = globe::current();
    const bool home = C.home;
    const uint32_t serial = globe::chart_serial();
    S.lists_serial = serial; S.lists_dirty = false;
    auto cut = [](auto& v, size_t at, size_t n) { if (n && at + n <= v.size()) v.erase(v.begin() + ptrdiff_t(at), v.begin() + ptrdiff_t(at + n)); };
    cut(eng.shelters_, S.blk_at[0], S.blk_n[0]); cut(eng.drive_pads_, S.blk_at[1], S.blk_n[1]);
    cut(eng.home_grass_cuts_, S.blk_at[2], S.blk_n[2]); cut(eng.home_grass_mown_, S.blk_at[3], S.blk_n[3]);
    auto aside = [](auto& list, auto& keep) { keep.insert(keep.end(), list.begin(), list.end()); list.clear(); };
    auto back = [](auto& list, auto& keep) { list.insert(list.begin(), keep.begin(), keep.end()); keep.clear(); };
    if (!home) { aside(eng.shelters_, S.keep_roofs); aside(eng.drive_pads_, S.keep_pads); aside(eng.home_grass_cuts_, S.keep_cuts); aside(eng.home_grass_mown_, S.keep_mown); S.away = true; }
    else if (S.away) { back(eng.shelters_, S.keep_roofs); back(eng.drive_pads_, S.keep_pads); back(eng.home_grass_cuts_, S.keep_cuts); back(eng.home_grass_mown_, S.keep_mown); S.away = false; }
    S.blk_at[0] = eng.shelters_.size(); S.blk_at[1] = eng.drive_pads_.size(); S.blk_at[2] = eng.home_grass_cuts_.size(); S.blk_at[3] = eng.home_grass_mown_.size();
    const glm::vec3 eye = eng.player_.eye_position();
    const glm::dvec2 eh = home ? glm::dvec2(eye.x, eye.z) : globe::to_chart(globe::Chart{}, globe::to_planet(C, double(eye.x), double(eye.z)));
    const bool beds_free = eng.sys<RestSys>().sleep_beds_clear();      // (false: somebody lies in one - they stay as they are)
    if (S.far_decks) { cover::carried().clear(); S.far_decks = false; }
    sector_roads::Field& road_floor = sector_road_floor();
    road_floor.clear(); S.road_surface.clear(); S.road_cars.clear(); S.road_pieces.clear();
    auto tubes = std::make_shared<sector_roads::Tubes>();
    auto dug = std::make_shared<cut_roads::Near>();
    for (const uint32_t slot : S.side_in) {
        PackageStreamState::Pkg& P = S.pkgs[slot];
        if (!home) {
            if (glm::distance(glm::dvec2(P.base.x, P.base.z), eh) > kCarry) continue;
            if (P.serial != serial) PackageStreamState::frame(P);
        }
        // (a rectangle on the ground of the package, in the chart: itself at home, else the box round its four corners)
        auto rect = [&](float x0, float z0, float x1, float z1) {
            return home ? glm::vec4(x0, z0, x1, z1) : place_frame::rect_to_chart(P.X, P.base, glm::vec4(x0, z0, x1, z1)); };
        for (const SideData::Roof& r : P.roofs) { const glm::vec4 b = rect(r.lo.x, r.lo.y, r.hi.x, r.hi.y); eng.shelters_.push_back({ glm::vec2(b.x, b.y), glm::vec2(b.z, b.w), r.top, r.clear }); }
        for (const SideData::Pad& p : P.pads) { const glm::vec4 b = rect(p.x0, p.z0, p.x1, p.z1); eng.drive_pads_.push_back({ b.x, b.y, b.z, b.w, p.h0, p.h1 }); }
        for (const glm::vec4& c : P.cuts) eng.home_grass_cuts_.push_back(rect(c.x, c.y, c.z, c.w));
        for (const auto& lawn : P.mown) {
            const auto& c = lawn.bounds;
            eng.home_grass_mown_.push_back({rect(c.x, c.y, c.z, c.w), lawn.planted});
        }
        if (beds_free) for (const SideData::Bed& e : P.beds) { if (home) eng.sys<RestSys>().sleep_bed_add(e.a, e.b, e.w); else eng.sys<RestSys>().sleep_bed_add(P.to_chart(e.a), P.to_chart(e.b), e.w); }
        // (its walks: home's registry has them in home coordinates - pkg_side_apply; another chart asks cover::carried())
        if (!home && !P.decks.empty()) {
            std::vector<cover::Strip> st = P.decks;
            for (cover::Strip& s : st) {
                const glm::vec3 a = P.to_chart(glm::vec3(s.a.x, P.base.y, s.a.y)), b2 = P.to_chart(glm::vec3(s.b.x, P.base.y, s.b.y));
                s.a = glm::vec2(a.x, a.z); s.b = glm::vec2(b2.x, b2.z);
            }
            cover::carried().set(P.id, st);
            S.far_decks = true;
        }
        // (a hosted place's roads: the floor of feet and wheels, and the physics')
        if (P.roads) {
            CPU_SCOPE("+pl-roads");
            if (P.serial != serial) PackageStreamState::frame(P);
            const auto to = [&](glm::vec3 p) { return glm::vec3(P.X * glm::vec4(p, 1.0f)); };
            bool cars = false; float reach_m = 0.0f;
            for (const sector_roads::Line& l : *P.roads) {
                road_floor.add(l, 8.0f, to);
                // (its tunnels: engine/sector_tunnel.h)
                for (const sector_roads::Line& b : sector_roads::bored_parts(l)) tubes->f.add(b, 6.0f, to);
                for (sector_roads::Mouth m : sector_roads::mouths(l)) { m.in = glm::normalize(glm::vec2(glm::mat3(P.X)[0].x * m.in.x + glm::mat3(P.X)[2].x * m.in.y, glm::mat3(P.X)[0].z * m.in.x + glm::mat3(P.X)[2].z * m.in.y)); m.at = to(m.at); tubes->mouths.push_back(m); }
                // (what the cars between places drive: places/through_traffic.cpp. A piece of a road between places has a neighbour beyond its end)
                const bool link = l.before || l.after;
                if (link) cut_roads::add(*dug, l, P.id, to);      // (the rock beside it, where it was dug into a hill: nature/rock_cliffs.cpp)
                if (!l.loop && !l.dirt && l.p.size() > 3) {
                    npc::RoadPiece q; q.turns = l.turn; q.link = link; q.p.reserve(l.p.size());
                    for (const glm::vec3& p : l.p) q.p.push_back(to(p));
                    S.road_pieces.push_back(std::move(q));
                }
                cars = cars || l.cars > 0 || link;
                if (l.cars > 0 || link) for (const glm::vec3& p : l.p) reach_m = std::max(reach_m, glm::length(glm::vec2(p.x, p.z)));
            }
            if (P.road_floor) S.road_surface.push_back({ P.road_floor, P.X });
            if (cars && P.arrived) S.road_cars.push_back(glm::dvec3(P.base.x, P.base.z, reach_m));
        }
    }
    sector_roads::near_tubes().set(std::move(tubes));
    rockf::cliff_roads(std::move(dug));
    S.blk_n[0] = eng.shelters_.size() - S.blk_at[0]; S.blk_n[1] = eng.drive_pads_.size() - S.blk_at[1];
    S.blk_n[2] = eng.home_grass_cuts_.size() - S.blk_at[2]; S.blk_n[3] = eng.home_grass_mown_.size() - S.blk_at[3];
    ++S.lists_gen;
    // The grass round the eye is baked again when the cuts and lawns NEAR IT are not what they were (2026-12-27: it was thrown away
    // at every place that came or went anywhere, and until its new bake landed there was none); the old one stands meanwhile.
    uint64_t near_sum = 1469598103934665603ull;
    const auto sum = [&](const glm::vec4& c) {
        if (c.z < eye.x - 700.0f || c.x > eye.x + 700.0f || c.w < eye.z - 700.0f || c.y > eye.z + 700.0f) return;
        near_sum = (near_sum ^ res::fnv1a64(&c, sizeof(c))) * 1099511628211ull;
    };
    for (const glm::vec4& c : eng.home_grass_cuts_) sum(c);
    for (const auto& m : eng.home_grass_mown_) { sum(m.bounds); if (m.planted) near_sum ^= 0x5bd1e995u; }
    if (S.started && near_sum != S.lists_near) eng.sys<PlantsSys>().wv_nf_refresh();
    S.lists_near = near_sum;
}
std::vector<RoadSurface> PackagesSys::pkg_road_surfaces() const { return eng.pkgs_ ? eng.pkgs_->road_surface : std::vector<RoadSurface>{}; }
bool PackagesSys::pkg_traffic_by(double x, double z, double m) const {
    if (eng.pkgs_) for (const glm::dvec3& r : eng.pkgs_->road_cars) if (std::hypot(x - r.x, z - r.y) < r.z + m) return true;
    return false;
}
const std::vector<npc::RoadPiece>& PackagesSys::pkg_road_pieces() const { static const std::vector<npc::RoadPiece> none; return eng.pkgs_ ? eng.pkgs_->road_pieces : none; }
uint64_t PackagesSys::pkg_lists_gen() const { return eng.pkgs_ ? eng.pkgs_->lists_gen : 0u; }
// A package's frame for what is kept in its model's terms elsewhere (its lit windows: render/lights.cpp; its glass):
// model -> chart. False: it is not within reach now.
bool PackagesSys::pkg_frame(int slot, glm::mat4& X) const {
    if (!eng.pkgs_ || slot < 0 || size_t(slot) >= eng.pkgs_->pkgs.size()) return false;
    const auto& P = eng.pkgs_->pkgs[size_t(slot)];
    if (P.serial != globe::chart_serial() || !std::binary_search(eng.pkgs_->active.begin(), eng.pkgs_->active.end(), uint32_t(slot))) return false;
    X = P.X;
    return true;
}

bool PackagesSys::pkg_models_in(int slot) const {
    glm::mat4 X;
    if (!pkg_frame(slot, X)) return false;
    const auto& P = eng.pkgs_->pkgs[size_t(slot)];
    return std::any_of(P.streams.begin(), P.streams.end(), [](const auto& s) { return s.stage == PackageStreamState::Stage::In; });
}

float PackagesSys::pkg_models_to(int slot, float usual) const {
    if (!pkg_models_in(slot)) return 0.0f;
    const auto& P = eng.pkgs_->pkgs[size_t(slot)];
    // (a city's towers are drawn as long as they are in: its picture from far away lay through them from 3.6 km to 6.2, 2026-12-29)
    if (!P.p || !P.p->plot_rules.on || P.p->plot_rules.free_m <= usual) return usual;
    return P.drawn >= 0 ? P.p->plot_rules.free_m : 0.0f;
}

void PackagesSys::pkg_stream_init() {
    if (eng.pkgs_) return;
    eng.pkgs_ = new PackageStreamState();
    gallery_targets::session() = {};
    PackageStreamState& S = *eng.pkgs_;
    // A SLOT A PACKAGE, FROM ITS RECORD (no manifest, no sidecar: with a packed index no folder is opened here) ...
    const auto t_slots = std::chrono::steady_clock::now();
    const std::vector<place_package::Record>& recs = place_package::records();
    S.pkgs.reserve(recs.size() + size_t(std::max(place_index::bench_count(), 0)));
    for (const place_package::Record& r : recs) pkg_slot_add(&r);
    // ... AND THE SIDECARS OF THE ONES WITHIN REACH OF WHERE THE GAME BEGINS, now: they are solid before the first frame
    // (COLLISION BEFORE THE PICTURE) and their planting is there for the first planting. Every other package's sidecar
    // is read on a worker when the eye first comes within its reach (pkg_stream_poll).
    {
        const glm::vec3 eye = eng.player_.eye_position();
        std::vector<uint32_t> hits;
        S.index.within(globe::current(), double(eye.x), double(eye.z), hits);
        std::vector<uint32_t> first;
        for (const uint32_t k : hits) first.push_back(uint32_t(S.index.at(k).ref));
        for (size_t i = 0; i < S.pkgs.size(); ++i) if (S.pkgs[i].force >= 0 && std::find(first.begin(), first.end(), uint32_t(i)) == first.end()) first.push_back(uint32_t(i));
        std::sort(first.begin(), first.end());
        for (const uint32_t k : first) {
            if (S.pkgs[k].remote) continue;      // (a remote's: looked at - and fetched if it is not here - on a worker when wanted; the frame thread asks nothing of its folder)
            SideData D = p_side_read(S.pkgs[k].id, S.pkgs[k].base); pkg_side_apply(k, &D);
        }
        log::infof("[packages] %zu slots from their records, the sidecars of the %zu within reach of (%.0f, %.0f) read: %.1f ms", S.pkgs.size(), first.size(), double(eye.x), double(eye.z),
                   std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_slots).count());
    }
    pkg_lists_sync();          // (their roofs, pads, grass cuts, beds into the engine's lists)
    S.started = true;
    // VIBE_BENCH_PLACES=<n>[,<km>]: n made-up packages scattered over a square of that many km (60) round home - each
    // a record in the index and a slot here with one file that is not there; world_places.cpp gives each a ground
    // shape. What the places cost with a level of thousands: start-up and a frame (the log's [packages] cost line).
    const auto t_bench = std::chrono::steady_clock::now();
    if (const int n = place_index::bench_count(); n > 0) {
        Package& G = S.ghost;
        G.format = 2; G.id = "bench";
        G.streams.push_back({ "far", "none.mesh", 2500.0f, 3000.0f, 0, -1 });
        place_package::Level L; L.name = "far"; L.draw.push_back({ 0, "*" });
        G.levels.push_back(L);
        S.pkgs.reserve(S.pkgs.size() + size_t(n));
        for (int i = 0; i < n; ++i) {
            const glm::vec2 c = place_index::bench_spot(i);
            PackageStreamState::Pkg P;
            P.p = &G; P.id = "bench"; P.side = PackageStreamState::kSideIn; P.base = glm::vec3(c.x, 0.0f, c.y);
            P.boxes.push_back(glm::vec4(c.x - 30.0f, c.y - 30.0f, c.x + 30.0f, c.y + 30.0f));
            P.streams.resize(1);
            P.streams[0].warned = true;                 // (nothing to read: it is polled, and that is all)
            S.index.add({ "bench", P.boxes[0], 3000.0f, int(S.pkgs.size()) });
            S.pkgs.push_back(std::move(P));
        }
    }
    S.cost_log = place_index::bench_count() > 0 || std::getenv("VIBE_LOG_PLACE_COST") != nullptr;      // VIBE_LOG_PLACE_COST=1: every 600 frames what the streamed place packages cost the frame thread (microseconds a frame), how many are within reach, how many the level holds
    log::infof("[packages] the index: %zu packages in %zu sectors of level %d, at most %zu listed in one (made in %.1f ms%s)", S.index.size(), S.index.cells(), place_index::kLevel, S.index.largest_cell(),
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_bench).count(), place_index::bench_count() > 0 ? ", the made-up ones of VIBE_BENCH_PLACES" : "");
}

void PackagesSys::pkg_stream_poll() {
    if (!eng.pkgs_) return;
    PackageStreamState& S = *eng.pkgs_;
    sector_roads::near_tubes().who(eng.jeep_ && eng.jeep_->driving ? eng.jeep_->st.body[3].y + 0.5f : eng.player_.position.y);      // (in a tunnel the ground is its road, over it the mountain)
    sector_roads::bridge_who().store(eng.jeep_ && eng.jeep_->driving ? eng.jeep_->st.body[3].y + 0.5f : eng.player_.position.y, std::memory_order_relaxed);
    for (auto it = S.retired.begin(); it != S.retired.end();) {
        if (--it->first > 0) { ++it; continue; }
        destroy_mesh_parts(it->second);
        it = S.retired.erase(it);
    }
    if (!eng.scene_desc_set_) return;
    {   // (the test of give-back and re-read: jumps as the travel menu makes them)
        static const char* trips = std::getenv("VIBE_TEST_TRAVEL");      // VIBE_TEST_TRAVEL=<frame>:<spot>[,<frame>:<spot>..]: at each frame the player travels to that travel spot (its number in levels/city/world/home.travel, from 0) as the menu does - what streams by distance is given back and read again
        for (const char* c = trips; c && *c;) {
            int f = 0, sp = 0;
            if (std::sscanf(c, "%d:%d", &f, &sp) == 2 && uint64_t(f) == eng.frame_number_) { const bool ok = eng.sys<HudSys>().menu_travel_to(sp); log::infof("[test] frame %d: travel to spot %d%s", f, sp, ok ? "" : " REFUSED"); }
            c = std::strchr(c, ','); if (c) ++c;
        }
    }
    {   // (the test of a package that arrives while the game runs)
        static const char* arrive = std::getenv("VIBE_TEST_PLACE_ARRIVE");      // VIBE_TEST_PLACE_ARRIVE=<frame>:<folder>: at that frame the place package in that folder arrives as a server's would - its ground into the level's registry, the bake, woods and grass of its box told, its slot and its index record made
        int f = 0; char folder[400] = {};
        if (arrive && std::sscanf(arrive, "%d:%399[^\n]", &f, folder) == 2 && uint64_t(f) == eng.frame_number_) pkg_stream_arrive(folder);
    }
    pkg_arrive_poll();
    // the physics' static cells of the packages' boxes: made again when the set changed (a sidecar came)
    // (and when the chart changed: they are the chart's copy then - pkg_colliders)
    if (S.phys_gen != pkg_colliders_gen() && eng.physics_) {
        CPU_SCOPE("+pkg-phys");
        const std::vector<collision::AABB>& cl = pkg_colliders();
        std::vector<PhysicsWorld::StaticBox> wb;
        wb.reserve(cl.size());
        for (size_t i = 0; i < cl.size(); ++i) {
            if (i < S.cols_glass.size() && S.cols_glass[i]) continue;      // (a glass sheet: bolts fly through - render/glass.cpp)
            const collision::AABB& a = cl[i];
            if (a.max.y < -8000.0f) continue;      // (a place that left, a prop that moves: nothing there)
            wb.push_back({ (a.min + a.max) * 0.5f, (a.max - a.min) * 0.5f });
        }
        eng.physics_->static_set_group(PhysicsWorld::kStaticPlaces, wb.data(), wb.size());
        S.phys_gen = pkg_colliders_gen();
    }
    const auto t_poll = std::chrono::steady_clock::now();
    const uint32_t serial = globe::chart_serial();
    const glm::vec3 eye = eng.player_.eye_position();
    const float half_h = 0.5f * float(eng.render_extent_.height), px_m = half_h * std::max(std::abs(eng.current_frame_view_.proj[1][1]), 0.1f);      // (what the levels are picked by: part_lod.h)
    const float night = glm::clamp(eng.env_->night >= 0.0f ? eng.env_->night : 1.0f - glm::smoothstep(4.0f, 16.0f, eng.rt_.sun_pitch_deg), 0.0f, 1.0f);
    auto now_s = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    using Stage = PackageStreamState::Stage;
    // THE ACTIVE SET: asked of the index when the eye has moved (or the chart changed). The slots that left it are
    // polled once more as "out of reach", so that whatever they still hold is given back (a jump by the travel menu).
    // IN ANY CHART (2026-12-10): the index is by sector, and each package is carried into the chart by its own frame
    // (PackageStreamState::frame) - a place 150 km out is drawn there as at home.
    // (and round a scene's next shot, before the cut to it: engine/stream_director.h Second)
    const director::Second& second = director::the().second;
    static glm::vec4 second_was(0.0f);
    if (serial != S.asked_serial || second_was != second.key() || glm::distance(glm::vec2(eye.x, eye.z), glm::vec2(S.asked_at.x, S.asked_at.z)) > place_index::kStride) {
        second_was = second.key();
        S.asked_serial = serial; S.asked_at = eye;
        std::vector<uint32_t> old;
        old.swap(S.active);
        std::vector<uint32_t> hits;
        S.index.within(globe::current(), double(eye.x), double(eye.z), hits);
        if (second.on) {
            std::vector<uint32_t> more;
            S.index.within(globe::current(), double(second.at.x), double(second.at.z), more);
            for (const uint32_t k : more) if (std::find(hits.begin(), hits.end(), k) == hits.end()) hits.push_back(k);
        }
        for (const uint32_t k : hits) S.active.push_back(uint32_t(S.index.at(k).ref));
        // (forced levels are active wherever the eye is: VIBE_PLACE_LOD)
        for (size_t i = 0; i < S.pkgs.size() && i < 64; ++i) if (S.pkgs[i].force >= 0 && std::find(S.active.begin(), S.active.end(), uint32_t(i)) == S.active.end()) S.active.push_back(uint32_t(i));
        std::sort(S.active.begin(), S.active.end());
        // (what left, and what was still leaving and has not come back)
        old.insert(old.end(), S.was_active.begin(), S.was_active.end());
        std::sort(old.begin(), old.end());
        old.erase(std::unique(old.begin(), old.end()), old.end());
        S.was_active.clear();
        std::set_difference(old.begin(), old.end(), S.active.begin(), S.active.end(), std::back_inserter(S.was_active));
        // THE FIRST SET, AT THE PLAYER'S OWN PLACE (start-up read the sidecars within reach of the level's origin: the
        // saved position is not known that early): what is within reach now and not in yet is read here, at once -
        // solid before the first picture. Every later one comes on a worker.
        if (!S.first_set) {
            S.first_set = true;
            size_t n = 0;
            for (const uint32_t k : S.active)
                if (S.pkgs[k].side == PackageStreamState::kSideOut && !S.pkgs[k].remote) { SideData D = p_side_read(S.pkgs[k].id, S.pkgs[k].base); pkg_side_apply(k, &D); ++n; }
            if (n) log::infof("[packages] %zu more sidecars read at the player's place (%.0f, %.0f), before the first picture", n, double(eye.x), double(eye.z));
        }
    }
    // (a slot that left stays on the list until all it held is given back - a file may still be on its worker)
    S.was_active.erase(std::remove_if(S.was_active.begin(), S.was_active.end(), [&](uint32_t k) {
        const auto& P = S.pkgs[k];
        if (P.drawn >= 0 || P.cars_in_space || P.side == PackageStreamState::kSideReading || P.rest_job.valid()) return false;
        for (const auto& T : P.streams) if (T.stage != Stage::Out) return false;
        return true; }), S.was_active.end());
    const size_t n_active = S.active.size();
    // One upload budget for the entire frame. Start at the first package
    // deferred last frame. Do not rotate the sorted visibility list itself.
    const size_t first = n_active ? S.upload_start % n_active : 0;
    director::Director& dir = director::the();
    const double turn_ms = dir.turns.turn(director::kPackages, dir.turns.unseen ? 14.0 : dir.turns.hurry ? 4.0 : 2.0);
    double upload_ms=turn_ms;
    float nearest_work=1e9f;                                 // (the nearest file that waits for its uploads)
    std::vector<std::pair<float, uint32_t>> want_fetch;      // (remote packages within reach whose folder is not here: by distance)
    for (size_t ai = 0; ai < n_active + S.was_active.size(); ++ai) {
        const bool home = ai < n_active;      // (a slot that left the set: as far as can be)
        const size_t index = home ? (first+ai)%n_active : 0;
        const uint32_t slot = home ? S.active[index] : S.was_active[ai - n_active];
        PackageStreamState::Pkg& P = S.pkgs[slot];
        const bool reframed=P.serial!=serial;
        if (reframed) PackageStreamState::frame(P);       // (the chart changed: placed again)
        const glm::vec3 pe = P.to_home(eye);                        // (the eye in the package's own terms: home coordinates near it)
        const glm::vec3 p_lead = P.to_home(eye + dir.lead) - pe;    // (and the way of the next seconds)
        if (P.side != PackageStreamState::kSideIn) {
            // ITS SIDECAR FIRST: asked for when the package is first within reach, applied when the worker is done
            // (a package of a remote whose folder is not complete here: FETCHED first - two at a time, the nearest first, below)
            if (P.side == PackageStreamState::kSideOut && ai < n_active && P.remote) {
                const glm::vec4 b = P.plot_box;
                if (P.retry.due(now_s())) want_fetch.push_back({ pkg_levels::rect_distance(pe.x, pe.z, b.x, b.y, b.z, b.w), slot });      // (a failed fetch: again when its back-off is over)
            } else if (P.side == PackageStreamState::kSideOut && ai < n_active) {
                P.side_job = std::async(std::launch::async, [id = P.id, base = P.base]() { jobs::Background bg; return p_side_read(id, base); });
                P.side = PackageStreamState::kSideReading;
            } else if (P.side == PackageStreamState::kSideReading && P.side_job.valid() && P.side_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                if (P.fetching) { P.fetching = false; --S.fetching; }
                SideData D = P.side_job.get();
                if (D.fetch_failed) {      // (not fetched: out again, and tried again after a wait that grows - place_fetch::Retry)
                    P.side = PackageStreamState::kSideOut;
                    P.retry.failed(now_s(), place_fetch::permanent(D.fetch_why));
                    log::warnf("[fetch] %s: try %d failed - again in %.0f s", P.id.c_str(), P.retry.tries, P.retry.next_s - now_s());
                    continue;
                }
                P.retry.ok();
                CPU_SCOPE("+pkg-side");
                pkg_side_apply(slot, &D);
            }
            continue;
        }
        const Package& pk = *P.p;
        // (one box of a prop put, or taken away: in the set, in its copy for the chart and in the physics' cell - none of what the
        //  whole set's number `cols_gen` makes everybody do over: the navmesh, the guards' grid, every cell of the world)
        const auto prop_box_set = [&](PackageStreamState& S, PackageStreamState::Pkg& P, size_t i, const collision::AABB& nb) {
            const bool current = S.phys_gen == pkg_colliders_gen();      // (else all of it is handed over at the next poll anyway)
            const bool home = globe::current().home;
            const collision::AABB was = home ? S.cols[i] : i < S.cols_chart.size() ? S.cols_chart[i] : S.cols[i];
            S.cols[i] = nb;
            collision::AABB now = nb;
            const auto there = [](const collision::AABB& b) { return b.max.y > -8000.0f; };
            if (!home) {
                if (there(nb)) { CastleMeshGpu g; PackageStreamState::place_part(g, P.X, P.X, nb.min - P.base, nb.max - P.base); now.min = g.bmin; now.max = g.bmax; }
                if (i < S.cols_chart.size() && S.chart_gen == pkg_colliders_gen()) { S.cols_chart[i].min = now.min; S.cols_chart[i].max = now.max; }
            }
            ++S.prop_gen;
            if (!current || !eng.physics_) return;
            const auto sb = [](const collision::AABB& b) { return PhysicsWorld::StaticBox{ (b.min + b.max) * 0.5f, (b.max - b.min) * 0.5f }; };
            const PhysicsWorld::StaticBox a = sb(was), b = sb(now);
            eng.physics_->static_edit_box(PhysicsWorld::kStaticPlaces, there(was) ? &a : nullptr, there(now) ? &b : nullptr);
        };
        bool props_changed = false;
        if (P.logic && !P.prop_pose.empty()) {
            const double t = eng.sys<SectorsSys>().logic_time();
            for (size_t k = 0; k < P.prop_pose.size(); ++k) {
                const sector_logic::Motion& m = P.logic->motions()[k];
                P.prop_pose[k] = m.pose(P.logic->program().props[k], t);
                if (bool(P.prop_shown[k]) != m.shown) { P.prop_shown[k] = m.shown; props_changed = true; }
                // (its boxes: gone while it moves, and put where it came to rest - the solid world is made again twice a move, not every frame)
                const char solid = m.shown && !m.moving(t) && !P.logic->program().props[k].goes(t);
                if (solid == P.prop_solid[k]) continue;
                P.prop_solid[k] = solid;
                for (const auto& [ci, prop] : P.prop_boxes) if (prop == int(k)) {
                    collision::AABB& box = S.cols[P.col0 + ci];
                    if (!solid) { prop_box_set(S, P, P.col0 + ci, { glm::vec3(0.0f, -9000.0f, 0.0f), glm::vec3(0.0f, -9000.0f, 0.0f) }); continue; }
                    const collision::AABB& q = P.cols[ci];
                    glm::vec3 lo(1e30f), hi(-1e30f);
                    for (int c = 0; c < 8; ++c) { const glm::vec3 p = P.base + glm::vec3(P.prop_pose[k] * glm::vec4(((c & 1) ? q.max.x : q.min.x) - P.base.x, ((c & 2) ? q.max.y : q.min.y) - P.base.y, ((c & 4) ? q.max.z : q.min.z) - P.base.z, 1.0f)); lo = glm::min(lo, p); hi = glm::max(hi, p); }
                    collision::AABB nb = box; nb.min = lo; nb.max = hi;
                    prop_box_set(S, P, P.col0 + ci, nb);
                }
            }
        }
        auto* port=pk.id=="harbor"?eng.env_->yachts.get():nullptr;
        const float d = !home ? 1e9f : P.force == 0 ? 0.0f : PackageStreamState::box_distance(P, 0, pe);
        // STEP 2 OF A REMOTE'S PACKAGE (engine/place_fetch.h): the rest of its files, fetched on a worker when a file that
        // is not here came within its read distance (step(), below, says so); a failure is tried again after its back-off.
        if (P.rest_job.valid() && P.rest_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const int why = P.rest_job.get();
            --S.fetching;
            if (why == 0) {
                P.retry.ok(); P.have = 2;
                pkg_ground(slot, true);
                for (size_t i = 0; i < P.streams.size(); ++i) {
                    P.streams[i].here = true;
                    if (pk.streams[i].kind == place_package::Stream::kFile) P.streams[i].path = res::resolve(pk.uri(pk.streams[i].file));
                }
            } else {
                P.retry.failed(now_s(), place_fetch::permanent(why));
                log::warnf("[fetch] %s: the rest of it, try %d failed - again in %.0f s", P.id.c_str(), P.retry.tries, P.retry.next_s - now_s());
            }
        }
        if (P.want_rest && !P.rest_job.valid() && S.fetching < 2 && P.retry.due(now_s())) {
            ++S.fetching;
            P.rest_job = std::async(std::launch::async, [id = P.id, root = P.root, version = P.version]() {
                jobs::Background bg;
                const auto t0 = std::chrono::steady_clock::now();
                std::string err; uint64_t bytes = 0; int why = 0;
                if (!place_fetch::ensure_package(std::filesystem::u8path(root).filename().string(), root, &err, &bytes, version, &why)) {
                    log::warnf("[fetch] %s: the rest of it not fetched - %s", id.c_str(), err.c_str());
                    return why ? why : int(place_fetch::kNoAnswer);
                }
                log::infof("[fetch] %s: the rest of it, %.1f KB, fetched in %.1f ms on a worker", id.c_str(), double(bytes) / 1024.0,
                           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                uint64_t freed = 0;
                if (const size_t n = place_fetch::evict(&freed)) log::infof("[fetch] the cache is over its bound: %zu folders used longest ago deleted (%.1f MB)", n, double(freed) / 1048576.0);
                return 0;
            });
        }
        P.want_rest = P.remote && P.have < 2 && d < 3400.0f && !pk.heights.empty();      // (its fine ground is read from 1.8 km: engine/region_tile.h kLoadM)
        // (a file of the nearest level or of a detail on it: its glass breaks, its lit windows and signs light round them)
        auto near_file = [&](size_t si) {
            if (pk.levels.empty()) return false;
            for (const auto& r : pk.levels[0].draw) if (r.stream == int(si)) return true;
            for (const auto& D : pk.details) for (const auto& r : D.draw) if (r.stream == int(si)) return true;
            return false; };
        // One file's life: asked for within `read`, made into GPU parts a few a frame, given back beyond `free`.
        // Returns true on the frame it came in or went.
        constexpr int kNearAtOnce = 4;
        int near_busy = 0;                    // (designs' near models being read)
        auto step = [&](size_t si, float dist) {
            PackageStreamState::Stream& T = P.streams[si];
            const place_package::Stream& M = pk.streams[si];
            T.dist = dist;
            switch (T.stage) {
            case Stage::Out:
                if (M.kind == place_package::Stream::kDesignNear && near_busy >= (dir.turns.unseen ? 3 * kNearAtOnce : kNearAtOnce)) return false;      // (the nearest designs first: S.order)
                if (dist < M.read && !T.warned && !T.here) { P.want_rest = true; return false; }      // (a remote's file that is not here yet: fetched now - step 2, below - and read when it is)
                if (dist < M.read && !T.warned) {
                    unsigned kinds = 0;
                    std::vector<CarBox> boxes;
                    if (pk.parked.on && pk.parked.stream == int(si)) {
                        bool want_boxes = false;
                        for (const auto& L : pk.levels) want_boxes = want_boxes || L.carboxes;
                        for (const auto& c : P.cars) { kinds |= 1u << c.kind; if (want_boxes) boxes.push_back({ c.pos - P.base, c.yaw, resi_car_half_length(c.kind), c.paint_i, c.paint }); }
                    }
                    if (T.path.empty()) { log::warnf("[packages] %s: %s not there", pk.id.c_str(), M.file.c_str()); T.warned = true; return false; }
                    PView view{ glm::vec3(glm::inverse(P.X) * glm::vec4(eye, 1.0f)), px_m, half_h };
                    for (const auto& c : P.cars) { float& kd = view.kind_d[size_t(c.kind) % view.kind_d.size()]; kd = std::min(kd, plots::box_distance(pe, c.lo, c.hi)); }
                    T.t_asked = now_s();
                    const auto priority = dist < (M.kind == place_package::Stream::kDesignNear ? 150.0f : dir.turns.unseen ? 120.0f : 60.0f) ? jobs::Background::Nearby : jobs::Background::Normal;
                    if (M.kind != place_package::Stream::kFile)
                        T.job = std::async(std::launch::async, [priority, p = &pk, kind = M.kind, only = M.design, props = M.props]() { jobs::Background bg(priority); return p_read_designs(p, kind, glm::vec3(0.0f), false, only, props); });      // (the plots' far model: from the package's base, as everything it draws)
                    else
                    T.job = std::async(std::launch::async, [priority, p = &pk, file = M.file, path = T.path, base = P.base, kinds, boxes = std::move(boxes), poles = P.poles, joins = M.joins, wl = eng.rt_.water_level, oct = std::clamp(eng.rt_.terrain_raymarch_octaves, 4, 24), glass = near_file(si), view]() { jobs::Background bg(priority); return p_read(p, file, path, base, kinds, boxes, joins, wl, oct, glass, view, poles); });
                    T.stage = Stage::Reading;
                    near_busy += M.kind == place_package::Stream::kDesignNear;
                    if (P.log) log::infof("[place %s] reading %s (%.0f m)", pk.id.c_str(), M.name.c_str(), double(dist));
                }
                return false;
            case Stage::Reading:
                if (T.job.valid() && T.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    T.items = T.job.get();
                    if (!P.poles.empty()) {      // (each lamp post's mesh, for when it falls: roadside_break.cpp)
                        std::map<int, std::vector<game::LevelMesh>> by;
                        for (const PItem& it : T.items) if (it.pole >= 0) by[it.pole].push_back(it.mesh);
                        if (M.kind != place_package::Stream::kFile && !M.props)      // (a post that is a design of its own: the design's mesh, carried to its plot)
                            for (size_t k = 0; k < P.poles.size(); ++k) if (const int pi = P.poles[k].plot; pi >= 0) {
                                const place_package::Plot& q = pk.plots[size_t(pi)];
                                const glm::mat4 LX = plots::matrix(P.plots[size_t(pi)].pl, glm::vec3(0.0f));
                                for (const PItem& it : T.items) if (it.design == q.design && it.mirror == int(q.mirror) && it.role != kBox) {
                                    auto& v = by[int(k)]; v.push_back(it.mesh);
                                    for (game::LevelVertex& a : v.back().verts) { a.p = glm::vec3(LX * glm::vec4(a.p, 1.0f)); a.n = glm::vec3(LX * glm::vec4(a.n, 0.0f)); }
                                }
                            }
                        for (auto& [k, v] : by) {      // (only a post whose model was found can fall: until then its box is a wall)
                            roadside::pole_mesh(place_poles::id(P.id, size_t(k)), int(si), P.base, std::move(v));
                            if (roadside::pole_col_add(P.col0 + size_t(P.poles[size_t(k)].box))) ++S.cols_gen;
                        }
                    }
                    if (T.items.empty() && M.kind == place_package::Stream::kDesignNear) {      // (a design without props, or that is props only)
                        T.parts.clear(); T.direct.clear(); T.tris = 0;
                        T.stage = Stage::In; T.t_in = now_s(); ++T.epoch;
                        return true;
                    }
                    if (T.items.empty()) { log::warnf("[packages] %s: %s holds no model", pk.id.c_str(), M.file.c_str()); T.warned = true; T.stage = Stage::Out; return false; }
                    T.next = 0; T.building.clear(); T.tris = 0;
                    T.building.reserve(T.items.size());
                    T.stage = Stage::Building;
                }
                return false;
            case Stage::Building: {
                if (home && dist<nearest_work) { nearest_work=dist; S.upload_start=index; }      // (the nearest first, next frame)
                if (dist > M.free_m) {
                    std::vector<CastleMeshGpu> g;
                    g.reserve(T.building.size());
                    for (auto& part : T.building) g.push_back(std::move(part.g));
                    destroy_mesh_parts(g); T.building.clear(); p_items_free(T.items); T.glass_wait.clear(); T.targets.clear(); T.stage = Stage::Out;
                    if (T.blast) { blast_solids::remove(p_blast_key(P.slot, si)); T.blast = false; }
                    return false;
                }
                if (upload_ms<=0.) {
                    return false;
                }
                const FrameBudget fb(upload_ms);
                CPU_SCOPE("+pkg-file");
                // (this frame's parts - each an upload and a ray-tracing build - in ONE submit, as the home places' and the roadside's: mesh.h GpuAsyncBatch)
                static const bool no_batch = std::getenv("VIBE_PKG_NO_BATCH") != nullptr;      // VIBE_PKG_NO_BATCH=1: a streamed place package's parts one submit per upload and per build, as before 2026-12-10 (to compare)
                std::optional<GpuAsyncBatch> upload_batch;
                if (!no_batch) upload_batch.emplace(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);
                // Collect a bounded group so the BLAS builder can share a
                // scratch allocation and record the builds in one call.
                // (by weight, not only by number: most parts are a few hundred triangles - at six a frame a city took ten seconds)
                const int batch_limit=dir.turns.unseen ? 96 : 24;
                const size_t batch_indices=dir.turns.unseen ? 3*150000 : 3*30000;
                size_t indices=0;
                const size_t first_part=T.building.size();
                std::vector<CastleMeshGpu> batch;
                std::vector<char> batch_compact;      // (which of them may have their ray-tracing structure compacted: not a car kind's template - cars take a template's structure field by field, state/part_blas.h)
                batch.reserve(batch_limit);
                for (int k = 0; k < batch_limit && T.next < T.items.size() && (k == 0 || (!fb.spent() && indices < batch_indices)); ++k, ++T.next) {
                    PItem& it = T.items[T.next];
                    if (it.mesh.idx.empty()) continue;
                    indices += it.mesh.idx.size();
                    if (it.mt && it.mt->blast && it.design < 0) {              // (a building's shell: what stops a falling bomb - engine/blast_solids.h)
                        std::vector<glm::vec3> c; c.reserve(it.mesh.idx.size());
                        for (uint32_t i : it.mesh.idx) c.push_back(it.mesh.verts[i].p + P.base);      // (home coordinates: the bombs fall in home's chart)
                        blast_solids::add(p_blast_key(P.slot, si), c.data(), c.size()); T.blast = true;
                    }
                    const bool part_tier = it.up != nullptr;      // (a block that comes in at a coarser tier: chunk_store.h)
                    game::LevelMesh tm;
                    if (part_tier) {
                        std::vector<game::LevelVertex> kv; std::vector<uint32_t> ki;
                        kv.swap(it.mesh.verts); ki.swap(it.mesh.idx);
                        tm = it.mesh;
                        kv.swap(it.mesh.verts); ki.swap(it.mesh.idx);
                        static_assert(sizeof(game::LevelVertex) == sizeof(Vertex));
                        tm.verts.resize(it.up->verts.size());
                        std::memcpy(tm.verts.data(), it.up->verts.data(), it.up->verts.size() * sizeof(Vertex));
                        tm.idx = std::move(it.up->idx);
                        stash_mesh_lods(reinterpret_cast<const Vertex*>(tm.verts.data()), tm.verts.size(), tm.idx.data(), tm.idx.size(), std::move(it.up->lods));
                        it.up.reset();
                    }
                    if (it.has_lods && !part_tier) stash_mesh_lods(reinterpret_cast<const Vertex*>(it.mesh.verts.data()), it.mesh.verts.size(), it.mesh.idx.data(), it.mesh.idx.size(), std::move(it.lods));
                    CPU_SCOPE("+pf-mesh");
                    auto& gpu=batch.emplace_back(make_mesh_part(part_tier ? tm : it.mesh));
                    if (it.chunk >= 0) {
                        gpu.chunk_key = (uint64_t(P.slot + 1) << 40) ^ (uint64_t(si + 1) << 24) ^ uint64_t(it.chunk + 1);
                        if (part_tier) gpu.lod_whole = uint32_t(it.mesh.idx.size());
                        T.store = it.store;
                    }
                    batch_compact.push_back(it.car < 0);
                    if (it.design < 0 && it.car < 0) PackageStreamState::place_part(gpu, P.X, P.X, it.mesh.bmin, it.mesh.bmax);      // (a design's and a car kind's parts are templates: their copies are placed)
                    if (buried::on() && it.design < 0 && it.car < 0) { buried::water(eng.rt_.water_level); buried::part(P.id.c_str(), part_tier ? tm : it.mesh, P.X); }
                    uint32_t mask = 0;
                    if (it.merged) mask = 1u << 16;
                    else if (it.design >= 0) mask = 0;                // (a design's part is drawn through its plots' copies only)
                    else if (it.carbox) { for (size_t l = 0; l < pk.levels.size(); ++l) if (pk.levels[l].carboxes) mask |= 1u << l; }
                    else if (it.car < 0) {
                        auto drawn_by = [&](const std::vector<place_package::DrawRef>& dr) { for (const auto& r : dr) if (r.stream == int(si) && (r.set == "*" || r.set == it.set)) return true; return false; };
                        for (size_t l = 0; l < pk.levels.size(); ++l) if (drawn_by(pk.levels[l].draw)) mask |= 1u << l;
                        for (size_t l = 0; l < pk.details.size(); ++l) if (drawn_by(pk.details[l].draw)) mask |= 1u << (8 + l);
                        // (said, not silent: a group no level draws is in memory and never seen; one with no material line is grey)
                        static int told = 0;
                        if (mask == 0 && told < 24) { ++told; log::warnf("[packages] %s: the group %s.%s of %s is drawn by no level or detail line - never shown", pk.id.c_str(), it.set.c_str(), it.mat.c_str(), M.file.c_str()); }
                        if (!it.mt && told < 24) { ++told; log::warnf("[packages] %s: the group %s.%s of %s has no material line - drawn grey", pk.id.c_str(), it.set.c_str(), it.mat.c_str(), M.file.c_str()); }
                    }
                    if (it.glass) T.glass_wait.push_back({ T.building.size(), std::move(it.glass), it.mt });
                    if (it.car < 0 && near_file(si)) light_static_from_mesh(it.mesh, it.mat, glm::vec3(0.0f), P.slot);      // (a lit window's, a sign's, a glazing's light at night, kept in the model's own terms and carried by the package's frame: render/lights.cpp)
                    T.building.push_back({ {}, mask, it.car, it.mat == "s_paint", it.night >= 0 ? it.night : it.mt ? it.mt->night : 0, glm::vec3(gpu.emissive), it.night >= 0 ? it.night_v : it.mt ? it.mt->night_v : glm::vec3(0.0f) });
                    if (port) {
                        auto& part=T.building.back();
                        if (it.set=="alba") part.vessel=0;
                        if (it.set=="solveig") part.vessel=1;
                        if (port->ship) {
                            if (it.set=="marea" || it.set.starts_with("marea_gear"))
                                part.vessel=harbor::Ship::hull;
                            if (it.set=="marea_gangway") part.vessel=harbor::Ship::gangway;
                            if (it.set.size()==11 && it.set.starts_with("marea_line") && it.set.back()>='0' && it.set.back()<='3')
                                part.vessel=harbor::Ship::first_line+it.set.back()-'0';
                        }
                        part.hawser=it.set=="hawser";
                        gpu.articulated=part.vessel>=0 || part.hawser;
                    }
                    if (P.logic && it.design < 0 && it.car < 0) if (const int q = P.logic->program().prop_at(it.set); q >= 0) {      // (a part its logic moves: drawn with the nearest level even when no line names it)
                        auto& part = T.building.back();
                        part.prop = q; if (!part.mask) part.mask = 1u;
                        gpu.articulated = true;
                    }
                    if (pk.id == "harbor" && M.name == "main") {
                        auto& rig = T.building.back().rig;
                        using Rig = harbor_crane::Part;
                        if (it.set == "lift0") rig=Rig::LiftA;
                        if (it.set == "lift1") rig=Rig::LiftB;
                        if (it.set == "pallet0") rig=Rig::PalletA;
                        if (it.set == "pallet1") rig=Rig::PalletB;
                        if (it.set == "trolley") rig = harbor_crane::Part::Trolley;
                        if (it.set == "hoist") rig = harbor_crane::Part::Hoist;
                        if (it.set == "freight") rig = harbor_crane::Part::Freight;
                        if (rig != Rig::Fixed) gpu.articulated=true;
                    }
                    if (it.design >= 0) { auto& B = T.building.back(); B.design = it.design; B.mirror = it.mirror; B.role = it.role; B.mat = it.mat;
                        gpu.residential_shell = it.role==kShell || it.role==kPlain;
                        if (it.role==kRooms && it.set.starts_with("unit")) {
                            const int u=std::atoi(it.set.c_str()+4);
                            if (u>=1 && u<=10) gpu.apartment_bit=1u<<(u-1);
                        }
                    }
                    for (size_t z = 0; z < P.zones.size(); ++z) if (P.zones[z].set == it.set) T.building.back().zone = int(z);
                    T.building.back().pole = it.pole;
                    T.building.back().chunk = it.chunk; T.building.back().tier = it.tier;
                    T.building.back().lmin = it.mesh.bmin; T.building.back().lmax = it.mesh.bmax;
                    if (it.car < 0) T.tris += it.mesh.idx.size() / 3;
                    if (pk.id=="gallery" && M.name=="main") {
                        int id=-1;
                        const bool sling=std::sscanf(it.set.c_str(),"sling_%d",&id)==1;
                        if ((sling || std::sscanf(it.set.c_str(),"face_%d",&id)==1) &&
                            id>=0 && id<gallery_targets::count) {
                            gpu.articulated=true;
                            if (sling && it.mat=="steel") gpu.show_m=54.f;
                            T.targets.push_back({T.building.size()-1,id,sling,mask,it.mat,std::move(it.mesh)});
                        }
                    }
                }
                if (!batch.empty()) {
                    build_mesh_part_blas(batch, true, &batch_compact);      // (compacted once built: state/part_blas.h)
                    for (size_t j=0;j<batch.size();++j)
                        T.building[first_part+j].g=std::move(batch[j]);
                }
                upload_batch.reset();
                upload_ms-=fb.used_ms();
                if (T.next < T.items.size()) return false;
                T.parts = std::move(T.building); T.building.clear();
                p_items_free(T.items);
                T.direct.clear();
                for (size_t j=0;j<T.parts.size();++j)
                    if (T.parts[j].mask) T.direct.push_back(uint32_t(j));
                CPU_SCOPE("+pkg-glass");
                for (auto& gw : T.glass_wait) {
                    if (gw.first >= T.parts.size()) continue;
                    const int gi = eng.glass_adopt_package(&T.parts[gw.first].g, gw.second.get(), P.base);
                    if (gi < 0) continue;
                    T.glass.push_back(&T.parts[gw.first].g);
                    // (`inside ..`: a tinted pane seen from its own room - place_package.h Material::inside)
                    if (gw.mt && gw.mt->inside >= 0.0f) eng.glass_set_inside(gi, gw.mt->inside, gw.mt->inside_at);
                }
                T.glass_wait.clear();
                T.stage = Stage::In; T.t_in = now_s(); ++T.epoch;
                log::infof("[place %s] %s is in: %zu parts, %zu triangles, %.2f s after it was asked for (%.0f m)", pk.id.c_str(), M.name.c_str(), T.parts.size(), T.tris, now_s() - T.t_asked, double(dist));
                return true; }
            case Stage::In:
                if (T.reread || (dist > M.free_m && (dist > 1e8f || director::may_leave(now_s() - T.t_in, dir.room.scale)))) {
                    for (const CastleMeshGpu* gp : T.glass) eng.glass_forget_package(gp);      // (its breakable glass goes with it: render/glass.cpp)
                    T.glass.clear();
                    std::vector<CastleMeshGpu> g;
                    g.reserve(T.parts.size());
                    for (auto& part : T.parts) g.push_back(std::move(part.g));
                    T.parts.clear(); T.direct.clear(); T.moorings.clear(); T.targets.clear();
                    if (!g.empty()) S.retired.emplace_back(12, std::move(g));
                    T.stage = Stage::Out; T.store.reset(); T.reread = false;
                    if (T.blast) { blast_solids::remove(p_blast_key(P.slot, si)); T.blast = false; }
                    log::infof("[place %s] %s given back (%.0f m)", pk.id.c_str(), M.name.c_str(), double(dist));
                    return true;
                }
                return false;
            }
            return false;
        };
        bool changed = false;
        // (what the farthest level is drawn from keeps its distance however short memory is: there is nothing behind it - the
        //  place would drop off the skyline)
        const auto skyline = [&](size_t si) {
            if (pk.levels.empty()) return true;
            for (const auto& r : pk.levels.back().draw) if (r.stream == int(si)) return true;
            return false; };
        // THE ORDER: the files as the manifest has them, then the designs' near models - whichever is wanted soonest for its reach
        // (a room's furniture at 20 m before a wall at 300), a few at a time.
        S.order.clear();
        for (size_t si = 0; si < pk.streams.size(); ++si) if (pk.streams[si].kind != place_package::Stream::kDesignNear) S.order.push_back(uint32_t(si));
        if (const size_t n_first = S.order.size(); n_first < pk.streams.size()) {
            S.design_d.assign(pk.designs.size(), 1e9f);
            S.need.assign(pk.streams.size(), 1e9f);
            if (home && P.streams[size_t(P.plots_stream)].stage == Stage::In)
                for (size_t k = 0; k < P.plots.size(); ++k) {
                    const auto& Q = P.plots[k];
                    float& m = S.design_d[size_t(pk.plots[k].design)];
                    m = P.plot_force == 0 ? 0.0f : std::min(m, director::swept_box(pe, p_lead, Q.lo, Q.hi));
                    if (second.on) m = std::min(m, plots::box_distance(P.to_home(second.at), Q.lo, Q.hi));
                }
            for (size_t si = 0; si < pk.streams.size(); ++si) {
                const place_package::Stream& M = pk.streams[si];
                if (M.kind != place_package::Stream::kDesignNear) continue;
                S.order.push_back(uint32_t(si));
                S.need[si] = std::max(S.design_d[size_t(M.design)], 1.0f) / M.read;
                near_busy += P.streams[si].stage == Stage::Reading;
            }
            std::stable_sort(S.order.begin() + ptrdiff_t(n_first), S.order.end(), [&](uint32_t a, uint32_t b) { return S.need[a] < S.need[b]; });
        }
        for (const size_t si : S.order) {
            const place_package::Stream& M = pk.streams[si];
            float dist = M.kind == place_package::Stream::kDesignNear ? S.design_d[size_t(M.design)] / dir.room.scale : M.box == 0 ? d : (home ? PackageStreamState::box_distance(P, M.box, pe) : 1e9f);
            if (home && dist > 0.0f && M.kind != place_package::Stream::kDesignNear)      // (its files: by the way of the next seconds, and nearer by when memory is short; what is DRAWN goes by where the eye is)
                dist = director::swept(p_lead, [&](float t) { return PackageStreamState::box_distance(P, M.box, pe + p_lead * t); }) / (skyline(si) ? 1.0f : dir.room.scale);
            if (home && second.on && M.kind != place_package::Stream::kDesignNear) dist = std::min(dist, PackageStreamState::box_distance(P, M.box, P.to_home(second.at)));
            if (M.below > 0.0f && home) dist = pkg_levels::read_distance(dist, pe.y - (P.base.y + pk.boxes[size_t(M.box)].top), M.below, M.read);      // (not read from the air: `below`)
            if (M.after >= 0 && (P.streams[size_t(M.after)].stage != Stage::In || P.no_detail || P.force > 0)) dist = 1e9f;
            const bool ch = step(si, dist);
            if (pk.id=="gallery" && M.name=="main") {
                auto& stream=P.streams[si];
                auto& range=gallery_targets::session();
                range.active=home && globe::current().home && stream.stage==Stage::In && !stream.targets.empty();
                if (!range.active) {
                    for (int id=0;id<gallery_targets::count;++id)
                        if (S.drops[id].body) S.drops[id].stop(eng.physics_.get(),range.panels[id]);
                }
                if (range.active) {
                    for (int id=0;id<gallery_targets::count;++id) {
                        auto& panel=range.panels[id];
                        if (!panel.moving || eng.state_!=State::Playing) continue;
                        if (panel.broken!=3) { panel.swing_step(id,eng.last_frame_dt_); continue; }
                        const auto ground=[&](float x,float z) { return eng.sample_terrain_height(x,z); };
                        if (eng.physics_ && S.drops[id].step(*eng.physics_,panel,id,P.base,eng.last_frame_dt_,ground) && eng.world_sound_)
                            eng.world_sound_->impact(gallery_targets::steel(id) ? impact_audio::Metal : impact_audio::Wood,
                                P.base+glm::vec3(panel.pose*glm::vec4(gallery_targets::centre(id),1)));
                    }
                    // Batch all hits since the last frame, including a shotgun's
                    // pellets. Moving a clean or already marked panel only updates its pose.
                    std::vector<CastleMeshGpu> fresh, old;
                    std::vector<size_t> replace;
                    std::optional<GpuAsyncBatch> upload;
                    for (auto& item:stream.targets) {
                        const auto& panel=range.panels[item.id];
                        if (item.sling || item.revision==panel.revision) continue;
                        item.revision=panel.revision;
                        auto mesh=gallery_targets::damaged(item.clean,item.material,item.id,panel);
                        auto& part=stream.parts[item.index];
                        // A shot through a small printed letter can erase that
                        // layer entirely. Do not leave its previous mesh floating.
                        part.mask=mesh.idx.empty() ? 0u : item.mask;
                        if (mesh.idx.empty()) { changed=true; continue; }
                        if (!upload) upload.emplace(eng.device_,eng.graphics_queue_,eng.graphics_queue_family_);
                        stash_mesh_lods(reinterpret_cast<const Vertex*>(mesh.verts.data()),mesh.verts.size(),
                                        mesh.idx.data(),mesh.idx.size(),{});
                        auto& g=fresh.emplace_back(make_mesh_part(mesh));
                        g.articulated=true;
                        part.lmin=mesh.bmin;
                        part.lmax=mesh.bmax;
                        replace.push_back(item.index);
                    }
                    if (!fresh.empty()) {
                        build_mesh_part_blas(fresh);
                        for (size_t j=0;j<fresh.size();++j) {
                            auto& g=stream.parts[replace[j]].g;
                            fresh[j].xf=g.xf;
                            old.push_back(std::move(g));
                            g=std::move(fresh[j]);
                        }
                        S.retired.emplace_back(12,std::move(old));
                        changed=true;
                    }
                    for (const auto& item:stream.targets) {
                        const auto& panel=range.panels[item.id];
                        auto& part=stream.parts[item.index];
                        const auto previous=part.g.xf;
                        const auto xf=P.X*(item.sling ? panel.sling : panel.pose);
                        if (xf==previous && !changed && !reframed && !ch) {
                            part.g.xf_prev=previous;
                            continue;
                        }
                        PackageStreamState::place_part(part.g,xf,xf,part.lmin,part.lmax);
                        if (!ch && !reframed) part.g.xf_prev=previous;
                    }
                }
            }
            if (P.logic && !P.prop_pose.empty() && P.streams[si].stage == Stage::In) for (const uint32_t j : P.streams[si].direct) {
                auto& part = P.streams[si].parts[j];
                if (part.prop < 0) continue;
                const glm::mat4 previous = part.g.xf, xf = P.X * P.prop_pose[size_t(part.prop)];
                if (xf == previous) { part.g.xf_prev = previous; continue; }
                PackageStreamState::place_part(part.g, xf, xf, part.lmin, part.lmax);
                if (!ch && !reframed) part.g.xf_prev = previous;
            }
            const auto ship=port && port->ship ? port->ship->transform(port->base) : glm::mat4(1);
            if (port && P.streams[si].stage==Stage::In &&
                (ch || reframed || P.streams[si].floating || port->active)) {
                auto& stream=P.streams[si];
                auto& fleet=*port;
                stream.floating=fleet.active;
                for (auto& part:stream.parts) {
                    if (part.vessel<0 && !part.hawser) continue;
                    auto move=[&](CastleMeshGpu& g,const glm::mat4& local) {
                        const auto previous=g.xf;
                        const auto xf=P.X*local;
                        PackageStreamState::place_part(g,xf,xf,part.lmin,part.lmax);
                        if (!ch && !reframed && fleet.active) g.xf_prev=previous;
                    };
                    if (part.hawser) {
                        if (stream.moorings.empty()) stream.moorings.assign(4*gannet::links,part.g);
                        for (int i=0;i<4*gannet::links;++i) move(stream.moorings[i],fleet.rope(i));
                    } else if (part.vessel>=harbor::Ship::hull) {
                        move(part.g,harbor::Ship::attachment(ship,part.vessel));
                    } else move(part.g,fleet.hull(part.vessel));
                }
            }
            if (pk.id == "harbor" && M.name == "main" && P.streams[si].stage == Stage::In) {
                using Rig = harbor_crane::Part;
                const auto pose = harbor_crane::pose(eng.anim_time_);
                for (auto& part : P.streams[si].parts) {
                    if (part.rig == Rig::Fixed) continue;
                    auto xf = glm::translate(P.X, glm::vec3(pose.travel, 0, 0));
                    if (part.rig==Rig::Freight || part.rig==Rig::Hoist) {
                        xf=P.X*harbor::Ship::transfer(ship,pose,part.rig==Rig::Hoist);
                    } else if (part.rig >= Rig::LiftA) {
                        const auto d=harbor_crane::shuttle(part.rig,eng.anim_time_);
                        xf=glm::translate(P.X,glm::vec3(d.east,d.up,d.south));
                    }
                    const auto prev = part.g.xf;
                    PackageStreamState::place_part(part.g, xf, xf, part.lmin, part.lmax);
                    if (!ch) part.g.xf_prev = prev;
                }
            }
            changed |= ch;
            if (ch) P.night=-1.f; // Only a new stream introduces unlit parts.
            if (ch && M.kind != place_package::Stream::kFile) {
                // THE PLOTS' COPIES of their design's parts, made when the designs (or their rooms) came in or went:
                // per plot a run per role, each copy with the plot's matrix, its colour set, its lit windows.
                const bool rooms = M.kind == place_package::Stream::kDesignRooms, close_by = M.kind == place_package::Stream::kDesignNear, in = P.streams[si].stage == Stage::In;
                const int role0 = rooms ? kRooms : close_by ? (M.props ? kProps : kShell) : kPlain, role1 = rooms || close_by ? role0 : kBox;
                std::vector<PackageStreamState::Inst>& to = rooms ? P.room_insts : close_by ? P.streams[si].insts : P.insts;
                to.clear();
                // Bucket templates once by design, orientation and role. A
                // walk-up has hundreds of material groups per orientation.
                using Parts=std::vector<const PackageStreamState::Part*>;
                std::vector<std::array<Parts,kRoles>> by_design(pk.designs.size()*2);
                if (in) {
                    for (const auto& pr:P.streams[si].parts) {
                        if (pr.design<0 || pr.role<0) continue; // merged skyline
                        by_design[2*pr.design+pr.mirror][pr.role].push_back(&pr);
                    }
                    size_t copies=0;
                    for (const auto& q:pk.plots)
                        for (const auto& group:by_design[2*q.design+int(q.mirror)]) copies+=group.size();
                    to.reserve(copies);
                }
                for (size_t pi = 0; pi < P.plots.size(); ++pi) {
                    PackageStreamState::PlotSt& Q = P.plots[pi];
                    const place_package::Plot& q = pk.plots[pi];
                    if (close_by && q.design != M.design) continue;
                    const glm::mat4 LX = plots::matrix(Q.pl, glm::vec3(0.0f));
                    if (M.kind == place_package::Stream::kDesigns) { Q.level = Q.previous = -1; Q.props = false; }
                    for (int role = role0; role <= role1; ++role) {
                        Q.first[role] = uint32_t(to.size());
                        if (in) for (const auto* part:by_design[2*q.design+int(q.mirror)][role]) {
                            const auto& pr=*part;
                            auto& I=to.emplace_back();
                            I.g = pr.g;
                            const glm::vec3 c0 = q.at + plots::turned(pr.g.bmin, q.turns), c1 = q.at + plots::turned(pr.g.bmax, q.turns);
                            I.lx = LX; I.lmin = glm::min(c0, c1); I.lmax = glm::max(c0, c1);
                            PackageStreamState::place_part(I.g, P.X * I.lx, P.X, I.lmin, I.lmax);
                            if (const place_package::Colour* c = pk.colour(plots::finish_set(q.colours, pk.colour_sets, q.number, pr.mat), pr.mat)) { I.g.tint = c->tint; I.g.tex_albedo = I.g.tex_normal = c->tex; I.g.fallback = c->tex >= 0 ? c->tint * 0.5f : c->tint; }
                            if (pr.glow == Material::kPlotWindow) {
                                const int group = int(pr.night_v.x);
                                if (plots::window_lit(int(pi), group)) { I.night = Material::kWindow; I.night_v = plots::window_colour(plots::window_tone(int(pi), group)) * pr.night_v.y; }
                            }
                            else if (pr.glow == Material::kWindow || pr.glow == Material::kLamp) { I.night = pr.glow; I.own = pr.own; I.night_v = pr.night_v; }      // (`night window`, `night lamp` on a plot, 2026-12-29: a pane or a tube lit whoever is home)
                            else if (pr.glow == Material::kRoom) { I.night = Material::kRoom; I.own = pr.own; I.night_v = pr.night_v * (plots::home(int(pi)) ? 1.0f : plots::kAwayRoomLight); }
                        }
                        Q.count[role] = uint32_t(to.size()) - Q.first[role];
                    }
                }
            }
            if (ch && pk.parked.on && pk.parked.stream == int(si)) {
                // the parked cars: each a copy of its kind's parts with its own matrix and paint
                const bool in = P.streams[si].stage == Stage::In;
                P.car_insts.clear();
                std::vector<std::vector<const PackageStreamState::Part*>> by_kind;
                if (in) {
                    by_kind.resize(resi_car_kinds());
                    for (const auto& part:P.streams[si].parts)
                        if (part.car>=0) by_kind[part.car].push_back(&part);
                    size_t copies=0;
                    for (const auto& c:P.cars) copies+=by_kind[c.kind].size();
                    P.car_insts.reserve(copies);
                }
                for (auto& c : P.cars) {
                    c.first = uint32_t(P.car_insts.size()); c.on = false; c.count = 0;
                    if (!in) continue;
                    for (const auto* part : by_kind[c.kind]) {
                        auto& g=P.car_insts.emplace_back(part->g);
                        PackageStreamState::place_car(g, P, c);
                        if (part->paint) g.tint = g.fallback = c.paint;
                    }
                    c.count = uint32_t(P.car_insts.size()) - c.first;
                }
            }
        }
        // the parked cars stand in the one space of all vehicles while their models are in (nothing is put into them)
        if (pk.parked.on) {
            const bool in = P.streams[size_t(pk.parked.stream)].stage == Stage::In;
            // (a car a story scene keeps out of the picture - scene_clear_set - is not in the space either: nothing meets it)
            if (npc::VehicleSpace* V = vspace_ptr(); V && (in != P.cars_in_space || P.clear_gen != S.clear_gen)) {
                P.cars_in_space = in;
                for (size_t i = 0; i < P.cars.size(); ++i) {
                    PackageStreamState::Car& c = P.cars[i];
                    c.cleared = c.taken || scene_clear::parked_car_cleared(S.clear, P.id, c.pos);
                    const bool want = in && !c.cleared;
                    if (want == c.in_space) continue;
                    c.in_space = want;
                    const uint32_t key = npc::vs_key(npc::VSys::Hazard, P.car_key + uint32_t(i));
                    if (want) V->put(npc::vs_box(key, c.pos, c.yaw, resi_car_half_length(c.kind), 0.95f, 0.0f, npc::kVsParked));
                    else V->drop(key);
                }
            }
            if (P.clear_gen != S.clear_gen) { P.clear_gen = S.clear_gen; for (PackageStreamState::Car& c : P.cars) c.cleared = c.taken || scene_clear::parked_car_cleared(S.clear, P.id, c.pos); }
        }
        // ------------------------------------------------------------------ what is drawn now
        float lin[8], lout[8];
        const int nl = int(pk.levels.size());
        for (int l = 0; l < nl; ++l) { lin[l] = pk.levels[size_t(l)].in; lout[l] = pk.levels[size_t(l)].out; }
        if (home && P.drawn < 0 && d < 60.0f) dir.nothing_here = true;      // (whoever just came stands before nothing: more time a frame until it is there)
        P.level = P.force >= 0 ? P.force : pkg_levels::pick_level(P.level, d, lin, lout, nl);
        auto level_in = [&](int l) {
            const auto& L = pk.levels[size_t(l)];
            // A district can consist entirely of plot designs. With no separate
            // street stream, both individual and merged geometry live in plots.
            if (L.draw.empty() && !L.plots && !L.merged) return false;
            if (L.plots || (L.merged && L.draw.empty())) {
                if (P.plots_stream<0 || P.streams[P.plots_stream].stage!=Stage::In) return false;
            }
            for (const auto& r : L.draw) if (P.streams[size_t(r.stream)].stage != Stage::In) return false;
            return true;
        };
        int drawn = -1;      // (the level asked for, else the nearest coarser one that is in, else a finer one)
        for (int l = P.level; l < nl && drawn < 0; ++l) if (level_in(l)) drawn = l;
        for (int l = P.level - 1; l >= 0 && drawn < 0; --l) if (level_in(l)) drawn = l;
        uint32_t det = 0;
        for (size_t k = 0; k < pk.details.size(); ++k) {
            const place_package::Detail& D = pk.details[k];
            bool in = drawn == D.with && !D.draw.empty();
            for (const auto& r : D.draw) in = in && P.streams[size_t(r.stream)].stage == Stage::In;
            if (in && pkg_levels::shown((P.details_on >> k) & 1u, home ? PackageStreamState::box_distance(P, D.box, pe) : 1e9f, D.in, D.out)) det |= 1u << k;
        }
        if (props_changed) changed = true;
        if (drawn != P.drawn || det != P.details_on) { P.drawn = drawn; P.details_on = det; changed = true; }
        bool whole = home && drawn == 0;      // (state/package_whole.h)
        for (size_t k = 0; k < pk.details.size() && whole; ++k)
            whole = pk.details[k].with != 0 || pk.details[k].draw.empty() || ((det >> k) & 1u) || PackageStreamState::box_distance(P, pk.details[k].box, pe) >= pk.details[k].in;
        if (whole) whole_now().insert(pk.id); else whole_now().erase(pk.id);
        // DESIGNS ON PLOTS: what is drawn of each plot, by the distance to its own box (slack both ways)
        const bool plots_on = drawn >= 0 && pk.levels[size_t(drawn)].plots && P.plots_stream >= 0 && P.streams[size_t(P.plots_stream)].stage == Stage::In;
        if (!P.plots.empty()) {
            const place_package::PlotRules& R = pk.plot_rules;
            const float pin[2] = { R.shell_in, R.plain_in }, pout[2] = { R.shell_out, R.plain_out };
            for (auto& Q : P.plots) {
                int lv = -1; bool pr = false, rm = false;
                if (plots_on) {
                    // Stagger nearby plots instead of changing a whole row at once.
                    const float bias = float(plots::window_hash(int(&Q-P.plots.data()))%601)*.01f;
                    const float pd = home ? std::max(0.f,plots::box_distance(pe,Q.lo,Q.hi)-bias) : 1e9f;
                    lv = P.plot_force >= 0 ? std::min(P.plot_force, 2) : pkg_levels::pick_level(Q.level, pd, pin, pout, 3);
                    pr = P.plot_force >= 0 ? P.plot_force == 0 : R.props_in > 0.0f && pkg_levels::shown(Q.props, pd, R.props_in, R.props_out);
                    // (what is not in yet: the plain model until its shell is, no props)
                    const int design = pk.plots[size_t(&Q - P.plots.data())].design;
                    if (lv == 0 && !P.near_in(design, false)) lv = 1;
                    pr = pr && P.near_in(design, true);
                    rm = lv == 0 && R.rooms_in > 0.0f && home && pkg_levels::shown(Q.rooms, plots::box_distance(pe, Q.rlo, Q.rhi), R.rooms_in, R.rooms_out);
                }
                if (rm) {
                    auto local=plots::turned(pe-P.base-Q.pl.at, (4-Q.pl.turns)&3);
                    if (Q.pl.mirror) local.x=-local.x;
                    const unsigned mask=plots::apartment_mask(local);
                    if (mask!=Q.units) { Q.units=mask; changed=true; }
                }
                if (Q.previous>=0 && (eng.frame_number_-Q.transition>=CastleMeshGpu::kPlotFrames || !eng.plot_fades_ready_)) {
                    Q.previous=-1; changed=true;
                }
                if (lv!=Q.level) {
                    Q.previous=eng.plot_fades_ready_ && lv>=0 && Q.level>=0 &&
                        std::abs(lv-Q.level)==1 && P.plot_force<0 ? Q.level : -1;
                    Q.transition=eng.frame_number_;
                }
                if (lv != Q.level || pr != Q.props || rm != Q.rooms) { Q.level = lv; Q.props = pr; Q.rooms = rm; changed = true; }
            }
        }
        // the sidecar's zones: each by the distance to its own box (in at `show`, out 15 % beyond)
        for (auto& Z : P.zones) {
            const float zd = home ? glm::distance(pe, glm::clamp(pe, Z.lo, Z.hi)) : 1e9f;
            const bool on = drawn >= 0 && (P.force == 0 || zd < (Z.on ? Z.show * 1.15f : Z.show));
            if (on != Z.on) { Z.on = on; changed = true; }
        }
        // ITS LAMP POSTS that fell (or stand loose) are a piece of roadside_break.cpp now: out of the picture here, the light
        // off, the box out of everybody's way. A new session has them back.
        if (const uint32_t pg = prop_break::session().gen(); !P.poles.empty() && (pg != P.pole_gen || eng.frame_number_ % 16 == 0)) {      // (a lamp shot out changes no count: asked now and then)
            P.pole_gen = pg;
            for (size_t k = 0; k < P.poles.size(); ++k) {
                const uint32_t id = place_poles::id(P.id, k);
                const auto& q = P.poles[k];
                const auto* st = prop_break::session_read().find(id);
                const char fell = st && st->phase == prop_break::Phase::Fallen;
                for (int li : q.lights) P.lamp_off[size_t(li)] = fell || (st && st->dark);
                const char down = !prop_break::session_read().standing_whole(id);
                if (down != P.pole_down[k]) { P.pole_down[k] = down; changed = true; }
                collision::AABB& box = S.cols[P.col0 + size_t(q.box)];
                if (fell != char(box.max.y < -1000.0f)) {
                    if (fell) box.min = box.max = glm::vec3(0.0f, -9000.0f, 0.0f); else box = P.cols[size_t(q.box)];
                    ++S.cols_gen;
                }
            }
        }
        const bool cars_on = drawn >= 0 && pk.levels[size_t(drawn)].cars;
        for (auto& c : P.cars) {
            // (`within`: each car by its own distance)
            const bool eligible = cars_on && c.count > 0 && !c.cleared;
            const bool near_enough = eligible && (pk.parked.out <= 0.0f || (P.force >= 0 ? P.force == 0 : home && pkg_levels::shown(c.on, plots::box_distance(pe, c.lo, c.hi), pk.parked.in, pk.parked.out)));
            const bool on = near_enough;       // (every car while its level is drawn: measured at the shopping centre, the 31 beyond 60 m cost 0.07 ms - their index levels and the batcher see to it)
            if (on != c.on) { c.on = on; changed = true; }
        }
        if (changed) {
            ++eng.hw_gen_;
            P.now.clear();
            if (drawn >= 0) {
                const uint32_t want = (1u << drawn) | (det << 8) | (pk.levels[size_t(drawn)].merged ? 1u << 16 : 0u);
                for (const auto& T : P.streams)
                    if (T.stage == Stage::In) for (const uint32_t j : T.direct) {
                        const auto& p=T.parts[j];
                        if (!(p.mask & want) || (p.pole>=0 && P.pole_down[size_t(p.pole)]) || (p.zone>=0 && !P.zones[size_t(p.zone)].on) || (p.prop >= 0 && !P.prop_shown[size_t(p.prop)])) continue;
                        if (p.hawser) for (const auto& link:T.moorings) P.now.push_back(&link);
                        else P.now.push_back(&p.g);
                    }
                for (const auto& c : P.cars)
                    if (c.on) for (uint32_t i = 0; i < c.count && c.first + i < P.car_insts.size(); ++i) P.now.push_back(&P.car_insts[c.first + i]);
                if (plots_on) {
                    const bool rooms_in = P.rooms_stream >= 0 && P.streams[size_t(P.rooms_stream)].stage == Stage::In;
                    for (size_t k = 0; k < P.plots.size(); ++k) {
                        const auto& Q = P.plots[k];
                        if (Q.pole >= 0 && P.pole_down[size_t(Q.pole)]) continue;
                        const std::array<int, 2>& own = P.near_stream[size_t(pk.plots[k].design)];
                        auto run = [&](int role, int direction=0) {
                          if (role <= kProps && own[role] < 0) return;
                          std::vector<PackageStreamState::Inst>& v = role == kRooms ? P.room_insts : role <= kProps ? P.streams[size_t(own[role])].insts : P.insts;
                          for (uint32_t i = 0; i < Q.count[role] && Q.first[role] + i < v.size(); ++i) {
                            auto& g=v[Q.first[role]+i].g;
                            if (direction<0 && g.tex_albedo==-3) continue;
                            g.plot_start=Q.transition; g.plot_direction=direction;
                            if (!g.apartment_bit || (Q.units & g.apartment_bit)) P.now.push_back(&g);
                        } };
                        auto shell = [](int l){ return l==0 ? kShell : l==1 ? kPlain : kBox; };
                        run(shell(Q.level),Q.previous>=0 ? 1 : 0);
                        if (Q.previous>=0) run(shell(Q.previous),-1);
                        if (Q.props) run(kProps);
                        if (Q.rooms && rooms_in) run(kRooms);
                    }
                }
            }
            if (P.log) {
                size_t tr = 0; int cars = 0;
                for (const CastleMeshGpu* g : P.now) tr += g->mesh.index_count / 3;
                for (const auto& c : P.cars) cars += c.on ? 1 : 0;
                std::string dn;
                for (size_t k = 0; k < pk.details.size(); ++k) if ((det >> k) & 1u) dn += " + " + pk.details[k].name;
                for (const auto& Z : P.zones) if (Z.on) dn += " + " + Z.set;
                if (plots_on) {
                    int n[3] = {}, np = 0, nr = 0;
                    for (const auto& Q : P.plots) { ++n[std::clamp(Q.level, 0, 2)]; np += Q.props; nr += Q.rooms; }
                    dn += " - plots whole " + std::to_string(n[0]) + ", plain " + std::to_string(n[1]) + ", boxes " + std::to_string(n[2]) + "; props of " + std::to_string(np) + ", rooms of " + std::to_string(nr);
                }
                log::infof("[place %s] drawn at %.0f m from the plot: level %s%s, %d parked cars: %zu parts, %zu triangles before their own levels and distances",
                           pk.id.c_str(), double(d), drawn >= 0 ? pk.levels[size_t(drawn)].name.c_str() : "(nothing in yet)", dn.c_str(), cars, P.now.size(), tr);
            }
        }
        // the night: lit glass on the coarse models, the walls inside, the lamps' heads (the manifest's `night`)
        if (std::abs(night - P.night) > 0.01f || (night != P.night && (night == 0.0f || night == 1.0f))) {
            P.night = night;
            for (auto& T : P.streams)
                for (auto& p : T.parts) {
                    if (p.glow == Material::kWindow) p.g.emissive = night > 0.01f ? glm::vec4(p.night_v * night, 2.0f) : glm::vec4(0.0f);
                    else if (p.glow == Material::kRoom) p.g.emissive = glm::vec4(p.own + p.night_v * night, 0.0f);
                    else if (p.glow == Material::kLamp) p.g.emissive = glm::vec4(p.own * glm::mix(p.night_v.x, p.night_v.y, night), 1.25f);      // (a lamp that is off is a pale lens)
                }
            // (the plots: the lit windows of the plain and box models; the shell's walls and ceilings through its glass)
            std::vector<std::vector<PackageStreamState::Inst>*> all{ &P.insts, &P.room_insts };
            for (auto& T : P.streams) if (!T.insts.empty()) all.push_back(&T.insts);
            for (auto* v : all)
                for (auto& i : *v) {
                    if (i.night == Material::kWindow) i.g.emissive = night > 0.01f ? glm::vec4(i.night_v * night, 2.0f) : glm::vec4(0.0f);
                    else if (i.night == Material::kRoom) i.g.emissive = glm::vec4(i.own + i.night_v * night, 0.0f);
                    else if (i.night == Material::kLamp) i.g.emissive = glm::vec4(i.own * glm::mix(i.night_v.x, i.night_v.y, night), 1.25f);
                }
        }
    }
    pkg_tiers_tick(upload_ms);
    TierPool::tick(eng, upload_ms);      // (the aircraft: state/tier_pool.h)
    dir.turns.used(std::max(turn_ms-upload_ms, 0.0));
    if (eng.tier_pool_) nearest_work=std::min(nearest_work, eng.tier_pool_->waiting());
    if (!S.tier_ready.empty()) nearest_work=std::min(nearest_work, S.tier_ready.back().d);      // (tiers read and waiting for the card are work too)
    if (nearest_work<1e8f) dir.turns.want(director::kPackages, nearest_work); else dir.turns.idle(director::kPackages);
    if (S.lists_dirty || S.lists_serial != serial) pkg_lists_sync();      // (a sidecar came, or the chart changed outside globe_enter)
    // ON-DEMAND DOWNLOAD (engine/place_fetch.h, 2026-12-10): the nearest packages of a remote that are within reach and not
    // here, two at a time, on workers - the manifest and every file it names, checked; then the sidecar as any package's
    if (!want_fetch.empty() && S.fetching < 2) {
        std::sort(want_fetch.begin(), want_fetch.end());
        for (const auto& wf : want_fetch) {
            if (S.fetching >= 2) break;
            PackageStreamState::Pkg& P = S.pkgs[wf.second];
            P.fetching = true; ++S.fetching;
            P.side = PackageStreamState::kSideReading;
            // STEP 1 (place_fetch.h): its manifest, its small files and its far stand-in - the files the index names -, unless
            // the cache has them in this version already; then its sidecar, as any package's. All on the worker: the frame
            // thread asks nothing of the folder.
            P.side_job = std::async(std::launch::async, [id = P.id, base = P.base, root = P.root, dist = wf.first, version = P.version, far_files = P.far_files]() {
                jobs::Background bg;
                const auto t0 = std::chrono::steady_clock::now();
                std::string err; uint64_t bytes = 0; int why = 0;
                if (!place_fetch::ensure_standin(std::filesystem::u8path(root).filename().string(), root, version, far_files, &err, &bytes, &why)) {
                    log::warnf("[fetch] %s: not fetched - %s", id.c_str(), err.c_str());
                    SideData F; F.fetch_failed = true; F.fetch_why = why;
                    return F;
                }
                if (bytes) {
                    log::infof("[fetch] %s: its stand-in and small files, %.1f KB, fetched in %.1f ms on a worker (%.0f m from its plot)", id.c_str(), double(bytes) / 1024.0,
                               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), double(dist));
                    uint64_t freed = 0;
                    if (const size_t n = place_fetch::evict(&freed)) log::infof("[fetch] the cache is over its bound: %zu folders used longest ago deleted (%.1f MB)", n, double(freed) / 1048576.0);
                }
                SideData D = p_side_read(id, base, true);
                D.have = place_fetch::have(root, version);
                return D;
            });
        }
    }
    if (S.cost_log) {
        S.cost_ns += std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t_poll).count();
        S.cost_active += n_active;
        if (++S.cost_frames >= 600) {
            log::infof("[packages] cost: %.1f microseconds a frame on the frame thread, %.1f packages within reach of %zu in the level (the last %d frames)",
                       S.cost_ns / 1000.0 / S.cost_frames, double(S.cost_active) / S.cost_frames, S.pkgs.size(), S.cost_frames);
            S.cost_ns = 0.0; S.cost_frames = 0; S.cost_active = 0;
        }
    }
}

void PackagesSys::ar_parked(arhud::Scan& scan) const {
    if (!eng.pkgs_) return;
    // Same order as residential.cpp kCarDirs, muscle is a separate model.
    static constexpr int models[] = {npc::kSaloon,npc::kHatchback,npc::kEstate,npc::kSuv,npc::kPickup,npc::kMuscle};
    for (const auto slot : eng.pkgs_->active) {
        const auto& p = eng.pkgs_->pkgs[slot];
        if (p.drawn < 0 || p.cars.empty()) continue;
        for (const auto& c : p.cars) {
            if (!c.on || c.cleared || unsigned(c.kind) >= std::size(models)) continue;
            scan.consider(p.to_chart(c.pos) + glm::vec3(0,.82f,0),models[c.kind],-1,0.f);
        }
    }
}

// THE CARS IN THE BAYS CAN BE DRIVEN (2026-12-25; jeep.cpp parked_access): which stands there, and its leaving.
static constexpr int kBayKinds[] = { npc::kSaloon, npc::kHatchback, npc::kEstate, npc::kSuv, npc::kPickup, npc::kMuscle };      // (residential.cpp kCarDirs)
bool PackagesSys::pkg_parked_id(uint32_t id, ParkedCar& out) const {
    const size_t slot = id >> 12, i = id & 4095u;
    if (!eng.pkgs_ || slot >= eng.pkgs_->pkgs.size() || i >= eng.pkgs_->pkgs[slot].cars.size()) return false;
    const auto& P = eng.pkgs_->pkgs[slot];
    const auto& c = P.cars[i];
    if (!c.on || c.cleared || unsigned(c.kind) >= std::size(kBayKinds)) return false;
    out = { P.to_chart(c.pos), c.yaw, kBayKinds[c.kind], id };
    return true;
}
bool PackagesSys::pkg_parked(glm::vec3 at, float reach, ParkedCar& out) const {
    if (!eng.pkgs_ || !globe::current().home) return false;
    bool any = false;
    for (const auto slot : eng.pkgs_->active) {
        const auto& P = eng.pkgs_->pkgs[slot];
        if (P.drawn < 0) continue;
        for (size_t i = 0; i < P.cars.size() && i < 4096; ++i) {
            if (!P.cars[i].on) continue;
            const float d = glm::distance(P.to_chart(P.cars[i].pos), at);
            if (d < reach && pkg_parked_id((uint32_t(slot) << 12) | uint32_t(i), out)) { reach = d; any = true; }
        }
    }
    return any;
}
bool PackagesSys::pkg_parked_take(glm::vec3 at, glm::vec3& paint) {
    if (!eng.pkgs_ || !globe::current().home) return false;
    PackageStreamState& S = *eng.pkgs_;
    for (auto& P : S.pkgs) for (size_t i = 0; i < P.cars.size(); ++i) {
        auto& c = P.cars[i];
        if (c.taken || glm::distance(P.to_chart(c.pos), at) > 1.0f) continue;
        c.taken = c.cleared = true;
        paint = c.paint;
        if (c.in_space) { c.in_space = false; if (npc::VehicleSpace* V = vspace_ptr()) V->drop(npc::vs_key(npc::VSys::Hazard, P.car_key + uint32_t(i))); }
        // (its box shrinks to a point under the ground: the set keeps its numbering - glass.cpp names boxes by it)
        const auto gone = [&](std::vector<collision::AABB>& v) {
            for (auto& b : v) if (b.max == c.hi && b.min == c.lo + glm::vec3(0.0f, 0.15f, 0.0f)) b.min = b.max = c.lo - glm::vec3(0.0f, 60.0f, 0.0f);
        };
        gone(P.cols); gone(S.cols); ++S.cols_gen;
        return true;
    }
    return false;
}

void PackagesSys::pkg_stream_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!eng.pkgs_) return;
    for (const uint32_t k : eng.pkgs_->active) { const auto& P = eng.pkgs_->pkgs[k]; out.insert(out.end(), P.now.begin(), P.now.end()); }
}

// A package's colliders by its id (they are in the level's own list too; this is the place's set alone - for the
// aircraft's crash test over the airfield, say). Empty when there is no such package. (Home coordinates: its code's.)
const std::vector<collision::AABB>& PackagesSys::place_colliders(const char* id) const {
    static const std::vector<collision::AABB> none;
    if (!eng.pkgs_ || !globe::current().home) return none;
    for (const auto& P : eng.pkgs_->pkgs) if (P.id == id) return P.cols;
    return none;
}
// THE PACKAGES' COLLIDERS IN THE CHART THE ENGINE IS IN. In home's chart the set itself; in another (2026-12-10: places
// in any chart) a copy, each box carried by its package's frame (the box round the turned box: a chart's axes are turned
// against home's by under a degree a hundred kilometres out), made when the chart or the set changed - the same numbering
// as the set (glass.cpp names a sheet's box by it).
const std::vector<collision::AABB>& PackagesSys::pkg_colliders() const {
    static const std::vector<collision::AABB> none;
    if (!eng.pkgs_) return none;
    PackageStreamState& S = *eng.pkgs_;
    if (globe::current().home) return S.cols;
    const uint64_t gen = pkg_colliders_gen();
    if (S.chart_gen != gen) {
        S.chart_gen = gen;
        S.cols_chart.resize(S.cols.size());
        for (size_t i = 0; i < S.cols.size(); ++i) {
            PackageStreamState::Pkg& P = S.pkgs[i < S.cols_owner.size() ? S.cols_owner[i] : 0];
            if (P.serial != globe::chart_serial()) PackageStreamState::frame(P);
            CastleMeshGpu g;
            PackageStreamState::place_part(g, P.X, P.X, S.cols[i].min - P.base, S.cols[i].max - P.base);
            S.cols_chart[i] = { g.bmin, g.bmax };
        }
    }
    return S.cols_chart;
}
const std::vector<collision::AABB>& PackagesSys::pkg_colliders_own() const {
    static const std::vector<collision::AABB> none;
    return eng.pkgs_ ? eng.pkgs_->cols : none;
}
// A glass sheet's box among the packages' colliders (render/glass.cpp): moved (a burst sheet's goes away; a part given
// back puts it back) and kept out of the physics' group while it is glass that was looked at.
void PackagesSys::pkg_glass_collider(size_t i, const collision::AABB& box, bool glass) {
    if (!eng.pkgs_ || i >= eng.pkgs_->cols.size()) return;
    PackageStreamState& S = *eng.pkgs_;
    S.cols[i] = box;
    if (S.cols_glass.size() < S.cols.size()) S.cols_glass.resize(S.cols.size(), 0);
    S.cols_glass[i] = glass ? 1 : 0;
    ++S.cols_gen;
}
// SEE-THROUGH COLLIDERS (2026-12-10): a box of a sidecar's `box .. see` line - a chain-link fence's mesh, a railing - is
// solid for walkers and cars (it is in the physics' group as any box) but not for sight (VulkanEngine::sight_clear, the
// armed people's eyes). Is p (a ray's hit) on one? Then how far along dir to its far side.
bool PackagesSys::pkg_see_through(glm::vec3 p, glm::vec3 dir, float& through) const {
    if (!eng.pkgs_ || eng.pkgs_->cols_see.empty()) return false;
    const std::vector<collision::AABB>& cl = pkg_colliders();
    constexpr float kOn = 0.03f;      // (a hit lies on the box's face: within this of it)
    for (const uint32_t i : eng.pkgs_->cols_see) {
        if (i >= cl.size()) continue;
        const collision::AABB& b = cl[i];
        if (p.x < b.min.x - kOn || p.y < b.min.y - kOn || p.z < b.min.z - kOn || p.x > b.max.x + kOn || p.y > b.max.y + kOn || p.z > b.max.z + kOn) continue;
        float t = 1e9f;      // (the ray's exit from the box)
        for (int a = 0; a < 3; ++a) {
            if (std::abs(dir[a]) < 1e-6f) continue;
            t = std::min(t, ((dir[a] > 0.0f ? b.max[a] : b.min[a]) - p[a]) / dir[a]);
        }
        through = std::max(t, 0.0f);
        return true;
    }
    return false;
}
bool PackagesSys::pkg_collider_see(size_t i) const {      // (the navmesh: no cover behind it - nav_glue.cpp)
    if (!eng.pkgs_) return false;
    for (const uint32_t k : eng.pkgs_->cols_see) if (k == i) return true;
    return false;
}
// (what asks the set again when this changes: a sidecar came, glass changed, or the chart did)
uint64_t PackagesSys::pkg_prop_gen() const { return eng.pkgs_ ? eng.pkgs_->prop_gen : 0u; }
uint64_t PackagesSys::pkg_colliders_gen() const { return eng.pkgs_ ? eng.pkgs_->cols_gen + (uint64_t(globe::chart_serial()) << 32) : 0u; }
// Whether the package's nearest level is what is drawn of it now (its own code asks: its lamps, its sounds).
bool PackagesSys::place_drawn_near(const char* id) const {
    if (!eng.pkgs_) return false;
    for (const uint32_t k : eng.pkgs_->active) if (eng.pkgs_->pkgs[k].id == id) return eng.pkgs_->pkgs[k].drawn == 0;
    return false;
}

// (eye and what is returned: the chart's; each package's lists are in its own terms, carried by its frame)
void PackagesSys::pkg_stream_lamps_near(glm::vec3 eye_c, float reach, std::vector<glm::vec3>& out, std::vector<float>& power, std::vector<glm::vec3>* in_rooms) const {
    if (!eng.pkgs_) return;
    for (const uint32_t k : eng.pkgs_->active) {
        const auto& P = eng.pkgs_->pkgs[k];
        if (P.side != PackageStreamState::kSideIn) continue;
        const glm::vec3 eye = P.to_home(eye_c);
        if (PackageStreamState::box_distance(P, 0, eye) > reach) continue;
        for (size_t li = 0; li < P.lamps.size(); ++li) if (!P.lamp_off[li] && glm::distance(P.lamps[li], eye) < reach) { out.push_back(P.to_chart(P.lamps[li])); power.push_back(P.lamp_power[li]); }
        // (`roomlights .. night`: the lamps inside as lanterns, only at night, while the nearest level is drawn - a yard's cabins)
        if (P.p->roomlights && P.p->room_night && P.drawn == 0)
            for (size_t li = 0; li < P.room_lights.size(); ++li) if (const glm::vec4& p = P.room_lights[li]; P.room_light_shown(li) && glm::distance(glm::vec3(p), eye) < std::min(reach, P.p->room_fade1)) { out.push_back(P.to_chart(glm::vec3(p))); power.push_back(P.room_power[li]); }
        // (`roomlights .. day`: by night the room lamps are lamps in rooms - the caller gives them a lantern's light, kept low)
        if (in_rooms && P.p->roomlights && P.p->room_day && P.drawn == 0)
            for (size_t li = 0; li < P.room_lights.size(); ++li) if (const glm::vec4& p = P.room_lights[li]; P.room_light_shown(li) && glm::distance(glm::vec3(p), eye) < std::min(reach, P.p->room_fade1)) in_rooms->push_back(P.to_chart(glm::vec3(p)));
    }
}

// The lamps inside (`roomlights`), day and night, while the nearest level is drawn: each fades out between the
// manifest's two distances. Returns whether it added any to `out` (a spot goes into the lamp list itself).
bool package_whole(const std::string& id) { return whole_now().count(id) != 0; }

bool PackagesSys::pkg_stream_room_lights(glm::vec3 eye_c, std::vector<glm::vec4>& out) const {
    if (!eng.pkgs_) return false;
    if (eng.pfx_) eng.pfx_->day_room_now = 0.0f;
    static const bool dark = std::getenv("VIBE_TEST_ROOMS_DARK") != nullptr;      // VIBE_TEST_ROOMS_DARK=1: no lamp inside burns - what is still seen in a closed room is light that leaked in
    if (dark) return false;
    bool any = false;
    const bool spots = light_port_pick_on(eng.rt_.lp_lamp_pick);
    for (const uint32_t k : eng.pkgs_->active) {
        const auto& P = eng.pkgs_->pkgs[k];
        if (P.side != PackageStreamState::kSideIn) continue;
        const Package& pk = *P.p;
        if (!pk.roomlights || P.drawn != 0 || P.room_lights.empty()) continue;
        if (pk.room_night && (pk.room_near <= 0.0f || P.night > 0.01f)) continue;      // (`night`: they are lanterns - pkg_stream_lamps_near)
        if (pk.room_day && P.night > 0.01f) continue;      // (`day`: by night they are lamps in rooms - pkg_stream_lamps_near)
        const glm::vec3 eye = P.to_home(eye_c);
        const glm::vec4 b = P.boxes[size_t(pk.room_box)];
        const float site_distance = pkg_levels::rect_distance(eye.x, eye.z, b.x, b.y, b.z, b.w);
        const float fade1 = pk.room_night ? pk.room_near : pk.room_fade1, fade0 = pk.room_night ? 0.65f * pk.room_near : pk.room_fade0;      // (`night near <m>`: by day, only that near)
        if (site_distance > fade1) continue;
        for (size_t li = 0; li < P.room_lights.size(); ++li) {
            const int with = P.light_prop.empty() || P.prop_pose.empty() ? -1 : P.light_prop[li];      // (it goes with a moving part: where that is now)
            glm::vec4 l = P.room_lights[li];
            if (with >= 0) l = glm::vec4(P.base + glm::vec3(P.prop_pose[size_t(with)] * glm::vec4(glm::vec3(l) - P.base, 1.0f)), l.w);
            const glm::mat3 turn = with < 0 ? glm::mat3(P.X) : glm::mat3(P.X) * glm::mat3(P.prop_pose[size_t(with)]);
            const auto& cone = P.room_cones[li];
            const bool flood = cone.reach > kRoomSpotReach;
            // Fade a field's floodlights together so the far goal stays lit from the opposite stand.
            const float dd = flood ? glm::length(glm::vec2(site_distance, eye.y - l.y)) : glm::distance(eye, glm::vec3(l));
            // (`roomlights <f0> <f1> near <m>`: the windows' sky light only for an eye in the room or at its door - a room
            //  as dark behind an open door as the eye outside in the sun sees it; its lamps keep their own distances)
            const float sky_near = !pk.room_night && pk.room_near > 0.0f && (cone.kind == 2 || cone.kind == 4)
                                 ? 1.0f - glm::smoothstep(0.65f * pk.room_near, pk.room_near, dd) : 1.0f;
            if (sky_near <= 0.0f) continue;
            // (a plot nobody is home in - place_plots.h home - is dark at night, until somebody walks into it)
            if (const int pi = P.room_light_plot[li]; pi >= 0 && P.night > 0.5f && !plots::home(pi) && plots::box_distance(eye, P.plots[size_t(pi)].rlo, P.plots[size_t(pi)].rhi) > 2.0f) continue;
            if (dd >= fade1) continue;
            // (`lightin .. night`: off by day - a room whose glass is seen from outside; the tower's apartment glowed by day)
            const uint8_t kind = cone.kind;
            // (one that rides along - a train's, a cable car's - burns all day, but by day only for who is in it or beside it: nobody sees it from further off,
            //  and the first lamp of a day's picture costs the lighting 0.9 ms)
            const float aboard = kind == 1 && P.night < 0.5f ? with < 0 ? 0.0f : 1.0f - glm::smoothstep(12.0f, 20.0f, dd) : 1.0f;
            if (aboard <= 0.0f) continue;
            if (!P.room_light_shown(li)) continue;      // (in a `zone`: only while it is drawn)
            float w = l.w * sky_near * aboard * (1.0f - glm::smoothstep(fade0, fade1, dd));
            if (!npc::shop::open(eng.rt_.time_of_day) && npc::shop::inside(glm::vec3(l))) w*=.12f;
            // (`lightin .. sky`, "towerlight" 2026-12-14: A WINDOW'S SKY LIGHT - a soft spot just inside the glass, aimed into
            //  the room, of the sky's colour, as strong as the day is: the sky seen through a big window lights a room far more
            //  than the few bounce rays that find it - a sky portal. Off at night. place_package.h RoomLamp)
            if (kind == 2 || kind == 4) {
                w *= 1.0f - P.night;
                // (a room with a window WALL - it has a `sky cast` lamp - and the eye in it: no indoor darkening by day, post_fx.cpp)
                if (kind == 4) {
                    auto in = [&](const auto& z, glm::vec3 p) { return glm::all(glm::greaterThan(p, z.lo - 0.3f)) && glm::all(glm::lessThan(p, z.hi + 0.3f)); };
                    for (const auto& z : P.zones) if (in(z, eye) && in(z, glm::vec3(l))) { if (eng.pfx_) eng.pfx_->day_room_now = 1.0f - P.night; break; }
                }
                if (w <= 0.01f || !spots || li >= P.room_spots.size() || P.room_spots[li].w < -1.0f) continue;
                const glm::vec3 ax = glm::normalize(turn * glm::vec3(P.room_spots[li]));
                // ("aptfix" 2026-12-14, the owner on the RR path: "the light on the wall flickers a bit, mainly opposite the window")
                // A sky portal is a LIGHT SPRITE, as `wash`: unshadowed, never in the list's random pick, summed exactly. Five
                // shadowed 0.5 m sources a few metres from a pale wall gave it a soft shadow from a few rays a pixel and a pick
                // that changed from frame to frame - noise the denoiser could not hold still. A window's daylight has no
                // sharp shadows to lose. VIBE_TEST_SKY_OLD=<frame>: the old shadowed lamps until that frame (a before / after).
                static const long long sky_old = [] { const char* e = std::getenv("VIBE_TEST_SKY_OLD"); return e ? std::atoll(e) : -1LL; }();
                const bool sprite = kind == 2 && (sky_old < 0 || eng.frame_number_ >= uint64_t(sky_old));      // (`sky cast`: a real lamp with a shadow - place_package.h RoomLamp::cast)
                light_list_add_room_spot(P.to_chart(glm::vec3(l)), w * kRoomLampPower, ax, cone.inner, P.room_spots[li].w,
                                         sky_portal_tint(eng.last_sky_rgb_), kSkyPortalSize, sprite);
                continue;
            }
            if (kind == 3) {      // (`lightin .. wash`: a cove's glow on the ceiling - a light sprite, state/lights.h)
                if (!spots || li >= P.room_spots.size() || P.room_spots[li].w < -1.0f) continue;
                const glm::vec3 ax = glm::normalize(turn * glm::vec3(P.room_spots[li]));
                light_list_add_room_spot(P.to_chart(glm::vec3(l)), w * kRoomLampPower, ax, cone.inner, P.room_spots[li].w,
                                         glm::vec3(1.0f), -1.0f, true);
                continue;
            }
            // (a SPOT - `lightin .. spot`, place_package.h RoomLamp: straight into the lamp list with its axis and cone,
            //  state/lights.h light_list_add_room_spot; without the list's pick - VIBE_OLD_LIGHTS, lp_lamp_pick off - it
            //  goes with the others as an all-round lamp, as before 2026-12-10)
            if (li < P.room_spots.size() && P.room_spots[li].w >= -1.0f && spots) {
                const glm::vec3 ax = glm::normalize(turn * glm::vec3(P.room_spots[li]));
                light_list_add_room_spot(P.to_chart(glm::vec3(l)), w * kRoomLampPower, ax, cone.inner, P.room_spots[li].w,
                                         flood && !cone.warm ? glm::vec3(.92f,1.04f,1.22f) : cone.film >= 0 ? cone.colour * eng.sys<LiveScreensSys>().light(cone.film) : cone.colour,
                                         flood ? .29f : -.1f, cone.glow, cone.reach);
                continue;
            }
            out.push_back(glm::vec4(P.to_chart(glm::vec3(l)), w)); any = true;
        }
    }
    return any;
}

// A PACKAGE THAT ARRIVES WHILE THE GAME RUNS (a server's, fetched into `folder`): its record made and mounted, its
// level-file blocks taken into the level's registry (the whole level parsed again with them), what stands on the ground
// of its shapes' boxes told - the baked ground and the patch terrain's bounds, the grass, the woods' cells -, a slot and
// an index record made. Its sidecar and models then come as any package's: when the eye is within reach.
// 2026-12-10: THE SLOW HALF ON A WORKER - the folder's files read and the level parsed again (0.1 s in a level of 5 000
// places) by places::home_prepare; the frame thread only swaps the registry in (home_commit), tells the ground and makes
// the slot (pkg_arrive_poll). Arrivals queue: one is prepared at a time (each is parsed on top of the one before).
// NOT taken late: its roads (the network is built at start-up), its people (`nav`: the NPC world is populated once, and
// its agents are numbered for the network), the doors of its designs (hung at start-up, named on the wire).
struct VulkanEngine::PackageStreamState::Arrival {
    std::string folder;
    const place_package::Record* rec = nullptr;
    places::Prepared prep;
    bool parsed = false;
    std::string err;
    double worker_ms = 0.0;
};
bool PackagesSys::pkg_stream_arrive(const std::string& folder) {
    if (!eng.pkgs_) return false;
    eng.pkgs_->arriving.push_back(folder);
    return true;
}
void PackagesSys::pkg_arrive_poll() {
    PackageStreamState& S = *eng.pkgs_;
    if (S.arrival.valid() && S.arrival.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto t0 = std::chrono::steady_clock::now();
        std::unique_ptr<PackageStreamState::Arrival> A = S.arrival.get();
        if (!A->rec) { log::warnf("[packages] %s: did not arrive - %s", A->folder.c_str(), A->err.c_str()); return; }
        const place_package::Record* r = A->rec;
        if (A->parsed && !places::home_commit(A->prep)) {      // (cannot happen while arrivals are one at a time; then on the spot)
            std::string e;
            places::home_add(r->places_text, &A->prep.changed, &e);
        }
        if (!A->parsed && !r->places_text.empty()) log::warnf("[packages] %s: its places do not parse (%s) - it stands on the ground as it is", r->id.c_str(), A->prep.error.c_str());
        const globe::Chart home;
        bool under_grass = false;
        for (const glm::vec4& hb : A->prep.changed) {
            // (its boxes are in home coordinates; what is told lies in the player's chart. The woods of a village far from home stayed
            //  as they were, their trunks in the air over the levelled ground: 2026-12-27)
            glm::vec4 bx = hb;
            if (!globe::current().home) {
                bx = glm::vec4(1e30f, 1e30f, -1e30f, -1e30f);
                for (int k = 0; k < 4; ++k) {
                    const glm::dvec2 q = globe::to_chart(globe::current(), globe::to_planet(home, double((k & 1) ? hb.z : hb.x), double((k & 2) ? hb.w : hb.y)));
                    bx = glm::vec4(std::min(bx.x, float(q.x)), std::min(bx.y, float(q.y)), std::max(bx.z, float(q.x)), std::max(bx.w, float(q.y)));
                }
            }
            if (const glm::vec3 e = eng.player_.eye_position(); bx.x < e.x + 700.0f && bx.z > e.x - 700.0f && bx.y < e.z + 700.0f && bx.w > e.z - 700.0f) under_grass = true;
            eng.sys<TerrainDataSys>().regions_box_changed(bx.x, bx.y, bx.z, bx.w);
            eng.sys<PlantsSys>().wv_ground_changed(glm::vec2(0.5f * (bx.x + bx.z), 0.5f * (bx.y + bx.w)), 0.5f * glm::length(glm::vec2(bx.z - bx.x, bx.w - bx.y)) + 2.0f);
        }
        if (under_grass) eng.sys<PlantsSys>().wv_nf_refresh();      // (the grass round the eye stands on ground that changed)
        const bool placed = pkg_slot_add(r);
        if (const int at = placed ? pkg_slot_of(r->id) : -1; at >= 0) S.pkgs[size_t(at)].arrived = true;      // (its doors are hung when its sidecar is in: pkg_side_apply)
        S.asked_at = glm::vec3(1e9f);      // (the active set is asked for again)
        log::infof("[packages] %s arrived from %s: %zu ground shapes' boxes told, %s - %.1f ms on a worker (its files, the level of %zu places parsed again), %.2f ms on the frame thread",
                   r->id.c_str(), A->folder.c_str(), A->prep.changed.size(), placed ? "a slot and an index record made" : "NOT placed", A->worker_ms,
                   places::home().all().size(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    if (!S.arrival.valid() && !S.arriving.empty()) {
        std::string folder = std::move(S.arriving.front());
        S.arriving.erase(S.arriving.begin());
        S.arrival = std::async(std::launch::async, [folder, gone = std::move(S.gone)]() {
            jobs::Background bg;
            const auto t0 = std::chrono::steady_clock::now();
            auto A = std::make_unique<PackageStreamState::Arrival>();
            A->folder = folder;
            A->rec = place_package::add_folder(folder, &A->err);
            if (A->rec && !A->rec->places_text.empty()) A->parsed = places::home_prepare(A->rec->places_text, A->prep, gone);
            A->worker_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            return A;
        });
        S.gone.clear();
    }
    // (now and then: which of the late ones lie far behind)
    if (S.arrival.valid() || eng.sys<SectorsSys>().logic_time() < S.tidy_at) return;
    S.tidy_at = eng.sys<SectorsSys>().logic_time() + 2.0;
    const glm::vec3 eye = eng.player_.eye_position();
    const glm::dvec2 h = globe::to_chart(globe::Chart{}, globe::to_planet(globe::current(), double(eye.x), double(eye.z)));
    constexpr double kBehind = 42000.0;      // (well beyond where the sectors' plan asks for a place: systems/sectors.h)
    for (size_t i = 0; i < S.pkgs.size(); ++i) {
        const auto& P = S.pkgs[i];
        if (P.arrived && glm::distance(glm::dvec2(P.base.x, P.base.z), h) > kBehind && pkg_slot_drop(uint32_t(i))) break;      // (one a turn)
    }
}

void PackagesSys::pkg_stream_destroy() {

    if (!eng.pkgs_) return;
    eng.sys<SectorsSys>().stop();
    eng.sys<FarSectorsSys>().destroy();
    eng.sys<SectorPeopleSys>().stop();
    for (int id=0;id<gallery_targets::count;++id)
        if (eng.pkgs_->drops[id].body) eng.pkgs_->drops[id].stop(eng.physics_.get(),gallery_targets::session().panels[id]);
    gallery_targets::session().active=false;
    eng.sys<SpeedboatsSys>().boats_destroy();
    eng.sys<CargoShipSys>().cargo_ship_destroy();
    eng.sys<OutdoorSys>().outdoor_destroy();
    if (eng.env_) for (auto* port : {&eng.env_->yachts}) {
        if (eng.physics_ && *port) (*port)->release(*eng.physics_);
        port->reset();
    }
    PackageStreamState& S = *eng.pkgs_;
    place_fetch::cancel();      // (a fetch under way stops between two files; a request ends by its timeouts)
    if (S.arrival.valid()) S.arrival.wait();
    if (S.tier_job.valid()) S.tier_job.wait();
    { std::vector<CastleMeshGpu> g; for (auto& c : S.tier_coming) g.push_back(c.g); destroy_mesh_parts(g); S.tier_coming.clear(); }
    for (auto& P : S.pkgs) { if (P.side_job.valid()) P.side_job.wait(); if (P.rest_job.valid()) P.rest_job.wait(); }
    for (auto& P : S.pkgs)
        for (size_t si = 0; si < P.streams.size(); ++si) {
            auto& T = P.streams[si];
            if (T.blast) blast_solids::remove(p_blast_key(P.slot, si));
            if (T.job.valid()) T.job.wait();
            for (auto* v : { &T.parts, &T.building }) {
                std::vector<CastleMeshGpu> g;
                for (auto& p : *v) g.push_back(p.g);
                destroy_mesh_parts(g);
            }
        }
    for (auto& r : S.retired) destroy_mesh_parts(r.second);
    delete eng.pkgs_;
    eng.pkgs_ = nullptr;
}

// THE BLOCKS' TIERS (engine/chunk_store.h), once a frame: what is built is shown, what is read is put on the card within the
// packages' share of the frame (`ms` is what is left of it), and now and then every block is asked which tier it should have.
void PackagesSys::pkg_tiers_tick(double& ms) {
    PackageStreamState& S = *eng.pkgs_;
    using Stage = PackageStreamState::Stage;
    CPU_SCOPE("+pkg-tiers");
    const auto part_of = [&](uint32_t slot, uint32_t si, uint32_t j, uint32_t epoch) -> PackageStreamState::Part* {
        if (slot >= S.pkgs.size() || si >= S.pkgs[slot].streams.size()) return nullptr;
        auto& T = S.pkgs[slot].streams[si];
        return T.stage == Stage::In && T.epoch == epoch && j < T.parts.size() ? &T.parts[j] : nullptr;
    };
    // on the card and its ray-tracing structure built: it takes the place of the one before it
    if (!S.tier_coming.empty()) {
        std::vector<CastleMeshGpu> old;
        std::erase_if(S.tier_coming, [&](PackageStreamState::TierComing& c) {
            if (partblas::pending(c.g) || gpu_async_as_pending(uint64_t(c.g.mesh.vertex_buffer)) || gpu_async_as_pending(uint64_t(c.g.mesh.index_buffer))) return false;
            PackageStreamState::Part* p = part_of(c.slot, c.stream, c.part, c.epoch);
            if (!p) { old.push_back(c.g); return true; }      // (the place went meanwhile)
            old.push_back(p->g);
            auto& P = S.pkgs[c.slot];
            const auto& T = P.streams[c.stream];
            const chunks::Chunk& C = T.store->chunks[size_t(p->chunk)];
            if (p->car >= 0) {      // (the parked cars of the kind: copies of its parts in the parts' order)
                size_t nth = 0;
                for (const auto* q = T.parts.data(); q != p; ++q) nth += q->car == p->car;
                for (const auto& car : P.cars) if (car.kind == p->car && nth < car.count) take_tier(P.car_insts[car.first + nth], c.g, C, p->tier, c.tier);
            }
            take_tier(p->g, c.g, C, p->tier, c.tier);      // (where it is, its colours, its night: as they are now)
            p->tier = c.tier; p->coming = false;
            ++S.tier_swaps;
            return true;
        });
        if (!old.empty()) { S.retired.emplace_back(12, std::move(old)); ++eng.hw_gen_; }
    }
    // read: onto the card
    if (S.tier_job.valid() && S.tier_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) S.tier_ready = S.tier_job.get();
    if (!S.tier_ready.empty() && ms > 0.0) {
        const FrameBudget fb(ms);
        std::optional<GpuAsyncBatch> batch;
        std::vector<CastleMeshGpu> made;
        std::vector<char> compact;
        for (int n = 0; n < 12 && !S.tier_ready.empty() && (n == 0 || !fb.spent()); ++n) {
            PackageStreamState::TierAsk a = std::move(S.tier_ready.back());
            S.tier_ready.pop_back();
            PackageStreamState::Part* p = part_of(a.slot, a.stream, a.part, a.epoch);
            if (!p) continue;
            if (!a.ok) {      // (its file is gone or broken: the model is read again, which makes the file again - twice; then its blocks stay as they are)
                auto& T = S.pkgs[a.slot].streams[a.stream];
                p->coming = false;
                if (T.rereads < 2) { if (!T.reread) { T.reread = true; ++T.rereads; log::warnf("[chunks] %s: a block could not be read - the model is read again", T.store ? T.store->path.c_str() : "?"); } }
                else p->chunk = -1;
                continue;
            }
            if (!batch) batch.emplace(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);
            made.push_back(tier_mesh(p->g, a.a, [&](const Vertex* v, uint32_t nv, const uint32_t* i, uint32_t ni) { return create_mesh_from_data(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, v, nv, i, ni); }));
            compact.push_back(p->car < 0);      // (not a car kind's template: its copies take the structure field by field - state/part_blas.h)
            S.tier_coming.push_back({ a.slot, a.stream, a.part, a.epoch, a.tier, {} });
        }
        if (!made.empty()) {
            build_mesh_part_blas(made, true, &compact);
            for (size_t k = 0; k < made.size(); ++k) S.tier_coming[S.tier_coming.size() - made.size() + k].g = made[k];
        }
        batch.reset();
        ms = std::max(ms - fb.used_ms(), 0.0);
    }
    // asked: the blocks that should be finer first, the nearest first; then those that may be coarser
    if (S.tier_job.valid() || !S.tier_ready.empty() || eng.frame_number_ % 6 != 0) return;
    const director::Director& dir = director::the();
    PView view;
    view.half_h = 0.5f * float(eng.render_extent_.height); view.px_m = view.half_h * std::max(std::abs(eng.current_frame_view_.proj[1][1]), 0.1f);
    const glm::vec3 eye = eng.player_.eye_position();
    std::vector<PackageStreamState::TierAsk> finer, coarser;
    size_t n_tier[chunks::kTiers] = {};
    for (const uint32_t slot : S.active) {
        auto& P = S.pkgs[slot];
        std::array<float, 32> kind_d;      // (a kind's nearest parked car)
        kind_d.fill(1e9f);
        if (!P.cars.empty()) {
            const glm::vec3 pe = P.to_home(eye);
            const glm::vec3 way = P.to_home(eye + dir.lead) - pe;
            for (const auto& c : P.cars) if (c.on) { float& kd = kind_d[size_t(c.kind) % kind_d.size()]; kd = std::min(kd, director::swept_box(pe, way, c.lo, c.hi)); if (dir.second.on) kd = std::min(kd, director::box_distance(P.to_home(dir.second.at), c.lo, c.hi)); }
        }
        for (size_t si = 0; si < P.streams.size(); ++si) {
            auto& T = P.streams[si];
            if (T.stage != Stage::In || !T.store) continue;
            for (size_t j = 0; j < T.parts.size(); ++j) {
                auto& p = T.parts[j];
                if (p.chunk < 0) continue;
                ++n_tier[p.tier];
                if (p.coming) continue;
                const float d = (p.car >= 0 ? kind_d[size_t(p.car) % kind_d.size()] : std::min(director::swept_box(eye, dir.lead, p.g.bmin, p.g.bmax), dir.second.on ? director::box_distance(dir.second.at, p.g.bmin, p.g.bmax) : 1e9f)) / dir.room.scale;
                const int t = p_tier_at(T.store->chunks[size_t(p.chunk)], p.tier, p.g.ssdm, p.g.bmin, p.g.bmax, d, view);
                if (t == p.tier) continue;
                (t < p.tier ? finer : coarser).push_back({ slot, uint32_t(si), uint32_t(j), T.epoch, t, d, T.store, p.chunk, {}, false });
            }
        }
    }
    if (static const bool lg = std::getenv("VIBE_LOG_PLACES") != nullptr; lg && eng.frame_number_ % 600 == 0)
        log::infof("[chunks] blocks whole %zu, at a quarter %zu, at a sixteenth %zu; %zu changed so far", n_tier[0], n_tier[1], n_tier[2], S.tier_swaps);
    if (finer.empty() && coarser.empty()) return;
    const auto by_d = [](const auto& a, const auto& b) { return a.d < b.d; };
    std::sort(finer.begin(), finer.end(), by_d);
    std::sort(coarser.begin(), coarser.end(), by_d);
    constexpr size_t kAtOnce = 32;
    std::vector<PackageStreamState::TierAsk> ask;
    for (auto& a : finer) if (ask.size() < kAtOnce) ask.push_back(std::move(a));
    while (!coarser.empty() && ask.size() < kAtOnce) { ask.push_back(std::move(coarser.back())); coarser.pop_back(); }      // (the farthest first: the most to gain)
    for (const auto& a : ask) if (auto* p = part_of(a.slot, a.stream, a.part, a.epoch)) p->coming = true;
    std::reverse(ask.begin(), ask.end());
    const bool urgent = !finer.empty() && finer.front().d < 60.0f;
    S.tier_job = std::async(std::launch::async, [ask = std::move(ask), urgent]() mutable {
        jobs::Background bg(urgent ? jobs::Background::Nearby : jobs::Background::Normal);
        for (auto& a : ask) a.ok = a.store->read(a.chunk, a.tier, a.a);
        return std::move(ask);
    });
}

// THE PACKAGES AS THE NAVMESH SEES THEM (2026-12-10; people/nav_glue.cpp, src/nav): every package whose sidecar is in and
// whose manifest names a baked navmesh (`navmesh <file>`) - its folder, its frame in the chart, its plot (its own frame),
// and its parked cars (the bake has no cars: they are put on its mesh as obstacles), in the package's frame.
void PackagesSys::pkg_nav_list(std::vector<PkgNav>& out, bool probes) const {
    out.clear();
    if (!eng.pkgs_) return;
    for (const auto& P : eng.pkgs_->pkgs) {
        if (P.side != PackageStreamState::kSideIn || !P.p) continue;
        const std::string f = P.p->file_of("navmesh");
        if (f.empty()) continue;
        PkgNav n;
        n.id = P.id; n.root = P.root; n.navmesh = f; n.X = P.X;
        n.plot = glm::vec4(P.plot_box.x - P.base.x, P.plot_box.y - P.base.z, P.plot_box.z - P.base.x, P.plot_box.w - P.base.z);
        for (const auto& c : P.cars) n.cars.push_back(glm::vec4(c.pos - P.base, c.yaw));
        // (the line-up check: the tops of its widest colliders one can stand on - 1.5 m or more each way - in the chart)
        std::vector<std::pair<float, glm::vec3>> tops;
        if (probes) for (const collision::AABB& b : P.cols) {
            const glm::vec3 s = b.max - b.min;
            if (s.x >= 1.5f && s.z >= 1.5f) tops.push_back({ -s.x * s.z, P.to_chart(glm::vec3(0.5f * (b.min.x + b.max.x), b.max.y, 0.5f * (b.min.z + b.max.z))) });
        }
        std::sort(tops.begin(), tops.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
        for (size_t i = 0; i < tops.size() && i < 40; ++i) n.probes.push_back(tops[i].second);
        out.push_back(std::move(n));
    }
}

// THE PACKAGES AS THE PAINT SEES THEM (2026-12-11; render/paint.cpp, engine/paint.h): every package whose sidecar is in
// and whose manifest names its painted markings (`paint <file>`) - its folder, the file, its frame in the chart.
void PackagesSys::pkg_paint_list(std::vector<PkgPaint>& out) const {
    out.clear();
    if (!eng.pkgs_) return;
    for (const auto& P : eng.pkgs_->pkgs) {
        if (P.side != PackageStreamState::kSideIn || !P.p) continue;
        const std::string f = P.p->file_of("paint");
        if (f.empty()) continue;
        PkgPaint n;
        n.id = P.id; n.root = P.root; n.file = f; n.X = P.X;
        out.push_back(std::move(n));
    }
}

// THE PACKAGES' TRIANGLES IN A BOX (2026-12-10; people/talk.cpp "A CLEAR VIEW OF THE FACE"): a streamed place keeps no
// triangles in memory once they are on the GPU, and its colliders are boxes for walking (the blender on the bar's
// counter has none). Whoever needs the real surfaces near a point - the talk camera's sight rays - gets them from the
// model files again: the files of the streams that are IN, read on a worker, the triangles that touch lo .. hi kept
// (corners in the chart the engine is in, three a triangle). 40 MB of model is ~0.2 s there; the caller polls the future.
std::future<std::vector<glm::vec3>> PackagesSys::pkg_triangles_near(glm::vec3 lo, glm::vec3 hi) const {
    struct Job { std::string path; glm::vec3 lo, hi; glm::mat4 X; };      // (lo / hi: in the file's own frame - from the package's base)
    std::vector<Job> jobs;
    if (eng.pkgs_) for (const uint32_t k : eng.pkgs_->active) {
        const auto& P = eng.pkgs_->pkgs[k];
        if (P.side != PackageStreamState::kSideIn || !P.p) continue;
        // (the box in the package's frame: its eight corners taken there)
        glm::vec3 a(1e30f), b(-1e30f);
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 q = glm::vec3(P.Xi * glm::vec4((c & 1) ? hi.x : lo.x, (c & 2) ? hi.y : lo.y, (c & 4) ? hi.z : lo.z, 1.0f));
            a = glm::min(a, q); b = glm::max(b, q);
        }
        for (size_t si = 0; si < P.streams.size() && si < P.p->streams.size(); ++si)
            if (P.p->streams[si].kind == place_package::Stream::kFile && P.streams[si].stage == PackageStreamState::In) jobs.push_back({ P.streams[si].path, a, b, P.X });
    }
    return std::async(std::launch::async, [jobs = std::move(jobs)]() {
        jobs::Background bg;
        std::vector<glm::vec3> out;
        for (const Job& j : jobs)
            for (const auto& g : game::load_mesh_groups(j.path.c_str())) {
                const game::LevelMesh& m = g.mesh;
                for (size_t i = 0; i + 2 < m.idx.size(); i += 3) {
                    const glm::vec3 p0 = m.verts[m.idx[i]].p, p1 = m.verts[m.idx[i + 1]].p, p2 = m.verts[m.idx[i + 2]].p;
                    if (glm::any(glm::greaterThan(glm::min(p0, glm::min(p1, p2)), j.hi)) || glm::any(glm::lessThan(glm::max(p0, glm::max(p1, p2)), j.lo))) continue;
                    for (glm::vec3 p : { p0, p1, p2 }) out.push_back(glm::vec3(j.X * glm::vec4(p, 1.0f)));
                }
            }
        return out;
    });
}

}  // namespace vibe
