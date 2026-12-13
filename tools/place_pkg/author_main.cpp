// vibe_placeauthor [control_house] [launch_car_park] [castle_car_park] [race_track] [race_pit] [castle_grounds] [castle_outposts] [sea_cliffs] [--water <m>] [--out <assets/places>] [--ground <home ground dump>]
//
// THE PLACES THAT WERE BUILT IN CODE AT START-UP, WRITTEN ONCE AS PACKAGES (2026-12-13, agent "pkg2"; the owner: "make
// all objects go through our loading system"; docs/ARCHITECTURE.md "Step P"). Until now vk_engine/places/rocket.cpp
// built the control house's path, the launch site's car park, access road, fence and gate, and the castle's car park,
// and places/race_game.cpp the mini game's ring and pit, box by box at every start - on the ground as the road
// builder and the land's formula give it. This tool is that code, moved to the author's desk: it runs the game's own
// road builder and land (it links the engine, as vibe_roadbake does), builds the same boxes, and writes them as place
// packages - `<x>.mesh` (groups by material), `<x>.col` (box, pad, nograss, light, bay, shelter and the place's
// marks), `<x>.paint`, `<id>.places` (where it stands) and, for a package it owns whole, `place.pkg`.
// Everything is written from the place's `at` (engine/place_package.h). Run it from the project root after a change
// to the road builder, the land's formula, the level file or one of the models it places, then
// `vibe_roadbake` (the packages' places are inputs of the road bake).
//
//   control_house    assets/places/control_house: house.col (the model house.mesh is tools/rocket/make_rocket.py's),
//                    path.mesh / path.col (the slab before the door and the gravel path to the pad's apron)
//   launch_car_park  assets/places/launch_car_park (slab, bays, kerb, lamps, the access road and its mouth, the fence)
//                    and assets/places/launch_gate (the gate building's sidecar; its model gate.mesh is
//                    tools/signal/make_gate.py's, its people gate.nav)
//   castle_car_park  assets/places/castle_car_park: slab.mesh (fitted at the lane's join), kerbs.mesh, slab.col -
//                    beside the wheel stops, bays and paint tools/castle/make_castle_parking.pl writes
//   race_track       assets/places/race_track: what stands along the dirt track and in its paddock (along.mesh,
//                    paddock.mesh, track.col with the colliders, the floodlights and - as marks - what breaks, the tyre
//                    walls, the grid and the gates; track.paint) and assets/regions: the track's ground as height tiles
//   race_pit         assets/places/race_pit: the mini game's ring on the ground and the pit (assets/track/pit.mesh and
//                    pit.col of tools/track/make_pit.py, turned along the pit lane), its spots as marks
//   castle_grounds   assets/places/castle_grounds: the castle's and the castle road's lamp posts, the stone bridge, the
//                    graveyard, the chapel's lantern; the bridge and the anti-aircraft vehicles as marks
//   castle_outposts  assets/places/castle_outpost_1 .. 7: the outpost towers
//                    (both: placed on the game's home ground, a file the game writes - `--ground`, VIBE_DUMP_HOME_GROUND;
//                    not in the default list, as they need that file)
#define NOMINMAX
#include "engine/highway.h"
#include "engine/highway_roadnet.h"
#include "engine/race_track.h"
#include "engine/prop_break.h"
#include "engine/sector.h"
#include "engine/globe.h"
#include "engine/track_dress.h"
#include "game/race.h"
#include "engine/region_tile.h"
#include "engine/sea_cliffs.h"
#include "engine/resource.h"
#include "engine/road_joins.h"
#include "engine/terrain.h"
#include "engine/world_places.h"
#include "engine/home_ground_dump.h"
#include "engine/road.h"
#include "engine/vk_engine/road_tone.h"
#include "game/level.h"
#include "game/minigame.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace vibe {
// (the level's and the yards' material tables: vk_engine/places/rocket.cpp kMats, quarry.cpp kQMats)
void dress_group(game::LevelMesh& m, const std::string& name);
void quarry_dress(game::LevelMesh& m, const std::string& name, glm::vec3 base);
float frand_range(uint32_t& s, float a, float b);      // (vk_engine/core/helpers.cpp: the placement code's numbers)
void track_piece_dress(game::LevelMesh& m, const std::string& mat);      // (vk_engine/places/race_track.cpp: the track's own materials, then the yards')
}  // namespace vibe

using namespace vibe;
namespace mg = vibe::game::minigame;

namespace {
// THE NUMBERS THE CODE HAD (terrain.h kLaunchSite*, kCastlePark; vk_engine.h's texture slots; rocket.cpp kHouseFloor).
constexpr float kSiteX = kLaunchSiteX, kSiteZ = kLaunchSiteZ, kSiteH = kLaunchSiteH;
constexpr int   kTexConcrete = 24, kTexAsphalt = 32, kTexGravel = 33;
constexpr float kHouseFloor = 0.30f;
constexpr int   kOctaves = 18;      // (the settings' default: the ground as drawn from close by)

float g_water = highway::roadnet::kWaterLevel;
std::string g_out = "assets/places";

struct Grp { std::string name; game::LevelMesh m; };

// A package's files, written from its `at`.
struct Pack {
    std::string id;
    glm::vec3 at{0.0f};
    std::vector<std::string> col, paint, mats;
    std::string dir() const { return g_out + "/" + id; }
    void line(std::vector<std::string>& to, const char* fmt, ...) {
        char b[512];
        va_list ap; va_start(ap, fmt); std::vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
        to.emplace_back(b);
    }
    void box(glm::vec3 lo, glm::vec3 hi) { lo -= at; hi -= at; line(col, "box %.3f %.3f %.3f %.3f %.3f %.3f", lo.x, lo.y, lo.z, hi.x, hi.y, hi.z); }
    // (`open`: a paving cars drive on that is not made solid tile by tile - its solid is the boxes beside it)
    void pad(float x0, float z0, float x1, float z1, float h0, float h1) { line(col, "pad %.3f %.3f %.3f %.3f %.3f %.3f open", x0 - at.x, z0 - at.z, x1 - at.x, z1 - at.z, h0 - at.y, h1 - at.y); }
    void nograss(glm::vec4 r) { line(col, "nograss %.3f %.3f %.3f %.3f", r.x - at.x, r.y - at.z, r.z - at.x, r.w - at.z); }
    void light(glm::vec3 p) { p -= at; line(col, "light %.3f %.3f %.3f", p.x, p.y, p.z); }
    void bay(glm::vec3 p, float yaw) { p -= at; line(col, "bay %.3f %.3f %.3f %.4f 0.00", p.x, p.y, p.z, yaw); }
    // a stripe on the paving: world points
    void stripe(const std::vector<glm::vec3>& pts, float width, const char* more = "") {
        if (pts.size() < 2) return;
        std::string s;
        char b[96];
        if (pts.size() == 2) {
            std::snprintf(b, sizeof(b), "line %.3f %.3f %.3f  %.3f %.3f %.3f  %.2f white%s", pts[0].x - at.x, pts[0].y - at.y, pts[0].z - at.z, pts[1].x - at.x, pts[1].y - at.y, pts[1].z - at.z, width, more);
            paint.emplace_back(b);
            return;
        }
        std::snprintf(b, sizeof(b), "polyline %.2f white%s n %zu", width, more, pts.size());
        s = b;
        for (const glm::vec3& p : pts) { std::snprintf(b, sizeof(b), "  %.3f %.3f %.3f", p.x - at.x, p.y - at.y, p.z - at.z); s += b; }
        paint.push_back(s);
    }
};

void put_file(const std::string& path, const std::string& text) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream f(path, std::ios::binary);
    f << text;
    std::printf("  %s (%zu bytes)\n", path.c_str(), text.size());
}
void put_lines(const std::string& path, const std::string& head, const std::vector<std::string>& lines) {
    // (the manifest is kept by hand: its `material` lines are said, not written)
    if (path.size() > 13 && path.compare(path.size() - 13, 13, "materials.txt") == 0) { std::printf("  the manifest's material lines:\n"); for (const std::string& l : lines) std::printf("    %s\n", l.c_str()); return; }
    std::string t = head;
    for (const std::string& l : lines) { t += l; t += '\n'; }
    put_file(path, t);
}
// `<x>.mesh`: a group a material, three corners a triangle, from `at`.
void put_mesh(const std::string& path, const std::vector<Grp*>& groups, glm::vec3 at) {
    std::string t;
    char b[160];
    for (const Grp* g : groups) {
        if (g->m.idx.empty()) continue;
        std::snprintf(b, sizeof(b), "mesh %s %zu\n", g->name.c_str(), g->m.idx.size() / 3);
        t += b;
        for (const uint32_t i : g->m.idx) {
            const game::LevelVertex& v = g->m.verts[i];
            std::snprintf(b, sizeof(b), "%.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f\n", v.p.x - at.x, v.p.y - at.y, v.p.z - at.z, v.n.x, v.n.y, v.n.z, v.u, v.v);
            t += b;
        }
    }
    put_file(path, t);
}
// A manifest's `material` line for a dressed mesh (place_package.h; package_stream.cpp p_dress reads it back the same).
std::string material(const std::string& name, const game::LevelMesh& m, float tile = 1.0f) {
    char b[256];
    std::string s;
    std::snprintf(b, sizeof(b), "material %s %d %.4g %.4g %.4g", name.c_str(), m.tex_albedo, m.tint.x, m.tint.y, m.tint.z);
    s = b;
    if (std::abs(tile - 1.0f) > 1e-4f) { std::snprintf(b, sizeof(b), " tile %.4g", tile); s += b; }
    if (m.emissive != glm::vec3(0.0f)) { std::snprintf(b, sizeof(b), " %s %.4g %.4g %.4g", m.full_emissive ? "glow" : "own", m.emissive.x, m.emissive.y, m.emissive.z); s += b; }
    if (m.lit_by_day) s += " day";
    if (m.point_lamp > 0.0f) { std::snprintf(b, sizeof(b), " point %.4g", m.point_lamp); s += b; }
    return s;
}
// ... for every group of a model file, by one of the game's tables (`yard`: quarry.cpp's, else rocket.cpp's).
void materials_of(const std::string& file, bool yard, std::vector<std::string>& out) {
    for (game::MeshGroup& g : game::load_mesh_groups(file.c_str())) {
        const size_t bar = g.name.find_first_of("|.");
        const std::string name = bar == std::string::npos ? g.name : g.name.substr(bar + 1);
        game::LevelMesh probe;
        probe.verts.push_back({ glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 1.0f, 1.0f });
        if (yard) quarry_dress(probe, name, glm::vec3(0.0f)); else dress_group(probe, name);
        const std::string l = material(name, probe, 1.0f / probe.verts[0].u);
        if (std::find(out.begin(), out.end(), l) == out.end()) out.push_back(l);
    }
}

