// Rock formations, the engine's side: the kit's meshes on the GPU, which formations are drawn
// at which level of detail, their colliders (the rule and the kit's file: rock_formations.cpp).
//
// STREAMED. The list of formations is a few numbers each (rockf::instances()). Once a frame
// (rockf_poll, from game_loop.cpp) every formation is given a level by its distance from the
// eye - level 0 within 55 m, 1 within 170 m, 2 within 900 m, none beyond (each a little further
// on the way out, so nothing flickers at a border). A piece's level is put on the GPU (mesh +
// ray-tracing structure) when a formation first wants it, one a frame, and given back when no
// formation has used it for fifteen seconds. What is drawn is a list of mesh parts that share
// the kit's buffers and carry the formation's place (CastleMeshGpu::xf) - the static mesh path
// draws, shadows and traces them like any other part (mesh_parts_now, castle_mesh.cpp), and
// the screen-space displacement pass moves their pixels (LevelMesh::ssdm).
// Home's chart only.
#include "engine/cut_roads.h"
#include "engine/sea_cliffs.h"
#include "engine/vk_engine/internal.h"
#include "engine/buried.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/physics_world.h"
#include "engine/jobs.h"
#include "engine/mesh_lod.h"
#include "engine/world_places.h"
#include "engine/cpu_prof.h"
#include <chrono>
#include <future>
#include "engine/vk_engine/state/rock_formations.h"
#include "engine/vk_engine/state/regions.h"
#include "engine/crater_stones.h"
#include "engine/cut_bank.h"
#include "engine/cliff_assets.h"
#include "engine/vk_engine/rock_sandstone.h"
#include "engine/highway.h"
#include "engine/airfield.h"
#include "engine/quarry.h"
#include "engine/terrain.h"
#include "engine/road.h"
#include "engine/road_clear.h"
#include "engine/globe.h"
#include "engine/water_course.h"
#include "engine/static_cells.h"
#include "engine/vk_engine/systems/story.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>

