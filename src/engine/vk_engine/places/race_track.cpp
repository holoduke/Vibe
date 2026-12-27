// THE DIRT RACE TRACK in the game (2026-12-04; docs/ARCHITECTURE.md "The dirt race track", "Step Q"). The track is data:
// levels/city/world/home.track, read and worked out by engine/race_track.h. Its ground is the road system's (its lines:
// highway.cpp build_tracks - a shelf at the file's heights, drawn as dirt) plus the track's delta - banks, berms, the
// kicker, the tabletop, the spectators' earth banks - which ships as height tiles of the region system
// (levels/city/regions, written by vibe_placeauthor race_track; until 2026-12-13 this file made them at every start, for
// the session).
//
// WHAT STANDS along it and in its paddock - the gantry, the stands, sheds, trailers, race control, the floodlight
// masts - is the place package `race_track` (levels/city/places/race_track: along.mesh, paddock.mesh, track.col,
// track.paint), written by the same tool from the kit (tools/track/make_track_kit.py, make_track_dress.py ->
// levels/city/track/kit.mesh, dress.mesh) and streamed by the one loader (package_stream.cpp). Until 2026-12-13 this file
// put every piece there at every start and handed the meshes to the places stream.
//
// WHAT STAYS HERE is behaviour, fed from the package's sidecar (marks the loader skips, in the order the code made
// them - a breakable's number is its id on the network):
//   loose <source> <kind> <piece> <x> <y> <z> <fx> <fz> <solid> <lift>
//                     what breaks - marker posts, corner boards, bales, cones, oil drums, straw bale walls, hoardings,
//                     fences, distance boards, flag and light poles, crates, pallets: handed to roadside_break.cpp
//                     with the kit's piece and a walkers' box while it stands
//   tyres <x> <z> <fx> <fz> <side>
//                     a 2.4 m piece of tyre wall (places/tyre_walls.cpp): its stacks stand on the ground as it is
//
// Hooks: VIBE_NO_TRACK=1 (no track at all: engine/race_track.cpp home), VIBE_LOG_TRACK=1 (what was handed over).
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/race_game.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/roadside_props.h"
#include "engine/vk_engine/tyre_walls.h"
#include "engine/prop_break.h"
#include "engine/vk_engine/state/regions.h"
#include "engine/race_track.h"
#include "engine/resource.h"
#include "engine/world_places.h"
#include "engine/paint.h"
#include "engine/track_dress.h"
#include "engine/region_tile.h"
#include "engine/sector.h"
#include "engine/globe.h"
#include "engine/highway.h"
#include "engine/terrain.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "game/level.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <future>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace vibe {

void quarry_dress(game::LevelMesh& m, const std::string& name, glm::vec3 base);      // (quarry.cpp: the yards' shared materials, q_*)