game::LevelMesh start(int tex, glm::vec3 tint, glm::vec4 emissive = glm::vec4(0.0f)) {
    game::LevelMesh m;
    m.tex_albedo = m.tex_normal = tex;
    m.tint = tint; m.fallback = tex >= 0 ? tint * 0.25f : tint;
    m.relief = 0.0f;
    m.emissive = glm::vec3(emissive); m.full_emissive = emissive.a > 0.5f;
    return m;
}
void quad(game::LevelMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, float tile) {
    glm::vec3 n = glm::cross(b - a, d - a);
    n = glm::length(n) > 1e-9f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
    const uint32_t i0 = uint32_t(m.verts.size());
    for (const glm::vec3& p : { a, b, c, d }) {
        // (texture by the metre: across the larger two of the normal's planes)
        const glm::vec2 uv = std::abs(n.y) > 0.6f ? glm::vec2(p.x, p.z) : std::abs(n.x) > 0.6f ? glm::vec2(p.z, p.y) : glm::vec2(p.x, p.y);
        m.verts.push_back({ p, n, uv.x / tile, uv.y / tile });
    }
    m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
}
void box(game::LevelMesh& m, glm::vec3 lo, glm::vec3 hi, float tile, bool bottom = false) {
    quad(m, { lo.x, hi.y, lo.z }, { lo.x, hi.y, hi.z }, { hi.x, hi.y, hi.z }, { hi.x, hi.y, lo.z }, tile);       // top
    quad(m, { lo.x, lo.y, hi.z }, { hi.x, lo.y, hi.z }, { hi.x, hi.y, hi.z }, { lo.x, hi.y, hi.z }, tile);       // +z
    quad(m, { hi.x, lo.y, lo.z }, { lo.x, lo.y, lo.z }, { lo.x, hi.y, lo.z }, { hi.x, hi.y, lo.z }, tile);       // -z
    quad(m, { hi.x, lo.y, hi.z }, { hi.x, lo.y, lo.z }, { hi.x, hi.y, lo.z }, { hi.x, hi.y, hi.z }, tile);       // +x
    quad(m, { lo.x, lo.y, lo.z }, { lo.x, lo.y, hi.z }, { lo.x, hi.y, hi.z }, { lo.x, hi.y, lo.z }, tile);       // -x
    if (bottom) quad(m, { lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { hi.x, lo.y, hi.z }, { lo.x, lo.y, hi.z }, tile);
}
// The ground AS IT IS DRAWN from close by: all its octaves and the close relief on top.
float drawn(float x, float z) {
    const float gh = world_ground_height(x, z, g_water, kOctaves);
    return gh + std::max(0.0f, raymarch_ground_relief(x, z, gh, g_water));
}
std::string places_block(const std::string& id, const std::string& note, glm::vec4 rect, glm::vec3 at) {
    char b[512];
    std::snprintf(b, sizeof(b), "# %s\n# Written by vibe_placeauthor (tools/place_pkg/author_main.cpp): home coordinates.\nplace %s\n  shape rect %.2f %.2f %.2f %.2f\n  at %.3f %.3f %.3f\n",
                  note.c_str(), id.c_str(), rect.x, rect.y, rect.z, rect.w, at.x, at.y, at.z);
    return b;
}
const char* kColHead = "# The sidecar (engine/place_package.h) - from the place's `at`, game space (x east, y up, z south). Written by\n"
                       "# vibe_placeauthor (tools/place_pkg/author_main.cpp): not by hand.\n";

// ---------------------------------------------------------------------------------------------------------------
// THE CONTROL HOUSE: its colliders and roof (rocket.cpp place_house had them typed in), and its way in - a concrete
// slab before the door's steps, flush with the ground, and a worn gravel path curving out to the pad's apron, ending
// in a step up onto the apron's edge (place_house_path; 2026-11-27). Both follow the ground as drawn.
void control_house() {
    Pack P; P.id = "control_house";
    const glm::vec3 hp(kSiteX - 88.0f, kSiteH - 0.03f, kSiteZ - 14.0f);
    P.at = hp;
    std::printf("control_house at (%.2f, %.2f, %.2f)\n", hp.x, hp.y, hp.z);
    {   // house.col: the model's colliders (house-local), its roof
        Pack H; H.id = P.id; H.at = glm::vec3(0.0f);
        const float F = kHouseFloor, W = F + 3.0f;
        H.col.push_back("# the house itself (its model: house.mesh, tools/rocket/make_rocket.py)");
        H.line(H.col, "shelter %.3f %.3f %.3f %.3f %.3f", -3.9f, -3.4f, 3.9f, 3.4f, kHouseFloor + 3.25f);
        H.box({ -3.8f, -3.0f, -3.3f }, { 3.8f, F, 3.3f });                                 // plinth + floor
        H.box({ -3.5f, F, -3.0f }, { -3.2f, W, 3.0f });                                    // west wall
        H.box({ 3.2f, F, -3.0f }, { 3.5f, W, 3.0f });                                      // east wall (window)
        H.box({ -3.5f, F, -3.0f }, { 3.5f, W, -2.7f });                                    // north wall
        H.box({ -3.5f, F, 2.7f }, { -2.5f, W, 3.0f });                                     // south wall, either side of the door
        H.box({ -1.5f, F, 2.7f }, { 3.5f, W, 3.0f });
        H.box({ -2.5f, F + 2.1f, 2.7f }, { -1.5f, W, 3.0f });
        H.box({ -4.0f, W, -3.5f }, { 4.0f, W + 0.34f, 3.5f });                             // roof
        H.box({ 2.05f, F, -2.2f }, { 3.2f, F + 0.96f, 2.2f });                             // console
        H.box({ -3.2f, F, -2.7f }, { -2.1f, F + 1.9f, -2.15f });                           // locker
        H.box({ -2.8f, -1.5f, 3.0f }, { -1.2f, F - 0.02f, 3.9f });                         // steps
        H.box({ -2.8f, -1.5f, 3.9f }, { -1.2f, F - 0.17f, 4.6f });
        // (the launch button's top, house-local: rocket.cpp reads it - make_rocket.py BUTTON)
        H.line(H.col, "button %.3f %.3f %.3f", 2.55f, kHouseFloor + 1.09f, 0.0f);
        put_lines(P.dir() + "/house.col", kColHead, H.col);
    }
    auto ground = [&](float x, float z) { return drawn(x, z); };
    auto vert = [](game::LevelMesh& m, glm::vec3 p, glm::vec3 n, float tile) {
        const glm::vec2 uv = std::abs(n.y) > 0.6f ? glm::vec2(p.x, p.z) : std::abs(n.x) > 0.6f ? glm::vec2(p.z, p.y) : glm::vec2(p.x, p.y);
        m.verts.push_back({ p, n, uv.x / tile, uv.y / tile });
    };
    // a level block: top at `top`, sides down to `bot` (no bottom)
    auto block = [&](game::LevelMesh& m, glm::vec2 lo, glm::vec2 hi, float top, float bot, float tile) {
        quad(m, { lo.x, top, lo.y }, { lo.x, top, hi.y }, { hi.x, top, hi.y }, { hi.x, top, lo.y }, tile);
        quad(m, { lo.x, bot, hi.y }, { hi.x, bot, hi.y }, { hi.x, top, hi.y }, { lo.x, top, hi.y }, tile);
        quad(m, { hi.x, bot, lo.y }, { lo.x, bot, lo.y }, { lo.x, top, lo.y }, { hi.x, top, lo.y }, tile);
        quad(m, { hi.x, bot, hi.y }, { hi.x, bot, lo.y }, { hi.x, top, lo.y }, { hi.x, top, hi.y }, tile);
        quad(m, { lo.x, bot, lo.y }, { lo.x, bot, hi.y }, { lo.x, top, hi.y }, { lo.x, top, lo.y }, tile);
    };
    Grp conc{ "path_slab", start(kTexConcrete, glm::vec3(0.92f, 0.91f, 0.88f)) }, grit{ "path_grit", start(kTexGravel, glm::vec3(0.82f, 0.76f, 0.66f)) };
    conc.m.fallback = conc.m.tint * 0.3f; grit.m.fallback = grit.m.tint * 0.3f;
    // -- the slab: before the steps (house-local x -2.8 .. -1.2, out to z 4.6), 2.8 x 1.9 m --
    const glm::vec2 s0(hp.x - 3.4f, hp.z + 4.6f), s1(hp.x - 0.6f, hp.z + 6.5f);
    float gmax = -1e9f, gmin = 1e9f;
    for (float fx = s0.x; fx <= s1.x + 1e-3f; fx += 0.2f) for (float fz = s0.y; fz <= s1.y + 1e-3f; fz += 0.2f) { const float g = ground(fx, fz); gmax = std::max(gmax, g); gmin = std::min(gmin, g); }
    const float slab_top = gmax + 0.03f;           // (over the highest of the ground's close relief under it)
    block(conc.m, s0, s1, slab_top, gmin - 0.3f, 1.6f);
    P.col.push_back("# the way in: the slab before the door, the gravel path to the pad's apron, the step onto it");
    P.nograss(glm::vec4(s0.x - 0.2f, s0.y - 0.1f, s1.x + 0.2f, s1.y + 0.25f));
    // -- the path: a quadratic curve from the slab's front edge to the apron's west edge --
    const float apron_x = kSiteX - 70.0f, apron_top = kSiteH + 0.35f;
    const glm::vec2 A(hp.x - 2.0f, s1.y - 0.05f);
    const glm::vec2 E(apron_x - 0.75f, kSiteZ - 1.5f);
    const glm::vec2 C(A.x + 2.5f, E.y + 1.5f);                   // (out from the door first, then round toward the pad)
    auto at = [&](float t) { const float u = 1.0f - t; return u * u * A + 2.0f * u * t * C + t * t * E; };
    float len = 0.0f;
    for (int i = 1; i <= 64; ++i) len += glm::distance(at(float(i - 1) / 64.0f), at(float(i) / 64.0f));
    const int n = std::max(8, int(len / 0.4f));
    // (a low bed of grit: 7 cm over the ground along its crown, its edges sloping 18 cm out to 4 cm under it - the
    //  ground's close relief, stones and rills a hand high, stands up through anything laid flat on it)
    constexpr float kCrown = 0.07f, kEdge = 0.18f;
    uint32_t prev = 0;
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / float(n);
        const glm::vec2 p = at(t);
        const glm::vec2 d = glm::normalize(at(std::min(t + 0.01f, 1.0f)) - at(std::max(t - 0.01f, 0.0f)));
        const glm::vec2 side(-d.y, d.x);
        // worn: about 1.1 m wide, wider where it bends and at the ends, the edges ragged
        const float s = float(i) * 0.4f;
        const float w = 0.55f + 0.08f * std::sin(s * 0.9f + 1.3f) + 0.05f * std::sin(s * 2.7f) + 0.12f * (1.0f - std::min(1.0f, std::min(t, 1.0f - t) * 8.0f));
        const float jl = 0.06f * std::sin(s * 5.3f + 0.7f), jr = 0.06f * std::sin(s * 4.1f + 2.1f);
        const glm::vec2 l = p + side * (w + jl), r = p - side * (w + jr);
        const glm::vec2 lo = l + side * kEdge, ro = r - side * kEdge;
        const uint32_t il = uint32_t(grit.m.verts.size());
        vert(grit.m, glm::vec3(lo.x, ground(lo.x, lo.y) - 0.04f, lo.y), glm::vec3(0.0f, 1.0f, 0.0f), 2.0f);
        vert(grit.m, glm::vec3(l.x, ground(l.x, l.y) + kCrown, l.y), glm::vec3(0.0f, 1.0f, 0.0f), 2.0f);
        vert(grit.m, glm::vec3(r.x, ground(r.x, r.y) + kCrown, r.y), glm::vec3(0.0f, 1.0f, 0.0f), 2.0f);
        vert(grit.m, glm::vec3(ro.x, ground(ro.x, ro.y) - 0.04f, ro.y), glm::vec3(0.0f, 1.0f, 0.0f), 2.0f);
        if (i > 0) {
            auto tri = [&](uint32_t i0, uint32_t i1, uint32_t i2) {      // (front faces up)
                const glm::vec3 a = grit.m.verts[i0].p, b = grit.m.verts[i1].p, c = grit.m.verts[i2].p;
                if (glm::cross(b - a, c - a).y < 0.0f) std::swap(i1, i2);
                grit.m.idx.insert(grit.m.idx.end(), { i0, i1, i2 });
            };
            for (uint32_t k = 0; k < 3; ++k) { tri(prev + k, prev + k + 1, il + k + 1); tri(prev + k, il + k + 1, il + k); }
        }
        prev = il;
        if (i % 2 == 0) { const float h = w + kEdge + 0.2f; P.nograss(glm::vec4(p.x - h, p.y - h, p.x + h, p.y + h)); }
    }
    // a step up onto the apron where the path meets it (and a walker's box for it)
    const float step_top = 0.5f * (ground(E.x, E.y) + apron_top);
    const glm::vec2 st0(E.x - 0.05f, E.y - 0.85f), st1(apron_x + 0.02f, E.y + 0.85f);
    block(conc.m, st0, st1, step_top, ground(E.x, E.y) - 0.3f, 1.6f);
    P.box(glm::vec3(st0.x, ground(E.x, E.y) - 0.3f, st0.y), glm::vec3(st1.x, step_top, st1.y));
    P.nograss(glm::vec4(st0.x - 0.2f, st0.y - 0.2f, st1.x + 0.2f, st1.y + 0.2f));
    std::printf("  path from the door (%.1f, %.1f) to the apron (%.1f, %.1f): %.1f m, %d pieces; slab top %.2f, ground %.2f .. %.2f\n", A.x, A.y, E.x, E.y, len, n, slab_top, gmin, gmax);
    put_mesh(P.dir() + "/path.mesh", { &conc, &grit }, P.at);
    put_lines(P.dir() + "/path.col", kColHead, P.col);
    put_file(P.dir() + "/control_house.places", places_block(P.id, "THE LAUNCH SITE'S CONTROL HOUSE: west of the pad, on the pad's own level ground, its window to the rocket. `at`: its floor's underside.",
                                                             glm::vec4(hp.x - 4.0f, hp.z - 3.5f, hp.x + 4.0f, hp.z + 6.6f), hp));
    std::vector<std::string> mats;
    materials_of(P.dir() + "/house.mesh", false, mats);
    mats.push_back(material(conc.name, conc.m)); mats.push_back(material(grit.name, grit.m));
    put_lines(P.dir() + "/materials.txt", "# the `material` lines of place.pkg, as the game's tables give them (vibe_placeauthor): paste into the manifest\n", mats);
}