namespace vibe {

namespace {
constexpr uint32_t kIdleFrames = 900;                    // an unused level is given back after this
constexpr float kWalkReach = 14.0f;                      // ... and this near, the walker's triangles
constexpr float kWalkAhead = 48.0f;                      // ... which are made on a worker from this far out

// A LEVEL'S COARSER FORMS ARE MADE BEFORE IT IS (2026-12-01). make_mesh_part hashes the level's
// mesh and reads - the first time ever: makes - its levels of detail: 25 ms for a big rock, up
// to 110 ms new, on the game thread, for every level that came into range: the stalls of a drive
// along the river. A single background request prepares the visible piece
// without waiting behind unrelated long jobs during world startup.
struct LodPrep {
    std::future<game::LevelMesh> job;      // (the level unpacked, its coarser forms made)
    int  piece = -1, level = -1;
};
LodPrep g_prep;

// THE STONES AT THE WATERLINE (2026-11-29, the owner at the pool below the fall: "the water / foam is not
// going round those 2 stones"). A formation in the water was ONE obstacle - a circle of 0.75 x half its box
// round its middle - and a formation of two or three stones is a box of 5 - 6 m: the water parted round a
// 2.4 m circle centred between the stones and ran straight through the stones themselves. Here the
// formation's collision surface is cut at the water's surface: the points where its triangles' edges cross
// the plane, linked into islands (points within 20 cm: two stones a hand apart are two), each island its own obstacle - its middle and its
// size at the waterline. False: nothing crosses (the formation lies under the water or stands clear of it).
bool waterline_piers(const rockf::Inst& in, float ss, bool lg) {
    tricol::Mesh m;
    rockf::collision_mesh(in, m);
    std::vector<glm::vec2> pts;
    for (size_t t = 0; t + 2 < m.v.size(); t += 3)
        for (int e = 0; e < 3; ++e) {
            const glm::vec3 a = m.v[t + size_t(e)], b = m.v[t + size_t((e + 1) % 3)];
            if ((a.y - ss) * (b.y - ss) >= 0.0f) continue;
            const glm::vec3 p = glm::mix(a, b, (ss - a.y) / (b.y - a.y));
            pts.emplace_back(p.x, p.z);
        }
    if (pts.size() < 3) return false;
    if (pts.size() > 3000) {      // (a big piece: every k-th point is plenty for its outline)
        std::vector<glm::vec2> s;
        const size_t k = pts.size() / 3000 + 1;
        for (size_t i = 0; i < pts.size(); i += k) s.push_back(pts[i]);
        pts.swap(s);
    }
    // islands: union-find over the pairs nearer than 20 cm
    std::vector<int> par(pts.size());
    for (size_t i = 0; i < par.size(); ++i) par[i] = int(i);
    auto find = [&](int i) { while (par[size_t(i)] != i) { par[size_t(i)] = par[size_t(par[size_t(i)])]; i = par[size_t(i)]; } return i; };
    for (size_t i = 0; i < pts.size(); ++i)
        for (size_t j = i + 1; j < pts.size(); ++j)
            if (glm::dot(pts[i] - pts[j], pts[i] - pts[j]) < 0.2f * 0.2f) {
                const int a = find(int(i)), b = find(int(j));
                if (a != b) par[size_t(a)] = b;
            }
    std::vector<int> root(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) root[i] = find(int(i));
    bool any = false;
    std::vector<char> done(pts.size(), 0);
    for (size_t i = 0; i < pts.size(); ++i) {
        if (done[size_t(root[i])]) continue;
        done[size_t(root[i])] = 1;
        glm::vec2 lo(1e30f), hi(-1e30f);
        int n = 0;
        for (size_t j = 0; j < pts.size(); ++j)
            if (root[j] == root[i]) { lo = glm::min(lo, pts[j]); hi = glm::max(hi, pts[j]); ++n; }
        if (n < 3) continue;
        const glm::vec2 c = 0.5f * (lo + hi);
        float dm = 0.0f, dx = 0.0f;
        for (size_t j = 0; j < pts.size(); ++j)
            if (root[j] == root[i]) { const float d = glm::distance(pts[j], c); dm += d; dx = std::max(dx, d); }
        dm /= float(n);
        const float r = 0.5f * (dm + dx) * 0.95f;      // (between its mean and widest: an outline is seldom round)
        if (r < 0.08f) continue;
        river_pier_add(c, r);
        any = true;
        if (lg) log::infof("[piers]   a stone at the waterline (%.1f, %.1f) radius %.2f", c.x, c.y, r);
    }
    return any;
}
}

void RocksSys::rocks_of(const std::string& owner, std::vector<rockf::Guest> rocks) { rocks_wait[owner] = std::move(rocks); }

// Do rocks stand in the chart the engine is in? At home all of them; near the ground anywhere else on the planet the cliff walls, which
// are made from the ground alone. (2026-12-30: home only, till then - 16 km out every steep face was bare.)
static bool rockf_here() {
    static const bool home_only = std::getenv("VIBE_NO_FAR_CLIFFS") != nullptr;      // VIBE_NO_FAR_CLIFFS=1: rock walls on steep ground within home's 16 km only, as before 2026-12-30 (to compare)
    const globe::Chart& C = globe::current();
    return C.home || (!home_only && !C.high && C.site <= 0);
}

void RocksSys::rockf_poll() {
    static const bool off = std::getenv("VIBE_NO_ROCK_FORMATIONS") != nullptr;
    if (off) return;
    if (eng.rockf_) {
        for (auto it = eng.rockf_->retired.begin(); it != eng.rockf_->retired.end();) {
            if (--it->first > 0) { ++it; continue; }
            eng.sys<PackagesSys>().destroy_mesh_parts(it->second);
            it = eng.rockf_->retired.erase(it);
        }
    }
    if (!highway::ready() || !eng.scene_desc_set_ || !eng.launch_site_placed_ || eng.terrain_data_.heights.empty()) return;
    if (!eng.rockf_) eng.rockf_ = new RockfState();
    RockfState& R = *eng.rockf_;
    const bool at_home = globe::current().home;
    if (rockf_here() && R.chart != globe::chart_serial()) {
        // From one chart to the next by whole tiles: the walls stay where they are on the planet. After a flight in a high chart, or a jump
        // round the planet, nothing of the old ones is here - but home's guests come home by the tiles they lie away from it.
        const globe::Chart& C = globe::current();
        const bool chain = R.tiled || (R.at_home && at_home);
        rockf::cliff_rechart(C.tile - R.tile, false);
        if (!chain) rockf::cliff_rechart(glm::ivec2(0), true);
        if (!at_home) rockf::sand_leave();                      // (made from home's ground: thrown away when it comes)
        R.chart = globe::chart_serial(); R.tile = C.tile; R.tiled = true; R.at_home = at_home;
        R.all_dirty = R.fixed_dirty = R.force_draw = true;
        rockf_drop_colliders();
        ++eng.hw_gen_;                                          // (the ray-tracing structure holds their places)
    }
    if (!rockf_here()) {
        R.tiled = false;
        eng.sys<PlantsSys>().rock_plants_leave();
        if (!R.draw.empty()) { R.draw.clear(); R.tris = 0; std::fill(R.lod.begin(), R.lod.end(), rock_lod::State{}); ++eng.hw_gen_; }
        rockf_drop_colliders();
        // (a cliff cell still being made read the home chart's ground: it is dropped when it comes, else
        //  its walls - made on the ground of the chart left behind - were taken in back home)
        rockf::cliff_leave();
        rockf::sand_leave();
        return;
    }
    if (!R.tried) {
        R.tried = true;
        R.ok = rockf::load_kit(rockf::kBoulderKit);
        if (!R.ok) { log::warnf("[rocks] %s missing or not understood - no rock formations (tools/rocks/scan_boulders.py makes it)", rockf::kBoulderKit); return; }
        // the shore kit (cobbles, driftwood, shingle slabs) as a second kit after it (rock_formations.cpp place_shore)
        if (!std::getenv("VIBE_NO_SHORE_KIT") && !rockf::load_kit("assets/shore/shore.rockf", true))
            log::warnf("[rocks] assets/shore/shore.rockf missing or not understood - no shore kit (tools/shore/make_shore_kit.py makes it)");
        // the cliff walls' kit as a third (rock_cliffs.cpp: steep ground round the camera)
        if (!std::getenv("VIBE_NO_CLIFF_WALLS") && !rockf::load_cliff_kit(rockf::kScanKit))
            log::warnf("[rocks] %s missing or not understood - no cliff walls (tools/rocks/make_scan_cliffs.py makes it)", rockf::kScanKit);
        // the big river rocks as a fourth (rock_formations.cpp place_river_big_rocks; its bake follows the
        // cliffs' in rock_bake.cpp - only after a cliff kit that loaded, so the two orders agree)
        if (!std::getenv("VIBE_NO_RIVER_BIG_ROCKS") && (std::getenv("VIBE_NO_CLIFF_WALLS") || rockf::cliff_base() >= 0)) {
            int rb = -1;
            if (!rockf::load_kit("assets/rocks/river.rockf", true, &rb))
                log::warnf("[rocks] assets/rocks/river.rockf missing or not understood - the river's big rocks fall back to the kit's boulders (tools/rocks/make_formations.py --set river makes it)");
            // the water-worn rocks as a fifth (make_formations.py --set worn; rock_formations.cpp
            // place_river_worn: what stands by the river is smooth and banded). Its bake follows the
            // river rocks' (rock_bake.cpp), so only after them.
            else if (!std::getenv("VIBE_NO_WORN_ROCKS") && !rockf::load_kit("assets/rocks/worn.rockf", true))
                log::warnf("[rocks] assets/rocks/worn.rockf missing or not understood - no water-worn rocks by the river (tools/rocks/make_formations.py --set worn makes it)");
        }
        // the white sandstone as a sixth (rock_sandstone.cpp; make_formations.py --set sand). Its bake
        // follows the water-worn kit's (rock_bake.cpp), so only right after that kit.
        if (!std::getenv("VIBE_NO_SANDSTONE") && !rockf::kit().empty() && rockf::kit().back().name.rfind("worn_", 0) == 0 &&
            !rockf::load_sand_kit("assets/rocks/sand.rockf"))
            log::warnf("[rocks] assets/rocks/sand.rockf missing or not understood - no white sandstone (tools/rocks/make_formations.py --set sand makes it)");
        // the river's bluff as a seventh (--set banks; river_bluff.h): its bake follows the sandstone's
        if (!rockf::kit().empty() && rockf::kit().back().name.rfind("sand_", 0) == 0 && !rockf::load_bluff_kit("assets/river/banks.rockf"))
            log::warnf("[rocks] assets/river/banks.rockf missing or not understood - no bluff below the race circuit (tools/rocks/make_formations.py --set banks makes it)");
        // (the bakes were read long ago, in the same order: one kit more or less here, and every piece behind it wears another's relief)
        if (const int baked = int(eng.sys<RocksSys>().rock_bake_block().x + 0.5f); baked > 0 && baked != int(rockf::kit().size()))
            log::warnf("[rocks] %d pieces, but the bakes of %d: rocks wear the relief of others (rock_bake.cpp: the kits' order)", int(rockf::kit().size()), baked);
    }
    if (!R.ok) return;
    const rockf::Ground ground = [this](float x, float z) {
        return (std::abs(x) < 1020.0f && std::abs(z) < 1020.0f) ? eng.sample_terrain_height(x, z) : world_drawn_ground_height(x, z, eng.rt_.water_level, 9);
    };
    if (!R.env_ok) {
        rockf::Env& env = R.env;
        env.ground = ground;
        env.water = eng.rt_.water_level;
        env.level = [wl = eng.rt_.water_level](float x, float z) { return wl + water_level_off(x, z); };
        // (the old castle road alone: the highways' lines are asked for by the rule itself)
        auto road = std::make_shared<Road>(eng.castle_road_);
        road->with_highways = false;
        // (the keep-out, given the boxes to keep clear of: the world's own for the placement here; a
        //  copy of those round a cell for the cliff walls, made on a worker: rock_cliffs.cpp)
        R.keep_out = [road, ground](float x, float z, float r, const std::vector<collision::AABB>& boxes, const std::vector<std::string>* but) {
            // (the hand-made places that keep rocks off: levels/city/world/home.places, layer "rocks" -
            //  the castle, its car park, the station, the launch site, the airfield, the quarry
            //  were named here one by one; engine/world_places.h)
            if (rockf::bluff_covers(x, z, 0.35f * r)) return true;             // (the river's bluff is a wall of its own; the hill's rock closes up to its ends)
            const places::Registry& PL = places::home();
            static const int rocks_layer = PL.layer("rocks");
            glm::vec2 h(x, z);                                      // (the places and their woods lie in home's coordinates)
            if (!globe::current().home) {
                const globe::Ring& rg = globe::ring_now();
                if (world_site_clearing(x, z)) return true;
                if (rg.on) h = glm::vec2(rg.to_home(glm::dvec2(x, z)));
                // (a place far out says where nothing wild grows: no rock comes out of a cut slope between its houses either)
                if (rg.on && !but && PL.woods(h.x, h.y) < 0.05f) return true;
            }
            if (PL.blocking(rocks_layer, h.x, h.y, r, but)) return true;
            if (!road->empty() && (road->distance(x, z) < road->half_width + road->shoulder + 1.0f + r ||
                                   road->touches_paving(x,z,r))) return true;
            if (world_track_works(x, z, r + 1.0f)) return true;                // (nor on a cut track's earthwork: highway.h in_track_works)
            const float gy = ground(x, z);
            for (const collision::AABB& a : boxes) {                                                           // buildings, bridges, towers
                if (a.max.x - a.min.x > 400.0f || a.max.z - a.min.z > 400.0f || a.max.y < gy - 1.0f) continue;
                const float dx = std::max(std::max(a.min.x - x, x - a.max.x), 0.0f), dz = std::max(std::max(a.min.z - z, z - a.max.z), 0.0f);
                if (dx * dx + dz * dz < (r + 1.5f) * (r + 1.5f)) return true;
            }
            return false;
        };
        env.blocked = [this, ko = R.keep_out](float x, float z, float r) { return ko(x, z, r, eng.world_.aabbs, nullptr); };
        R.env_ok = true;
    }
    if (at_home && !rockf::placed()) {
        const rockf::Env& env = R.env;
        rockf::place(env);
        if (buried::on()) { buried::water(eng.rt_.water_level); buried::rocks(); }
        sea_rocks_draw(env.level(sea_cliffs::kRockMap[0] + 100.0f, sea_cliffs::kRockMap[1] + 500.0f) - 0.35f);
        R.lod.assign(rockf::instances().size(), rock_lod::State{});
        R.all_dirty = R.fixed_dirty = true;
        // The rocks in the water part the current (water_fx.cpp river_piers: the water shader's
        // pillow, wake and eddies round each, and the CPU's flow).
        for (const rockf::Inst& in : rockf::instances()) {
            // (2026-11-28, the owner: "make sure the water streams round the rocks, small ones too":
            //  any formation with its foot in the stream's water - the worn whalebacks by the bank, the
            //  small stones of the scree - not only those placed AS stream rocks)
            if (in.why == 13 || in.why == 15) continue;  // follows the shoreline, never a circular pier in the channel
            const float s_here = (in.why == 5 || in.why == 6) ? -1e9f : wc::stream_surface(glm::vec2(in.pos.x, in.pos.z), eng.rt_.water_level);
            const bool in_stream = s_here > -1e8f && in.lo.y < s_here - 0.05f;
            if (in.why == 8 || (in.why == 9 && in.lo.y < eng.rt_.water_level - 0.05f) || in_stream) {      // (a boulder at the edge with its feet in the river too)
                // (a stone in the stream whose top lies under the water: a round stone the water runs
                //  over - its top goes with it; rock_formations.cpp place_stream_boulders)
                // (2026-11-27: or the river's level - the rapids' ledges lie under it: rock_formations.cpp place_rapid_ledges)
                const float ss = std::max(wc::stream_surface(glm::vec2(in.pos.x, in.pos.z), eng.rt_.water_level),
                                          in.why == 8 ? eng.rt_.water_level + water_level_off(in.pos.x, in.pos.z) : -1e9f);
                const bool under = (in.why == 8 || in_stream) && ss > -1e8f && in.hi.y < ss;
                const bool lg = std::getenv("VIBE_LOG_PIERS") != nullptr;
                if (lg) log::infof("[piers] formation (%.1f, %.1f) why %d: box radius %.2f%s", in.pos.x, in.pos.z, int(in.why), 0.75f * 0.5f * std::max(in.hi.x - in.lo.x, in.hi.z - in.lo.z), under ? ", under the water" : "");
                // (standing out of the water: each of its stones where the surface cuts it - waterline_piers)
                if (!under && ss > -1e8f && waterline_piers(in, ss, lg)) continue;
                river_pier_add(glm::vec2(in.pos.x, in.pos.z), 0.75f * 0.5f * std::max(in.hi.x - in.lo.x, in.hi.z - in.lo.z), under ? in.hi.y : 1e5f);
            }
        }
    }
    sea_rocks_poll();
    // Placement appends the site-specific cut banks before either consumer takes a snapshot.
    if (R.kit.size() != rockf::kit().size()) R.kit.resize(rockf::kit().size());
    // The physics world's rock meshes: one per piece, built once on a worker thread.
    if (!R.phys_requested && eng.physics_) {
        R.phys_requested = true;
        std::vector<std::vector<glm::vec3>> pieces(rockf::kit().size());
        for (size_t p = 0; p < pieces.size(); ++p) rockf::collision_triangles(int(p), pieces[p]);
        eng.physics_->mesh_pieces_build_async(std::move(pieces));
    }
    // The cliff walls round the camera (rock_cliffs.cpp): their slots follow the fixed formations.
    // (made on a worker: the Env it gets copies the world's boxes round the cell - world_.aabbs
    //  changes on this thread while the vegetation streams)
    if (R.env_ok) {
        const rockf::CliffEnvFor env_for = [this, &R](glm::vec2 lo, glm::vec2 hi) {
            rockf::Env e = R.env;
            auto boxes = std::make_shared<std::vector<collision::AABB>>();
            for (const collision::AABB& a : eng.world_.aabbs)
                if (a.max.x > lo.x && a.min.x < hi.x && a.max.z > lo.y && a.min.z < hi.y) boxes->push_back(a);
            e.blocked = [ko = R.keep_out, boxes](float x, float z, float r) { return ko(x, z, r, *boxes, nullptr); };
            if (e.roads = rockf::cliff_roads(); e.roads) e.beside = [ko = R.keep_out, boxes, roads = e.roads](float x, float z, float r) { return ko(x, z, r, *boxes, &roads->ids); };
            return e;
        };
        if (at_home) for (const auto& [owner, rocks] : rocks_wait) {
            const size_t n = rockf::guests_set(owner, rocks);
            if (!rocks.empty()) log::infof("[rocks] %s: %zu of its %zu rocks stand", owner.c_str(), n, rocks.size());
            R.all_dirty = true;
        }
        if (at_home) rocks_wait.clear();
        { CPU_SCOPE("+rockf-cliff"); if (rockf::cliff_stream(env_for, eng.player_.eye_position())) R.all_dirty = true; }
        if (at_home) { CPU_SCOPE("+rockf-sand"); if (rockf::sand_stream(env_for, eng.player_.eye_position())) R.all_dirty = true; }      // (the white sandstone: rock_sandstone.cpp)
        // (once, at frame 1800: what the rule of engine/road_clear.h took off the roads - the home tile's boulders and
        //  the formations are all placed by then, the streamed cliff walls and sandstone round the eye so far)
        if (static bool told = false; !told && eng.frame_number_ >= 1800) {
            told = true;
            log::infof("[rocks] rocks removed from roads: %d (%s %d, %s %d, %s %d - the streamed ones so far)%s", road_clear::removed_total(),
                       road_clear::system_name(road_clear::kHomeRocks), road_clear::removed(road_clear::kHomeRocks),
                       road_clear::system_name(road_clear::kFormations), road_clear::removed(road_clear::kFormations),
                       road_clear::system_name(road_clear::kColumn), road_clear::removed(road_clear::kColumn),
                       road_clear::keep() ? " - VIBE_ROCKS_ON_ROADS: counted, but left standing" : "");
        }
    }
    // A CRATER takes the formations whose footing it blew away (crater_stones.h): the fixed list's for good, the sandstone's
    // slots as they are listed below. The cliff walls are made again on the new ground (cliff_ground_changed).
    const auto crater_gone = [](const rockf::Inst& in) {
        const float x = 0.5f * (in.lo.x + in.hi.x), z = 0.5f * (in.lo.z + in.hi.z), r = 0.5f * std::max(in.hi.x - in.lo.x, in.hi.z - in.lo.z);
        for (const CraterRec& c : crater_list_home()) if (crater_takes(c, x, z, r)) return true;
        return false;
    };
    if (static uint32_t last_id = 0; !crater_list_home().empty() && crater_list_home().back().id != last_id) {
        last_id = crater_list_home().back().id;
        const size_t n = rockf::take_out(crater_gone);
        if (n) log::infof("[crater] %zu rock formations gone", n);
        R.all_dirty = R.fixed_dirty = true;
        R.force_draw = true;
        R.cols_at = glm::vec3(1e9f);
        ++R.walk_epoch;
    }
    if (R.all_dirty) {
        R.all_dirty = false;
        ++R.list_gen;
        R.candidates_at = glm::vec3(1e9f);
        CPU_SCOPE("+rockf-relist");
        const std::vector<rockf::Inst>& F = rockf::instances();
        const std::vector<rockf::Inst>& S = rockf::cliff_slots();
        // (ALL = the fixed list, the sandstone's slots - a fixed block, rock_sandstone.h - then the
        //  cliff walls' slots, which grow; `gen` the slots' generations in that order)
        const std::vector<rockf::Inst>& SS = rockf::sand_slots();
        std::vector<uint32_t> gen(rockf::sand_slot_gen());
        gen.insert(gen.end(), rockf::cliff_slot_gen().begin(), rockf::cliff_slot_gen().end());
        // The fixed list stays as it is while only the streamed slots change - a cliff's cell came in: several times a
        // second on the coast road. (2026-12-29: it was laid out again each time, and with a place from outside in the
        // world every formation within 1.5 km of it asked for its ground again: 3.5 ms of the frame.)
        const void* guests = eng.rg_ ? static_cast<const void*>(eng.rg_->store.guests.get()) : nullptr;
        const bool home = globe::current().home;
        if (R.fixed_dirty || R.fixed_guests != guests || R.fixed_home != home || R.all.size() < F.size()) {
        CPU_SCOPE("+rl-fixed");
        R.fixed_dirty = false; R.fixed_guests = guests; R.fixed_home = home;
        R.all.assign(F.begin(), F.end());
        // A PLACE FROM OUTSIDE WITH GROUND OF ITS OWN (2026-12-28): the fixed list was laid out on the land before it. What no longer stands on
        // the ground there is left out while the place is in - boulders hung in the air over the mill's lane. Nowhere else is anything looked at.
        R.left_out = 0;
        if (eng.rg_ && eng.rg_->store.guests && globe::current().home) {
            size_t& n = R.left_out;
            for (const region::Guest& g : *eng.rg_->store.guests) {
                const glm::dvec2 h = globe::home_az(g.G);
                const float reach = float(std::min(g.reach, 1500.0));
                for (size_t i = 0; i < F.size(); ++i) {
                    rockf::Inst& in = R.all[i];
                    if (in.piece < 0 || std::abs(in.pos.x - float(h.x)) > reach || std::abs(in.pos.z - float(h.y)) > reach) continue;
                    const float x = 0.5f * (in.lo.x + in.hi.x), z = 0.5f * (in.lo.z + in.hi.z), y = eng.sample_terrain_height(x, z);
                    if (in.lo.y > y - 0.2f || in.hi.y < y + 0.3f) { in.piece = -1; ++n; }
                }
            }
            if (n) log::infof("[rocks] %zu rock formations left out: a place from outside has changed the ground under them", n);
        }
        }
        R.all.resize(F.size());
        R.all.insert(R.all.end(), SS.begin(), SS.end());
        if (!crater_list_home().empty())
            for (size_t i = F.size(); i < R.all.size(); ++i) if (R.all[i].piece >= 0 && crater_gone(R.all[i])) R.all[i].piece = -1;
        if (!at_home) for (rockf::Inst& in : R.all) in.piece = -1;      // (home's own rocks: their numbers are another place here)
        R.all.insert(R.all.end(), S.begin(), S.end());
        if (!at_home) for (size_t i = F.size() + SS.size(); i < R.all.size(); ++i) if (R.all[i].why == 14) R.all[i].piece = -1;      // (a place's own, `rock` lines: home's)
        // VIBE_TEST_ROCK_ROADS=1: every formation as it comes (the fixed list once, each cliff wall
        // when its cell is made) is checked against the road system (rockf::clear_of_roads, no
        // margin) - the log says "[rocks] ON A ROAD" with what and where, and a count per check.
        if (static const bool chk = std::getenv("VIBE_TEST_ROCK_ROADS") != nullptr; chk) {
            static std::vector<uint32_t> seen;          // (per formation: its slot generation + 1 when checked)
            seen.resize(R.all.size(), 0u);
            int checked = 0, bad = 0;
            for (size_t i = 0; i < R.all.size(); ++i) {
                const rockf::Inst& in = R.all[i];
                const uint32_t tag = i < F.size() ? 1u : gen[i - F.size()] + 1u;
                if (in.piece < 0 || seen[i] == tag) continue;
                seen[i] = tag; ++checked;
                glm::vec3 w(0.0f);
                if (!rockf::clear_of_roads(in, 0.0f, &w)) {
                    ++bad;
                    log::warnf("[rocks] ON A ROAD: %s (why %d) at (%.1f, %.1f, %.1f), its point (%.1f, %.1f, %.1f) is on the road", rockf::kit()[size_t(in.piece)].name.c_str(), in.why,
                               double(in.pos.x), double(in.pos.y), double(in.pos.z), double(w.x), double(w.y), double(w.z));
                }
            }
            if (checked) log::infof("[rocks] road check: %d formations checked, %d on a road", checked, bad);
        }
        R.lod.resize(R.all.size());
        R.traced.resize(R.all.size(), uint8_t(1));
        R.slot_gen.resize(gen.size(), 0xFFFFFFFFu);
        for (size_t s = 0; s < gen.size(); ++s) {
            if (R.slot_gen[s] == gen[s]) continue;
            R.slot_gen[s] = gen[s];
            const int key = int(F.size() + s);
            R.lod[size_t(key)] = {};
            if (auto b = R.bodies.find(key); b != R.bodies.end()) { if (b->second && eng.physics_) eng.physics_->remove_mesh_instance(b->second); R.bodies.erase(b); }
            R.walk.erase(key);
            ++R.walk_epoch;                                    // (a job under way may hold this slot's old rock: its result is not taken)
            R.cols_at = glm::vec3(1e9f);                       // (the walker's list is made again below, this frame)
            R.force_draw = true;
        }
        // THE PHYSICS' ROCKS (2026-12-01): every placement goes into the static world's cells (physics_world.h
        // static_set_meshes) - a body per 128 m cell where something needs it, not a body per formation.
        if (eng.physics_) {
            CPU_SCOPE("+rl-phys");
            std::vector<PhysicsWorld::StaticMesh> sm;
            sm.reserve(R.all.size());
            for (const rockf::Inst& in : R.all)
                if (in.piece >= 0 && !rockf::no_collider(in)) sm.push_back({ in.piece, in.pos, in.yaw, in.scale, in.tilt, in.roll });
            eng.physics_->static_set_meshes(sm.data(), sm.size());
        }
    }
    const std::vector<rockf::Inst>& I = R.all;
    if (I.empty()) return;
    { CPU_SCOPE("+rockf-tops"); rockf_tops_poll(); }
    { CPU_SCOPE("+rockf-plants"); eng.sys<PlantsSys>().rock_plants_poll(I, R.list_gen, ground); }
    if (buried::on() && eng.frame_number_ % 500 == 499) buried::report();
    const glm::vec3 eye = eng.player_.eye_position();
    const uint32_t now = uint32_t(eng.frame_number_);
    const float wall_pixels = .5f * float(eng.swapchain_extent_.height) * std::abs(eng.current_frame_view_.proj[1][1]);
    bool changed = R.force_draw;
    // At most one upload. Start preparing the best outstanding request this
    // same frame, even when the previous piece is no longer in view.
    const bool ready = g_prep.job.valid() && R.retired.empty() &&
        g_prep.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    int pending_piece = -1, pending_level = -1;
    game::LevelMesh prepared;
    if (ready) prepared = g_prep.job.get();
    float best = -1.0f;
    R.force_draw = false;
    // Maintain placement order for upload priority and the ray scene.
    // Rebuild on every slot change, teleport or 64 m of eye movement.
    const glm::vec3 moved = eye - R.candidates_at;
    if (glm::dot(moved, moved) >= rock_lod::list_step * rock_lod::list_step) {
        R.candidates_at = eye;
        R.candidates.clear();
        for (size_t i = 0; i < I.size(); ++i) {
            const auto& in = I[i];
            if (in.piece < 0) continue;
            const float size = std::max(in.hi.y - in.lo.y, 0.5f * std::max(in.hi.x - in.lo.x, in.hi.z - in.lo.z));
            const bool wall = in.wall_far > 0.f;
            const float range = wall ? in.wall_far : std::max(900.0f * in.reach, size * 130.0f);
            const float trace = wall ? std::min(.75f * range, in.look == 1 ? 615.f : 430.f) : 1200.f;
            const glm::vec3 delta = eye - glm::clamp(eye, in.lo, in.hi);
            if (rock_lod::needs_update(R.lod[i], glm::dot(delta, delta), range, trace))
                R.candidates.push_back({uint32_t(i), size, range, trace});
            else
                R.traced[i] = 0;   // already invisible and outside the trace exit band
        }
    }
    // (A film's cut: what stands there stands there from the first picture. Faded in, a wall of rock beside the road was bare for a fifth of a second)
    const bool cut = eng.sys<StorySys>().story_cut_now();
    for (const auto& candidate : R.candidates) {
        const auto [i, size, range, trace] = candidate;
        const rockf::Inst& in = I[i];
        const float d = glm::distance(eye, glm::clamp(eye, in.lo, in.hi));
        // The coarsest level (0.8 - 2.5 thousand triangles) stays as the far form, out to where the
        // piece is a couple of pixels high and never past the range objects are drawn to (the
        // trees': object_far_, 3.8 km). VIBE_ROCK_FAR=<m> caps it (900 = as before).
        static const float far_cap = std::getenv("VIBE_ROCK_FAR") ? float(std::atof(std::getenv("VIBE_ROCK_FAR"))) : 1e9f;
        const float reach = in.wall_far > 0.f ? rock_lod::wall_detail(in.reach, size, wall_pixels) : in.reach;
        const float far2 = std::min({range, eng.object_far_ - 150.0f, far_cap});
        auto& state = R.lod[i];
        auto& levels = R.kit[size_t(in.piece)];
        static const int only = std::getenv("VIBE_ROCK_LEVEL") ? std::atoi(std::getenv("VIBE_ROCK_LEVEL")) : -1;      // VIBE_ROCK_LEVEL=0/1/2: every rock formation and cliff wall in range wears this one of its three meshes (to lay the pictures over each other)
        const int fit = rock_lod::select(state.level, d, reach, far2), want = fit >= 0 && only >= 0 ? std::min(only, rockf::kLevels - 1) : fit;
        if (want >= 0 && !levels[want].made) {
            if (ready && g_prep.piece == in.piece && g_prep.level == want) {
                CPU_SCOPE("+rockf-make");
                const auto& lm = prepared;
                std::vector<CastleMeshGpu> one;
                one.push_back(eng.sys<PackagesSys>().make_mesh_part(lm));
                eng.sys<PackagesSys>().build_mesh_part_blas(one);
                levels[want] = { one[0], true, now, uint32_t(lm.idx.size() / 3) };
            } else if (!g_prep.job.valid()) {
                const float rank = rock_lod::priority(size, d, state.level < 0);
                if (rank > best) { best = rank; pending_piece = in.piece; pending_level = want; }
            }
        }
        const int target = rock_lod::resident(levels, state.level, want);
        const bool fade = eng.plot_fades_ready_ && !cut && (in.why == 11 || size > .004f * d);        // (at .009 a formation at the end of its range, 130 x its size, never faded: 11 pixels at once)
        static const bool pops = std::getenv("VIBE_LOG_ROCK_POPS") != nullptr;      // VIBE_LOG_ROCK_POPS=1: every rock that comes, goes or changes its mesh while it is over 4 pixels on the screen, and how tall it is there
        const int8_t was = state.level;
        if (state.update(target, eng.frame_number_, CastleMeshGpu::kPlotFrames, fade)) changed = true;
        if (pops && state.level != was) {
            const float cover = in.wall_far > 0.f || range > 0.f ? 1.f - rock_lod::wall_hide(d, range) : 1.f;
            const float px = size * wall_pixels / std::max(d, 1.f) * cover;
            if (px > 4.f) log::infof("[rockpop] %s %s %d -> %d at %.0f m: %.0f px tall, %s%s", in.wall_far > 0.f ? "wall" : "formation", rockf::kit()[size_t(in.piece)].name.c_str(),
                                     int(was), int(state.level), double(d), double(px), fade ? "faded" : "AT ONCE", want != target ? " (its own mesh is not there yet)" : "");
        }
        if (state.level >= 0) levels[state.level].last_used = now;
        if (state.previous >= 0) levels[state.previous].last_used = now;
        const uint8_t tr = d < trace ? 1 : (d > trace * rock_lod::trace_exit ? 0 : R.traced[i]);
        if (tr != R.traced[i]) { R.traced[i] = tr; changed = true; }
    }
    if (pending_piece >= 0) {
        g_prep.piece = pending_piece; g_prep.level = pending_level;
        const auto* packed = &rockf::kit()[size_t(pending_piece)].lod[pending_level];
        g_prep.job = std::async(std::launch::async, [packed] {
            jobs::Background bg(jobs::Background::Nearby);
            game::LevelMesh lm = packed->whole();
            const auto* pm = &lm;
            static const bool no_lod = std::getenv("VIBE_NO_MESH_LOD") != nullptr;
            if (!no_lod && !pm->sway && pm->tex_albedo != -3)
                prepare_mesh_lods(reinterpret_cast<const Vertex*>(pm->verts.data()), pm->verts.size(), pm->idx.data(), pm->idx.size());
            return lm;
        });
    }
    // Levels nobody has wanted for a while go back.
    for (auto& piece : R.kit)
        for (RockfState::Level& L : piece)
            if (L.made && now - L.last_used > kIdleFrames) {
                R.retired.emplace_back(12, std::vector<CastleMeshGpu>{ L.part });
                L = RockfState::Level{};
                changed = true;
            }
    if (changed) {
        R.staging.clear(); R.tris = 0;
        CPU_SCOPE("+rockf-draw");
        uint64_t traced_sig = 1469598103934665603ull;         // (what the ray-tracing structure holds of them: the traced ones and their levels)
        for (const auto& candidate : R.candidates) {
            const size_t i = candidate.index;
            auto& state = R.lod[i];
            if (state.level < 0 && state.previous < 0) continue;
            const rockf::Inst& in = I[i];
            auto emit = [&](int level, int direction) {
                const auto& L = R.kit[size_t(in.piece)][size_t(level)];
                CastleMeshGpu g = L.part;                          // (shares the kit's buffers)
                // The batch uses complementary coverage in depth and colour.
                // Keep the outgoing copy out of the ray-tracing structure.
                g.plot_start = state.start;
                // (One that comes in from nothing, 2, casts no shadow until it is all there: it stands metres before the ground it
                //  covers, and that ground, still seen through the fade, went black under it - dark patches on a cliff.)
                const bool arriving = direction > 0 && state.previous < 0;
                g.plot_direction = arriving ? 2 : direction;
                if (direction >= 0) {
                    // Preserve the smaller index-buffer transitions when another
                    // formation streams in and causes the draw list to be rebuilt.
                    if (state.draw >= 0) {
                        const auto& last = R.draw[size_t(state.draw)];
                        g.lod_shown = last.lod_shown; g.lod_from = last.lod_from;
                        g.lod_since = last.lod_since; g.lod_seen = last.lod_seen;
                    }
                    state.draw = int(R.staging.size());
                }
                g.xf = rockf::transform(in);
                g.xf_prev = g.xf;
                g.bmin = in.lo; g.bmax = in.hi;
                g.rock_piece = in.piece;
                // Fixed mountain formations need the same smooth outer
                // edge as streamed walls, including their outgoing level.
                g.show_m = candidate.range;
                if (direction < 0 || arriving || !R.traced[i]) g.blas_addr = 0;
                else traced_sig = (traced_sig ^ (uint64_t(i) * 8u + uint64_t(level) + 1u)) * 1099511628211ull;
                if (in.look == 1) { g.tex_normal = -10; g.ssdm = rockf::scanned(in.piece) ? 0.0f : 0.10f; }       // (chalk: its blocks stand out a hand's width - rock_form.glsl rf_chalk_h)
                if (in.look == 2) { g.tex_normal = -11; g.ssdm = 0.06f; }       // (white sandstone: its colour from the bake's key - rock_form.glsl rf_sand_colour)
                if (in.look == 3) { g.tex_normal = -12; }                       // (a cliff wall / scree in the sandstone country: the same colours from level strata - rock_cliffs.cpp)
                if (in.look == 6) { g.tex_normal = -11; g.tex_albedo = 9; g.ssdm = 0.03f; }      // (the river's bluff: rf_sand_colour tells it by the soil's index - rf_bank_colour)
                // (a scanned piece: 2 to 5 cm between a joint's bottom and the face beside it, by its size - ssdm_height.frag)
                static const bool no_relief = std::getenv("VIBE_NO_SCAN_RELIEF") != nullptr;      // scanned rocks without their displaced joints and cracks
                if (!no_relief && rockf::scanned(in.piece)) g.ssdm = std::min(0.05f, 0.014f + 0.012f * glm::distance(in.lo, in.hi));
                // (each formation a shade of its own: warmer or cooler, lighter or darker by a few percent)
                const uint32_t h = uint32_t(i) * 2654435761u;
                const float t0 = float(h & 255u) / 255.0f, t1 = float((h >> 8) & 255u) / 255.0f;
                g.tint = glm::mix(glm::vec3(1.04f, 1.0f, 0.94f), glm::vec3(0.96f, 0.99f, 1.03f), t0) * glm::mix(0.90f, 1.08f, t1);
                if (in.why >= 6 && in.why != 9 && in.why != 12 && in.why != 14) g.tint = glm::vec3(1.0f);       // (the pieces of a run are one rock; boulders and the sandstone keep their own shade)
                if (in.why == 13) g.tint = glm::vec3(cutbank::shade_of(cutbank::order_of(in.piece)));      // (a cut bank: its shade tells the shader the order of its beds)
                R.staging.push_back(g);
                R.tris += L.tris;
            };
            if (state.level >= 0) emit(state.level, state.previous == rock_lod::State::idle ? 0 : 1);
            if (state.previous >= 0) emit(state.previous, -1);
        }
        R.draw.swap(R.staging);
        // (the ray-tracing structure is rebuilt only when what it holds of them changed - a far
        //  formation changing its level, drawn but not traced, rebuilt the whole TLAS nearly every
        //  frame while flying)
        static uint64_t last_traced_sig = 0;
        if (traced_sig != last_traced_sig) { last_traced_sig = traced_sig; ++eng.hw_gen_; }
        static const bool verbose = std::getenv("VIBE_LOG_ROCKS") != nullptr;
        if (verbose) {
            size_t counts[3]{}, pairs = 0, arrivals = 0, departures = 0;
            for (const auto& s : R.lod) {
                if (s.level >= 0) ++counts[s.level];
                if (s.previous >= 0) {
                    if (s.level >= 0) ++pairs;
                    else ++departures;
                } else if (s.previous == -1) ++arrivals;
            }
            log::infof("[rocks] drawn: %zu formations, %u triangles, levels %zu/%zu/%zu, fading %zu pairs, %zu in, %zu out",
                       counts[0]+counts[1]+counts[2], R.tris, counts[0], counts[1], counts[2], pairs, arrivals, departures);
        }
    }
    // VIBE_TEST_ROCK_DROP=1: once, the player is dropped 3 m above the middle of the nearest
    // formation (the log's per-second position then shows where they come to rest).
    static bool dropped = std::getenv("VIBE_TEST_ROCK_DROP") == nullptr;
    if (!dropped && !I.empty()) {
        dropped = true;
        size_t best = 0; float bd = 1e30f;
        for (size_t i = 0; i < I.size(); ++i) {
            if (I[i].piece < 0) continue;
            const float d = glm::distance(glm::vec2(0.5f * (I[i].lo.x + I[i].hi.x), 0.5f * (I[i].lo.z + I[i].hi.z)), glm::vec2(eng.player_.position.x, eng.player_.position.z));
            if (d < bd) { bd = d; best = i; }
        }
        const rockf::Inst& in = I[best];
        const glm::vec3 c = 0.5f * (in.lo + in.hi);
        eng.player_.position = glm::vec3(c.x, in.hi.y + 3.0f, c.z);
        eng.player_.velocity = glm::vec3(0.0f);
        R.cols_at = glm::vec3(1e9f);
        log::infof("[rocks] test drop onto %s at (%.1f, %.1f, %.1f): its top %.1f, the ground there %.1f",
                   rockf::kit()[size_t(in.piece)].name.c_str(), double(c.x), double(eng.player_.position.y), double(c.z), double(in.hi.y),
                   double(eng.sample_terrain_height(c.x, c.z)));
    }
    // Colliders: the rock's own surface for what stands near the player, looked at again when
    // the player has moved a few metres (or a piece's physics mesh has come in).
    const glm::vec3 pp = eng.player_.position;
    bool pending = false;
    for (const auto& kv : R.bodies) if (kv.second == 0) { pending = true; break; }
    // (the walker's triangles made ahead on a worker have come in: taken, and the near list made again)
    if (R.walk_job.valid() && R.walk_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        RockfState::WalkBatch wb = R.walk_job.get();
        if (wb.epoch == R.walk_epoch)
            for (auto& km : wb.meshes) if (R.walk.find(km.first) == R.walk.end()) R.walk.emplace(km.first, std::move(km.second));
        pending = true;
    }
    // (2026-12-31: at the wheel nobody walks into a rock - the car has the rocks' bodies. A group passed at speed before the worker was done
    //  with the one before it was made on the spot all the same: 20 ms. Stepping out looks again at once.)
    const bool riding = eng.jeep_driving();
    if (riding != R.walk_riding) { R.walk_riding = riding; pending = true; }
    if (pending || glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(R.cols_at.x, R.cols_at.z)) > 4.0f) {
        CPU_SCOPE("+rockf-cols");
        R.cols_at = pp;
        R.walk_near.clear();
        // (2026-12-03: a formation's triangles were made when the player came within kWalkReach of it - every
        //  one of a group in the same frame, 12 ms on the drive. Now those within kWalkAhead are made on a
        //  worker, long before the walker can touch them; one that is within kWalkReach and still not there
        //  - the player was put down among the rocks - is made on the spot as before.)
        static const bool walk_old = std::getenv("VIBE_ROCK_WALK_OLD") != nullptr;
        std::vector<std::pair<int, rockf::Inst>> ahead;
        for (size_t i = 0; i < I.size(); ++i) {
            const rockf::Inst& in = I[i];
            const float dx = std::max(std::max(in.lo.x - pp.x, pp.x - in.hi.x), 0.0f), dz = std::max(std::max(in.lo.z - pp.z, pp.z - in.hi.z), 0.0f);
            float d = std::sqrt(dx * dx + dz * dz);
            if (in.piece < 0 || rockf::no_collider(in)) d = 1e9f;                  // (the shore kit's small cobbles and sticks: walked over, not into)
            const int key = int(i);
            // the walker's triangles: within kWalkReach, freed beyond 2 x
            auto w = R.walk.find(key);
            if (d < kWalkReach) {
                if (w == R.walk.end()) {
                    if (riding) { ahead.push_back({ key, in }); continue; }
                    w = R.walk.emplace(key, std::make_unique<tricol::Mesh>()).first;
                    rockf::collision_mesh(in, *w->second);
                }
                R.walk_near.push_back(w->second.get());
            } else if (w == R.walk.end() && d < kWalkAhead && !walk_old) {
                ahead.push_back({ key, in });
            } else if (w != R.walk.end() && d > (walk_old ? 2.0f * kWalkReach : kWalkAhead + 16.0f)) {
                R.walk.erase(w);
            }
        }
        if (!ahead.empty() && !R.walk_job.valid()) {
            R.walk_job = std::async(std::launch::async, [ahead = std::move(ahead), epoch = R.walk_epoch]() {
                jobs::Background bg;
                RockfState::WalkBatch wb;
                wb.epoch = epoch;
                for (const auto& ki : ahead) {
                    auto m = std::make_unique<tricol::Mesh>();
                    rockf::collision_mesh(ki.second, *m);
                    wb.meshes.push_back({ ki.first, std::move(m) });
                }
                return wb;
            });
        }
    }
}