namespace {
bool t_log() { static const bool on = std::getenv("VIBE_LOG_TRACK") != nullptr; return on; }      // VIBE_LOG_TRACK=1: the race track's pieces and tiles in the log

// The track's own materials (the rest are the yards': quarry.cpp kQMats).
struct TMat { const char* name; glm::vec3 tint; };
const TMat kTMats[] = {
    { "t_hay",   { 0.80f, 0.64f, 0.30f } },
    { "t_twine", { 0.10f, 0.25f, 0.60f } },
    { "t_orange", { 0.90f, 0.27f, 0.03f } },      // (cones, a marshal's board)
    { "t_loo",    { 0.05f, 0.30f, 0.40f } },
    { "t_canvas", { 0.84f, 0.82f, 0.74f } },
    { "t_rust",   { 0.15f, 0.07f, 0.04f } },
};
void t_dress(game::LevelMesh& m, const std::string& mat) {
    for (const TMat& k : kTMats) {
        if (mat != k.name) continue;
        m.tex_albedo = m.tex_normal = -1;
        m.tint = k.tint; m.fallback = k.tint;
        m.emissive = glm::vec3(0.0f); m.full_emissive = false; m.lit_by_day = false; m.relief = 0.0f;
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
        for (auto& v : m.verts) { m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
        return;
    }
    quarry_dress(m, mat, glm::vec3(0.0f));
}

}  // namespace
// (the author's tool - tools/place_pkg/author_main.cpp - dresses the kit's pieces as the game does)
void track_piece_dress(game::LevelMesh& m, const std::string& mat) { t_dress(m, mat); }
namespace {
// A piece of the kit: its groups by material.
struct Piece { std::vector<std::pair<std::string, const game::LevelMesh*>> mats; glm::vec3 lo{1e9f}, hi{-1e9f}; };

}  // namespace

void RaceGameSys::place_race_track() {
    const race_track::Track* T = race_track::home();
    if (!T) return;
    const places::Place* pl = places::home().find("race_track");
    const res::Blob side = res::read("pkg:race_track/track.col");
    if (!pl || !pl->has_at || !side.ok) {
        log::warnf("[track] the place package race_track (assets/places/race_track: track.col, the level's `at`) is not there - a bare track: nothing that breaks, no tyre walls (vibe_placeauthor race_track)");
        minigame_place();
        return;
    }
    auto groups = game::load_mesh_groups("assets/track/kit.mesh");
    if (groups.empty()) log::warnf("[track] assets/track/kit.mesh missing - no posts, boards or bales (blender -b --python tools/track/make_track_kit.py)");
    // (the dressing's pieces, 2026-12-06: a second file of the same form)
    auto groups2 = game::load_mesh_groups("assets/track/dress.mesh");
    if (groups2.empty()) log::warnf("[track] assets/track/dress.mesh missing - the track without its loose dressing (blender -b --python tools/track/make_track_dress.py)");
    std::map<std::string, Piece> kit;
    for (auto* gs : { &groups, &groups2 }) for (auto& g : *gs) {
        const size_t bar = g.name.find('|');
        if (bar == std::string::npos) continue;
        const std::string piece = g.name.substr(0, bar), mat = g.name.substr(bar + 1);
        t_dress(g.mesh, mat);
        Piece& P = kit[piece];
        P.mats.push_back({ mat, &g.mesh });
        P.lo = glm::min(P.lo, g.mesh.bmin); P.hi = glm::max(P.hi, g.mesh.bmax);
    }
    const float wl = eng.rt_.water_level;
    // The ground a tyre stack stands on: the land as the game has it now and the track's own delta - the same sum
    // whether the track's tiles are in yet or not.
    auto ground = [&](float x, float z) { return world_ground_height(x, z, wl, 9) - region::ground_delta(x, z) + race_track::delta(*T, x, z); };
    const glm::vec3 o = pl->at;
    const size_t cols0 = eng.world_.aabbs.size();
    int loose = 0, walls = 0, unknown = 0;
    const std::string_view t = side.text();
    for (size_t a = 0; a < t.size();) {
        size_t e = t.find('\n', a);
        if (e == std::string_view::npos) e = t.size();
        const std::string ln(t.substr(a, e - a));
        a = e + 1;
        int src = 0, kind = 0, solid = 0; char name[64] = {}; float x = 0.0f, yr = 0.0f, z = 0.0f, fx = 0.0f, fz = 0.0f, lift = 0.0f, sd = 0.0f;
        if (std::sscanf(ln.c_str(), "loose %d %d %63s %f %f %f %f %f %d %f", &src, &kind, name, &x, &yr, &z, &fx, &fz, &solid, &lift) == 10) {
            // WHAT BREAKS: handed to roadside_break.cpp, which draws what stands whole by cell and lets a car or a blast
            // knock it over. Solid for walkers while it stands: its box in the level, taken out when it falls.
            const auto it = kit.find(name);
            if (it == kit.end() || kind < 0 || kind >= int(prop_break::Kind::kCount)) { ++unknown; continue; }
            const Piece& P = it->second;
            const glm::vec2 at(o.x + x, o.z + z), fwd(fx, fz), right(-fwd.y, fwd.x);
            const float y = o.y + yr;      // (the lowest ground under its footprint: the tool's)
            std::vector<game::LevelMesh> ms;
            for (const auto& [mat, src_m] : P.mats) ms.push_back(*src_m);
            if (kind==int(prop_break::Kind::AwningLeg)) {
                roadside::add_awning(eng.world_,ms,{at.x,y-.1f,at.y},{fx,0,fz},{-fz,0,fx});
                ++loose;
                continue;
            }
            int col = -1;
            if (solid) {
                glm::vec2 lo(1e9f), hi(-1e9f);
                for (float gx : { P.lo.x, P.hi.x }) for (float gz : { P.lo.z, P.hi.z }) { const glm::vec2 q = at + fwd * gx + right * gz; lo = glm::min(lo, q); hi = glm::max(hi, q); }
                // (no wider than the round a car breaks it on - roadside_break.cpp: else a car meets the box before it breaks)
                const float r = 0.25f * ((P.hi.x - P.lo.x) + (P.hi.z - P.lo.z));
                const glm::vec2 mid = 0.5f * (lo + hi);
                lo = glm::max(lo, mid - glm::vec2(r)); hi = glm::min(hi, mid + glm::vec2(r));
                col = int(eng.world_.aabbs.size());
                eng.world_.aabbs.push_back({ glm::vec3(lo.x, y - 0.3f, lo.y), glm::vec3(hi.x, y + lift + P.hi.y, hi.y) });
            }
            roadside::track_add(prop_break::Source(src), prop_break::Kind(kind), name, ms, glm::vec3(at.x, y - 0.05f + lift, at.y), glm::vec3(fwd.x, 0.0f, fwd.y), glm::vec3(right.x, 0.0f, right.y), col, lift);
            ++loose;
        } else if (std::sscanf(ln.c_str(), "tyres %f %f %f %f %f", &x, &z, &fx, &fz, &sd) == 5) {
            // A PIECE OF TYRE WALL: loose stacks of real tyres that a car scatters (places/tyre_walls.cpp)
            tyre_walls::add(glm::vec2(o.x + x, o.z + z), glm::vec2(fx, fz), sd, [](float gx, float gz, const void* c) { return (*static_cast<const decltype(ground)*>(c))(gx, gz); }, &ground, eng.world_.aabbs);
            ++walls;
        }
    }
    minigame_place();      // (the race's pit and its spots: places/race_game.cpp)
    log::infof("[track] '%s': %.0f m a lap; handed over from the package race_track: %d things that break, %d tyre wall pieces, %zu walkers' boxes%s", T->name.c_str(), double(T->length), loose, walls, eng.world_.aabbs.size() - cols0,
               unknown ? " - SOME PIECES ARE NOT IN THE KIT (assets/track/kit.mesh, dress.mesh older than track.col?)" : "");
    if (t_log())
        for (const race_track::Lip& l : race_track::lips(*T)) {
            glm::vec2 f; const glm::vec3 c = race_track::at(*T, l.s, &f);
            log::infof("[track] %s lip at s %.0f: (%.1f, %.2f + %.2f, %.1f), heading (%.2f, %.2f)", l.kind == race_track::Feature::Table ? "tabletop" : "kicker", double(l.s),
                       double(c.x), double(c.y), double(race_track::delta(*T, c.x, c.z)), double(c.z), double(f.x), double(f.y));
        }
}

}  // namespace vibe