// ---------------------------------------------------------------------------------------------------------------
// THE LAUNCH SITE'S CAR PARK east of the pavilion: an asphalt slab level with the pad's apron, marked bays, a kerb,
// lamp posts; THE ACCESS ROAD from its east aisle to the coast road (2026-12-02), on the ground as drawn, with its
// mouth; THE FENCE round the pad, the office, the houses and the car park; and where THE GATE stands on the road
// (the package launch_gate). rocket.cpp place_parking, as it was.
void launch_car_park() {
    const float T = kSiteH + 0.35f;                     // (the apron's top)
    const float X0 = kSiteX + 26.0f, X1 = kSiteX + 70.0f, Z0 = kSiteZ - 106.0f, Z1 = kSiteZ - 70.0f;
    Pack P; P.id = "launch_car_park";
    P.at = glm::vec3(0.5f * (X0 + X1), T, 0.5f * (Z0 + Z1));
    Pack G; G.id = "launch_gate";
    Grp asphalt{ "asphalt", start(kTexAsphalt, glm::vec3(0.92f)) };
    // (the access road and its mouth are one paving with the coast road: road_tone.h - the car park's slab is its own)
    Grp road{ "road", start(kTexAsphalt, kRoadMeshTint) };
    Grp kerb{ "kerb", start(24, glm::vec3(1.0f)) };
    Grp steel{ "steel", start(-5, glm::vec3(0.30f, 0.31f, 0.33f)) };
    Grp lamp{ "lamp", start(-1, glm::vec3(1.0f, 0.96f, 0.86f), glm::vec4(2.6f, 2.4f, 2.0f, 1.0f)) };
    Grp fence{ "fence", start(-5, glm::vec3(0.20f, 0.22f, 0.24f)) };
    const float pl = 0.012f;      // (the paint's height over the paving, as the old boxes of paint had it)

    // -- the slab --
    box(asphalt.m, { X0, T - 2.8f, Z0 }, { X1, T, Z1 }, 3.0f);
    P.col.push_back("# the slab");
    P.box(glm::vec3(X0, T - 2.8f, Z0), glm::vec3(X1, T, Z1));
    P.nograss(glm::vec4(X0 - 0.6f, Z0 - 0.6f, X1 + 0.6f, Z1 + 0.6f));
    P.pad(X0, Z0, X1, Z1, T, T);

    const float az0 = Z0 + 6.4f, az1 = Z0 + 13.6f;               // the north aisle
    const float azc = 0.5f * (az0 + az1);
    float gate_x = 0.0f, road_x = X1 + 14.0f;
    {
        float d = 0.0f, h = kSiteH, s = 0.0f;
        // (the road's nearer edge at the aisle's latitude: walk east until the centre line is 5.4 m off)
        for (float x = X1; x < X1 + 220.0f; x += 0.5f)
            if (highway::nearest(x, azc, 40.0f, d, h, s) && d < 5.4f) { road_x = x; break; }
        const float rh = highway::ground(world_ground_height(road_x, azc, g_water, 9), road_x, azc) + 0.03f;
        // (it lies ON the ground all the way: 2 m pieces, each end at least 12 cm over the ground as drawn round it)
        std::vector<glm::vec2> prof;                               // (x, top)
        for (float x = X1; x < road_x - 1.0f; x += 2.0f) {
            const float lin = glm::mix(T, rh, (x - X1) / std::max(road_x - X1, 0.5f));
            float g = -1e9f;
            for (float dx : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f }) for (float z = az0; z <= az1 + 0.01f; z += 0.6f) g = std::max(g, drawn(x + dx, z));
            prof.push_back({ x, x == X1 ? T : std::max(lin, g + 0.12f) });
        }
        prof.push_back({ road_x, rh });
        auto top_at = [&](float x) {
            for (size_t i = 1; i < prof.size(); ++i)
                if (x <= prof[i].x) return glm::mix(prof[i - 1].y, prof[i].y, std::clamp((x - prof[i - 1].x) / std::max(prof[i].x - prof[i - 1].x, 1e-3f), 0.0f, 1.0f));
            return prof.back().y;
        };
        P.col.push_back("# the access road: a pad and a walker's floor every 2 m");
        for (size_t i = 1; i < prof.size(); ++i) {
            const float xa = prof[i - 1].x, xb = prof[i].x, ya = prof[i - 1].y, yb = prof[i].y;
            quad(road.m, { xa, ya, az0 }, { xa, ya, az1 }, { xb, yb, az1 }, { xb, yb, az0 }, 3.0f);
            quad(road.m, { xa, ya - 2.8f, az1 }, { xb, yb - 2.8f, az1 }, { xb, yb, az1 }, { xa, ya, az1 }, 3.0f);
            quad(road.m, { xb, yb - 2.8f, az0 }, { xa, ya - 2.8f, az0 }, { xa, ya, az0 }, { xb, yb, az0 }, 3.0f);
            P.pad(xa, az0, xb, az1, ya, yb);
            P.box(glm::vec3(xa, std::min(ya, yb) - 2.8f, az0), glm::vec3(xb, 0.5f * (ya + yb), az1));
        }
        P.nograss(glm::vec4(X1 - 0.5f, az0 - 0.6f, road_x + 0.5f, az1 + 0.6f));
        // its middle line (dashes): 3 m painted, 6 m bare, from 2 m beyond the slab
        {
            std::vector<glm::vec3> mid;
            float x = X1 + 2.0f, last = x;
            for (; x + 3.0f < road_x - 2.0f; x += 9.0f) last = x + 3.0f;
            for (float q = X1 + 2.0f; q < last + 1e-3f; q += 1.0f) mid.push_back(glm::vec3(std::min(q, last), top_at(std::min(q, last)) + pl, azc));
            P.paint.push_back("# the access road: its middle line");
            P.stripe(mid, 0.12f, " dash 3 6");
        }
        // THE MOUTH on the coast road: the corners rounded (6 m), the edge lines round them, give-way dashes across
        // the lane that leaves. The coast road's edge is found row by row - it does not cross the access road square.
        {
            const float R = 6.0f;
            auto edge_x = [&](float z) {
                float dd = 0.0f, hh = 0.0f, ss = 0.0f;
                for (float x = road_x - 4.0f; x < road_x + 6.0f; x += 0.1f)
                    if (highway::nearest(x, z, 40.0f, dd, hh, ss) && dd < 5.4f) return x;
                return road_x;
            };
            auto top = [&](float x, float z) { return std::max(top_at(std::min(x, road_x)), drawn(x, z) + 0.05f); };
            auto up = [&](game::LevelMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, float tile) {
                if (glm::cross(b - a, d - a).y < 0.0f) quad(m, a, d, c, b, tile); else quad(m, a, b, c, d, tile);
            };
            // (the coast road has a MOUTH here - engine/highway.cpp, Junction kTagLaunch: the ground draws the junction's
            //  paving and breaks the edge line, so the mesh ends a hand short of the coast road's edge)
            bool has_mouth = false;
            for (const highway::Junction& J : highway::junctions()) has_mouth = has_mouth || (J.on && J.kind == highway::Junction::kMouth && J.tag == highway::Junction::kTagLaunch);
            const float lap = has_mouth ? -0.10f : 0.9f;
            for (int i = 0; i < 12; ++i) {
                const float za = glm::mix(az0, az1, float(i) / 12.0f), zb = glm::mix(az0, az1, float(i + 1) / 12.0f);
                const float ea = edge_x(za) + lap, eb = edge_x(zb) + lap;
                up(road.m, { road_x - 0.05f, top(road_x, za), za }, { road_x - 0.05f, top(road_x, zb), zb }, { eb, top(eb, zb), zb }, { ea, top(ea, za), za }, 3.0f);
            }
            P.paint.push_back("# its mouth on the coast road: the edge lines, straight and round the corners; the give-way dashes");
            for (float sd : { -1.0f, 1.0f }) {                      // north, south
                const float ze = sd < 0.0f ? az0 : az1;             // the access road's edge
                const float xe = edge_x(ze + sd * R);
                const glm::vec2 C(xe - R, ze + sd * R);
                auto arc = [&](float a, float r) { return glm::vec2(C.x + r * std::sin(a), C.y - sd * r * std::cos(a)); };
                const int n = 12;
                std::vector<glm::vec3> line;
                for (int i = 0; i < n; ++i) {
                    const float a0 = 1.5708f * float(i) / float(n), a1 = 1.5708f * float(i + 1) / float(n);
                    const glm::vec2 p0 = arc(a0, R), p1 = arc(a1, R);
                    const float e0 = std::max(edge_x(p0.y), p0.x) + lap, e1 = std::max(edge_x(p1.y), p1.x) + lap;
                    up(road.m, { p0.x, top(p0.x, p0.y), p0.y }, { p1.x, top(p1.x, p1.y), p1.y }, { e1, top(e1, p1.y), p1.y }, { e0, top(e0, p0.y), p0.y }, 3.0f);
                    // (its rim down into the ground)
                    quad(road.m, { p0.x, top(p0.x, p0.y) - 0.6f, p0.y }, { p1.x, top(p1.x, p1.y) - 0.6f, p1.y }, { p1.x, top(p1.x, p1.y), p1.y }, { p0.x, top(p0.x, p0.y), p0.y }, 3.0f);
                    quad(road.m, { p1.x, top(p1.x, p1.y) - 0.6f, p1.y }, { p0.x, top(p0.x, p0.y) - 0.6f, p0.y }, { p0.x, top(p0.x, p0.y), p0.y }, { p1.x, top(p1.x, p1.y), p1.y }, 3.0f);
                    // the edge line round the corner (it ends 20 degrees short of the coast road: its tip lay on the rim over the verge)
                    if (i < n - 3) {
                        const glm::vec2 m0 = arc(a0, R + 0.31f), m1 = arc(a1, R + 0.31f);
                        if (line.empty()) line.push_back(glm::vec3(m0.x, top(m0.x, m0.y) + pl, m0.y));
                        line.push_back(glm::vec3(m1.x, top(m1.x, m1.y) + pl, m1.y));
                    }
                }
                P.stripe(line, 0.12f);
                P.nograss(glm::vec4(C.x - 0.4f, std::min(ze, C.y) - 0.4f, xe + 1.0f, std::max(ze, C.y) + 0.4f));
                // the straight edge line, as far as the corner begins
                const float z = (sd < 0.0f ? az0 + 0.25f : az1 - 0.37f) + 0.06f;
                std::vector<glm::vec3> st;
                for (float x = X1; x < C.x; x += 2.0f) st.push_back(glm::vec3(x, top_at(x) + pl, z));
                st.push_back(glm::vec3(C.x, top_at(C.x) + pl, z));
                P.stripe(st, 0.12f);
            }
            // give way: broad dashes across the lane that leaves (the south one), 1.2 m short of the coast road
            for (float z = azc + 0.35f; z + 0.6f < az1 - 0.3f; z += 0.9f)
                P.stripe({ glm::vec3(road_x - 1.45f, top_at(road_x - 1.45f) + pl, z), glm::vec3(road_x - 1.45f, top_at(road_x - 1.45f) + pl, z + 0.6f) }, 0.5f);
        }
        // THE GATE: 50 m from the car park (70 m and more of road before it: a queue never reaches the coast road)
        const float gx = X1 + 50.0f;
        gate_x = gx;
        G.at = glm::vec3(gx, top_at(gx), azc);
        {
            // (solid: the flank walls, the portal's columns, the booths, the barriers' housings - make_gate.py's numbers;
            //  the model's +Y is north: game z = gate z - Y)
            auto solid = [&](float x0, float y0, float x1, float y1, float hh) {
                G.box(glm::vec3(gx + x0, G.at.y - 0.6f, azc - std::max(y0, y1)), glm::vec3(gx + x1, G.at.y + hh, azc - std::min(y0, y1)));
            };
            for (float sd : { 1.0f, -1.0f }) {
                solid(0.3f, sd * 4.3f, 0.85f, sd * 14.6f, 1.1f);
                solid(8.7f, sd * 4.35f, 9.3f, sd * 4.95f, 5.0f);
                solid(4.9f, sd * 3.95f, 7.3f, sd * 5.65f, 2.5f);
                solid(3.68f, sd * 3.63f, 4.12f, sd * 4.07f, 1.1f);
            }
            G.nograss(glm::vec4(gx - 0.5f, azc - 15.0f, gx + 9.8f, azc + 15.0f));
        }
        // THE FENCE: from the gate's walls round the pad, the office, the houses and the car park. Posts 3 m apart on
        // the ground as it lies, three rails, bars between. One solid box a side.
        {
            const float fx0 = kSiteX - 108.0f, fx1 = gx + 0.55f, fz0 = Z0 - 3.0f, fz1 = kSiteZ + 100.0f, fh = 2.3f;
            auto gy = [&](float x, float z) { return world_ground_height(x, z, g_water, 9); };
            P.col.push_back("# the fence: one solid box a side");
            auto run = [&](glm::vec2 a, glm::vec2 b) {
                const float len = glm::distance(a, b);
                if (len < 0.5f) return;
                const int n = std::max(1, int(std::round(len / 3.0f)));
                const bool along_x = std::abs(b.x - a.x) > std::abs(b.y - a.y);
                float lo = 1e9f, hi = -1e9f;
                for (int i = 0; i <= n; ++i) {
                    const glm::vec2 p = glm::mix(a, b, float(i) / float(n));
                    const float y = gy(p.x, p.y);
                    lo = std::min(lo, y); hi = std::max(hi, y);
                    box(fence.m, { p.x - 0.05f, y - 0.4f, p.y - 0.05f }, { p.x + 0.05f, y + fh + 0.12f, p.y + 0.05f }, 1.0f);
                    if (i == n) break;
                    const glm::vec2 q = glm::mix(a, b, float(i + 1) / float(n));
                    const float y1 = 0.5f * (y + gy(q.x, q.y));
                    const glm::vec2 mn = glm::min(p, q), mx = glm::max(p, q);
                    for (float rz : { 0.25f, 1.25f, fh })
                        box(fence.m, along_x ? glm::vec3(mn.x, y1 + rz - 0.03f, mn.y - 0.02f) : glm::vec3(mn.x - 0.02f, y1 + rz - 0.03f, mn.y),
                                     along_x ? glm::vec3(mx.x, y1 + rz + 0.03f, mx.y + 0.02f) : glm::vec3(mx.x + 0.02f, y1 + rz + 0.03f, mx.y), 1.0f, true);
                    for (int k = 1; k < 6; ++k) {
                        const glm::vec2 c = glm::mix(p, q, float(k) / 6.0f);
                        box(fence.m, { c.x - 0.012f, y1 + 0.25f, c.y - 0.012f }, { c.x + 0.012f, y1 + fh + 0.1f, c.y + 0.012f }, 1.0f);
                    }
                }
                const glm::vec2 mn = glm::min(a, b), mx = glm::max(a, b);
                P.box(glm::vec3(mn.x - 0.05f, lo - 0.4f, mn.y - 0.05f), glm::vec3(mx.x + 0.05f, hi + fh, mx.y + 0.05f));
            };
            run({ fx1, azc - 14.6f }, { fx1, fz0 });                               // east, north of the gate
            run({ fx1, azc + 14.6f }, { fx1, fz1 });                               //       south of it
            // (the north side steps out round the houses' plot, assets/world/home.places `houses` and 5 m)
            const float nx0 = kSiteX - 45.0f, nx1 = kSiteX + 58.0f, nz = kSiteZ - 162.0f;      // (the row stands askew: its east house reaches x +50)
            run({ fx1, fz0 }, { nx1, fz0 });                                       // north, east of the houses
            run({ nx1, fz0 }, { nx1, nz });                                        // round them: east,
            run({ nx1, nz }, { nx0, nz });                                         //   north,
            run({ nx0, nz }, { nx0, fz0 });                                        //   west
            run({ nx0, fz0 }, { fx0, fz0 });                                       // north, west of the houses
            run({ fx0, fz0 }, { fx0, fz1 });                                       // west
            run({ fx0, fz1 }, { fx1, fz1 });                                       // south
        }
        std::printf("launch_car_park at (%.2f, %.2f, %.2f): (%.0f..%.0f, %.0f..%.0f), its road meets the coast road at x %.1f (%.2f m); launch_gate at (%.2f, %.3f, %.2f)\n",
                    P.at.x, P.at.y, P.at.z, X0, X1, Z0, Z1, road_x, rh, G.at.x, G.at.y, G.at.z);
    }

    // -- bays: a row along the north edge, a double row in the middle; aisles between --
    const float bay_w = 2.7f, bay_d = 5.3f;
    const int   n_bays = int((X1 - X0 - 5.0f) / bay_w);
    const float bx0 = 0.5f * (X0 + X1) - 0.5f * float(n_bays) * bay_w;
    struct Row { float z0; float yaw; };
    const Row rows[3] = { { Z0 + 0.9f, 0.0f }, { Z0 + 13.6f, 3.14159265f }, { Z0 + 13.6f + bay_d, 0.0f } };
    P.col.push_back("# the bays (rocket.cpp reads them: the cars the players find here) and the lamps");
    P.paint.push_back("# the bays' lines");
    for (int r = 0; r < 3; ++r) {
        const float z0 = rows[r].z0, z1 = z0 + bay_d;
        for (int k = 0; k <= n_bays; ++k) {
            const float x = bx0 + float(k) * bay_w;
            P.stripe({ glm::vec3(x, T, z0), glm::vec3(x, T, z1) }, 0.12f);
        }
        for (int k = 0; k < n_bays; ++k) P.bay(glm::vec3(bx0 + (float(k) + 0.5f) * bay_w, T, 0.5f * (z0 + z1)), rows[r].yaw);
    }
    P.stripe({ glm::vec3(bx0, T, rows[1].z0 + bay_d), glm::vec3(bx0 + float(n_bays) * bay_w, T, rows[1].z0 + bay_d) }, 0.12f);       // between the two middle rows
    P.stripe({ glm::vec3(bx0, T, rows[0].z0), glm::vec3(bx0 + float(n_bays) * bay_w, T, rows[0].z0) }, 0.12f);                         // the north row's head
    // -- the kerb: north and west whole, east but for the way out --
    const float kw = 0.22f, kh = 0.13f;
    box(kerb.m, { X0, T, Z0 }, { X1, T + kh, Z0 + kw }, 4.0f);
    box(kerb.m, { X0, T, Z0 }, { X0 + kw, T + kh, Z1 }, 4.0f);
    box(kerb.m, { X1 - kw, T, Z0 }, { X1, T + kh, az0 }, 4.0f);
    box(kerb.m, { X1 - kw, T, az1 }, { X1, T + kh, Z1 - 6.0f }, 4.0f);
    // -- lamp posts on the middle rows' line and the north edge --
    for (const glm::vec2& lp : { glm::vec2(X0 + 9.0f, rows[1].z0 + bay_d), glm::vec2(X1 - 9.0f, rows[1].z0 + bay_d), glm::vec2(0.5f * (X0 + X1), Z0 + 0.5f) }) {
        box(steel.m, { lp.x - 0.07f, T, lp.y - 0.07f }, { lp.x + 0.07f, T + 6.6f, lp.y + 0.07f }, 1.0f);
        box(steel.m, { lp.x - 0.9f, T + 6.5f, lp.y - 0.10f }, { lp.x + 0.9f, T + 6.62f, lp.y + 0.10f }, 1.0f, true);
        for (float sx : { -0.62f, 0.62f }) box(lamp.m, { lp.x + sx - 0.24f, T + 6.44f, lp.y - 0.09f }, { lp.x + sx + 0.24f, T + 6.5f, lp.y + 0.09f }, 1.0f, true);
        P.light(glm::vec3(lp.x, T + 6.2f, lp.y));
        P.box(glm::vec3(lp.x - 0.1f, T, lp.y - 0.1f), glm::vec3(lp.x + 0.1f, T + 6.6f, lp.y + 0.1f));
    }
    put_mesh(P.dir() + "/car_park.mesh", { &asphalt, &kerb, &steel, &lamp }, P.at);
    put_mesh(P.dir() + "/fence.mesh", { &fence }, P.at);      // (a file of its own: thin bars, drawn near only - not in the far stand-in)
    put_mesh(P.dir() + "/road.mesh", { &road }, P.at);
    put_lines(P.dir() + "/car_park.col", kColHead, P.col);
    put_lines(P.dir() + "/car_park.paint", "vibe-paint 1\nwear_seed 742\n# The launch site's car park and access road: their markings, in the place's frame. Written by vibe_placeauthor.\n", P.paint);
    put_file(P.dir() + "/launch_car_park.places", places_block(P.id, "THE LAUNCH SITE'S CAR PARK east of the pavilion, its access road to the coast road, the site's fence. `at`: the slab's middle, its top.",
                                                               glm::vec4(X0, Z0, X1, Z1), P.at));
    std::vector<std::string> mats;
    for (const Grp* g : { &asphalt, &road, &kerb, &steel, &lamp, &fence }) mats.push_back(material(g->name, g->m));
    put_lines(P.dir() + "/materials.txt", "# the `material` lines of place.pkg (vibe_placeauthor): paste into the manifest\n", mats);
    // the gate
    put_lines(G.dir() + "/gate.col", std::string(kColHead) + "# the gate's solids (tools/signal/make_gate.py's numbers); its model: gate.mesh\n", G.col);
    put_file(G.dir() + "/launch_gate.places", places_block(G.id, "THE LAUNCH SITE'S GATE on its access road, 50 m from the car park: a portal, two booths, barriers, flank walls. `at`: the road's top on its axis.",
                                                           glm::vec4(gate_x - 0.5f, azc - 15.0f, gate_x + 9.8f, azc + 15.0f), G.at));
    mats.clear();
    materials_of(G.dir() + "/gate.mesh", false, mats);
    put_lines(G.dir() + "/materials.txt", "# the `material` lines of place.pkg, as the game's table gives them (vibe_placeauthor): paste into the manifest\n", mats);
}