// THE TOPS FROM ABOVE, for the grass placement (tuft_place.comp binding 10): a picture of
// 96 m round the camera at 0.25 m, per texel the highest rock surface there and whether the
// ground lies on it (it faces up enough for the material's rule: N.y >= 0.82) or it is bare
// rock (then nothing grows through it). Made on the CPU from the formations' middle level -
// a few thousand triangles each, only those standing in the window - when the window moves on
// by 16 m or the set in it changes. Row 0 is the header: texel 0 = the window's corner (x, z),
// texel 1 = (metres a texel, the mark 77). VIBE_NO_ROCK_TOP_GRASS=1: the picture stays empty.
void RocksSys::rockf_tops_poll() {
    static const bool off = std::getenv("VIBE_NO_ROCK_TOP_GRASS") != nullptr || std::getenv("VIBE_NO_ROCK_TOPS") != nullptr;
    if (off || !eng.rockf_ || !eng.rockf_->ok || !eng.rockf_->env_ok || !rock_tops_view()) return;
    RockfState& R = *eng.rockf_;
    const int N = kRockTopsN;
    const float T = kRockTopsTexel, snap = 16.0f;
    // (the picture is drawn on a worker - a few thousand triangles of every formation in the window,
    //  every 16 m, was 10 - 40 ms on the main thread while walking among the rocks - and taken here
    //  when it is done)
    static std::future<std::vector<float>> job;
    if (job.valid()) {
        if (job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        R.tops_px = job.get();
        rock_tops_upload(R.tops_px.data());
        return;
    }
    const glm::vec3 eye = eng.player_.eye_position();
    const glm::ivec2 c(int(std::floor(eye.x / snap + 0.5f)), int(std::floor(eye.z / snap + 0.5f)));
    const glm::vec2 org(float(c.x) * snap - 0.5f * float(N) * T, float(c.y) * snap - 0.5f * float(N) * T);
    const glm::vec2 end = org + glm::vec2(float(N) * T);
    const std::vector<rockf::Inst>& I = R.all;            // (the fixed formations and the cliff walls)
    std::vector<size_t> in_win;
    uint64_t sig = 1469598103934665603ull;
    for (size_t i = 0; i < I.size(); ++i) {
        const rockf::Inst& in = I[i];
        if (in.piece < 0) continue;
        if (in.hi.x < org.x || in.lo.x > end.x || in.hi.z < org.y || in.lo.z > end.y || !rockf_here()) continue;
        in_win.push_back(i);
        sig = (sig ^ uint64_t(i + 1)) * 1099511628211ull;
    }
    // THE HOME TILE'S OWN ROCKS (2026-12-03, round 3): its boulder clusters and limestone pavements are vegetation
    // instances (world_props.cpp, species 3), not formations of the kit - they were not in this picture, so grass
    // and turf grew through a boulder's foot and through the slabs. They are drawn into it as BARE rock (nothing
    // grows on a boulder or on a clint), one texel wider than they are. VIBE_NO_HOME_ROCK_TOPS=1: as before.
    static const bool no_home_rocks = std::getenv("VIBE_NO_HOME_ROCK_TOPS") != nullptr;
    const bool home_rocks = !no_home_rocks && globe::current().home && !eng.veg_arch_.empty();
    if (home_rocks) sig = (sig ^ uint64_t(eng.veg_inst_cpu_.size() + 7u)) * 1099511628211ull;
    if (c == R.tops_c && sig == R.tops_sig) return;
    struct Item { const game::LevelMesh* m; glm::mat4 M; bool washed; bool wide; const rockf::Lod* rock = nullptr; bool turf = false; };      // (rock: a piece of the kit, unpacked by the job)
    std::vector<Item> items;
    if (home_rocks)
        for (const VegInstance& V : eng.veg_inst_cpu_) {
            const int a = int(V.rot_arch_phase.y + 0.5f);
            if (a < 0 || size_t(a) >= eng.veg_arch_.size() || eng.veg_arch_[size_t(a)].species != 3 || V.pos_scale.w <= 0.0f) continue;
            const float s = V.pos_scale.w, r = eng.veg_arch_[size_t(a)].radius * s * 1.6f;
            if (V.pos_scale.x + r < org.x || V.pos_scale.x - r > end.x || V.pos_scale.z + r < org.y || V.pos_scale.z - r > end.y) continue;
            const game::LevelMesh& lm = eng.veg_arch_[size_t(a)].lods[1];
            if (lm.idx.empty()) continue;
            const float ysq = V.rot_arch_phase.w > 0.0f ? V.rot_arch_phase.w : 1.0f;
            // (the matrix the ray-tracing instance has: rt.cpp)
            const glm::mat4 M = glm::translate(glm::mat4(1.0f), glm::vec3(V.pos_scale)) * glm::rotate(glm::mat4(1.0f), -V.rot_arch_phase.x, glm::vec3(0, 1, 0)) *
                                (V.rot_arch_phase.z != 0.0f ? glm::rotate(glm::mat4(1.0f), V.rot_arch_phase.z, glm::vec3(1, 0, 0)) : glm::mat4(1.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(s, s * ysq, s));
            items.push_back({ &lm, M, true, true });
        }
    if (static const bool lg = std::getenv("VIBE_LOG_HOME_ROCKS") != nullptr; lg && !items.empty())      // (where they are, for a test shot)
        for (size_t k = 0; k < items.size(); k += std::max<size_t>(1, items.size() / 6)) log::infof("[homerock] %zu of %zu at %.1f %.1f %.1f", k, items.size(), double(items[k].M[3].x), double(items[k].M[3].y), double(items[k].M[3].z));
    const bool nothing = in_win.empty() && items.empty();
    const bool was_empty = R.tops_empty;
    R.tops_c = c; R.tops_sig = sig; R.tops_empty = nothing;
    if (nothing && was_empty && !R.tops_px.empty()) return;        // (nothing there before, nothing now: the picture on the GPU is still empty)
    items.reserve(items.size() + in_win.size());
    for (size_t idx : in_win) items.push_back({ nullptr, rockf::transform(I[idx]), I[idx].why == 8 || (I[idx].why == 6 && I[idx].hi.y < sea_cliffs::kWater + 6.0f) || (I[idx].look >= 2 && I[idx].look != 6), false, &rockf::kit()[size_t(I[idx].piece)].lod[1], I[idx].look == 6 });      // (the sandstone's slickrock and cliff walls: bare, no grass on them)
    job = std::async(std::launch::async, [items = std::move(items), N, T, org, n_in = in_win.size()]() { jobs::Background bg;
    std::vector<float> P(size_t(N) * N * 2, 0.0f);
    bool cut_banks = false;
    std::unordered_map<const rockf::Lod*, game::LevelMesh> rocks;
    for (const Item& it : items) {
        if (it.rock && !rocks.count(it.rock)) rocks.emplace(it.rock, it.rock->whole());
        const game::LevelMesh& m = it.rock ? rocks[it.rock] : *it.m;
        const bool bank = m.tex_normal == -14 || it.turf;
        cut_banks |= bank;
        const glm::mat4& M = it.M;
        // (2026-11-27: the stones in the river (why 8) are washed bare - no turf or grass on their tops; 2026-12-28: nor on what the sea breaks over)
        const bool washed = it.washed;
        for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
            glm::vec3 p[3];
            for (int k = 0; k < 3; ++k) p[k] = glm::vec3(M * glm::vec4(m.verts[m.idx[t + k]].p, 1.0f));
            glm::vec3 n = glm::cross(p[1] - p[0], p[2] - p[0]);
            const float nl = glm::length(n);
            if (nl < 1e-9f) continue;
            n /= nl;
            if (n.y < 0.0f) n = -n;
            const glm::vec2 a((p[0].x - org.x) / T, (p[0].z - org.y) / T), b((p[1].x - org.x) / T, (p[1].z - org.y) / T), q((p[2].x - org.x) / T, (p[2].z - org.y) / T);
            const float area = (b.x - a.x) * (q.y - a.y) - (q.x - a.x) * (b.y - a.y);
            if (std::abs(area) < 1e-6f) continue;
            const int x0 = std::max(0, int(std::floor(std::min({ a.x, b.x, q.x })))), x1 = std::min(N - 1, int(std::ceil(std::max({ a.x, b.x, q.x }))));
            const int z0 = std::max(1, int(std::floor(std::min({ a.y, b.y, q.y })))), z1 = std::min(N - 1, int(std::ceil(std::max({ a.y, b.y, q.y }))));
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    const float px = float(x) + 0.5f, pz = float(z) + 0.5f;
                    const float w0 = ((b.x - px) * (q.y - pz) - (q.x - px) * (b.y - pz)) / area;
                    const float w1 = ((q.x - px) * (a.y - pz) - (a.x - px) * (q.y - pz)) / area;
                    const float w2 = 1.0f - w0 - w1;
                    if (w0 < -0.02f || w1 < -0.02f || w2 < -0.02f) continue;
                    const float y = p[0].y * w0 + p[1].y * w1 + p[2].y * w2;
                    float* o = &P[(size_t(z) * N + size_t(x)) * 2];
                    if (o[1] > 0.0f && y <= o[0]) continue;
                    o[0] = y; o[1] = it.wide ? 0.45f : (n.y >= 0.82f && !washed) ? (bank ? 2.0f : 1.0f) : 0.5f;
                }
        }
    }
    // (the home tile's rocks, mark 0.45: one texel wider - a clump's blades are wider than its root)
    {
        const std::vector<float> Q = P;
        for (int z = 2; z + 1 < N; ++z)
            for (int x = 1; x + 1 < N; ++x) {
                float* o = &P[(size_t(z) * N + size_t(x)) * 2];
                if (o[1] > 0.0f) continue;
                for (const int d : { -1, 1, -N, N }) {
                    const float* q = &Q[size_t((long(z) * N + x + d)) * 2];
                    if (q[1] > 0.40f && q[1] < 0.48f) { o[0] = q[0]; o[1] = 0.46f; break; }
                }
            }
    }
    // BESIDE A ROCK (2026-12-31): the open texels up to kBeside round one carry how close it is, 0 .. 0.2 in the mark (under every reader's
    // "there is rock here"), and its height: loose stones gather there and the grass stands fuller (tuft_place.comp rock_beside).
    {
        constexpr float kBeside = 2.4f;
        const float step = 0.2f * T / kBeside, corner = 1.41421f * step;
        const auto take = [&](size_t at, size_t from, float less) {
            float* o = &P[at * 2]; const float* q = &P[from * 2];
            if (o[1] > 0.25f || q[1] <= 0.0f) return;
            const float near_v = std::min(q[1], 0.2f) - less;
            if (near_v > o[1]) { o[0] = q[0]; o[1] = near_v; }
        };
        for (int z = 2; z + 1 < N; ++z)
            for (int x = 1; x + 1 < N; ++x) {
                const size_t at = size_t(z) * N + size_t(x);
                take(at, at - 1, step); take(at, at - N, step); take(at, at - N - 1, corner); take(at, at - N + 1, corner);
            }
        for (int z = N - 2; z >= 2; --z)
            for (int x = N - 2; x >= 1; --x) {
                const size_t at = size_t(z) * N + size_t(x);
                take(at, at + 1, step); take(at, at + N, step); take(at, at + N + 1, corner); take(at, at + N - 1, corner);
            }
    }
    P[0] = org.x; P[1] = org.y; P[2] = T; P[3] = 77.0f;
    P[4] = cut_banks ? 1.f : 0.f; // turf over a bare or underwater footprint (tuft_place.comp)
    static const bool verbose = std::getenv("VIBE_LOG_ROCKS") != nullptr;
    if (verbose) {
        size_t top = 0, bare = 0;
        for (size_t k = size_t(N); k < size_t(N) * N; ++k) { if (P[k * 2 + 1] > 0.75f) ++top; else if (P[k * 2 + 1] > 0.25f) ++bare; }
        log::infof("[rocks] tops picture round (%.0f, %.0f): %zu formations, %.0f m2 of top the ground lies on, %.0f m2 bare", double(org.x + 0.5f * N * T), double(org.y + 0.5f * N * T),
                   n_in, double(top) * double(T * T), double(bare) * double(T * T));
    }
    return P;
    });
}