// ---------------------------------------------------------------------------------------------------------------
// THE CAR PARK AT THE CASTLE LANE'S END (terrain.h kCastlePark; its terrace: world.cpp): 26 x 22 m of asphalt on the
// knoll east of the stone bridge's far end, a kerb all round but for the gate where the lane comes in - with the bell
// mouth's kerbs -, two lamps, a "P" board. rocket.cpp place_castle_parking, as it was. The bays' lines, the wheel
// stops and the bays are tools/castle/make_castle_parking.pl's.
void castle_car_park() {
    glm::vec3 le, ld;
    if (!highway::lane_end(le, ld)) { std::printf("castle_car_park: the castle lane has no end - nothing written\n"); return; }
    const float X0 = kCastlePark[0], Z0 = kCastlePark[1], X1 = kCastlePark[2], Z1 = kCastlePark[3];
    const float T = le.y + 0.03f;                              // (the terrace lies 45 cm under this: world.cpp)
    Pack P; P.id = "castle_car_park";
    const places::Place* pl = places::home().find(P.id);
    P.at = pl && pl->has_at ? pl->at : glm::vec3(0.5f * (X0 + X1), T, 0.5f * (Z0 + Z1));
    std::printf("castle_car_park: %.0f x %.0f m at %.3f m (the level file's `at` %.3f), its gate at z %.2f\n", X1 - X0, Z1 - Z0, T, P.at.y, le.z);
    Grp asphalt{ "asphalt", start(kTexAsphalt, glm::vec3(0.92f)) };
    Grp kerb{ "kerb", start(24, glm::vec3(1.0f)) };
    Grp steel{ "steel", start(-5, glm::vec3(0.30f, 0.31f, 0.33f)) };
    Grp lamp{ "lamp", start(-1, glm::vec3(1.0f, 0.96f, 0.86f), glm::vec4(2.6f, 2.4f, 2.0f, 1.0f)) };
    Grp sign{ "sign", start(-1, glm::vec3(0.04f, 0.16f, 0.55f)) };
    Grp letter{ "letter", start(-1, glm::vec3(0.80f, 0.80f, 0.77f)) };
    // -- the slab. Where the lane comes in (the east side) the GROUND draws the road on to the slab's edge, widening
    //    into it with a bell mouth (highway.h kEnd + end_mouth_out, kLaneMouthR), and the slab's edge dives under it
    //    (`stream slab .. joins`: road_joins "castle_gate") - one surface, no lip. --
    const int lane = highway::road_line("castle_lane");
    const float hw = highway::kPaved * (lane >= 0 ? highway::line_width(lane) : 0.364f), R = highway::kLaneMouthR;
    const float gz0 = le.z - (hw + R), gz1 = le.z + (hw + R);  // the gate: the mouth's width at the slab's edge
    box(asphalt.m, { X0, T - 3.0f, Z0 }, { X1, T, Z1 }, 3.0f);
    P.col.push_back("# the slab (its solid's top under the ground's road: nothing to walk into at its edge)");
    P.box(glm::vec3(X0, T - 3.0f, Z0), glm::vec3(X1, T - 0.06f, Z1));
    P.nograss(glm::vec4(X0 - 0.8f, Z0 - 0.8f, X1 + 3.5f, Z1 + 0.8f));
    P.pad(X0, Z0, X1, Z1, T, T);
    // -- the kerb: all round, open at the gate --
    const float kw = 0.24f, kh = 0.14f;
    P.col.push_back("# the kerbs, the bell mouth's, the lamps, the board");
    auto kerb_run = [&](glm::vec3 lo, glm::vec3 hi) { box(kerb.m, lo, hi, 4.0f); P.box(lo, hi); };
    kerb_run({ X0 - kw, T - 0.4f, Z1 }, { X1 + kw, T + kh, Z1 + kw });
    kerb_run({ X0 - kw, T - 0.4f, Z0 - kw }, { X1 + kw, T + kh, Z0 });
    kerb_run({ X0 - kw, T - 0.4f, Z0 }, { X0, T + kh, Z1 });
    kerb_run({ X1, T - 0.4f, Z0 }, { X1 + kw, T + kh, gz0 });
    kerb_run({ X1, T - 0.4f, gz1 }, { X1 + kw, T + kh, Z1 });
    // -- the bell mouth's kerbs: the east kerb turns out of the gate along each quarter circle (centre R east of the
    //    slab's edge, hw + R to the side of the lane's axis) and runs down to nothing where the road's own edge begins
    {
        const float yb = le.y - 0.35f;
        constexpr int kSeg = 10;
        for (int side = -1; side <= 1; side += 2) {
            const glm::vec2 c(X1 + R, le.z + float(side) * (hw + R));            // (x, z) of the arc's centre
            for (int k = 0; k < kSeg; ++k) {
                // phi 0: at the road's edge (x = X1 + R, |v| = hw); phi pi/2: at the slab's edge (x = X1, |v| = hw + R)
                const float p0 = 1.5707963f * float(k) / float(kSeg), p1 = 1.5707963f * float(k + 1) / float(kSeg);
                auto at = [&](float ph, float rad) { return glm::vec2(c.x - rad * std::sin(ph), c.y - float(side) * rad * std::cos(ph)); };
                auto rise = [&](float ph) { const float t = std::clamp(ph / 0.6f, 0.0f, 1.0f); return le.y + 0.005f + (T + kh - le.y - 0.005f) * t * t * (3.0f - 2.0f * t); };
                const glm::vec2 i0 = at(p0, R), i1 = at(p1, R), o0 = at(p0, R - kw), o1 = at(p1, R - kw);
                const float t0 = rise(p0), t1 = rise(p1);
                const glm::vec3 I0(i0.x, t0, i0.y), I1(i1.x, t1, i1.y), O0(o0.x, t0, o0.y), O1(o1.x, t1, o1.y);
                const glm::vec3 Ib0(i0.x, yb, i0.y), Ib1(i1.x, yb, i1.y), Ob0(o0.x, yb, o0.y), Ob1(o1.x, yb, o1.y);
                // (wound so that each face looks out: the top up, the inner face to the paving, the outer one away)
                if (side < 0) { quad(kerb.m, I0, O0, O1, I1, 4.0f); quad(kerb.m, Ib0, I0, I1, Ib1, 4.0f); quad(kerb.m, Ob1, O1, O0, Ob0, 4.0f); }
                else          { quad(kerb.m, I1, O1, O0, I0, 4.0f); quad(kerb.m, Ib1, I1, I0, Ib0, 4.0f); quad(kerb.m, Ob0, O0, O1, Ob1, 4.0f); }
                if (std::max(t0, t1) > le.y + 0.06f) P.box(glm::min(glm::min(Ob0, Ib1), glm::min(Ob1, Ib0)), glm::max(glm::max(I0, I1), glm::max(O0, O1)));
            }
        }
    }
    // -- two lamps on the south side, and a "P" board by the gate --
    for (const glm::vec2& lp : { glm::vec2(X0 + 6.5f, Z1 + 0.12f), glm::vec2(X1 - 6.5f, Z1 + 0.12f) }) {
        box(steel.m, { lp.x - 0.07f, T, lp.y - 0.07f }, { lp.x + 0.07f, T + 6.0f, lp.y + 0.07f }, 1.0f);
        box(steel.m, { lp.x - 0.09f, T + 5.9f, lp.y - 1.3f }, { lp.x + 0.09f, T + 6.0f, lp.y + 0.07f }, 1.0f, true);
        box(lamp.m, { lp.x - 0.20f, T + 5.84f, lp.y - 1.3f }, { lp.x + 0.20f, T + 5.9f, lp.y - 0.7f }, 1.0f, true);
        P.light(glm::vec3(lp.x, T + 5.6f, lp.y - 1.0f));
        P.box(glm::vec3(lp.x - 0.1f, T, lp.y - 0.1f), glm::vec3(lp.x + 0.1f, T + 6.0f, lp.y + 0.1f));
    }
    {   // (the board faces east, toward who comes up the lane: +z is on the reader's right)
        const float sx = X1 + 0.5f, sz = gz1 + 1.0f;
        box(steel.m, { sx - 0.04f, T, sz - 0.04f }, { sx + 0.04f, T + 2.6f, sz + 0.04f }, 1.0f);
        box(sign.m, { sx + 0.04f, T + 1.9f, sz - 0.35f }, { sx + 0.06f, T + 2.6f, sz + 0.35f }, 1.0f, true);
        box(letter.m, { sx + 0.06f, T + 2.0f, sz + 0.08f }, { sx + 0.075f, T + 2.5f, sz + 0.16f }, 1.0f, true);
        box(letter.m, { sx + 0.06f, T + 2.42f, sz - 0.14f }, { sx + 0.075f, T + 2.5f, sz + 0.08f }, 1.0f, true);
        box(letter.m, { sx + 0.06f, T + 2.22f, sz - 0.14f }, { sx + 0.075f, T + 2.30f, sz + 0.08f }, 1.0f, true);
        box(letter.m, { sx + 0.06f, T + 2.22f, sz - 0.16f }, { sx + 0.075f, T + 2.5f, sz - 0.08f }, 1.0f, true);
        P.box(glm::vec3(sx - 0.08f, T, sz - 0.08f), glm::vec3(sx + 0.08f, T + 2.6f, sz + 0.08f));
    }
    put_mesh(P.dir() + "/slab.mesh", { &asphalt }, P.at);
    put_mesh(P.dir() + "/kerbs.mesh", { &kerb, &steel, &lamp, &sign, &letter }, P.at);
    put_lines(P.dir() + "/slab.col", kColHead, P.col);
    std::vector<std::string> mats;
    for (const Grp* g : { &asphalt, &kerb, &steel, &lamp, &sign, &letter }) mats.push_back(material(g->name, g->m));
    put_lines(P.dir() + "/materials.txt", "# the `material` lines of place.pkg for slab.mesh and kerbs.mesh (vibe_placeauthor): paste into the manifest\n", mats);
}

// ---------------------------------------------------------------------------------------------------------------
// THE DIRT RACE TRACK (vk_engine/places/race_track.cpp place_race_track, as it was; docs/ARCHITECTURE.md "Step Q").
// The track is data (assets/world/home.track, engine/race_track.h); what stands along it was put there at every
// start, piece by piece of the kit (assets/track/kit.mesh, dress.mesh), on the ground as the track shapes it.
//   WHAT STANDS      (the gantry, the stands, the paddock's sheds, masts ..) is merged by material into along.mesh and
//                    paddock.mesh, with its boxes and lamps in track.col
//   WHAT BREAKS      (posts, boards, bales, cones, drums, hoardings, fences, poles ..: places/roadside_break.cpp) and
//                    THE TYRE WALLS (places/tyre_walls.cpp) stay behaviour: track.col lists them as marks, in the order
//                    the code made them (a breakable's number is its id on the network) -
//                      loose <source> <kind> <piece> <x> <y> <z> <fx> <fz> <solid 0|1> <lift>
//                      tyres <x> <z> <fx> <fz> <side>
//                    (x, z from the place's `at`; y: the lowest ground under the piece's footprint, from `at`)
//   THE GRID, THE GATES  marks too: `slot <x> <y> <z> <yaw>` (pole first), `course <length> <start s> <gates>`,
//                    `gate <k> <x> <z>` (where gate k crosses the line: places/race_game.cpp reads slot and course)
//   THE MARKINGS     the start line, each slot's bar and number: track.paint
//   THE GROUND       banks, berms, the kicker, the tabletop, the spectators' banks: race_track::delta over the land,
//                    written as the region system's height tiles into assets/regions (engine/region_tile.h) - the code
//                    made the same tiles at every start, for the session.
void dirt_track() {
    const race_track::Track* T = race_track::home();
    if (!T) { std::printf("race_track: no race track - nothing written\n"); return; }
    Pack P; P.id = "race_track";
    const places::Place* pl = places::home().find(P.id);
    P.at = pl && pl->has_at ? pl->at : glm::vec3(std::round(0.5f * (T->box.x + T->box.z)), 76.0f, std::round(0.5f * (T->box.y + T->box.w)));
    if (!pl || !pl->has_at) std::printf("race_track: the level's place `race_track` has no `at` - add `at %.0f %.0f %.0f` to it (assets/world/home.places)\n", P.at.x, P.at.y, P.at.z);
    // ---- the ground: the tiles
    {
        region::Store store;
        store.local_dir = "assets/regions";
        const glm::vec4 b = T->box;
        const glm::dvec2 c(0.5 * double(b.x + b.z), 0.5 * double(b.y + b.w));
        const double radius = 0.5 * std::sqrt(double(b.z - b.x) * double(b.z - b.x) + double(b.w - b.y) * double(b.w - b.y)) + 20.0;
        std::vector<sector::Id> cells;
        sector::cover(globe::to_planet(globe::Chart{}, c.x, c.y), radius, region::kTileLevel, cells);
        std::vector<region::Tile> tiles;
        size_t touched_samples = 0;
        for (sector::Id id : cells) {
            region::Tile t(id);      // (the land's own ground under the track: no stored tile - the code found none either)
            bool touched = false;
            constexpr int S = region::kTileN - 1;
            for (int ib = 0; ib < region::kTileN; ++ib)
                for (int ia = 0; ia < region::kTileN; ++ia) {
                    const glm::dvec2 p = sector::to_chart(globe::Chart{}, id, double(ia) / S, double(ib) / S);
                    if (p.x < b.x || p.x > b.z || p.y < b.y || p.y > b.w) continue;
                    const float d = race_track::delta(*T, float(p.x), float(p.y));
                    if (d == 0.0f) continue;
                    t.at(ia, ib) = region::to_sample(float(t.at(ia, ib)) * t.unit_m + d, t.unit_m);
                    touched = true; ++touched_samples;
                }
            if (touched) tiles.push_back(std::move(t));
        }
        for (size_t i = 0; i < tiles.size(); ++i)
            for (size_t j = i + 1; j < tiles.size(); ++j) region::join_tiles(tiles[i], tiles[j]);
        const auto has = [&](sector::Id id) { for (const region::Tile& t : tiles) if (t.id == id) return true; return false; };
        int saved = 0;
        for (region::Tile& t : tiles) { region::join_corners(t, has); if (store.save_tile(t, true, false)) { ++saved; std::printf("  assets/regions/%s\n", region::Store::tile_file(t.id).c_str()); } }
        std::printf("race_track: the ground's finer shape: %d height tiles in assets/regions, %zu samples\n", saved, touched_samples);
    }
    // ---- the kit
    auto groups = game::load_mesh_groups("assets/track/kit.mesh");
    auto groups2 = game::load_mesh_groups("assets/track/dress.mesh");
    if (groups.empty() || groups2.empty()) { std::printf("race_track: assets/track/kit.mesh / dress.mesh missing (tools/track/make_track_kit.py, make_track_dress.py) - nothing more written\n"); return; }
    struct Piece { std::vector<std::pair<std::string, const game::LevelMesh*>> mats; glm::vec3 lo{1e9f}, hi{-1e9f}; };
    std::map<std::string, Piece> kit;
    for (auto* gs : { &groups, &groups2 }) for (auto& g : *gs) {
        const size_t bar = g.name.find('|');
        if (bar == std::string::npos) continue;
        const std::string piece = g.name.substr(0, bar), mat = g.name.substr(bar + 1);
        track_piece_dress(g.mesh, mat);
        Piece& K = kit[piece];
        K.mats.push_back({ mat, &g.mesh });
        K.lo = glm::min(K.lo, g.mesh.bmin); K.hi = glm::max(K.hi, g.mesh.bmax);
    }
    struct Set { std::map<std::string, game::LevelMesh> by_mat; size_t n = 0; };
    Set along, paddock;
    // The ground a piece stands on: the land and the track's own delta - the sum the tiles give once they are in.
    auto ground = [&](float x, float z) { return world_ground_height(x, z, g_water, 9) - region::ground_delta(x, z) + race_track::delta(*T, x, z); };
    std::vector<std::string> marks;      // (loose and tyres, in the code's order; written after the boxes)
    int n_loose = 0;
    // put one piece: at (x, z), its +X along `fwd`, its foot at the lowest ground under its footprint; `solid`: its box is a collider
    auto put = [&](Set& S, const std::string& name, glm::vec2 at, glm::vec2 fwd, bool solid, float sink = 0.05f, float lift = 0.0f) {
        auto it = kit.find(name);
        if (it == kit.end()) return glm::vec3(0.0f);
        const Piece& K = it->second;
        const glm::vec2 right(-fwd.y, fwd.x);
        auto plan = [&](float gx, float gz) { return at + fwd * gx + right * gz; };
        float y = 1e9f;
        for (float gx : { K.lo.x, 0.5f * (K.lo.x + K.hi.x), K.hi.x }) for (float gz : { K.lo.z, K.hi.z }) { const glm::vec2 q = plan(gx, gz); y = std::min(y, ground(q.x, q.y)); }
        y -= sink - lift;
        const glm::vec3 base(at.x, y, at.y);
        for (const auto& [mat, src] : K.mats) {
            game::LevelMesh& dst = S.by_mat[mat];
            if (dst.verts.empty()) {
                dst.tex_albedo = src->tex_albedo; dst.tex_normal = src->tex_normal; dst.tint = src->tint; dst.fallback = src->fallback;
                dst.emissive = src->emissive; dst.full_emissive = src->full_emissive; dst.lit_by_day = src->lit_by_day; dst.relief = src->relief;
            }
            const uint32_t o = uint32_t(dst.verts.size());
            for (const game::LevelVertex& v : src->verts) {
                game::LevelVertex w = v;
                const glm::vec2 q = plan(v.p.x, v.p.z), n = fwd * v.n.x + right * v.n.z;
                w.p = glm::vec3(q.x, y + v.p.y, q.y);
                w.n = glm::vec3(n.x, v.n.y, n.y);
                dst.verts.push_back(w);
            }
            for (uint32_t i : src->idx) dst.idx.push_back(o + i);
        }
        if (solid) {
            glm::vec2 lo(1e9f), hi(-1e9f);
            for (float gx : { K.lo.x, K.hi.x }) for (float gz : { K.lo.z, K.hi.z }) { const glm::vec2 q = plan(gx, gz); lo = glm::min(lo, q); hi = glm::max(hi, q); }
            P.box(glm::vec3(lo.x, y - 0.3f, lo.y), glm::vec3(hi.x, y + K.hi.y, hi.y));
        }
        ++S.n;
        return base;
    };
    // a loose one: a mark (the game hangs it on what breaks, with its walkers' box - places/race_track.cpp)
    auto put_loose = [&](const std::string& name, glm::vec2 at, glm::vec2 fwd, bool solid, prop_break::Source src, prop_break::Kind kind, float lift = 0.0f) {
        auto it = kit.find(name);
        if (it == kit.end()) return;
        const Piece& K = it->second;
        const glm::vec2 right(-fwd.y, fwd.x);
        float y = 1e9f;
        for (float gx : { K.lo.x, 0.5f * (K.lo.x + K.hi.x), K.hi.x }) for (float gz : { K.lo.z, K.hi.z }) { const glm::vec2 q = at + fwd * gx + right * gz; y = std::min(y, ground(q.x, q.y)); }
        char b[256];
        std::snprintf(b, sizeof(b), "loose %d %d %s %.4f %.4f %.4f %.7f %.7f %d %.3f", int(src), int(kind), name.c_str(), at.x - P.at.x, y - P.at.y, at.y - P.at.z, fwd.x, fwd.y, solid ? 1 : 0, lift);
        marks.emplace_back(b);
        ++n_loose;
    };
    std::vector<glm::vec2> tyre_at;      // (the walls handed over so far: tyre_walls::near_one)
    auto tyre_near = [&](glm::vec2 at, float r) { for (const glm::vec2& w : tyre_at) if (glm::distance(w, at) < r) return true; return false; };
    auto tyre_add = [&](glm::vec2 at, glm::vec2 fwd, float side) {
        char b[160];
        std::snprintf(b, sizeof(b), "tyres %.4f %.4f %.7f %.7f %.0f", at.x - P.at.x, at.y - P.at.z, fwd.x, fwd.y, side);
        marks.emplace_back(b);
        tyre_at.push_back(at);
    };
    const float hw = race_track::half_width(T[0]), verge = highway::kVerge * T->width;
    constexpr float kTyreOff = 1.1f;      // (a tyre wall's stacks' middles: this far past the firm dirt's edge - tyre_walls.cpp)
    auto along_at = [&](float s, float d, glm::vec2& fwd) { const glm::vec3 c = race_track::at(*T, s, &fwd); return glm::vec2(c.x, c.z) + glm::vec2(-fwd.y, fwd.x) * d; };
    std::vector<glm::vec2> walled;      // s0, s1 (stretches already walled: no posts there)
    auto in_walled = [&](float s) { for (const glm::vec2& w : walled) { float x = std::fmod(s - w.x + 2.0f * T->length, T->length); if (x <= w.y - w.x) return true; } return false; };
    P.col.push_back("# what stands: its boxes");
    // THE TIGHT BENDS: a tyre wall along the outside, boards before them
    int walls = 0, boards = 0;
    for (const race_track::Corner& c : race_track::corners(*T, 80.0f)) {
        const float out = c.dir > 0 ? -1.0f : 1.0f;            // (a right-hand bend's outside is its left)
        if (c.r < 30.0f) {                                      // (the hairpins and the tightest bends)
            const float s0 = c.s0 - 10.0f, s1 = c.s1 + 12.0f;
            walled.push_back(glm::vec2(s0, s1));
            // (loose stacks of real tyres AT THE TRACK'S EDGE: the stacks' middles kTyreOff past the firm dirt, the
            //  pieces 2.4 m apart along the wall itself, not along the line: the outside of a bend is longer)
            glm::vec2 last(1e9f);
            for (float s = s0; s <= s1; s += 0.1f) {
                glm::vec2 f; const glm::vec2 p = along_at(s, out * (hw + kTyreOff), f);
                if (glm::distance(p, last) < 2.4f) continue;
                last = p;
                if (tyre_near(p, 2.3f)) continue;      // (where two bends' walls meet: no stack in another)
                tyre_add(p, f, out);
                ++walls;
            }
        }
        if (c.r < 60.0f) {
            for (float back : { 45.0f, 80.0f }) {
                glm::vec2 f; const glm::vec2 p = along_at(c.s0 - back, out * (verge + 1.5f), f);
                put_loose(c.dir > 0 ? "board_r" : "board_l", p, f, true, prop_break::Source::TrackBoard, prop_break::Kind::CornerBoard); ++boards;
            }
        }
    }
    // THE JUMPS: straw bales either side of the run-up and of the landing
    int bales = 0;
    for (const race_track::Lip& l : race_track::lips(*T))
        for (float ds : { -10.0f, -2.0f, 18.0f, 26.0f })
            for (float side : { -1.0f, 1.0f }) { glm::vec2 f; const glm::vec2 p = along_at(l.s + ds, side * (hw + 4.2f), f); put_loose("bale", p, f, true, prop_break::Source::TrackBale, prop_break::Kind::Bale); ++bales; }
    // THE GANTRY over the start / finish line (its legs are solid); MARKER POSTS every 25 m either side
    const float s_start = race_track::start_s(*T);
    { glm::vec2 f; const glm::vec2 p = along_at(s_start, 0.0f, f); put(along, "gantry", p, f, false);
      const glm::vec2 r(-f.y, f.x);
      for (float side : { -9.0f, 9.0f }) { const glm::vec2 q = p + r * side; const float y = ground(q.x, q.y); P.box(glm::vec3(q.x - 0.7f, y - 0.3f, q.y - 0.7f), glm::vec3(q.x + 0.7f, y + 7.0f, q.y + 0.7f)); } }
    // THE START / FINISH LINE AND THE GRID, PAINTED: a white band 0.6 m deep across the track under the gantry, and at
    // every grid slot a bar across the slot ahead of the car's nose with its number before it, read by its driver.
    const std::vector<race_track::Slot> slots = race_track::grid_slots(*T);
    {
        char b[256];
        glm::vec2 f; const glm::vec2 p = along_at(s_start, 0.0f, f);
        const glm::vec2 r(-f.y, f.x);
        const float half = hw + 0.3f;
        std::string line = "polyline 0.60 white wear 0.35 n 13";
        for (int k = -6; k <= 6; ++k) { const glm::vec2 q = p + r * (half * float(k) / 6.0f); std::snprintf(b, sizeof(b), "  %.3f %.3f %.3f", q.x - P.at.x, ground(q.x, q.y) - P.at.y, q.y - P.at.z); line += b; }
        P.paint.push_back("# the start / finish line");
        P.paint.push_back(line);
        P.paint.push_back("# the grid: a bar ahead of each slot, its number before it");
        int n = 0;
        for (const race_track::Slot& sl : slots) {
            const glm::vec2 fw(std::sin(sl.yaw), -std::cos(sl.yaw)), rt(-fw.y, fw.x);
            const glm::vec2 c = glm::vec2(sl.p.x, sl.p.z) + fw * 2.9f;           // (a hand ahead of the nose of a car on it)
            const glm::vec2 a = c - rt * 1.2f, e = c + rt * 1.2f, m = c + fw * 1.3f;
            std::snprintf(b, sizeof(b), "line %.3f %.3f %.3f  %.3f %.3f %.3f  0.25 white wear 0.35", a.x - P.at.x, ground(a.x, a.y) - P.at.y, a.y - P.at.z, e.x - P.at.x, ground(e.x, e.y) - P.at.y, e.y - P.at.z);
            P.paint.push_back(b);
            std::snprintf(b, sizeof(b), "text %.3f %.3f %.3f  %.5f  1.40 white wear 0.35 \"%d\"", m.x - P.at.x, ground(m.x, m.y) - P.at.y, m.y - P.at.z, sl.yaw, ++n);
            P.paint.push_back(b);
        }
    }
    int posts = 0;
    for (float s = 0.0f; s < T->length; s += 25.0f) {
        if (in_walled(s) || std::abs(s - s_start) < 8.0f) continue;
        for (float side : { -1.0f, 1.0f }) { glm::vec2 f; const glm::vec2 p = along_at(s, side * (verge + 0.6f), f); if (race_track::pit_distance(*T, p.x, p.y) < race_track::pit_half_width() + 0.6f) continue; put_loose("post", p, f, false, prop_break::Source::TrackPost, prop_break::Kind::MarkerPost); ++posts; }
    }
    // THE DRESSING (engine/track_dress.h): where the rules put each thing. One that stands goes into the track's mesh
    // with a box; a loose one is a mark (its kind's numbers: prop_break.h).
    std::vector<glm::vec2> guard_pts;      // (what gets tyres between it and the track, below)
    int dress_n[int(track_dress::What::kCount)] = {};
    auto place = [&](const track_dress::Thing& th, Set& S) {
        using W = track_dress::What; using K = prop_break::Kind; using Sr = prop_break::Source;
        ++dress_n[int(th.what)];
        if (th.what == W::Stand) { put(S, th.piece, th.p, th.fwd, th.walk, 0.10f); guard_pts.push_back(th.p); return; }
        Sr src = Sr::TrackBale; K kind = K::StrawBale;
        switch (th.what) {
        case W::Cone:      kind = K::Cone; break;
        case W::Barrel:    kind = K::Barrel; break;
        case W::StrawBale: kind = K::StrawBale; break;
        case W::Crate:     kind = K::Crate; break;
        case W::Pallet:    kind = K::Pallet; break;
        case W::Hoarding:  src = Sr::TrackBoard; kind = K::Hoarding; break;
        case W::Fence:     src = Sr::TrackBoard; kind = K::FencePanel; break;
        case W::DistBoard: src = Sr::TrackBoard; kind = K::CornerBoard; break;
        case W::FlagPole:  src = Sr::TrackPost; kind = K::FlagPole; break;
        case W::LightPole: src = Sr::TrackPost; kind = K::LightPole; break;
        default: break;
        }
        put_loose(th.piece, th.p, th.fwd, th.walk, src, kind, th.lift);
    };
    for (const track_dress::Thing& th : track_dress::make(*T)) place(th, along);
    // THE PADDOCK and the file's other props
    int props = 0, lamps = 0;
    for (const race_track::Prop& pr : T->props) {
        const glm::vec2 f(std::sin(pr.yaw), -std::cos(pr.yaw));
        // (a cluster of loose things - pallets, crates, drums, cones, bales - or a piece of the dressing)
        if (std::vector<track_dress::Thing> cl; track_dress::cluster(pr, cl)) { for (const auto& th : cl) place(th, along); ++props; continue; }
        if (kit.find(pr.kind) == kit.end()) continue;
        if (pr.kind == "tent") {        // (an awning: open under its canvas - its four legs are what is solid)
            const glm::vec3 b = put(along, pr.kind, pr.p, f, false, 0.10f);
            const glm::vec2 r(-f.y, f.x);
            for (float gx : { -3.0f, 3.0f }) for (float gz : { -2.0f, 2.0f }) { const glm::vec2 q = pr.p + f * gx + r * gz; P.box(glm::vec3(q.x - 0.08f, b.y - 0.3f, q.y - 0.08f), glm::vec3(q.x + 0.08f, b.y + 2.3f, q.y + 0.08f)); }
            ++props; continue;
        }
        if (pr.kind != "flag" && pr.kind != "catchf") guard_pts.push_back(pr.p);
        const bool in_paddock = pr.p.x >= T->paddock.x && pr.p.x <= T->paddock.z && pr.p.y >= T->paddock.y && pr.p.y <= T->paddock.w;
        const glm::vec3 b = put(in_paddock ? paddock : along, pr.kind, pr.p, f, pr.kind != "flag", pr.kind == "light" ? 0.25f : 0.10f);
        if (pr.kind == "light") { P.light(b + glm::vec3(0.0f, 11.4f, 0.0f)); ++lamps; }
        ++props;
    }
    // TYRES IN FRONT OF WHAT A CAR MUST NOT HIT: a floodlight's mast, a shed, the gantry's legs within 9 m of the firm
    // dirt get a wall of two pieces between them and the track, at the edge (or just before the thing)
    {
        auto guard = [&](glm::vec2 at) {
            race_track::Near n;
            if (!race_track::nearest(*T, at.x, at.y, hw + 10.0f, n)) return;
            const float e = std::abs(n.d) - hw;
            if (e < 0.3f || e > 9.0f) return;
            const float side = n.d > 0.0f ? 1.0f : -1.0f;
            const float d = side * std::max(hw + 0.4f, std::min(hw + kTyreOff, std::abs(n.d) - 0.9f));
            for (float ds : { -1.2f, 1.2f }) {
                glm::vec2 f; const glm::vec2 p = along_at(n.s + ds, d, f);
                if (tyre_near(p, 2.3f)) continue;
                tyre_add(p, f, side);
                ++walls;
            }
        };
        for (const glm::vec2& gp : guard_pts) guard(gp);
        { glm::vec2 f; const glm::vec2 p = along_at(s_start, 0.0f, f); const glm::vec2 r(-f.y, f.x); guard(p + r * 9.0f); guard(p - r * 9.0f); }
    }
    // ---- the marks
    P.col.push_back("# WHAT BREAKS AND THE TYRE WALLS (marks: vk_engine/places/race_track.cpp reads them, the loader skips them), in the");
    P.col.push_back("# order they are handed over - a breakable's number is its id on the network:");
    P.col.push_back("#   loose <source> <kind> <piece> <x> <y> <z> <fx> <fz> <solid 0|1> <lift>   (engine/prop_break.h Source, Kind; the kit's piece;");
    P.col.push_back("#         y: the lowest ground under its footprint; fx fz: its +X on the ground plan)");
    P.col.push_back("#   tyres <x> <z> <fx> <fz> <side>   (a 2.4 m piece of tyre wall: its middle, the way along the track, which side of the line)");
    for (const std::string& m : marks) P.col.push_back(m);
    P.col.push_back("# THE GRID AND THE GATES (marks: vk_engine/places/race_game.cpp reads `slot` and `course`):");
    P.col.push_back("#   slot <x> <y> <z> <yaw>: a grid slot, pole first (yaw: the game's, radians); course <lap m> <the line's s> <gates>;");
    P.col.push_back("#   gate <k> <x> <z>: where gate k crosses the track's line (gate <gates - 1> is the start / finish line)");
    for (const race_track::Slot& sl : slots) P.line(P.col, "slot %.4f %.4f %.4f %.6f", sl.p.x - P.at.x, sl.p.y - P.at.y, sl.p.z - P.at.z, sl.yaw);
    const vibe::game::race::Course C = vibe::game::race::course_of(*T);
    P.line(P.col, "course %.4f %.4f %d", C.length, C.start_s, C.gates);
    for (int k = 0; k < C.gates; ++k) { const glm::vec3 g = race_track::at(*T, C.start_s + C.gate_at(k)); P.line(P.col, "gate %d %.3f %.3f", k, g.x - P.at.x, g.z - P.at.z); }
    // ---- the files
    std::vector<Grp> ga, gp;
    std::vector<std::string> mats;
    for (auto& [mat, m] : along.by_mat) { mats.push_back(material(mat, m)); ga.push_back({ mat, std::move(m) }); }
    for (auto& [mat, m] : paddock.by_mat) { const std::string l = material(mat, m); if (std::find(mats.begin(), mats.end(), l) == mats.end()) mats.push_back(l); gp.push_back({ mat, std::move(m) }); }
    std::vector<Grp*> pa, pp;
    size_t tris = 0;
    for (Grp& g : ga) { pa.push_back(&g); tris += g.m.idx.size() / 3; }
    for (Grp& g : gp) { pp.push_back(&g); tris += g.m.idx.size() / 3; }
    put_mesh(P.dir() + "/along.mesh", pa, P.at);
    put_mesh(P.dir() + "/paddock.mesh", pp, P.at);
    put_lines(P.dir() + "/track.col", kColHead, P.col);
    put_lines(P.dir() + "/track.paint", "vibe-paint 1\nwear_seed 2335\n# The dirt race track's markings on the ground, in the place's frame. Written by vibe_placeauthor.\n", P.paint);
    put_lines(P.dir() + "/materials.txt", "", mats);
    std::printf("race_track at (%.0f, %.0f, %.0f) '%s': %.0f m a lap; %d tyre wall pieces, %d corner boards, %d bales, %d marker posts, the gantry; %d props; %zu triangles that stand, %d loose things, %d floodlights, %zu slots, %d gates\n",
                P.at.x, P.at.y, P.at.z, T->name.c_str(), double(T->length), walls, boards, bales, posts, props, tris, n_loose, lamps, slots.size(), C.gates);
    std::printf("  box plot %.0f %.0f %.0f %.0f   (the track's box and the paddock, from `at`)\n", std::floor(std::min(T->box.x, T->paddock.x) - P.at.x), std::floor(std::min(T->box.y, T->paddock.y) - P.at.z),
                std::ceil(std::max(T->box.z, T->paddock.z) - P.at.x), std::ceil(std::max(T->box.w, T->paddock.w) - P.at.z));
}