// All the rock colliders given back (left home, or shutting down).
void RocksSys::rockf_ground_changed(float x0, float z0, float x1, float z1) {
    if (!eng.rockf_ || !rockf::placed() || !eng.rg_ || (!eng.rg_->store.guests && !eng.rockf_->left_out)) return;      // (the last one left: what it moved comes back)
    for (const rockf::Inst& in : rockf::instances())
        if (in.piece >= 0 && in.pos.x > x0 && in.pos.x < x1 && in.pos.z > z0 && in.pos.z < z1) {
            eng.rockf_->all_dirty = eng.rockf_->fixed_dirty = eng.rockf_->force_draw = true;
            eng.rockf_->cols_at = glm::vec3(1e9f);
            ++eng.rockf_->walk_epoch;
            return;
        }
}

void RocksSys::rockf_drop_colliders() {
    if (!eng.rockf_) return;
    RockfState& R = *eng.rockf_;
    if (eng.physics_) for (const auto& kv : R.bodies) if (kv.second) eng.physics_->remove_mesh_instance(kv.second);
    R.bodies.clear();
    R.walk.clear();
    ++R.walk_epoch;
    R.walk_near.clear();
    R.cols_at = glm::vec3(1e9f);
}

// The parts to draw and trace this frame (castle_mesh.cpp mesh_parts_now).
void RocksSys::rockf_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!eng.rockf_ || !rockf_here()) return;
    for (const CastleMeshGpu& g : eng.rockf_->draw) out.push_back(&g);
}

// The triangles of the formations near the player, for the walker (game_loop.cpp).
const std::vector<const tricol::Mesh*>& RocksSys::rockf_walk_meshes() const {
    static const std::vector<const tricol::Mesh*> none;
    return eng.rockf_ ? eng.rockf_->walk_near : none;
}

void RocksSys::rockf_destroy() {
    if (g_prep.job.valid()) g_prep.job.get();
    rockf::cliff_wait();                                     // (a cell still being made on the worker reads the engine's ground)
    rockf::sand_wait();
    if (!eng.rockf_) return;
    rockf_drop_colliders();
    for (auto& r : eng.rockf_->retired) eng.sys<PackagesSys>().destroy_mesh_parts(r.second);
    for (auto& piece : eng.rockf_->kit)
        for (RockfState::Level& L : piece)
            if (L.made) { std::vector<CastleMeshGpu> one{ L.part }; eng.sys<PackagesSys>().destroy_mesh_parts(one); }
    delete eng.rockf_;
    eng.rockf_ = nullptr;
}

}  // namespace vibe