// ---------------------------------------------------------------------------------------------------------------
// THE MINI GAME'S RING AND PIT (race_game.cpp minigame_place, as it was): the start circle's lit ring on the ground as
// it lies with four posts, and the pit - tools/track/make_pit.py's piece (assets/track/pit.mesh, pit.col, in its own
// frame: x along the track, z away from it) set on the pit lane, turned along it. A package's model is not turned
// when it is placed, so the piece is written turned; its colliders are the boxes round the turned ones, as the code
// made them; its frame and its spots are marks of the sidecar (race_game.cpp reads them).
void race_pit() {
    const race_track::Track* T = race_track::home();
    if (!T) { std::printf("race_pit: no race track - nothing written\n"); return; }
    std::vector<mg::Def> defs;
    std::string err;
    {
        std::ifstream f("assets/world/home.minigames");
        std::stringstream ss; ss << f.rdbuf();
        if (!f || !mg::parse(ss.str(), defs, &err)) { std::printf("race_pit: assets/world/home.minigames - %s\n", err.c_str()); return; }
    }
    const places::Registry& reg = places::home();
    glm::vec2 circle(0.0f); float radius = 0.0f; bool usable = false;
    for (const mg::Def& d : defs) {
        if (d.kind != "race") continue;
        if (!mg::resolve(d, [&](const std::string& id, glm::vec2& o) {
                const places::Place* p = reg.find(id);
                if (!p) return false;
                o = p->has_at ? glm::vec2(p->at.x, p->at.z) : glm::vec2(0.5f * (p->a.x + p->a.z), 0.5f * (p->a.y + p->a.w));
                return true;
            }, circle)) continue;
        radius = d.radius; usable = true;
        break;
    }
    if (!usable) { std::printf("race_pit: no race among the mini games - nothing written\n"); return; }
    auto ground = [&](float x, float z) { return world_ground_height(x, z, g_water, 9) - region::ground_delta(x, z) + race_track::delta(*T, x, z); };
    auto set_mat = [](game::LevelMesh& m, glm::vec3 tint, glm::vec3 emissive) {
        m.tex_albedo = m.tex_normal = -1; m.tint = m.fallback = tint; m.emissive = emissive;
        m.full_emissive = emissive != glm::vec3(0.0f); m.lit_by_day = m.full_emissive; m.relief = 0.0f;
    };
    auto add_quad = [](game::LevelMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
        const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        const uint32_t o = uint32_t(m.verts.size());
        for (glm::vec3 p : { a, b, c, d }) m.verts.push_back({ p, n, p.x, p.z });
        for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) m.idx.push_back(o + i);
    };
    auto add_box = [&](game::LevelMesh& m, glm::vec3 lo, glm::vec3 hi) {
        add_quad(m, { lo.x, hi.y, lo.z }, { lo.x, hi.y, hi.z }, { hi.x, hi.y, hi.z }, { hi.x, hi.y, lo.z });
        add_quad(m, { lo.x, lo.y, hi.z }, { hi.x, lo.y, hi.z }, { hi.x, hi.y, hi.z }, { lo.x, hi.y, hi.z });
        add_quad(m, { hi.x, lo.y, lo.z }, { lo.x, lo.y, lo.z }, { lo.x, hi.y, lo.z }, { hi.x, hi.y, lo.z });
        add_quad(m, { lo.x, lo.y, lo.z }, { lo.x, lo.y, hi.z }, { lo.x, hi.y, hi.z }, { lo.x, hi.y, lo.z });
        add_quad(m, { hi.x, lo.y, hi.z }, { hi.x, lo.y, lo.z }, { hi.x, hi.y, lo.z }, { hi.x, hi.y, hi.z });
    };
    // THE RING: a lit band on the ground as it lies, a post with a lit head at four sides (seen over the cars)
    Grp ring{ "ring", {} }, post{ "post", {} };
    set_mat(ring.m, glm::vec3(1.0f, 0.55f, 0.05f), glm::vec3(3.0f, 1.6f, 0.15f));
    set_mat(post.m, glm::vec3(0.03f, 0.03f, 0.035f), glm::vec3(0.0f));
    {
        const int n = 56;
        const float r1 = radius, r0 = r1 - 0.24f;
        for (int i = 0; i < n; ++i) {
            const float a0 = 6.2831853f * float(i) / float(n), a1 = 6.2831853f * float(i + 1) / float(n);
            // (a low lit kerb, over the grass: its top, its outer and its inner side)
            auto Pt = [&](float a, float r, float up) { const float x = circle.x + std::cos(a) * r, z = circle.y + std::sin(a) * r; return glm::vec3(x, ground(x, z) + up, z); };
            add_quad(ring.m, Pt(a0, r0, 0.16f), Pt(a0, r1, 0.16f), Pt(a1, r1, 0.16f), Pt(a1, r0, 0.16f));
            add_quad(ring.m, Pt(a0, r1, 0.16f), Pt(a0, r1, -0.1f), Pt(a1, r1, -0.1f), Pt(a1, r1, 0.16f));
            add_quad(ring.m, Pt(a1, r0, 0.16f), Pt(a1, r0, -0.1f), Pt(a0, r0, -0.1f), Pt(a0, r0, 0.16f));
        }
        for (int k = 0; k < 4; ++k) {
            const float a = 0.785398f + 1.570796f * float(k);
            const float x = circle.x + std::cos(a) * (r1 + 0.25f), z = circle.y + std::sin(a) * (r1 + 0.25f), y = ground(x, z);
            add_box(post.m, { x - 0.05f, y - 0.2f, z - 0.05f }, { x + 0.05f, y + 1.05f, z + 0.05f });
            add_box(ring.m, { x - 0.09f, y + 1.05f, z - 0.09f }, { x + 0.09f, y + 1.23f, z + 0.09f });
        }
    }
    // THE PIT
    const glm::vec2 kPitAt(1360.5f, 2279.0f);
    auto groups = game::load_mesh_groups("assets/track/pit.mesh");
    std::ifstream cf("assets/track/pit.col");
    if (groups.empty() || !cf) { std::printf("race_pit: assets/track/pit.mesh / pit.col missing (blender -b --python tools/track/make_pit.py) - nothing written\n"); return; }
    race_track::Near nr;
    glm::vec2 f(0.0f, -1.0f);
    float pit_s = -1.0f;
    if (race_track::nearest(*T, kPitAt.x, kPitAt.y, 60.0f, nr)) { race_track::at(*T, nr.s, &f); pit_s = nr.s; }
    glm::vec2 pit_at = kPitAt;
    const glm::vec2 pit_f = f, pit_r(-f.y, f.x);
    float pit_hx = 12.5f, pit_hz = 7.0f, pit_slab = 0.06f, slab_z0 = -7.0f, slab_z1 = 7.0f, lane_z = -2.5f;
    struct Box { glm::vec3 lo, hi; };
    struct Spot { std::string name; float x, z, yaw; };
    std::vector<Box> boxes;
    std::vector<Spot> spots;
    std::string line;
    while (std::getline(cf, line)) {
        std::istringstream ls(line);
        std::string w; ls >> w;
        if (w == "size") ls >> pit_hx >> pit_hz >> pit_slab;
        else if (w == "slab") ls >> slab_z0 >> slab_z1;
        else if (w == "lane") ls >> lane_z;
        else if (w == "box") { Box b; ls >> b.lo.x >> b.lo.y >> b.lo.z >> b.hi.x >> b.hi.y >> b.hi.z; boxes.push_back(b); }
        else if (w == "spot") { Spot s; ls >> s.name >> s.x >> s.z >> s.yaw; spots.push_back(s); }
    }
    // ON THE PIT LANE: the piece's lane middle on the lane's (its offset beside the line here)
    if (pit_s >= 0.0f && !T->pit_line.empty()) {
        const float off = race_track::pit_offset(*T, pit_s);
        if (off != 0.0f) pit_at = glm::vec2(race_track::at(*T, pit_s).x, race_track::at(*T, pit_s).z) + pit_r * (off - lane_z * (off > 0.0f ? 1.0f : -1.0f));
    }
    auto pit_xz = [&](float x, float z) { return pit_at + pit_f * x + pit_r * z; };
    // (its slab's top a hand over the highest ground under it: the skirt goes down where the land falls away)
    float y = -1e9f;
    for (float gx : { -pit_hx, 0.0f, pit_hx }) for (float gz : { -pit_hz, 0.0f, pit_hz }) { const glm::vec2 q = pit_xz(gx, gz); y = std::max(y, ground(q.x, q.y)); }
    const float pit_y = y - 0.02f;
    Pack P; P.id = "race_pit";
    P.at = glm::vec3(pit_at.x, pit_y, pit_at.y);
    std::vector<Grp> parts;
    std::vector<std::string> mats;
    size_t tris = 0;
    for (auto& gr : groups) {
        const size_t bar = gr.name.find('|');
        const std::string mat = bar == std::string::npos ? gr.name : gr.name.substr(bar + 1);
        game::LevelMesh probe;
        probe.verts.push_back({ glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 1.0f, 1.0f });
        if (mat == "t_orange") set_mat(probe, glm::vec3(0.90f, 0.27f, 0.03f), glm::vec3(0.0f)); else quarry_dress(probe, mat, glm::vec3(0.0f));
        mats.push_back(material(mat, probe, 1.0f / probe.verts[0].u));
        game::LevelMesh& m = gr.mesh;
        for (game::LevelVertex& v : m.verts) {
            const glm::vec2 q = pit_xz(v.p.x, v.p.z), n = pit_f * v.n.x + pit_r * v.n.z;
            v.p = glm::vec3(q.x, pit_y + v.p.y, q.y); v.n = glm::vec3(n.x, v.n.y, n.y);
        }
        tris += m.idx.size() / 3;
        parts.push_back({ mat, std::move(m) });
    }
    P.col.push_back("# the pit's solids: the boxes round the piece's own, turned along the pit lane");
    auto solid = [&](glm::vec3 lo, glm::vec3 hi) {
        glm::vec2 a(1e9f), b(-1e9f);
        for (float gx : { lo.x, hi.x }) for (float gz : { lo.z, hi.z }) { const glm::vec2 q = pit_xz(gx, gz); a = glm::min(a, q); b = glm::max(b, q); }
        P.box(glm::vec3(a.x, pit_y + lo.y - (lo.y <= 0.001f ? 0.3f : 0.0f), a.y), glm::vec3(b.x, pit_y + hi.y, b.y));
    };
    for (const Box& b : boxes) solid(b.lo, b.hi);
    // (the slab itself, in strips: something to stand and drive on where the land is lower than it)
    for (int i = 0; i < 10; ++i) solid({ -pit_hx + 2.0f * pit_hx * float(i) / 10.0f, -0.9f, slab_z0 }, { -pit_hx + 2.0f * pit_hx * float(i + 1) / 10.0f, pit_slab, slab_z1 });
    P.col.push_back("# its lamps (over bays 1 and 3)");
    for (const char* n : { "bay1", "bay3" }) for (const Spot& s : spots) if (s.name == n) { const glm::vec2 q = pit_xz(s.x, s.z); P.light(glm::vec3(q.x, pit_y + 3.3f, q.y)); }
    P.col.push_back("# THE PIECE'S FRAME AND SPOTS (vk_engine/places/race_game.cpp reads these; the loader skips them):");
    P.col.push_back("#   frame <fx> <fz>: the way along the track here, in the world (the piece's x axis; its z axis is (-fz, fx))");
    P.col.push_back("#   size <half length> <half depth> <slab top>; slab <z0> <z1>: the concrete across; lane <z>: the lane's middle (the piece's frame)");
    P.col.push_back("#   spot <name> <x> <z> <yaw>: where somebody or something of the game stands - from `at`, yaw the game's, in the world");
    P.col.push_back("#   circle <x> <z> <radius>: the start circle (assets/world/home.minigames), from `at`");
    P.line(P.col, "frame %.6f %.6f", pit_f.x, pit_f.y);
    P.line(P.col, "size %.3f %.3f %.3f", pit_hx, pit_hz, pit_slab);
    P.line(P.col, "slab %.3f %.3f", slab_z0, slab_z1);
    P.line(P.col, "lane %.3f", lane_z);
    P.line(P.col, "circle %.3f %.3f %.3f", circle.x - P.at.x, circle.y - P.at.z, radius);
    const float turn = std::atan2(pit_f.x, -pit_f.y) - 1.5707963f;      // (yaw_of(f) - a quarter: as race_game.cpp turned a spot's yaw)
    for (const Spot& s : spots) { const glm::vec2 q = pit_xz(s.x, s.z); P.line(P.col, "spot %s %.3f %.3f %.4f", s.name.c_str(), q.x - P.at.x, q.y - P.at.z, s.yaw + turn); }
    std::vector<Grp*> gp;
    for (Grp& g : parts) gp.push_back(&g);
    put_mesh(P.dir() + "/pit.mesh", gp, P.at);
    put_mesh(P.dir() + "/ring.mesh", { &ring, &post }, P.at);
    put_lines(P.dir() + "/pit.col", kColHead, P.col);
    // (its outline: the piece's corners and the circle)
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (float gx : { -pit_hx, pit_hx }) for (float gz : { -pit_hz, pit_hz }) { const glm::vec2 q = pit_xz(gx, gz); lo = glm::min(lo, q); hi = glm::max(hi, q); }
    lo = glm::min(lo, circle - glm::vec2(radius + 0.5f)); hi = glm::max(hi, circle + glm::vec2(radius + 0.5f));
    put_file(P.dir() + "/race_pit.places", places_block(P.id, "THE DIRT TRACK'S PIT on its pit lane, and the mini game's start circle. `at`: the pit piece's middle on the lane, its slab's foot.", glm::vec4(lo, hi), P.at));
    mats.push_back(material(ring.name, ring.m)); mats.push_back(material(post.name, post.m));
    put_lines(P.dir() + "/materials.txt", "# the `material` lines of place.pkg, as the yards' table gives them (vibe_placeauthor): paste into the manifest\n", mats);
    std::printf("race_pit at (%.2f, %.3f, %.2f), along (%.4f, %.4f): %zu triangles, %zu colliders, %zu spots; the circle at (%.1f, %.1f)\n", P.at.x, P.at.y, P.at.z, pit_f.x, pit_f.y, tris, boxes.size() + 10, spots.size(), circle.x, circle.y);
}

// ---------------------------------------------------------------------------------------------------------------
// THE CASTLE'S SURROUNDINGS (batch 4, 2026-12-13, agent "pkg4"; vk_engine/places/world.cpp and vehicles/aa.cpp, as
// they were). They were placed at every start on the home tile's stored heights and along the castle road - neither
// of which this tool can make (they are the game's start-up: a saved sculpt, the river and stream cuts, the shelves,
// the chapel's pad), so the game writes them once (VIBE_DUMP_HOME_GROUND=<file>, engine/home_ground_dump.h) and the
// tool runs the old placement on that file (`--ground <file>`, default build/trshot/home_ground.bin):
//   castle_grounds   assets/places/castle_grounds: the stone bridge - bridge.mesh (by material), grounds.col (its
//                    colliders) - and as marks:
//                      stone_bridge <ax> <ay> <az> <bx> <by> <bz> <width>   the deck's ends and width (the walker's floor,
//                                    the physics' deck, the piers in the river, the sound, the grass keep out of it)
//                      lamp_post <x> <y> <z> <arm x> <arm z> <seed> <snap>, grave <model> <x> <z> <yaw> <lean> <dir>
//                                    <sink> <scale> <u> <v>: the castle's, the bridge's, the road's and the chapel's lamp
//                                    posts and the gravestones, in the old order - the game builds them (a crater
//                                    collapses them: Level::Loose)
//                      aa <kind> <x> <y> <z> <body yaw> <turret yaw> <gun pitch> <cooldown> <radar>
//                                    an anti-aircraft vehicle (behaviour: vehicles/aa.cpp), in the old order
//   castle_outposts  assets/places/castle_outpost_1 .. 7: one tower each (game/level.cpp append_outpost_tower), `at`
//                    its base point - which the game reads for the woods' keep-out
// The models' code stays in game/level.cpp (append_lamp_post, append_outpost_tower, append_stone_bridge,
// append_graveyard): the author's desk runs it; the game no longer does.
std::string g_ground = "build/trshot/home_ground.bin";
// `--other <file>`: a second dump (the home ground of another setup - a release's, without the saved sculpt): the ground
// under every placed thing in both, printed as `[ground] <what> ...` - what a place would stand on there.
std::string g_other;
void ground_diff(const char* what, float x, float z, float y_here) {
    static home_ground::Dump d;
    static int state = 0;
    if (g_other.empty()) return;
    if (state == 0) state = home_ground::read(g_other, d) ? 1 : -1;
    if (state < 0) return;
    const float y = d.hm.sample_world(x, z);
    std::printf("[ground] %-24s at (%8.2f, %8.2f): here %7.3f, there %7.3f, there - here %+.3f m\n", what, x, z, y_here, y, y - y_here);
}
const home_ground::Dump* ground_dump() {
    static home_ground::Dump d;
    static int state = 0;
    if (state == 0) {
        state = home_ground::read(g_ground, d) ? 1 : -1;
        if (state < 0) std::printf("the home ground dump %s is not there or not whole: run the game once with VIBE_DUMP_HOME_GROUND=%s\n", g_ground.c_str(), g_ground.c_str());
        else std::printf("home ground %s: %d cells a side of %.2f m, castle road %zu points, water %.2f, chapel %s at (%.1f, %.2f, %.1f)\n", g_ground.c_str(), d.hm.dim, double(d.hm.cell),
                         d.road.pts.size(), double(d.water), d.church_placed ? "placed" : "NOT placed", double(d.church.x), double(d.church.y), double(d.church.z));
    }
    return state > 0 ? &d : nullptr;
}
// A material line for a level mesh as the game drew it (relief, screen-space displacement: castle_mesh.cpp make_mesh_part).
std::string level_material(const std::string& name, const game::LevelMesh& m) {
    std::string s = material(name, m);
    char b[64];
    if (m.relief > 0.0f) { std::snprintf(b, sizeof(b), " relief %.4g", m.relief); s += b; }
    if (m.ssdm > 0.0f) { std::snprintf(b, sizeof(b), " ssdm %.4g", m.ssdm); s += b; }
    return s;
}
// A level's meshes, merged by how they are dressed: one group a material, named in the order they come (`<base><n>`
// for a second material under the same base name).
struct Merged { std::vector<Grp> groups; std::vector<std::string> keys; };
void merge_into(Merged& M, const game::LevelMesh& m, const std::string& base) {
    if (m.idx.empty()) return;
    const std::string key = level_material("x", m);
    size_t k = 0;
    while (k < M.keys.size() && M.keys[k] != key) ++k;
    if (k == M.keys.size()) {
        std::string name = base;
        for (int n = 2; std::any_of(M.groups.begin(), M.groups.end(), [&](const Grp& g) { return g.name == name; }); ++n) name = base + std::to_string(n);
        M.keys.push_back(key);
        Grp g{ name, m };
        g.m.verts.clear(); g.m.idx.clear();
        M.groups.push_back(std::move(g));
    }
    game::LevelMesh& d = M.groups[k].m;
    const uint32_t off = uint32_t(d.verts.size());
    d.verts.insert(d.verts.end(), m.verts.begin(), m.verts.end());
    for (const uint32_t i : m.idx) d.idx.push_back(i + off);
}
void level_bounds(const game::Level& lv, size_t m0, size_t a0, glm::vec2& lo, glm::vec2& hi) {
    for (size_t i = m0; i < lv.meshes.size(); ++i) for (const game::LevelVertex& v : lv.meshes[i].verts) { lo = glm::min(lo, glm::vec2(v.p.x, v.p.z)); hi = glm::max(hi, glm::vec2(v.p.x, v.p.z)); }
    for (size_t i = a0; i < lv.aabbs.size(); ++i) { lo = glm::min(lo, glm::vec2(lv.aabbs[i].min.x, lv.aabbs[i].min.z)); hi = glm::max(hi, glm::vec2(lv.aabbs[i].max.x, lv.aabbs[i].max.z)); }
}
std::string manifest(const std::string& id, const std::string& head, const std::vector<std::string>& streams, const std::string& draw, const std::string& col,
                     const std::vector<std::string>& mats, const std::string& more) {
    std::string t = head;
    t += "vibe-place 2\nid " + id + "\nversion 1\nplaces " + id + ".places\n";
    t += "stream far  " + id + "_far.mesh read 6000 free 7000\n";
    for (const std::string& s : streams) t += s + "\n";
    t += "level near in 700 out 800 draw " + draw + "\nlevel far draw far:*\ncol " + col + "\n" + more;
    for (const std::string& m : mats) t += m + "\n";
    return t;
}

void castle_grounds() {
    const home_ground::Dump* G = ground_dump();
    if (!G) return;
    const Heightmap& hm = G->hm;
    const Road& road = G->road;
    const float water = G->water;
    game::Level lv;
    std::vector<glm::vec3> lamps;
    // THE LAMP POSTS AND THE GRAVESTONES STAY BEHAVIOUR (a crater collapses them: Level::Loose, craters.cpp): marks, in the
    // order the code made them; the game builds them from these at start-up, on the ground as it is there (`snap` 1)
    const glm::vec3 at0(0.0f, G->plateau, 0.0f);
    std::vector<std::string> order;
    game::Level scratch;      // (the lanterns' places, for the print only)
    auto lamp = [&](glm::vec3 base, glm::vec3 arm, uint32_t seed, int snap) {
        char t[256];
        const glm::vec3 q = base - at0;
        std::snprintf(t, sizeof(t), "lamp_post %.9g %.9g %.9g %.9g %.9g %u %d", q.x, q.y, q.z, arm.x, arm.z, seed, snap);
        order.emplace_back(t);
        lamps.push_back(game::append_lamp_post(scratch, base, arm, seed));
        ground_diff(snap ? "lamp post" : "lamp post (castle floor)", base.x, base.z, hm.sample_world(base.x, base.z));
    };
    // -- the castle's own lamp posts (gate and keep door): world.cpp, after the castle was lifted onto the plateau --
    {
        const game::Level castle = game::make_arena();
        for (size_t i = 0; i < castle.lamp_spots.size(); ++i) {
            const auto& ls = castle.lamp_spots[i];
            lamp(ls.base + glm::vec3(0.0f, G->plateau, 0.0f), ls.arm, 0xCA571Eu + uint32_t(i) * 197u, 0);
        }
    }
    // -- the stone bridge over the river, from the end of the castle road, and a lantern post at each end --
    glm::vec3 ba(0.0f), bb(0.0f);
    bool bridge = false;
    if (!road.empty()) {
        const glm::vec2 o(19.7038f, 274.479f), dir(std::sin(8.62199f), -std::cos(8.62199f));
        const glm::vec2 a2 = o + dir * 3.0f, b2 = o + dir * 76.0f;
        float ya = hm.sample_world(a2.x, a2.y), best = 1e9f;
        for (const auto& p : road.pts) {
            const float d2 = (p.x - a2.x) * (p.x - a2.x) + (p.z - a2.y) * (p.z - a2.y);
            if (d2 < best) { best = d2; ya = p.y; }
        }
        ba = glm::vec3(a2.x, ya + 0.02f, a2.y);
        bb = glm::vec3(b2.x, hm.sample_world(b2.x, b2.y) + 0.12f, b2.y);
        game::append_stone_bridge(lv, ba, bb, 2.0f * road.half_width, [&](float x, float z) { return hm.sample_world(x, z); });
        bridge = true;
        for (float s = 0.0f; s <= 1.0001f; s += 0.125f) {      // (along the deck: the ends and what the piers stand in)
            const glm::vec3 p = glm::mix(ba, bb, s);
            ground_diff("stone bridge", p.x, p.z, hm.sample_world(p.x, p.z));
        }
        const glm::vec2 nrm(-dir.y, dir.x);
        const float off = road.half_width + 1.5f;
        const glm::vec2 l0 = a2 - dir * 1.2f + nrm * off, l1 = b2 + dir * 1.2f - nrm * off;
        lamp(glm::vec3(l0.x, hm.sample_world(l0.x, l0.y), l0.y), glm::vec3(-nrm.x, 0.0f, -nrm.y), 0xB21D6E1u, 1);
        lamp(glm::vec3(l1.x, hm.sample_world(l1.x, l1.y), l1.y), glm::vec3(nrm.x, 0.0f, nrm.y), 0xB21D6E2u, 1);
    }
    // -- lamp posts along the castle road: one about every 50 m, on a random side, the arm over the verge --
    if (!road.empty()) {
        uint32_t lr = 0x1A4E7u;
        const auto& P = road.pts;
        float acc = 0.0f, next = 26.0f;
        for (size_t i = 1; i + 1 < P.size(); ++i) {
            if (road.spur_a >= 0 && int(i) > road.spur_a && int(i) <= road.spur_b) continue;      // (not along the side road to the chapel)
            acc += glm::length(glm::vec2(P[i].x - P[i - 1].x, P[i].z - P[i - 1].z));
            if (acc < next) continue;
            next = acc + frand_range(lr, 42.0f, 58.0f);
            glm::vec2 t = glm::normalize(glm::vec2(P[i + 1].x - P[i - 1].x, P[i + 1].z - P[i - 1].z));
            const float side = frand_range(lr, 0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f;
            const glm::vec2 n(-t.y * side, t.x * side);
            const float off = road.half_width + 0.75f;
            const float x = P[i].x + n.x * off, z = P[i].z + n.y * off;
            const float y = hm.sample_world(x, z);
            if (y < water + 0.2f) continue;
            lamp(glm::vec3(x, y, z), glm::vec3(-n.x, 0.0f, -n.y), 0xC0FFEEu + uint32_t(i) * 131u, 1);
        }
    }
    // -- the graveyard beside the chapel, and the lantern by its door --
    int graves = 0;
    if (G->church_placed) {
        for (const game::GravePlace& g : game::graveyard_layout(G->church)) {
            char t[256];
            std::snprintf(t, sizeof(t), "grave %s %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g", g.model.c_str(), g.x - at0.x, g.z - at0.z, g.yaw, g.lean, g.lean_dir, g.sink, g.scale, g.us, g.vs);
            order.emplace_back(t);
            ++graves;
            ground_diff("gravestone", g.x, g.z, hm.sample_world(g.x, g.z));
        }
        const float x = G->church.x - 6.4f, z = G->church.z + 3.2f;
        lamp(glm::vec3(x, hm.sample_world(x, z), z), glm::vec3(0.0f, 0.0f, -1.0f), 0xC4A9E1u, 1);
    }
    // -- the anti-aircraft vehicles (vehicles/aa.cpp place_aa_vehicles, as it was): marks, they are behaviour --
    struct Aa { int kind; glm::vec3 pos; float body, turret, pitch, cool, radar; };
    std::vector<Aa> aa;
    {
        uint32_t rng = 0xA11A7u;
        auto h_at = [&](float x, float z) { return hm.sample_world(x, z); };
        auto add_vehicle = [&](float x, float z, float y, float yaw, int kind = 0) {
            Aa v{};
            v.kind = kind; v.pos = glm::vec3(x, y, z); v.body = yaw;
            v.turret = frand_range(rng, -3.0f, 3.0f);
            v.pitch = kind == 1 ? 0.12f : 0.3f;
            v.cool = kind == 1 ? frand_range(rng, 3.0f, 9.0f) : 0.0f;
            v.radar = frand_range(rng, 0.0f, 6.28f);
            aa.push_back(v);
            ground_diff(kind ? "aa launcher" : "aa gun", x, z, h_at(x, z));
        };
        auto footprint = [&](float x, float z, float& hmin, float& hmax) {
            hmin = hmax = h_at(x, z);
            for (int k = 0; k < 8; ++k) {
                const float a = float(k) * 0.785f;
                const float hh = h_at(x + std::cos(a) * 3.6f, z + std::sin(a) * 3.6f);
                hmin = std::min(hmin, hh); hmax = std::max(hmax, hh);
            }
        };
        auto by_chapel = [&](float x, float z) { return G->church_placed && glm::distance(glm::vec2(x, z), glm::vec2(G->church.x, G->church.z)) < 45.0f; };
        if (!road.empty()) {
            const auto& P = road.pts;
            float best = 1e9f; glm::vec3 bp(0.0f); float byaw = 0.0f, arc = 0.0f;
            for (size_t i = 1; i + 1 < P.size(); ++i) {
                arc += glm::distance(P[i], P[i - 1]);
                if (arc < 16.0f) continue;
                if (arc > 75.0f) break;
                const glm::vec2 t = glm::normalize(glm::vec2(P[i + 1].x - P[i - 1].x, P[i + 1].z - P[i - 1].z)), n(-t.y, t.x);
                for (float side : { -1.0f, 1.0f })
                    for (float off : { 8.0f, 9.5f, 11.0f }) {
                        const float x = P[i].x + n.x * side * off, z = P[i].z + n.y * side * off;
                        if (std::max(std::abs(x), std::abs(z)) < 22.0f) continue;
                        if (by_chapel(x, z)) continue;
                        float hmin, hmax; footprint(x, z, hmin, hmax);
                        if (hmin < water + 0.8f) continue;
                        const float score = (hmax - hmin) + std::abs(hmax - P[i].y) * 0.5f + off * 0.02f;
                        if (score < best) { best = score; bp = glm::vec3(x, (hmin + hmax) * 0.5f, z); byaw = std::atan2(t.x, t.y); }
                    }
            }
            if (best < 1.6f) add_vehicle(bp.x, bp.z, bp.y, byaw);
        }
        const float want[6] = { 0.6f, 1.7f, 2.8f, 3.9f, 5.0f, 5.9f };
        for (float ang0 : want)
            for (int tries = 0; tries < 400; ++tries) {
                const float a = ang0 + frand_range(rng, -0.45f, 0.45f), d = frand_range(rng, 48.0f, 105.0f);
                const float x = std::cos(a) * d, z = std::sin(a) * d, h = h_at(x, z);
                if (h < water + 1.2f) continue;
                if (by_chapel(x, z)) continue;
                if (!road.empty() && road.distance(x, z) < 9.0f) continue;
                float hmin = h, hmax = h;
                for (int k = 0; k < 8; ++k) {
                    const float q = float(k) * 0.785f;
                    const float hh = h_at(x + std::cos(q) * 3.6f, z + std::sin(q) * 3.6f);
                    hmin = std::min(hmin, hh); hmax = std::max(hmax, hh);
                }
                if (hmax - hmin > 0.9f) continue;
                bool clash = false;
                for (const Aa& o : aa) if (glm::distance(glm::vec2(o.pos.x, o.pos.z), glm::vec2(x, z)) < 40.0f) clash = true;
                if (clash) continue;
                add_vehicle(x, z, (hmin + h) * 0.5f, frand_range(rng, 0.0f, 6.2831853f));
                break;
            }
        const float sam_ang[3] = { 1.15f, 3.25f, 5.35f };
        for (float ang0 : sam_ang)
            for (int tries = 0; tries < 600; ++tries) {
                const float a = ang0 + frand_range(rng, -0.6f, 0.6f), d = frand_range(rng, 110.0f, 210.0f);
                const float x = std::cos(a) * d, z = std::sin(a) * d;
                float hmin, hmax; footprint(x, z, hmin, hmax);
                if (hmin < water + 1.2f || hmax - hmin > 0.9f) continue;
                if (by_chapel(x, z)) continue;
                if (!road.empty() && road.distance(x, z) < 9.0f) continue;
                bool clash = false;
                for (const Aa& o : aa) if (glm::distance(glm::vec2(o.pos.x, o.pos.z), glm::vec2(x, z)) < 40.0f) clash = true;
                if (clash) continue;
                add_vehicle(x, z, (hmin + hmax) * 0.5f, frand_range(rng, 0.0f, 6.2831853f), 1);
                break;
            }
    }
    // -- written from the castle's middle on the plateau --
    Pack P; P.id = "castle_grounds";
    P.at = glm::vec3(0.0f, G->plateau, 0.0f);
    glm::vec2 lo(1e9f), hi(-1e9f);
    level_bounds(lv, 0, 0, lo, hi);
    for (const Aa& v : aa) { lo = glm::min(lo, glm::vec2(v.pos.x, v.pos.z) - glm::vec2(4.0f)); hi = glm::max(hi, glm::vec2(v.pos.x, v.pos.z) + glm::vec2(4.0f)); }
    level_bounds(scratch, 0, 0, lo, hi);      // (the lamp posts too: the outline is what the place covers)
    lo = glm::floor(lo - glm::vec2(2.0f)); hi = glm::ceil(hi + glm::vec2(2.0f));
    P.col.push_back("# the bridge's colliders: its parapet and pier columns (its deck is a floor: the game makes it from `stone_bridge`)");
    for (const collision::AABB& a : lv.aabbs) P.box(a.min, a.max);
    P.col.push_back("# marks (the loader skips them; places/world.cpp castle_grounds_marks and vehicles/aa.cpp read them), from `at`:");
    P.col.push_back("#   stone_bridge <ax> <ay> <az> <bx> <by> <bz> <width>: the deck's ends and its width");
    P.col.push_back("#   lamp_post <x> <y> <z> <arm x> <arm z> <seed> <snap>: a timber lamp post with its lantern (game/level.cpp append_lamp_post);");
    P.col.push_back("#                 snap 1: its foot on the ground as it is there (y: what it stood on at the bake)");
    P.col.push_back("#   grave <model> <x> <z> <yaw> <lean> <lean dir> <sink> <scale> <u> <v>: a gravestone of assets/church/graves.mesh on");
    P.col.push_back("#                 the ground as it is (game/level.cpp append_graves)");
    P.col.push_back("#   (lamp posts and gravestones are built by the game in this order - each a Level::Loose a crater collapses)");
    P.col.push_back("#   aa <kind> <x> <y> <z> <body yaw> <turret yaw> <gun pitch> <cooldown> <radar>: an anti-aircraft vehicle (1: a launcher)");
    if (bridge) {
        const glm::vec3 a = ba - P.at, c = bb - P.at;
        P.line(P.col, "stone_bridge %.4f %.4f %.4f %.4f %.4f %.4f %.4f", a.x, a.y, a.z, c.x, c.y, c.z, 2.0f * road.half_width);
    }
    for (const std::string& s : order) P.col.push_back(s);
    for (const Aa& v : aa) { const glm::vec3 p = v.pos - P.at; P.line(P.col, "aa %d %.4f %.4f %.4f %.6f %.6f %.4f %.4f %.4f", v.kind, p.x, p.y, p.z, v.body, v.turret, v.pitch, v.cool, v.radar); }
    Merged M;
    for (const game::LevelMesh& m : lv.meshes)      // (the bridge's masonry, its dressed stone, its cobbles)
        merge_into(M, m, m.tex_albedo == 14 ? "cobbles" : m.relief < 0.4f ? "dressed" : "stone");
    std::vector<Grp*> gp;
    std::vector<std::string> mats;
    size_t tris = 0;
    for (Grp& g : M.groups) { gp.push_back(&g); mats.push_back(level_material(g.name, g.m)); tris += g.m.idx.size() / 3; }
    put_mesh(P.dir() + "/bridge.mesh", gp, P.at);
    put_lines(P.dir() + "/grounds.col", kColHead, P.col);
    put_file(P.dir() + "/" + P.id + ".places", places_block(P.id, "THE CASTLE'S SURROUNDINGS: the stone bridge; its lamp posts, the castle road's, the graveyard and the anti-aircraft vehicles as marks. `at`: the castle's middle on the plateau.", glm::vec4(lo, hi), P.at));
    put_file(P.dir() + "/place.pkg", manifest(P.id,
        "# THE CASTLE'S SURROUNDINGS - a place package (engine/place_package.h; a working copy: no checksums). Until 2026-12-13 they were\n"
        "# built in code at every start (vk_engine/places/world.cpp; game/level.cpp has their models' code). Every file but the far\n"
        "# stand-in is written by `vibe_placeauthor castle_grounds` (tools/place_pkg/author_main.cpp) from the game's home ground\n"
        "# (VIBE_DUMP_HOME_GROUND); castle_grounds_far.mesh: `vibe_placepack assets/places/castle_grounds --far 800`.\n"
        "# The model is the stone bridge. Behaviour, hooked by the id in code, from grounds.col's marks (places/world.cpp\n"
        "# castle_grounds_marks): the bridge's deck, piers and keep-out (`stone_bridge`); the lamp posts and the gravestones, built\n"
        "# by the game in the old order so that a crater still collapses them (`lamp_post`, `grave`); the anti-aircraft\n"
        "# vehicles (`aa`: vehicles/aa.cpp).\n",
        { "stream main bridge.mesh read 900 free 1100" }, "main:*", "grounds.col", mats, ""));
    std::printf("castle_grounds at (%.1f, %.2f, %.1f): %zu triangles in %zu groups, %zu colliders, %zu lanterns, %d gravestones, bridge %s (%.1f, %.2f, %.1f) -> (%.1f, %.2f, %.1f), %zu anti-aircraft vehicles; outline %.0f %.0f %.0f %.0f\n",
                P.at.x, P.at.y, P.at.z, tris, M.groups.size(), lv.aabbs.size(), lamps.size(), graves, bridge ? "at" : "NOT placed", ba.x, ba.y, ba.z, bb.x, bb.y, bb.z, aa.size(), lo.x, lo.y, hi.x, hi.y);
    for (const glm::vec3& l : lamps) std::printf("  lantern (%.3f, %.3f, %.3f)\n", l.x, l.y, l.z);
    for (const Aa& v : aa) std::printf("  %s at (%.0f, %.1f, %.0f)\n", v.kind == 1 ? "missile launcher" : "gun vehicle", v.pos.x, v.pos.y, v.pos.z);
}

void castle_outposts() {
    const home_ground::Dump* G = ground_dump();
    if (!G) return;
    const Heightmap& hm = G->hm;
    const Road& road = G->road;
    // Outpost towers on prominent spots in the foothills toward the mountains (world.cpp, as it was).
    uint32_t rng = 0x70E125u;
    struct Cand { glm::vec3 p; float score; };
    std::vector<Cand> cands;
    for (int i = 0; i < 9000; ++i) {
        const float a = frand_range(rng, 0.0f, 6.2831853f), d = frand_range(rng, 210.0f, 560.0f);
        const float x = std::cos(a) * d, z = std::sin(a) * d;
        const float h = hm.sample_world(x, z);
        if (h < G->water + 5.0f || h > 84.0f) continue;
        if (!road.empty() && road.distance(x, z) < 16.0f) continue;
        float lo = h, hi = h, ring = 0.0f;
        for (int k = 0; k < 8; ++k) {
            const float aa = float(k) * 0.785f;
            const float hh = hm.sample_world(x + std::cos(aa) * 5.0f, z + std::sin(aa) * 5.0f);
            lo = std::min(lo, hh); hi = std::max(hi, hh);
            ring += hm.sample_world(x + std::cos(aa) * 40.0f, z + std::sin(aa) * 40.0f);
        }
        if (hi - lo > 3.0f) continue;
        cands.push_back({ glm::vec3(x, lo, z), (h - ring / 8.0f) + (h - 30.0f) * 0.12f });
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
    const int styles[7] = { 0, 3, 1, 2, 0, 1, 2 };
    const char* style_name[4] = { "a watchtower", "a beacon", "a ruin", "a two-storey keep" };
    std::vector<glm::vec3> placed;
    for (const auto& cd : cands) {
        if (placed.size() >= 7) break;
        bool clash = false;
        for (const auto& o : placed) if (glm::distance(glm::vec2(o.x, o.z), glm::vec2(cd.p.x, cd.p.z)) < 150.0f) clash = true;
        if (clash) continue;
        const int k = int(placed.size()), st = styles[k];
        game::Level lv;
        game::append_outpost_tower(lv, cd.p, st, 0xBEEF00u + uint32_t(k) * 977u);
        placed.push_back(cd.p);
        for (int q = 0; q < 9; ++q) { const float a = 0.785f * float(q), r = q ? 3.0f : 0.0f; ground_diff("outpost tower", cd.p.x + r * std::cos(a), cd.p.z + r * std::sin(a), hm.sample_world(cd.p.x + r * std::cos(a), cd.p.z + r * std::sin(a))); }
        Pack P; P.id = "castle_outpost_" + std::to_string(k + 1);
        P.at = cd.p;
        glm::vec2 lo(1e9f), hi(-1e9f);
        level_bounds(lv, 0, 0, lo, hi);
        lo = glm::floor(lo - glm::vec2(1.0f)); hi = glm::ceil(hi + glm::vec2(1.0f));
        P.col.push_back("# the tower's colliders");
        for (const collision::AABB& a : lv.aabbs) P.box(a.min, a.max);
        Merged M;
        for (const game::LevelMesh& m : lv.meshes) merge_into(M, m, m.tex_albedo == 13 ? "roof" : "stone");
        std::vector<Grp*> gp;
        std::vector<std::string> mats;
        size_t tris = 0;
        for (Grp& g : M.groups) { gp.push_back(&g); mats.push_back(level_material(g.name, g.m)); tris += g.m.idx.size() / 3; }
        put_mesh(P.dir() + "/tower.mesh", gp, P.at);
        put_lines(P.dir() + "/tower.col", kColHead, P.col);
        put_file(P.dir() + "/" + P.id + ".places", places_block(P.id, std::string("AN OUTPOST TOWER in the castle's foothills: ") + style_name[st] + ". `at`: its base point on the ground (the woods keep 10 m off it).", glm::vec4(lo, hi), P.at));
        put_file(P.dir() + "/place.pkg", manifest(P.id,
            "# AN OUTPOST TOWER IN THE CASTLE'S FOOTHILLS - a place package (engine/place_package.h; a working copy: no checksums). Until\n"
            "# 2026-12-13 the seven were placed in code at every start, on prominent spots of the home tile's stored heights\n"
            "# (vk_engine/places/world.cpp; their model: game/level.cpp append_outpost_tower). Every file but the far stand-in is written\n"
            "# by `vibe_placeauthor castle_outposts` (tools/place_pkg/author_main.cpp) from the game's home ground (VIBE_DUMP_HOME_GROUND);\n"
            "# the far stand-in: `vibe_placepack assets/places/" + P.id + " --far 800`. The game reads its `at` (the woods keep off it).\n",
            { "stream main tower.mesh read 900 free 1100" }, "main:*", "tower.col", mats, ""));
        std::printf("%s: %s at (%.2f, %.3f, %.2f), %zu triangles, %zu colliders\n", P.id.c_str(), style_name[st], cd.p.x, cd.p.y, cd.p.z, tris, lv.aabbs.size());
    }
}
// THE SEA CLIFFS (2026-12-13; engine/sea_cliffs.h): the coast south-east of home raised into sandstone cliffs with the
// clifftop behind them - the rule's delta over the land (sea_cliffs::ground(h) - h, h the land without any stored
// tile), written as height tiles into assets/regions. Run it again when the rule or the land there changes.
void sea_cliffs_tiles() {
    region::Store store;
    store.local_dir = "assets/regions";
    const float* b = sea_cliffs::kBox;
    const glm::dvec2 c(0.5 * double(b[0] + b[2]), 0.5 * double(b[1] + b[3]));
    const double radius = 0.5 * std::sqrt(double(b[2] - b[0]) * double(b[2] - b[0]) + double(b[3] - b[1]) * double(b[3] - b[1])) + 20.0;
    std::vector<sector::Id> cells;
    sector::cover(globe::to_planet(globe::Chart{}, c.x, c.y), radius, region::kTileLevel, cells);
    std::vector<region::Tile> tiles;
    size_t touched_samples = 0;
    float top = 0.0f;
    for (sector::Id id : cells) {
        region::Tile t(id);
        bool touched = false;
        constexpr int S = region::kTileN - 1;
        for (int ib = 0; ib < region::kTileN; ++ib)
            for (int ia = 0; ia < region::kTileN; ++ia) {
                const glm::dvec2 p = sector::to_chart(globe::Chart{}, id, double(ia) / S, double(ib) / S);
                const float x = float(p.x), z = float(p.y);
                if (x < b[0] || x > b[2] || z < b[1] || z > b[3]) continue;
                const float h = world_ground_height(x, z, g_water, 9) - region::ground_delta(x, z);
                const float d = sea_cliffs::ground(h, x, z) - h;
                if (d < 0.01f) continue;
                top = std::max(top, d);
                t.at(ia, ib) = region::to_sample(d, t.unit_m);
                touched = true; ++touched_samples;
            }
        if (touched) tiles.push_back(std::move(t));
    }
    for (size_t i = 0; i < tiles.size(); ++i)
        for (size_t j = i + 1; j < tiles.size(); ++j) region::join_tiles(tiles[i], tiles[j]);
    const auto has = [&](sector::Id id) { for (const region::Tile& t : tiles) if (t.id == id) return true; return false; };
    int saved = 0;
    for (region::Tile& t : tiles) { region::join_corners(t, has); if (store.save_tile(t, true, false)) { ++saved; std::printf("  assets/regions/%s\n", region::Store::tile_file(t.id).c_str()); } }
    std::printf("sea_cliffs: %d height tiles in assets/regions, %zu samples raised, at most %.1f m\n", saved, touched_samples, double(top));
}
}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> what;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--water") && i + 1 < argc) g_water = std::strtof(argv[++i], nullptr);
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) g_out = argv[++i];
        else if (!std::strcmp(argv[i], "--ground") && i + 1 < argc) g_ground = argv[++i];
        else if (!std::strcmp(argv[i], "--other") && i + 1 < argc) g_other = argv[++i];
        else if (argv[i][0] != '-') what.push_back(argv[i]);
        else { std::fprintf(stderr, "usage: vibe_placeauthor [control_house] [launch_car_park] [castle_car_park] [race_track] [race_pit] [castle_grounds] [castle_outposts] [--water <m>] [--out <assets/places>] [--ground <home ground dump>]\n"); return 2; }
    }
    if (what.empty()) what = { "control_house", "launch_car_park", "castle_car_park", "race_track", "race_pit" };
    // (the roads as the game has them: the shipped bake when it is one of today's inputs, else today's search)
    {
        std::ifstream f(res::where(highway::roadnet::kFile), std::ios::binary);
        const std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::string why;
        highway::roadnet::inputs(g_water);
        if (!highway::roadnet::load(file, g_water, &why)) { std::printf("(the road bake is not today's - %s: the roads are searched)\n", why.c_str()); highway::roadnet::search(g_water); }
    }
    for (const std::string& w : what) {
        if (w == "control_house") control_house();
        else if (w == "launch_car_park") launch_car_park();
        else if (w == "castle_car_park") castle_car_park();
        else if (w == "race_pit") race_pit();
        else if (w == "race_track") dirt_track();
        else if (w == "castle_grounds") castle_grounds();
        else if (w == "castle_outposts") castle_outposts();
        else if (w == "sea_cliffs") sea_cliffs_tiles();
        else { std::fprintf(stderr, "vibe_placeauthor: `%s` is not a place this tool writes\n", w.c_str()); return 2; }
    }
    return 0;
}
