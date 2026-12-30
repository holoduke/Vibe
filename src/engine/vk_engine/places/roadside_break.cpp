// WHAT BREAKS BESIDE THE ROAD (2026-12-04; docs/ARCHITECTURE.md "What breaks beside the road").
//
// The owner: "make signs destructible. with car or shooting. some for little poles and maybe even light poles and
// other small objects. use proper physics and let them break."
//
// The rules (the numbers of each kind of thing, a car's blow, a shot, the swing, the session's memory) are
// engine/prop_break.h (tested). Here they meet the game:
//   * WHAT: the road signs, the stop signs, the street lamps and the reflector posts (highway_furniture.cpp lists
//     them: roadside_props.h road_*), and the race track's marker posts, corner boards and straw bales (handed
//     over by race_track.cpp at start-up and drawn from here: track_*).
//   * A CAR this machine simulates strikes one (rbreak_tick): its outline, swept a frame or two ahead, against the
//     posts. Too slow to snap it (prop_break::hold_speed): nothing here - the post's box in the car's obstacles
//     (hw_rail_boxes) stops it. Faster: its box is taken out of the car's way as far ahead as the longest next frame
//     can carry the car (prop_break::clear_reach; 2026-12-05), and when the car reaches it the thing breaks - the car loses the
//     energy and the momentum of the blow (vehicle_impulse), is dented by what it absorbed (car_damage's hit,
//     with the "known by the speed it lost" dent held off for that step), and the loose part leaves as a body of
//     the physics (Jolt: PhysicsWorld::add_debris_compound - its post and plate as boxes, its mass, the
//     velocity and spin of the blow) that tumbles and comes to rest; beyond the home tile, where the physics has
//     no ground, it gets a patch of the ground as drawn under it (add_ground_patch: a layer the driven car does not
//     meet - 2026-12-05). Its stump stays (drawn only: no box).
//   * A BOLT (rbreak_bolt, from combat.cpp's test against the road's boxes): in a post it weakens it (a light
//     one falls after a few); in a plate it leaves a hole (geometry: the piece's mesh) and kicks the plate - a
//     sign that was shot stands LOOSE, a piece of its own that swings on its post and turns about it, and
//     leans a little for good; in a lamp's head it puts the lamp out. A blast (rbreak_blast) throws down what
//     stands near it.
//   * STREAMING: a piece is drawn while the eye is within kKeep; beyond it its parts are freed, and the
//     session (prop_break::session) keeps that it was broken, where it came to lie and its holes - it is
//     brought back when the eye comes near again. What stands whole is drawn in the roadside's chunks, which
//     are made again when something in them breaks (hw_chunk_remake).
//   * NETWORK: a fall is told to the others (Event PropBreak: the id, the velocity and spin it left with, why);
//     each machine lets its own copy fall from there. Shots are replayed as bolts on every machine (as glass), so
//     holes and swings are each machine's own. The join snapshot includes fallen pieces, bent rails
//     and weakened lamp bases. The last two use absolute amounts so duplicate events are harmless.
//
// Hooks: VIBE_LOG_BREAK=1 (every break, the car's loss, the piece's way to rest); VIBE_NO_BREAK=1 (nothing breaks:
// as before); VIBE_TEST_BREAK=<frame>[,<km/h>[,<kind>]] (the car is put 14 m before the nearest breakable thing in front of
// the eye and driven into it at that speed, 60 by default; with a kind - "lamp", "sign", "marker", ... - the nearest of
// that kind within 2.5 km, driven at from the road). VIBE_TEST_KNOCK=<frame>[,<km/h>] (a still
// test: the nearest lamp and sign within 60 m of the eye knocked over as by a car at that speed, without a car).

#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/combat.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/roadside_break.h"
#include "engine/track_awning.h"
#include "engine/vk_engine/state/glass.h"
#include "engine/vk_engine/stop_parts.h"
#include "engine/tyre_wall.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/car_damage.h"
#include "engine/gpu_particles.h"
#include "engine/impact_sparks.h"
#include "engine/globe.h"
#include "engine/log.h"
#include "engine/resource.h"
#include "engine/world_places.h"
#include "engine/place_package.h"
#include "engine/place_plots.h"
#include <sstream>
#include "engine/net/net.h"
#include "engine/net/debris_rest.h"
#include "engine/net/net_state.h"
#include "engine/net/join_state.h"
#include "engine/physics_world.h"
#include "engine/highway.h"
#include "engine/ramp_wall.h"
#include "engine/region_tile.h"
#include "engine/jobs.h"
#include "engine/cpu_prof.h"
#include "engine/fn_part.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <chrono>
#include <thread>
#include <future>
#include <tuple>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace vibe {

namespace {

using prop_break::Kind;
using prop_break::Phase;
using prop_break::Source;

constexpr float kKeep = 900.0f, kBring = 700.0f;      // a piece is freed beyond kKeep from the eye, brought back within kBring
constexpr size_t kMaxPieces = 256;      // (2026-12-06: 96 before the race track was dressed - a car through a bale wall and a row of cones is thirty pieces)

bool log_on() { static const bool l = std::getenv("VIBE_LOG_BREAK") != nullptr; return l; }      // VIBE_LOG_BREAK=1: every break, the car's loss, the piece's way to rest
bool off() { static const bool o = std::getenv("VIBE_NO_BREAK") != nullptr; return o; }           // VIBE_NO_BREAK=1: nothing breaks (as before)

glm::mat4 frame_of(const roadside::Item& it) {
    glm::mat4 F(1.0f);
    F[0] = glm::vec4(it.ax, 0.0f); F[1] = glm::vec4(0.0f, 1.0f, 0.0f, 0.0f); F[2] = glm::vec4(it.az, 0.0f); F[3] = glm::vec4(it.o, 1.0f);
    return F;
}

// The thing laid down at its foot: turned a quarter about its own x, backwards (its own z goes up: a sign face up, a lamp's
// arm up off the ground), lifted by what of it would be under the ground. For a fallen piece nobody saw come to rest.
glm::mat4 lying_at_foot(const roadside::Item& it) {
    const glm::vec3 foot(it.posts == 1 ? it.post_x[0] : 0.0f, it.post_y0, 0.0f);
    float lift = std::max(it.post_r, 0.05f);
    if (it.plate_h.y > 0.0f) lift = std::max(lift, it.plate_h.z - it.plate_c.z);
    if (it.head_h.y > 0.0f) lift = std::max(lift, it.head_h.z - it.head_c.z);
    glm::mat4 L = glm::translate(glm::mat4(1.0f), foot + glm::vec3(0.0f, lift, 0.0f));
    L = glm::rotate(L, -1.5707963f, glm::vec3(1.0f, 0.0f, 0.0f));
    L = glm::translate(L, -foot);
    return frame_of(it) * L;
}

// The holes a piece took, as geometry in its own frame: a dark hole and a ring of bare, pushed-in metal round it on
// the face it went in by, a torn ring on the other.
void hole_meshes(const roadside::Item& it, const prop_break::State* st, std::vector<game::LevelMesh>& out) {
    if (!st || st->holes.empty() || it.plate_h.x <= 0.0f) return;
    game::LevelMesh dark, bare;
    const float zf = it.plate_c.z + it.plate_h.z + 0.004f, zb = it.plate_c.z - it.plate_h.z - 0.004f;
    auto disc = [](game::LevelMesh& m, glm::vec3 c, float r0, float r1, float n_z, float seed) {
        const uint32_t base = uint32_t(m.verts.size());
        const int N = 7;
        const glm::vec3 n(0.0f, 0.0f, n_z);
        for (int k = 0; k < N; ++k) {
            const float a = 6.2831853f * (float(k) + 0.5f * std::sin(seed + float(k))) / float(N);
            const float wob = 1.0f + 0.25f * std::sin(seed * 3.1f + float(k) * 1.7f);
            const glm::vec3 dir(std::cos(a), std::sin(a), 0.0f);
            for (float r : { r0 * wob, r1 * wob }) {
                const glm::vec3 p = c + dir * r;
                m.verts.push_back({ p, n, 0.0f, 0.0f });
                m.bmin = glm::min(m.bmin, p); m.bmax = glm::max(m.bmax, p);
            }
        }
        for (int k = 0; k < N; ++k) {
            const uint32_t i0 = base + uint32_t(2 * k), o0 = i0 + 1, i1 = base + uint32_t(2 * ((k + 1) % N)), o1 = i1 + 1;
            if (n_z > 0.0f) m.idx.insert(m.idx.end(), { i0, o0, o1, i0, o1, i1 });
            else            m.idx.insert(m.idx.end(), { i0, o1, o0, i0, i1, o1 });
        }
        if (r0 <= 0.0f) return;
    };
    auto fill = [](game::LevelMesh& m, glm::vec3 c, float r, float n_z) {
        const uint32_t base = uint32_t(m.verts.size());
        const glm::vec3 n(0.0f, 0.0f, n_z);
        m.verts.push_back({ c, n, 0.0f, 0.0f });
        for (int k = 0; k < 7; ++k) { const float a = 6.2831853f * float(k) / 7.0f; const glm::vec3 p = c + glm::vec3(std::cos(a), std::sin(a), 0.0f) * r; m.verts.push_back({ p, n, 0.0f, 0.0f }); m.bmin = glm::min(m.bmin, p); m.bmax = glm::max(m.bmax, p); }
        for (int k = 0; k < 7; ++k) {
            const uint32_t a = base + 1 + uint32_t(k), b = base + 1 + uint32_t((k + 1) % 7);
            if (n_z > 0.0f) m.idx.insert(m.idx.end(), { base, a, b }); else m.idx.insert(m.idx.end(), { base, b, a });
        }
    };
    float seed = 0.37f;
    for (const prop_break::Hole& h : st->holes) {
        seed += 1.618f;
        const bool front = h.n.z >= 0.0f;
        const glm::vec3 pf(h.p.x, h.p.y, zf), pb(h.p.x, h.p.y, zb);
        // (5.6 mm: a rifle bullet's hole, a little torn; the ring of paint knocked off round it 2 - 3 times that)
        fill(dark, front ? pf : pb, 0.0045f, front ? 1.0f : -1.0f);
        disc(bare, front ? pf : pb, 0.0045f, 0.0115f, front ? 1.0f : -1.0f, seed);
        fill(dark, front ? pb : pf, 0.0055f, front ? -1.0f : 1.0f);
        disc(bare, front ? pb : pf, 0.0055f, 0.0090f, front ? -1.0f : 1.0f, seed + 0.5f);
    }
    dark.tex_albedo = dark.tex_normal = -1; dark.tint = dark.fallback = glm::vec3(0.012f); dark.relief = 0.0f;
    bare.tex_albedo = bare.tex_normal = -5; bare.tint = bare.fallback = glm::vec3(0.62f, 0.63f, 0.64f); bare.relief = 0.0f;
    out.push_back(std::move(dark)); out.push_back(std::move(bare));
}

// ---------------------------------------------------------------- THE RACE TRACK'S PIECES
struct TrackThing { uint32_t id; Kind kind; int kit; glm::vec3 base, ax, az; int cell; int col; float lift; bool fixed_base; bool own_draw = false; };      // (col: its walkers' box in Level::aabbs, -1 none; lift: what of base.y is over the ground)
struct TrackCell { int cx, cz; std::vector<int> things; };
std::unordered_map<uint32_t, glm::vec3> g_lamp_of;      // (level_lamp: where its light is in the engine's list)
std::vector<TrackThing> g_tt;
// Either half post identifies the two ends of its fence span.
std::map<uint32_t,uint32_t> garden_ends;
std::map<uint32_t,uint32_t> awning_base;
std::vector<TrackCell> g_tcells;
std::map<std::string, int> g_tkit_by_name;
std::vector<std::vector<game::LevelMesh>> g_tkit;
std::vector<glm::vec3> g_tkit_lo, g_tkit_hi;
uint32_t g_tcount[3] = {};
constexpr float kTrackCell = 128.0f;
// (the track's things put on the ground as drawn: RoadBreakState::track_seat)
struct TrackSeat { std::vector<float> y; };
std::future<TrackSeat> g_tseat_job;
bool g_tseated = false; const void* g_tseat_regions = nullptr;

}  // namespace

namespace roadside {

void track_add(Source src, Kind kind, const std::string& name, const std::vector<game::LevelMesh>& meshes, glm::vec3 base, glm::vec3 ax, glm::vec3 az, int walk_col, float lift, bool fixed_base) {
    if (!fixed_base && std::getenv("VIBE_NO_BREAK")) return;
    int k;
    if (auto f = g_tkit_by_name.find(name); f != g_tkit_by_name.end()) k = f->second;
    else {
        k = int(g_tkit.size()); g_tkit_by_name[name] = k; g_tkit.push_back(meshes);
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const game::LevelMesh& m : meshes) for (const auto& v : m.verts) { lo = glm::min(lo, v.p); hi = glm::max(hi, v.p); }
        g_tkit_lo.push_back(lo); g_tkit_hi.push_back(hi);
    }
    const int si = std::clamp(int(src) - int(Source::TrackPost), 0, 2);
    TrackThing t{ prop_break::make_id(src, g_tcount[si]++), kind, k, base, ax, az, -1, walk_col, lift, fixed_base };
    const int cx = int(std::floor(base.x / kTrackCell)), cz = int(std::floor(base.z / kTrackCell));
    for (size_t c = 0; c < g_tcells.size(); ++c) if (g_tcells[c].cx == cx && g_tcells[c].cz == cz) { t.cell = int(c); break; }
    if (t.cell < 0) { t.cell = int(g_tcells.size()); g_tcells.push_back({ cx, cz, {} }); }
    g_tcells[size_t(t.cell)].things.push_back(int(g_tt.size()));
    g_tt.push_back(t);
}

void add_awning(game::Level& world,const std::vector<game::LevelMesh>& source,glm::vec3 base,glm::vec3 ax,glm::vec3 az) {
    const auto kit=track_awning::separate(source);
    for (const auto& p:kit) if (p.meshes.empty()) {
        log::warnf("[break] incomplete awning kit");
        return;
    }
    const auto first=prop_break::make_id(Source::TrackPost,g_tcount[0]);
    for (int i=0;i<=track_awning::roof;++i) {
        const auto& part=kit[i];
        const auto q=part.origin;
        const auto at=base+q.x*ax+q.z*az+glm::vec3(0,q.y,0);
        const bool roof=i==track_awning::roof;
        int col=-1;
        if (!roof) {
            col=int(world.aabbs.size());
            world.aabbs.push_back({at-glm::vec3(.08f,.3f,.08f),at+glm::vec3(.08f,2.3f,.08f)});
        }
        track_add(Source::TrackPost,roof ? Kind::AwningRoof:Kind::AwningLeg,"awning_"+std::to_string(i),
                  part.meshes,at,ax,az,col,0.f,true);
        awning_base[g_tt.back().id]=first;
    }
}

// The package still bakes the standing boxes into navigation. Only this registry
// owns the live colliders, so a fallen panel cannot leave an invisible wall.
void garden_panels(game::Level& world) {
    const auto* plot = places::home().find("shoreside");
    if (!plot || !plot->has_at || std::getenv("VIBE_NO_SHORESIDE")) return;
    const auto side = res::read("pkg:shoreside/street.col");
    if (!side.ok) return;
    const auto prototype = game::load_mesh_groups(res::resolve("pkg:shoreside/panel.mesh").c_str());
    if (prototype.empty()) { log::warnf("[break] missing Shoreside timber panels"); return; }
    std::map<int,std::vector<game::LevelMesh>> kits;
    std::istringstream input{std::string(side.text())};
    int count = 0;
    for (std::string line; std::getline(input,line);) {
        glm::vec3 a,b;
        if (line.find(" timber_panel")==std::string::npos ||
            std::sscanf(line.c_str(),"box %f %f %f %f %f %f",&a.x,&a.y,&a.z,&b.x,&b.y,&b.z)!=6) continue;
        const bool east = b.x-a.x > b.z-a.z;
        const float span = east ? b.x-a.x : b.z-a.z;
        if (!(span>0 && span<=4 && b.y>a.y)) continue;
        const auto center = plot->at + glm::vec3((a.x+b.x)*.5f,a.y,(a.z+b.z)*.5f);
        const auto axis = east ? glm::vec3(1,0,0) : glm::vec3(0,0,1);
        // The prototype has fifteen pickets between two half posts.
        // Split at board seams, shorten the four rails to match, and
        // retain the original grain on every board. Reuse each size.
        constexpr float seam[] = {-1.2f,-.3815f,.3785f,1.2f};
        const float scale = span/2.4f;
        for (int section=0;section<3;++section) {
            const float lo=seam[section], hi=seam[section+1], mid=.5f*(lo+hi);
            const int key = 3*int(std::round(span*1000))+section;
            auto& kit=kits[key];
            if (kit.empty()) for (const auto& group : prototype) {
                const bool dark=group.name=="p.wood_d";
                const auto& src=group.mesh;
                auto& m=kit.emplace_back();
                m.tex_albedo=m.tex_normal=26;
                m.tint=m.fallback=dark ? glm::vec3(.50f,.38f,.27f) : glm::vec3(.92f,.82f,.66f);
                m.bmin=glm::vec3(1e9f); m.bmax=-m.bmin;
                for (size_t t=0;t+2<src.idx.size();t+=3) {
                    // The rail ends sit just inside the posts (make_shoreside.py).
                    bool rail=dark;
                    for (int j=0;j<3;++j) {
                        const float x=std::abs(src.verts[src.idx[t+j]].p.x);
                        rail=rail && x>1.1415f && x<1.145f;
                    }
                    const float x=src.verts[src.idx[t]].p.x;
                    if (!rail && (x<lo || x>=hi)) continue;
                    for (int j=0;j<3;++j) {
                        auto v=src.verts[src.idx[t+j]];
                        if (rail) v.p.x=std::clamp(v.p.x,lo,hi);
                        v.p.x=(v.p.x-mid)*scale;
                        m.bmin=glm::min(m.bmin,v.p); m.bmax=glm::max(m.bmax,v.p);
                        m.idx.push_back(uint32_t(m.verts.size()));
                        m.verts.push_back(v);
                    }
                }
            }
            const int col=int(world.aabbs.size());
            world.aabbs.push_back({plot->at+a+axis*((lo+1.2f)*scale),
                                   plot->at+b+axis*((hi-1.2f)*scale)});
            track_add(Source::TrackBoard,Kind::Pickets,"garden_"+std::to_string(key),kit,
                      center+axis*(mid*scale),axis,glm::vec3(-axis.z,0,axis.x),col,0,true);
        }
        const auto first=g_tt[g_tt.size()-3].id;
        garden_ends[first]=garden_ends[first+2]=first;
        ++count;
    }
    log::infof("[break] %d garden panels, %d breakable sections in %zu sizes",count,3*count,kits.size()/3);
}

// THE WHEELIE BINS (2026-12-25, the owner: "garbage bins are not possible to hit with car"). They were part of the houses' models, solid
// as a wall, and the ones along the collection rounds had no body at all. Now each stands loose, as the track's barrels do: a car, a
// blast or a shot sends it over, and it lies where it came to rest on every machine. The model is the collection lorry's own bin.
static const std::vector<game::LevelMesh>& bin_kit(bool blue) {
    static std::vector<game::LevelMesh> kit[2];
    if (kit[0].empty()) for (auto& g : game::load_mesh_groups(res::resolve("pkg:recycling/collection.mesh").c_str())) {
        const bool lid = g.name.rfind("lid.", 0) == 0;
        if (!lid && g.name.rfind("bin.", 0) != 0) continue;
        const std::string m = g.name.substr(4);
        glm::vec3 col(.024f, .028f, .031f);                                   // (the paints of collection_draw.inl)
        if (m == "plastic") col = { .036f, .105f, .088f };
        if (m == "paper") col = { .925f, .953f, .88f };
        if (m == "metal" || m == "iron") col = { .20f, .21f, .22f };
        g.mesh.tex_albedo = g.mesh.tex_normal = -1; g.mesh.relief = 0.f; g.mesh.clean = true;
        for (int b = 0; b < 2; ++b) {
            g.mesh.tint = g.mesh.fallback = lid && m == "lid" ? (b ? glm::vec3(.023f, .205f, .568f) : glm::vec3(.086f, .452f, .093f)) : col;
            kit[b].push_back(g.mesh);
        }
    }
    return kit[blue];
}
void loose_bins(game::Level& world) {
    const auto* pk = place_package::open("shoreside");
    const auto* plot = places::home().find("shoreside");
    if (!pk || !plot || !plot->has_at || bin_kit(false).empty() || std::getenv("VIBE_NO_SHORESIDE")) return;
    std::vector<std::vector<std::pair<glm::vec3, glm::vec3>>> stand(pk->designs.size());
    for (size_t d = 0; d < pk->designs.size(); ++d) {
        const auto side = res::read(pk->uri(pk->designs[d].col));
        std::istringstream input{ std::string(side.text()) };
        for (std::string line; std::getline(input, line);) {
            glm::vec3 a, b;
            if (line.find(" wheelie_bins") != std::string::npos && std::sscanf(line.c_str(), "box %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) == 6) stand[d].push_back({ a, b });
        }
    }
    int n = 0;
    for (const auto& pp : pk->plots) {
        const plots::Placement L{ pp.at, pp.turns, pp.mirror };
        for (const auto& [a, b] : stand[size_t(pp.design)]) for (int k = 0; k < 2; ++k) {
            // (side by side along the box, their fronts to the street, one a little askew)
            const glm::vec3 foot = plot->at + plots::to_site(L, { a.x + .30f + .64f * float(k), a.y, .5f * (a.z + b.z) });
            const glm::vec3 f = -plots::front(L);
            const float turn = std::atan2(f.z, f.x) + .10f * std::sin(float(n) * 2.4f);
            const glm::vec3 ax(std::cos(turn), 0.f, std::sin(turn)), az(-ax.z, 0.f, ax.x);
            const int col = int(world.aabbs.size());
            world.aabbs.push_back({ foot - glm::vec3(.30f, 0.f, .30f), foot + glm::vec3(.30f, 1.05f, .30f) });
            track_add(Source::TrackBale, Kind::WheelieBin, k ? "wheelie_blue" : "wheelie_green", bin_kit(k != 0), foot, ax, az, col, 0.f, true);
            ++n;
        }
    }
    log::infof("[break] %d wheelie bins stand loose by the houses", n);
}
// A LAMP POST THE LEVEL ITSELF BUILDS (the castle road's timber ones, the bridges'): its meshes as made, in the world.
void level_lamp(std::vector<game::LevelMesh> meshes, glm::vec3 foot, glm::vec3 light, int walk_col) {
    glm::vec3 az(light.x - foot.x, 0.0f, light.z - foot.z);
    az = glm::length(az) > 0.05f ? glm::normalize(az) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 ax(az.z, 0.0f, -az.x);
    for (game::LevelMesh& m : meshes) {
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
        for (game::LevelVertex& v : m.verts) {
            const glm::vec3 p = v.p - foot, n = v.n;
            v.p = { glm::dot(p, ax), p.y, glm::dot(p, az) }; v.n = { glm::dot(n, ax), n.y, glm::dot(n, az) };
            m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p);
        }
    }
    track_add(Source::TrackPost, Kind::LampPost, "level_lamp_" + std::to_string(g_tt.size()), meshes, foot, ax, az, walk_col, 0.0f, true);
    g_lamp_of[g_tt.back().id] = light;
}
uint32_t street_bin(glm::vec3 foot, float yaw, bool blue) {
    if (bin_kit(blue).empty()) return 0;
    const glm::vec3 ax(std::cos(yaw), 0.f, std::sin(yaw));
    track_add(Source::TrackBale, Kind::WheelieBin, blue ? "wheelie_blue" : "wheelie_green", bin_kit(blue), foot, ax, glm::vec3(-ax.z, 0.f, ax.x), -1, 0.f, true);
    g_tt.back().own_draw = true;                                              // (whole, the collection round draws it: its lid, its bag, the lorry's arm)
    return g_tt.back().id;
}
bool street_bin_stands(uint32_t id) { return !id || prop_break::session_read().standing_whole(id); }

// ---- the places' lamp posts (roadside_props.h pole_set)
struct PlacePole { Item it; std::map<int, std::vector<game::LevelMesh>> parts; };
static std::unordered_map<uint32_t, PlacePole> g_poles;
void pole_set(uint32_t id, glm::vec3 foot, glm::vec3 light, float half, float height) {
    PlacePole& P = g_poles[id];
    Item& it = P.it;
    it = {}; it.id = id; it.kind = Kind::LampPost; it.o = foot;
    const glm::vec2 arm(light.x - foot.x, light.z - foot.z);
    const float a = glm::length(arm);
    if (a > 0.3f) it.az = glm::vec3(arm.x / a, 0.0f, arm.y / a);      // (its own z along the arm, as a road lamp's)
    it.ax = glm::vec3(it.az.z, 0.0f, -it.az.x);
    it.posts = 1; it.post_r = std::clamp(half, 0.05f, 0.2f); it.post_y1 = height;
    it.head_c = { 0.0f, light.y - foot.y, a }; it.head_h = { 0.25f, 0.12f, 0.35f };
    it.com_h = 0.5f * height; it.len = height;
}
void pole_mesh(uint32_t id, int stream, glm::vec3 base, std::vector<game::LevelMesh> parts) {
    const auto f = g_poles.find(id);
    if (f == g_poles.end()) return;
    const Item& it = f->second.it;
    for (game::LevelMesh& m : parts) {
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f); m.show_m = 0.0f;
        for (game::LevelVertex& v : m.verts) {
            const glm::vec3 p = v.p + (base - it.o), n = v.n;
            v.p = { glm::dot(p, it.ax), p.y, glm::dot(p, it.az) }; v.n = { glm::dot(n, it.ax), n.y, glm::dot(n, it.az) };
            m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p);
        }
    }
    f->second.parts[stream] = std::move(parts);
}
static std::unordered_set<size_t> g_pole_cols;
bool pole_col_add(size_t i) { return g_pole_cols.insert(i).second; }
bool pole_col(size_t i) { return globe::current().home && g_pole_cols.count(i) != 0; }
static bool pole_piece(uint32_t id, std::vector<game::LevelMesh>& meshes, std::vector<PhysicsWorld::StaticBox>& boxes) {
    const auto f = g_poles.find(id);
    if (f == g_poles.end()) return false;
    const std::vector<game::LevelMesh>* best = nullptr; size_t most = 0;
    for (const auto& [s, v] : f->second.parts) { size_t n = 0; for (const auto& m : v) n += m.idx.size(); if (n > most) { most = n; best = &v; } }
    if (best) meshes = *best;
    const Item& it = f->second.it;
    boxes.push_back({ glm::vec3(0.0f, 0.5f * it.post_y1, 0.0f), glm::vec3(it.post_r, 0.5f * it.post_y1, it.post_r) });
    if (it.head_c.z > 0.4f) boxes.push_back({ glm::vec3(0.0f, it.head_c.y, 0.5f * it.head_c.z), glm::vec3(0.06f, 0.06f, 0.5f * it.head_c.z) });
    return true;
}

static const TrackThing* track_thing(uint32_t id) {
    for (const TrackThing& t : g_tt) if (t.id == id) return &t;
    return nullptr;
}

static Item track_item_of(const TrackThing& t) {
    Item it; it.id = t.id; it.kind = t.kind; it.o = t.base; it.ax = t.ax; it.az = t.az;
    const glm::vec3 lo = g_tkit_lo[size_t(t.kit)], hi = g_tkit_hi[size_t(t.kit)];
    if (prop_break::is_post(t.kind) || t.kind == Kind::LampPost) {
        // (a flag pole's pennant and a light pole's arm are not its post: those two by their kit's numbers)
        it.posts = 1; it.post_x[0] = t.kind == Kind::MarkerPost ? 0.5f * (lo.x + hi.x) : 0.0f;
        it.post_r = t.kind == Kind::FlagPole ? 0.03f : t.kind == Kind::LightPole || t.kind == Kind::LampPost ? 0.09f : std::max(0.03f, 0.5f * std::min(hi.x - lo.x, hi.z - lo.z));
        it.post_y0 = 0.0f; it.post_y1 = hi.y;
    } else {
        it.posts = 0;
        it.plate_c = 0.5f * (lo + hi); it.plate_h = glm::max(0.5f * (hi - lo), glm::vec3(0.02f));
        it.post_y0 = 0.0f; it.post_y1 = hi.y;
    }
    it.com_h = 0.5f * hi.y; it.len = std::max(hi.y, 0.04f);
    return it;
}

int track_walk_col(uint32_t id) { const TrackThing* t = track_thing(id); return t ? t->col : -1; }

template<class Visit>
static void track_near(glm::vec3 at, float reach, Visit visit) {
    for (const TrackCell& cell : g_tcells) {
        if (std::abs((cell.cx+.5f)*kTrackCell-at.x)>reach+.5f*kTrackCell ||
            std::abs((cell.cz+.5f)*kTrackCell-at.z)>reach+.5f*kTrackCell) continue;
        for (int i : cell.things) {
            const TrackThing& t = g_tt[size_t(i)];
            if (std::abs(t.base.x-at.x)<reach && std::abs(t.base.z-at.z)<reach) visit(t);
        }
    }
}

void track_items_near(glm::vec3 at, float reach, std::vector<Item>& out) {
    if (!globe::current().home) return;
    stops::nearby(at,reach,[&](const Item& it) { out.push_back(it); });
    track_near(at,reach,[&](const TrackThing& t) { out.push_back(track_item_of(t)); });
    for (const auto& [id, P] : g_poles) if (!P.parts.empty() && std::abs(P.it.o.x - at.x) < reach && std::abs(P.it.o.z - at.z) < reach) out.push_back(P.it);
}
bool track_item(uint32_t id, Item& out) {
    if (const auto* it=stops::find(id)) { out=*it; return globe::current().home; }
    if (const auto f = g_poles.find(id); f != g_poles.end() && !f->second.parts.empty()) { out = f->second.it; return globe::current().home; }
    const TrackThing* t = track_thing(id);
    if (!t || !globe::current().home) return false;
    out = track_item_of(*t);
    return true;
}
void track_piece(uint32_t id, bool whole, std::vector<game::LevelMesh>& meshes, std::vector<PhysicsWorld::StaticBox>& boxes) {
    if (stops::find(id)) {
        const auto& a = stops::kit[stop_damage::part(id)];
        meshes = a.meshes;
        boxes = a.boxes;
        return;
    }
    if (pole_piece(id, meshes, boxes)) {
        if (!whole) for (game::LevelMesh& m : meshes) { m.emissive = glm::vec3(0.0f); m.full_emissive = false; }      // (its lamp is out)
        return;
    }
    const TrackThing* t = track_thing(id);
    if (!t) return;
    for (const game::LevelMesh& m : g_tkit[size_t(t->kit)]) meshes.push_back(m);
    if (!whole && t->kind==Kind::AwningRoof) {
        glm::vec3 lo(1e9f),hi(-1e9f);
        for (auto& m:meshes) {
            prop_break::bend_mesh(m,track_awning::fold);
            lo=glm::min(lo,m.bmin); hi=glm::max(hi,m.bmax);
        }
        boxes.push_back({.5f*(lo+hi),.5f*(hi-lo)});
        return;
    }
    const Item it = track_item_of(*t);
    if (it.posts > 0) boxes.push_back({ glm::vec3(it.post_x[0], 0.5f * it.post_y1, 0.0f), glm::vec3(it.post_r, 0.5f * it.post_y1, it.post_r) });
    else boxes.push_back({ it.plate_c, it.plate_h });
}
int track_cell_of(uint32_t id) { const TrackThing* t = track_thing(id); return t ? t->cell : -1; }
int track_cells() { return int(g_tcells.size()); }
glm::vec3 track_cell_middle(int c) {
    const TrackCell& C = g_tcells[size_t(c)];
    return glm::vec3((float(C.cx) + 0.5f) * kTrackCell, C.things.empty() ? 0.0f : g_tt[size_t(C.things[0])].base.y, (float(C.cz) + 0.5f) * kTrackCell);
}
// the pieces of cell c that stand whole, in the world, a mesh a material of the kit (as race_track.cpp's put did)
void track_cell_meshes(int c, std::vector<game::LevelMesh>& out) {
    // (2026-12-06: one mesh a MATERIAL, not a mesh a kit piece's material - with the dressing a cell holds twenty pieces
    //  that share a dozen paints: a third of the draws)
    using MatKey = std::tuple<int, int, int, int, int, int, int>;
    std::map<MatKey, size_t> slot;
    for (int ti : g_tcells[size_t(c)].things) {
        const TrackThing& t = g_tt[size_t(ti)];
        if (t.own_draw || !prop_break::session_read().standing_whole(t.id)) continue;
        const std::vector<game::LevelMesh>& K = g_tkit[size_t(t.kit)];
        for (size_t mi = 0; mi < K.size(); ++mi) {
            const game::LevelMesh& src = K[mi];
            const MatKey key{ src.tex_albedo, src.tex_normal, int(src.tint.x * 1000.0f), int(src.tint.y * 1000.0f), int(src.tint.z * 1000.0f), int(src.emissive.x * 100.0f) + (src.full_emissive ? 100000 : 0) + (src.lit_by_day ? 200000 : 0), int(src.relief * 100.0f) };
            auto [it, made] = slot.try_emplace(key, out.size());
            if (made) {
                game::LevelMesh dst;
                dst.tex_albedo = src.tex_albedo; dst.tex_normal = src.tex_normal; dst.tint = src.tint; dst.fallback = src.fallback;
                dst.emissive = src.emissive; dst.full_emissive = src.full_emissive; dst.lit_by_day = src.lit_by_day; dst.relief = src.relief;
                out.push_back(std::move(dst));
            }
            game::LevelMesh& dst = out[it->second];
            const uint32_t o = uint32_t(dst.verts.size());
            for (const game::LevelVertex& v : src.verts) {
                game::LevelVertex w = v;
                w.p = t.base + t.ax * v.p.x + glm::vec3(0.0f, v.p.y, 0.0f) + t.az * v.p.z;
                w.n = t.ax * v.n.x + glm::vec3(0.0f, v.n.y, 0.0f) + t.az * v.n.z;
                dst.verts.push_back(w);
                dst.bmin = glm::min(dst.bmin, w.p); dst.bmax = glm::max(dst.bmax, w.p);
            }
            for (uint32_t i : src.idx) dst.idx.push_back(o + i);
        }
    }
}
void track_boxes(glm::vec3 at, float reach, std::vector<PhysicsWorld::OrientedBox>& out, bool shelters) {
    if (!globe::current().home) return;
    if (shelters) stops::nearby(at,reach,[&](const Item& it) {
        if (!prop_break::session().solid_for_cars(it.id)) return;
        out.push_back({it.o+it.plate_c,it.plate_h,std::atan2(it.az.x,it.az.z)});
    });
    for (const auto& [id, P] : g_poles) {
        const Item& it = P.it;
        if (P.parts.empty() || std::abs(it.o.x - at.x) > reach || std::abs(it.o.z - at.z) > reach || !prop_break::session().solid_for_cars(id)) continue;
        out.push_back({ it.o + glm::vec3(0.0f, 0.5f * it.post_y1, 0.0f), { kCarLampHalf, 0.5f * it.post_y1, kCarLampHalf }, 0.0f, ObstacleMaterial::Steel });
    }
    track_near(at,reach,[&](const TrackThing& t) {
        if (t.kind==Kind::MarkerPost || t.kind==Kind::FlagPole || !prop_break::session().solid_for_cars(t.id)) return;
        const Item it = track_item_of(t);
        if (it.posts > 0) {
            out.push_back({t.base + glm::vec3(0, .5f*it.post_y1, 0), {kCarLampHalf, .5f*it.post_y1, kCarLampHalf}, 0.f});
            return;
        }
        const glm::vec3 c = t.base + t.ax * it.plate_c.x + glm::vec3(0.0f, it.plate_c.y, 0.0f) + t.az * it.plate_c.z;
        out.push_back({ c, it.plate_h, std::atan2(t.az.x, t.az.z) });
    });
}

}  // namespace roadside

// ---------------------------------------------------------------- THE ENGINE'S SIDE

namespace {
// The kinds that swing when shot (a plate on a post): the others are only holed or weakened.
bool swings(Kind k) { return k == Kind::SignPlate || k == Kind::SignBoard || k == Kind::CornerBoard; }
float impact_depth(const roadside::Item& it,glm::vec3 n) {
    if (it.posts) return 2.f*it.post_r;
    return 2.f*(it.plate_h.x*std::abs(glm::dot(it.ax,n))+it.plate_h.z*std::abs(glm::dot(it.az,n)));
}
}  // namespace

// (the piece's parts made again from its meshes: on its first frame, after a hole, after it fell)
static prop_break::Fold frame_fold(const roadside::Item& it,const prop_break::Fracture& damage) {
    return prop_break::frame_fold(it.kind,damage,it.plate_c,it.plate_h,it.post_y0);
}

void VulkanEngine::RoadBreakState::piece_mesh(Piece& P, std::vector<game::LevelMesh>& lms,std::vector<game::LevelMesh>& right) {
    const prop_break::State* st = prop_break::session().find(P.id);
    std::vector<PhysicsWorld::StaticBox> boxes;
    roadside::piece(P.id, !P.fallen, lms, boxes);
    if (prop_break::source_of(P.id)!=prop_break::Source::Shelter) hole_meshes(P.it, st, lms);
    const auto& damage=P.remains.damage;
    if (damage.cut>0) {
        boxes={prop_break::timber_box(P.it.plate_c,P.it.plate_h,damage.cut,false)};
        const float cut=P.it.plate_c.x+(2.f*damage.cut-1.f)*P.it.plate_h.x;
        P.right_lo=glm::vec3(1e9f); P.right_hi=-P.right_lo;
        for (auto& m:lms) {
            auto other=prop_break::broken_half(m,cut,true);
            if (!other.idx.empty()) {
                P.right_lo=glm::min(P.right_lo,other.bmin); P.right_hi=glm::max(P.right_hi,other.bmax);
                right.push_back(std::move(other));
            }
            m=prop_break::broken_half(m,cut,false);
        }
    } else if (const auto fold=frame_fold(P.it,damage)) {
        for (auto& m:lms) fold.mesh(m);
        fold.boxes(boxes);
    } else if (damage.dent>0.f) {
        const auto bend=[&](glm::vec3 p) {
            return prop_break::crush_prop(p,P.it.kind,damage,P.it.plate_c,P.it.plate_h);
        };
        for (auto& m:lms) prop_break::bend_mesh(m,bend);
    }
    if (!boxes.empty()) P.boxes = std::move(boxes);
    P.lo = glm::vec3(1e9f); P.hi = glm::vec3(-1e9f);
    for (const game::LevelMesh& m : lms) for (const auto& v : m.verts) { P.lo = glm::min(P.lo, v.p); P.hi = glm::max(P.hi, v.p); }
    P.rev = st ? st->rev : 0u;
}

void RoadFurnitureSys::rbreak_destroy() {
    RoadBreakState::tyres_destroy(eng);          // (the race track's tyre walls: tyre_walls.cpp)
    if (g_tseat_job.valid()) g_tseat_job.wait();   // (its result is let go)
    g_tseat_job = {};
    if (!eng.rbreak_) return;
    for (auto& P : eng.rbreak_->pieces) {
        if (eng.physics_ && P.body) eng.physics_->remove_body(P.body);
        if (eng.physics_ && P.right_body) eng.physics_->remove_body(P.right_body);
        eng.rbreak_->release_ground(P,eng.physics_.get());
        eng.sys<PackagesSys>().destroy_mesh_parts(P.parts);
    }
    for (auto& r : eng.rbreak_->retired) eng.sys<PackagesSys>().destroy_mesh_parts(r.second);
    delete eng.rbreak_;
    eng.rbreak_ = nullptr;
}

void RoadFurnitureSys::rbreak_parts(std::vector<const CastleMeshGpu*>& out) const {
    RoadBreakState::tyres_parts(out);              // (the race track's tyre walls: tyre_walls.cpp)
    if (!eng.rbreak_ || !globe::current().home) return;
    for (const auto& P : eng.rbreak_->pieces) for (const CastleMeshGpu& g : P.parts) out.push_back(&g);
}

// THE PIECE of thing `id` (made now if there is none); null when it is not a thing of this world
VulkanEngine::RoadBreakState::Piece* VulkanEngine::RoadBreakState::piece_of(RoadBreakState& R, uint32_t id, bool make) {
    for (auto& P : R.pieces) if (P.id == id) return &P;
    if (!make) return nullptr;
    roadside::Item it;
    if (!roadside::item(id, it) || it.kind==Kind::StopGlass) return nullptr;
    if (R.pieces.size() >= kMaxPieces) return nullptr;
    Piece P;
    P.id = id; P.it = it;
    P.xf = P.xf_prev = frame_of(it);
    const prop_break::State* st = prop_break::session().find(id);
    P.fallen = st && st->phase == Phase::Fallen;
    if (P.fallen) if (auto old=R.remains.find(id); old!=R.remains.end()) {
        P.remains=old->second;
        P.right_prev=P.remains.right;
    }
    if (P.fallen && st->rest_known) P.xf = P.xf_prev = glm::translate(glm::mat4(1.0f), st->rest_p) * glm::mat4_cast(st->rest_q);
    else if (P.fallen) {
        // FALLEN, NOT SEEN COME TO REST (another machine's word while it was far, the piece cap, no body made): it lies at
        // its foot, face down across its own z - it was drawn upright on its stump (whole to the eye, yet out of the cars'
        // obstacles: driven through). Kept so, for the session. (2026-12-05 review)
        P.xf = P.xf_prev = lying_at_foot(it);
        prop_break::session().rest(id, glm::vec3(P.xf[3]), glm::normalize(glm::quat_cast(glm::mat3(P.xf))));
    }
    R.pieces.push_back(std::move(P));
    return &R.pieces.back();
}

// A track piece's walkers' box is taken out of the level when it falls (as glass.cpp does with a burst sheet's) - and
// out of the physics' static world, which world.cpp filled from the level's boxes at load: left there, a fallen
// bale's or corner board's box still met the car's body as a wall where nothing stood (2026-12-05; tyre_walls.cpp
// does the same for its stacks).
template <class Boxes> static void walk_box_off(Boxes& aabbs, uint32_t id, PhysicsWorld* phys, std::vector<glm::vec3>& lights) {
    if (const auto f = g_lamp_of.find(id); f != g_lamp_of.end())      // (its lantern goes out: as craters.cpp puts one out)
        for (glm::vec3& l : lights) if (glm::distance(l, f->second) < 0.05f) l.y = -9000.0f;
    const int c = roadside::is_track(id) ? roadside::track_walk_col(id) : -1;
    if (c >= 0 && size_t(c) < aabbs.size() && aabbs[size_t(c)].min.y > -1000.0f) {
        if (phys) phys->remove_static_box(0.5f * (aabbs[size_t(c)].min + aabbs[size_t(c)].max), 0.5f * (aabbs[size_t(c)].max - aabbs[size_t(c)].min));
        aabbs[size_t(c)].min = aabbs[size_t(c)].max = glm::vec3(0.0f, -9000.0f, 0.0f);
    }
}

// Toughened glass crumbles outwards from the contact. Use the existing
// bouncing, glinting glass renderer and its shared fragment budget.
void VulkanEngine::RoadBreakState::shatter(VulkanEngine& E, const roadside::Item& pane, glm::vec3 impulse, glm::vec3 impact) {
    const glm::vec3 center=pane.o+pane.plate_c, up(0,1,0);
    if (!E.glass_) return;
    E.glass_sound(1,center);
    auto& shards=E.glass_->shards;
    uint32_t seed=pane.id*747796405u;
    auto rnd=[&]() { seed=1664525u*seed+1013904223u; return float(seed>>8)*(1.f/16777216.f); };
    if (glm::distance(impact,center)>3.f) impact=center;
    const auto push=impulse*(std::min(5.f,glm::length(impulse))/(.001f+glm::length(impulse)));
    const int nx=int(26.f*pane.plate_h.x);
    constexpr int ny=25;
    for (int j=0;j<ny;++j) for (int i=0;i<nx;++i) {
        GlassState::Shard sh;
        const float u=((i+rnd())*2/nx-1)*pane.plate_h.x;
        const float v=((j+rnd())*2/ny-1)*pane.plate_h.y;
        sh.pos=center+pane.ax*u+up*v;
        sh.ex=pane.ax; sh.ey=up; sh.pane_o=center; sh.pane_n=pane.az;
        const auto d=sh.pos-impact;
        const float r=glm::length(d);
        sh.vel=push*(.4f/(.28f+r)) + d*(1.2f/(.4f+r)) + pane.az*(rnd()*2.2f-1.1f) + up*(rnd()-.55f);
        sh.wait=.036f*r+.025f*rnd();
        const float angle=rnd()*6.283f;
        const auto x=glm::vec2(std::cos(angle),std::sin(angle))*(.008f+.018f*rnd());
        const auto y=glm::vec2(-x.y,x.x)*(.65f+.55f*rnd());
        sh.c[0]=-x-y; sh.c[1]=x-y; sh.c[2]=x+y;
        sh.quad=true; sh.axis=glm::normalize(pane.ax*(rnd()-.5f)+up*(rnd()-.5f)+pane.az*.15f);
        sh.spin=32.f*rnd()-16.f; sh.lie=angle; sh.life=10.f+12.f*rnd();
        sh.floor_y[0]=sh.floor_y[1]=pane.o.y-.2f;
        shards.push_back(sh);
    }
    if (shards.size()>GlassState::kMaxShards)
        shards.erase(shards.begin(),shards.end()-GlassState::kMaxShards);
    if (log_on()) log::infof("[break] shelter glass %u burst into %d fragments",pane.id,nx*ny);
}

// IT FALLS: the session is told (once), the piece becomes a body of the physics leaving with `v` and `spin`, its
// stump stays in its chunk, a lamp goes dark; the others are told when `tell`.
void VulkanEngine::RoadBreakState::fall(VulkanEngine& E, uint32_t id, glm::vec3 v, glm::vec3 spin, uint8_t why, bool tell, const char* what, glm::vec3 impact, bool cascade, float received_cut) {
    RoadBreakState& R = *E.rbreak_;
    PhysicsWorld* phys = E.physics_.get();
    net::Session* net = E.net_;
    if (prop_break::session().phase(id)==Phase::Fallen) return;
    // Capture the standing transform before publishing the fall. Otherwise
    // an impact without a prepared piece starts in the distant rest pose.
    Piece* P = piece_of(R, id, true);
    if (!prop_break::session().fall(id)) return;
    walk_box_off(E.world_.aabbs, id, phys, E.lamp_lights_);
    if (roadside::is_track(id)) for (JeepState* c : E.jeep_all_) if (c) c->obst_sig = ~size_t(0);      // (the cars' obstacles gathered again: that box is gone)
    if (P && why==1 && P->it.kind==Kind::StopPost) {
        if (tell) stop_damage::tip_post(stop_damage::part(id),P->it.ax,P->it.az,v,spin);
        P->xf=roadside::stops::released_post(P->xf,spin);
    }
    if (P && P->it.kind==Kind::Pickets) {
        P->xf[3].y+=.10f; // lift the buried end of a freed post
        if (glm::distance(P->it.o,impact)<3.f) {
            const float arm=glm::clamp(glm::dot(impact-P->it.o,P->it.ax),-P->it.plate_h.x,P->it.plate_h.x);
            spin.y-=glm::clamp(arm*glm::dot(v,P->it.az)*1.8f,-9.f,9.f);
        }
    }
    if (P && (P->it.plate_h.x>0.f || prop_break::folding_post(P->it.kind))) {
        const auto& it=P->it;
        const glm::vec2 speed(glm::dot(v,it.ax),glm::dot(v,it.az));
        const float offset=glm::distance(it.o,impact)<4.f ? glm::dot(impact-it.o,it.ax)-it.plate_c.x:0.f;
        P->remains.damage=prop_break::fracture(it.kind,it.plate_h,speed,offset);
        if (P->remains.damage.cut && received_cut>0.f) P->remains.damage.cut=received_cut;
    }
    const int ch = roadside::road_chunk_of(id);
    if (ch >= 0) R.remake.push_back(ch);
    if (tell && net && net->role() != net::Role::Off && net->role() != net::Role::Solo) {
        prop_break::Told t; t.id = id; t.v = v; t.spin = spin; t.why = why;
        if (P) t.cut=P->remains.damage.cut;
        net::Event e{}; e.kind = net::Event::PropBreak; e.from = net->id();
        prop_break::pack(t, e.to, e.a, e.b, e.v);
        net->send_event(e);
    }
    if (log_on()) log::infof("[break] %s %u fell (%s): leaves at %.1f m/s, spin %.1f rad/s", P ? prop_break::spec(P->it.kind).name : "thing", id, what, double(glm::length(v)), double(glm::length(spin)));
    // WHAT LAY ON IT comes down with it (2026-12-06: a straw bale wall's upper rows, a crate on a stack of pallets): each
    // machine works this out for itself from the one fall it was told
    if (const auto* hit=roadside::stops::find(id)) {
        ++E.hw_gen_;
        if (hit->kind==Kind::StopGlass) {
            shatter(E,*hit,v,impact);
            return;
        }
        if (tell && cascade && (hit->kind==Kind::StopPost || hit->kind==Kind::StopRoof)) {
            namespace sd = stop_damage;
            const auto stop = sd::index(id);
            uint32_t lost = 0;
            for (unsigned i=1;i<sd::Count;++i)
                if (!roadside::stops::standing(sd::id(stop,sd::Part(i)))) lost |= 1u<<i;
            const auto released = sd::released(lost);
            for (unsigned i=1;i<sd::Count;++i) {
                if (!(released & (1u<<i))) continue;
                const auto part = sd::Part(i);
                const auto key = sd::id(stop,part);
                const auto* other = roadside::stops::find(key);
                if (!other) continue;
                // The unsupported edge drops first. The heavy roof takes
                // very little of the sideways velocity of the struck post.
                const auto lever = other->o-hit->o;
                const auto tip = glm::cross(glm::vec3(0,1,0),lever);
                const auto kick = glm::clamp(v,glm::vec3(-12),glm::vec3(12));
                const bool roof = part==sd::Roof;
                fall(E,key,kick*(roof?.07f:.22f)+glm::vec3(0,-.35f,0),
                     roof ? -.48f*tip : .24f*spin+.15f*tip,why,true,"lost its support",hit->o,false);
            }
            P = piece_of(R,id,false);
        }
    } else if (auto tent=awning_base.find(id);tent!=awning_base.end()) {
        // Each lost part gets its own normal fall event. Do not cascade
        // again on receiving those events or while releasing the braces.
        if (tell && cascade) {
            const auto first=tent->second;
            int lost=0;
            for (int i=0;i<track_awning::roof;++i)
                lost+=prop_break::session().phase(first+i)==Phase::Fallen;
            if (id==first+track_awning::roof || track_awning::collapses(lost,glm::length(v))) {
                const auto* canopy=roadside::track_thing(first+track_awning::roof);
                const auto* struck=roadside::track_thing(id);
                const glm::vec3 lever=struck->base-canopy->base;
                const auto tip=glm::cross(lever,glm::vec3(0,-1,0));
                const glm::vec3 kick=glm::clamp(v,glm::vec3(-30),glm::vec3(30));
                for (int i=0;i<=track_awning::roof;++i) {
                    if (first+i==id) continue;
                    const bool roof=i==track_awning::roof;
                    const auto arm=roadside::track_thing(first+i)->base-canopy->base;
                    fall(E,first+i,kick*(roof?.18f:.10f)+glm::vec3(0,-.55f,0),
                         roof ? .38f*tip:glm::cross(glm::vec3(0,1,0),arm)*.95f,
                         why,true,"awning braces folded",struck->base,false);
                }
                P=piece_of(R,id,false);
            }
        }
    } else if (P && P->it.kind==Kind::Pickets) {
        // The middle rails can cantilever from one post, but cannot
        // remain suspended when both ends have been knocked out.
        if (auto end=garden_ends.find(id); end!=garden_ends.end() && tell) {
            const auto first=end->second;
            if (prop_break::session().phase(first)==Phase::Fallen &&
                prop_break::session().phase(first+2)==Phase::Fallen) {
                fall(E,first+1,v*.16f+glm::vec3(0,-.2f,0),spin*.24f,why,true,"both fence posts lost");
                P=piece_of(R,id,false);
            }
        }
    } else if (roadside::is_track(id)) {
        std::vector<uint32_t> above;
        for (const TrackThing& t : g_tt) if (t.id == id) {
            for (const TrackThing& u : g_tt)
                if (u.lift > t.lift + 0.05f && u.lift < t.lift + 0.8f && std::abs(u.base.x - t.base.x) < 0.75f && std::abs(u.base.z - t.base.z) < 0.75f && prop_break::session().phase(u.id) != Phase::Fallen) above.push_back(u.id);
            break;
        }
        for (uint32_t a : above) fall(E, a, v * 0.6f + glm::vec3(0.0f, 0.3f, 0.0f), spin * 0.5f, why, false, "what it lay on fell");
        if (!above.empty()) P = piece_of(R, id, false);      // (the list of pieces grew: its place in it may have moved)
    }
    if (!P || !phys) return;
    P->fallen = true;
    P->knock_t[0]=P->knock_t[1]=.20f;
    P->rev = ~0u;           // (its mesh: from the break up)
    if (P->it.plate_h.x>0.f || prop_break::folding_post(P->it.kind)) {
        const auto& it=P->it;
        const auto& f=P->remains.damage;
        if (f.cut>0.f) {
            P->remains.right=P->right_prev=P->xf;
            const auto seam=it.plate_c+glm::vec3((2.f*f.cut-1.f)*it.plate_h.x,0,0);
            uint32_t seed=id;
            auto rnd=[&](){seed=1664525u*seed+1013904223u;return float(seed>>8)/16777216.f;};
            // Thin splinters use the same bounded fragment pool as trees.
            for (int i=0;i<10 && E.jet_debris_.size()<400;++i) {
                JetDebris chip;
                chip.pos=chip.prev_pos=glm::vec3(P->xf*glm::vec4(seam,1.f));
                chip.pos.y+=it.plate_h.y*(2.f*rnd()-1.f);
                chip.vel=v*(.12f+.45f*rnd())+it.ax*(8.f*rnd()-4.f)+glm::vec3(0,1.f+3.f*rnd(),0);
                chip.dims={.12f+.30f*rnd(),.015f+.03f*rnd(),.025f};
                chip.color=glm::vec3(.52f,.30f,.13f)*(.6f+.5f*rnd());
                chip.rot=chip.prev_rot=glm::mat3(P->xf);
                chip.spin_axis=glm::normalize(glm::vec3(rnd()-.5f,.2f,rnd()-.5f));
                chip.spin_rate=7.f+8.f*rnd(); chip.vt=12.f; chip.id=seed;
                E.jet_debris_.push_back(std::move(chip));
            }
        }
        if (log_on() && (f.cut>0 || f.dent>0))
            log::infof("[break] %s %u: split %.2f, dent %.2f",prop_break::spec(it.kind).name,id,double(f.cut),double(f.dent));
    }
    launch(E,*P,v,spin,true);
}

// The piece becomes a body of the physics where it is drawn now (a sign that swung: as it leans; one that lay at rest:
// where it lay - a car knocked it on, 2026-12-06), leaving with `v` and `spin`; the ground under it where the physics
// has none.
void VulkanEngine::RoadBreakState::launch(VulkanEngine& E, Piece& Pc, glm::vec3 v, glm::vec3 spin,bool first,bool rightSide) {
    Piece* P = &Pc;
    PhysicsWorld* phys = E.physics_.get();
    if (!phys) return;
    auto ground = [&E](float x, float z) { return E.sample_terrain_height(x, z); };
    P->t = 0.0f;
    auto& active=rightSide ? P->right_body:P->body;
    if (active) { phys->remove_body(active); active = 0; }
    if (!P->body && !P->right_body) E.rbreak_->release_ground(*P,phys);
    const auto& xf=rightSide ? P->remains.right:P->xf;
    const glm::vec3 pos(xf[3]);
    const glm::quat q = glm::normalize(glm::quat_cast(glm::mat3(xf)));
    const float mass=prop_break::spec(P->it.kind).mass;
    const float share=P->remains.damage.cut;
    if (share>0.f) {
        const auto h=P->it.plate_h;
        const auto c=P->it.plate_c;
        const auto left=prop_break::timber_box(c,h,share,false);
        const auto right=prop_break::timber_box(c,h,share,true);
        const auto ax=glm::vec3(P->xf[0]);
        const auto separate=ax*3.2f+glm::vec3(0,1.35f,0);
        if (first) {
            P->right_body=phys->add_debris_compound(&right,1,pos+.025f*ax,q,mass*(1.f-share),
                v+separate*share,spin+glm::vec3(0,3.8f,1.5f));
            v-=separate*(1.f-share);
            spin-=glm::vec3(0,3.8f,1.5f);
        }
        active=phys->add_debris_compound(rightSide ? &right:&left,1,pos,q,mass*(rightSide ? 1.f-share:share),v,spin);
        if (log_on() && first) log::infof("[break] timber %u bodies %u and %u",P->id,P->body,P->right_body);
    } else {
        std::vector<game::LevelMesh> lms;
        std::vector<PhysicsWorld::StaticBox> boxes;
        roadside::piece(P->id, false, lms, boxes);
        if (boxes.empty()) return;
        frame_fold(P->it,P->remains.damage).boxes(boxes);
        P->body=phys->add_debris_compound(boxes.data(),boxes.size(),pos,q,mass,v,spin,
                                          prop_break::source_of(P->id)==Source::Shelter);
    }
    // the ground where the physics has none (beyond the home tile): a patch as drawn, 31 m across, where it will go
    if ((P->body || P->right_body) && !P->ground && (std::abs(pos.x) > 1000.0f || std::abs(pos.z) > 1000.0f)) {
        constexpr int n = 32; constexpr float cell = 1.0f;
        const glm::vec2 mid = glm::vec2(pos.x, pos.z) + glm::vec2(v.x, v.z) * 0.5f;
        // A collapsing shelter should sample the ground once. Share
        // only if both the launch point and likely landing fit.
        const glm::vec2 origin(pos.x,pos.z);
        for (const auto& other:E.rbreak_->pieces) {
            if (!other.ground || glm::distance(other.ground_center,origin)>12.f ||
                glm::distance(other.ground_center,mid*2.f-origin)>12.f) continue;
            P->ground=other.ground;
            P->ground_center=other.ground_center;
            return;
        }
        P->ground_center=mid;
        const glm::vec2 org = mid - glm::vec2(0.5f * cell * float(n - 1));
        std::vector<float> h(size_t(n * n));
        for (int iz = 0; iz < n; ++iz) for (int ix = 0; ix < n; ++ix) h[size_t(iz * n + ix)] = ground(org.x + float(ix) * cell, org.y + float(iz) * cell);
        P->ground = phys->add_ground_patch(h.data(), n, org, cell);
    }
}

// THE TRACK'S THINGS ON THE GROUND AS DRAWN (2026-12-06; as the tyre walls' feet, tyre_walls.cpp). race_track.cpp put
// each on its own idea of the ground at load (the shelf + the track's carving) - not quite what is drawn once the
// region tiles are in (banks, berms, ramps). Each thing's foot is put on the lowest drawn ground under its footprint
// (sample_terrain_height: what the eye sees), once and again whenever the region tiles change - worked out on a
// worker; a thing that moved has its walkers' box moved with it and its cell's mesh made again.
void VulkanEngine::RoadBreakState::track_seat(VulkanEngine& E) {
    if (g_tt.empty() || !E.rbreak_) return;
    if (const void* reg = region::active().get(); (!g_tseated || reg != g_tseat_regions) && !g_tseat_job.valid()) {
        g_tseated = true; g_tseat_regions = reg;
        struct Ask { glm::vec2 q[6]{}; bool fixed = false; };
        std::vector<Ask> ask(g_tt.size());
        for (size_t i = 0; i < g_tt.size(); ++i) {
            const TrackThing& t = g_tt[i];
            if (t.fixed_base) { ask[i].fixed = true; continue; }
            const glm::vec3 lo = g_tkit_lo[size_t(t.kit)], hi = g_tkit_hi[size_t(t.kit)];
            int k = 0;
            for (float gx : { lo.x, 0.5f * (lo.x + hi.x), hi.x }) for (float gz : { lo.z, hi.z }) ask[i].q[k++] = glm::vec2(t.base.x + t.ax.x * gx + t.az.x * gz, t.base.z + t.ax.z * gx + t.az.z * gz);
        }
        g_tseat_job = std::async(std::launch::async, [&E, ask = std::move(ask)]() {
            jobs::Background bg;
            TrackSeat r; r.y.resize(ask.size());
            for (size_t i = 0; i < ask.size(); ++i) { if (ask[i].fixed) continue; float y = 1e9f; for (const glm::vec2& q : ask[i].q) y = std::min(y, E.sample_terrain_height(q.x, q.y)); r.y[i] = y; }
            return r;
        });
    }
    if (!g_tseat_job.valid() || g_tseat_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    CPU_SCOPE("+track-seat");
    const TrackSeat r = g_tseat_job.get();
    if (r.y.size() != g_tt.size()) return;
    PhysicsWorld* phys = E.physics_.get();
    std::vector<PhysicsWorld::StaticBox> add;
    int moved = 0; float worst = 0.0f;
    for (size_t i = 0; i < g_tt.size(); ++i) {
        TrackThing& t = g_tt[i];
        if (t.fixed_base) continue;
        const float y = r.y[i] - 0.05f + t.lift, dy = y - t.base.y;
        if (std::abs(dy) < 0.01f) continue;
        t.base.y = y;
        ++moved; worst = std::max(worst, std::abs(dy));
        if (t.col >= 0 && size_t(t.col) < E.world_.aabbs.size() && E.world_.aabbs[size_t(t.col)].min.y > -1000.0f) {
            auto& b = E.world_.aabbs[size_t(t.col)];
            const bool had = phys && phys->remove_static_box(0.5f * (b.min + b.max), 0.5f * (b.max - b.min));
            b.min.y += dy; b.max.y += dy;
            if (had) add.push_back({ 0.5f * (b.min + b.max), 0.5f * (b.max - b.min) });
        }
        if (prop_break::session().standing_whole(t.id)) { const int ch = roadside::road_chunk_of(t.id); if (ch >= 0 && std::find(E.rbreak_->remake_slow.begin(), E.rbreak_->remake_slow.end(), ch) == E.rbreak_->remake_slow.end()) E.rbreak_->remake_slow.push_back(ch); }
    }
    if (phys && !add.empty()) phys->add_static_boxes(add.data(), add.size());
    if (moved) for (JeepState* c : E.jeep_all_) if (c) c->obst_sig = ~size_t(0);
    if (log_on() || moved) log::infof("[break] the race track's things put on the ground as drawn: %d of %zu moved, by up to %.2f m", moved, g_tt.size(), double(worst));
}

void RoadFurnitureSys::rbreak_tick(float dt) {
    if (off()) return;
    if (!eng.rbreak_) eng.rbreak_ = new RoadBreakState();
    RoadBreakState& R = *eng.rbreak_;
    R.wall.tick(dt,eng.jeep_);
    RoadBreakState::tyres_tick(eng, dt);         // (the race track's tyre walls: tyre_walls.cpp)
    if (globe::current().home) RoadBreakState::track_seat(eng);
    dt = std::clamp(dt, 0.0f, 0.1f);
    for (auto it = R.retired.begin(); it != R.retired.end();) {
        if (--it->first > 0) { ++it; continue; }
        eng.sys<PackagesSys>().destroy_mesh_parts(it->second);
        it = R.retired.erase(it);
    }
    const bool home = globe::current().home;
    auto ground = [this](float x, float z) { return eng.sample_terrain_height(x, z); };
    if (!home) {
        // (another chart: no piece is drawn - each is a body or a memory; bodies stop where they are)
        for (auto& P : R.pieces) {
            if (eng.physics_ && P.body) {      // (a moving one stops where it is - remembered there, as the far free below does)
                prop_break::session().rest(P.id, glm::vec3(P.xf[3]), glm::normalize(glm::quat_cast(glm::mat3(P.xf))));
                eng.physics_->remove_body(P.body); P.body = 0;
            }
            R.retire_split(P,eng.physics_.get());
            R.release_ground(P,eng.physics_.get());
            if (!P.parts.empty()) { R.retired.emplace_back(12, std::move(P.parts)); P.parts.clear(); }
        }
        R.pieces.clear();
        return;
    }
    const glm::vec3 eye = eng.player_.eye_position();
    bool changed = false;

    // VIBE_TEST_KNOCK=<frame>[,<km/h>]: a still test (the camera stays where the cfg puts it): the nearest lamp and the
    // nearest sign within 60 m of the eye are knocked over as by a 1450 kg car at that speed (60 by default) coming
    // from the road - the same blow, speed and spin as a car's, without a car
    vibe::fn_part([&] {
    if (static const char* tk = std::getenv("VIBE_TEST_KNOCK"); tk) {      // VIBE_TEST_KNOCK=<frame>[,<km/h>]: the nearest lamp and sign knocked over as by a car (a still test)
        static bool done = false;
        if (!done && int(eng.frame_number_) >= std::atoi(tk)) {
            done = true;
            const char* c = std::strchr(tk, ',');
            const float kmh = c ? float(std::atof(c + 1)) : 60.0f, M = 1450.0f;
            R.scratch.clear();
            roadside::items_near(eye, 60.0f, R.scratch);
            const roadside::Item* pick[2] = { nullptr, nullptr }; float pd[2] = { 1e9f, 1e9f };
            for (const roadside::Item& it : R.scratch) {
                if (prop_break::session().phase(it.id) == Phase::Fallen) continue;
                const int w = it.kind == Kind::LampPost ? 0 : (it.kind == Kind::SignPlate || it.kind == Kind::SignBoard) ? 1 : -1;
                if (w < 0) continue;
                const float d = glm::distance(glm::vec2(it.o.x, it.o.z), glm::vec2(eye.x, eye.z));
                if (d < pd[w]) { pd[w] = d; pick[w] = &it; }
            }
            for (const roadside::Item* p : pick) {
                if (!p) continue;
                const roadside::Item& it = *p;
                const glm::vec3 nb = -it.az;
                const prop_break::Strike s = prop_break::car_strike(it.kind, M, kmh / 3.6f);
                const glm::vec3 v = nb * s.piece_v + glm::vec3(0.0f, 0.4f + 0.05f * s.piece_v, 0.0f);
                const glm::vec3 spin = glm::cross(nb, glm::vec3(0.0f, 1.0f, 0.0f)) * prop_break::strike_spin(it.kind, s.piece_v, it.com_h, 0.6f, it.len,impact_depth(it,nb));
                log::infof("[break] test: %s %u knocked as by a %.0f kg car at %.0f km/h: %s, the car would keep %.0f km/h, the piece leaves at %.1f m/s",
                           prop_break::spec(it.kind).name, it.id, double(M), double(kmh), s.breaks ? "it snaps" : "it holds", double(s.car_v * 3.6f), double(s.piece_v));
                if (s.breaks) { ++R.n_car; RoadBreakState::fall(eng, it.id, v, spin, 0, false, "knocked (test)"); changed = true; }
            }
            if (!pick[0] && !pick[1]) log::infof("[break] test: no lamp or sign within 60 m of the eye");
        }
    }
    });

    // ---- A CAR this machine simulates, against what stands
    R.keep_clear.clear();          // (what stays out of the car's way after this frame: below)
    vibe::fn_part([&] {
    if (eng.jeep_ && eng.jeep_->posed && eng.jeep_->spawned && eng.physics_ && eng.physics_->vehicle_exists() && (eng.jeep_->driving || eng.jeep_->net_mine)) {
        JeepState& J = *eng.jeep_;
        // VIBE_TEST_BREAK=<frame>[,<km/h>[,<kind>]]: the car put 14 m before the nearest breakable thing ahead of the eye (or of that kind, within 2.5 km) and driven into it
        // (several drives: ";<km/h>,<kind>" more, each after the last; a kind ending in "!" puts a 60 ms stall in the frame
        //  before the car reaches it. Each ends with a "[break] test result" line - the speed before the blow, just after it,
        //  0.3 s after it and the lowest between, beside what prop_break::car_strike says - and the car stopped where it began.
        //  "<kind>@<degrees><c|w|s|x>": a glancing drive along the road, below.)
        vibe::fn_part([&] {
        if (static const char* tb = std::getenv("VIBE_TEST_BREAK"); tb) {
            static int stage = 0; static uint32_t target = 0; static glm::vec3 run_from(0.0f), run_dir(0.0f); static float kmh = 60.0f; static std::string want;
            static const char* next = tb; static int start = std::atoi(tb); static Kind tkind = Kind::SignPlate; static float v_last = 0.0f, v_before = -1.0f, v_low = 0.0f, after_t = -1.0f, run_t = 0.0f, t_coast = -1.0f, v_coast = 0.0f, v_soon = -1.0f;
            static bool stall = false, stalled = false; static glm::vec3 target_at(0.0f);
            static int clip = 0; static float clip_deg = 0.0f, clip_run = 14.0f, clip_cl = 0.0f, v_held = -1.0f, t_held = 0.0f, a_coast = 0.0f; static glm::vec3 clip_head(0.0f); static float after_t_soon = 0.05f;
            static bool rail = false; static glm::vec3 rail_p(0.0f), rail_n(0.0f), rail_ax(0.0f);      // ("rail@<degrees>": the guard rail, below)
            if (stage == 0 && int(eng.frame_number_) >= start) {
                const char* c = std::strchr(next, ','), * semi = std::strchr(next, ';');
                if (next != tb) c = next - 1;                       // (a later drive: "<km/h>,<kind>")
                if (c && (!semi || c < semi)) {
                    kmh = float(std::atof(c + 1));
                    const char* k = std::strchr(c + 1, ',');
                    want = (k && (!semi || k < semi)) ? std::string(k + 1, semi ? size_t(semi - k - 1) : std::strlen(k + 1)) : std::string();
                }
                next = semi ? semi + 1 : nullptr;
                v_before = -1.0f; after_t = -1.0f; run_t = 0.0f; t_coast = -1.0f; v_coast = 0.0f; v_soon = -1.0f;
                // (a glancing drive: "<kind>@<degrees><part>" - along the road at that angle, met with the front corner
                //  (c), the wing (w) or the middle of the side (s), or sliding sideways into it (x); the car held on that
                //  line until just before)
                clip = 0;
                if (const size_t at_ = want.find('@'); at_ != std::string::npos) {
                    clip_deg = float(std::atof(want.c_str() + at_ + 1));
                    const char pc = want.empty() ? 'c' : want.back();
                    clip = pc == 'w' ? 2 : pc == 's' ? 3 : pc == 'x' ? 4 : 1;
                    want.resize(at_);
                }
                stall = stalled = !want.empty() && want.back() == '!';
                if (stall) want.pop_back();
                const glm::vec3 fw(std::sin(eng.player_.yaw), 0.0f, -std::cos(eng.player_.yaw));
                // ("rail@<degrees>": the guard rail - the nearest straight run of it (its boxes in line 14 m round) - met with
                //  the car's front corner at that angle, as a rail's crash test; the speed 0.3 s and 0.6 s after the first touch)
                // "wall@<degrees>" uses the concrete on an interchange ramp.
                const bool wall=want=="wall";
                rail = want == "rail" || wall;
                if (rail) {
                    std::vector<PhysicsWorld::OrientedBox> rb;
                    if (!wall) hw_rail_boxes(eye, 150.0f, rb);
                    auto is_rail = [](const PhysicsWorld::OrientedBox& b) { return std::abs(b.half_extents.x - 0.20f) < 0.01f && std::abs(b.half_extents.y - 0.46f) < 0.01f && b.half_extents.z > 1.0f; };
                    float bd = 1e9f; int bi = -1;
                    for (size_t i = 0; i < rb.size(); ++i) {
                        if (!is_rail(rb[i])) continue;
                        const glm::vec3 ax(std::sin(rb[i].yaw), 0.0f, std::cos(rb[i].yaw)), pp(ax.z, 0.0f, -ax.x);
                        int inline_n = 0;
                        for (const auto& o : rb)
                            if (is_rail(o) && glm::length(glm::vec2(o.center.x - rb[i].center.x, o.center.z - rb[i].center.z)) < 14.0f && std::abs(std::sin(o.yaw - rb[i].yaw)) < 0.035f && std::abs(glm::dot(o.center - rb[i].center, pp)) < 0.15f) ++inline_n;
                        const float dd = glm::length(glm::vec2(rb[i].center.x - eye.x, rb[i].center.z - eye.z));
                        if (inline_n >= 5 && dd < bd) { bd = dd; bi = int(i); }
                    }
                    stage = 1;
                    if (wall && ramp_wall::slide_line.score>-1.f) {
                        const auto& test=ramp_wall::slide_line;
                        rail_ax=test.along; rail_n=test.normal; rail_p=test.face;
                    } else if (bi >= 0) {
                        const PhysicsWorld::OrientedBox& b = rb[size_t(bi)];
                        rail_ax = glm::vec3(std::sin(b.yaw), 0.0f, std::cos(b.yaw)); if (glm::dot(rail_ax, fw) < 0.0f) rail_ax = -rail_ax;
                        rail_n = glm::vec3(rail_ax.z, 0.0f, -rail_ax.x);      // (its face toward the road: the side nearer the centre line)
                        if (highway::distance(b.center.x + rail_n.x * 2.0f, b.center.z + rail_n.z * 2.0f) > highway::distance(b.center.x - rail_n.x * 2.0f, b.center.z - rail_n.z * 2.0f)) rail_n = -rail_n;
                        rail_p = b.center + rail_n * b.half_extents.x;
                    } else { log::infof("[break] test: no suitable %s",want.c_str()); stage=next ? 0:3; start=int(eng.frame_number_)+30; }
                    if (stage==1) {
                        const float a = glm::radians(clip_deg);
                        run_dir = glm::normalize(rail_ax * std::cos(a) - rail_n * std::sin(a));
                        glm::vec3 sv(-run_dir.z, 0.0f, run_dir.x); if (glm::dot(sv, -rail_n) < 0.0f) sv = -sv;
                        float hx, z0, z1; J.body_box(hx, z0, z1);
                        clip_run = 16.0f; clip_head = run_dir; target = 0;
                        run_from = rail_p - (run_dir * -z0 + sv * hx) - run_dir * clip_run;
                        eng.sys<CarCrashSys>().car_damage_reset(J);
                        if (eng.cdmg_) if (auto* C = eng.cdmg_->car(J, false); C && C->model) {
                            std::vector<float> rest; for (const auto& bm : C->model->cage.beams) rest.push_back(bm.rest);
                            eng.physics_->vehicle_set_cage_shape(rest, C->model->cage.rest);
                        }
                        for (int w = 0; w < 4; ++w) eng.physics_->vehicle_wheel_off(w, false);
                        eng.physics_->vehicle_teleport(glm::vec3(run_from.x, ground(run_from.x, run_from.z) + 0.6f, run_from.z), std::atan2(-run_dir.x, -run_dir.z));
                        eng.physics_->vehicle_state(J.st);
                        J.body_prev = J.st.body; J.patch_valid = false; J.patch_centre = glm::vec2(1e9f); J.obst_centre = glm::vec2(1e9f);
                        if (eng.cdmg_) eng.cdmg_->blow_skip = 3;
                        stage = 2;
                        log::infof("[break] test: the car (%s, %.0f kg) put %.0f m before the %s at (%.1f, %.1f, %.1f), face normal (%.2f, %.2f), driven at it at %.0f km/h, %.0f deg", J.dir.c_str(), double(J.tune.mass),
                                   double(clip_run), wall ? "ramp wall":"guard rail", double(rail_p.x), double(rail_p.y), double(rail_p.z), double(rail_n.x), double(rail_n.z), double(kmh), double(clip_deg));
                    }
                }
                if (!rail) {
                R.scratch.clear();
                // "garden" targets the north parking aisle, independent of the test car's spawn.
                glm::vec3 origin = eye;
                if (want=="garden") {
                    if (const auto* p=places::home().find("shoreside"))
                        origin=p->at+glm::vec3(26.4f,0,-85.6f);
                    want="fence";
                }
                roadside::items_near(origin, want.empty() ? 80.0f : 2500.0f, R.scratch);
                float bd = 1e9f; roadside::Item best;
                for (const roadside::Item& it : R.scratch) {
                    if (prop_break::session().phase(it.id) != Phase::Intact) continue;
                    if (!want.empty()) {        // (a kind asked for: the nearest of it, anywhere around)
                        if (std::strncmp(prop_break::spec(it.kind).name, want.c_str(), want.size()) != 0) continue;
                        const float dd = glm::length(glm::vec2(it.o.x - origin.x, it.o.z - origin.z));
                        if (dd < bd) { bd = dd; best = it; }
                        continue;
                    }
                    const glm::vec3 d = it.o - eye;
                    const float ahead = glm::dot(glm::vec3(d.x, 0.0f, d.z), fw);
                    const float side = glm::length(glm::vec3(d.x, 0.0f, d.z) - fw * ahead);
                    if (ahead < 3.0f || side > 12.0f) continue;
                    if (ahead + side * 2.0f < bd) { bd = ahead + side * 2.0f; best = it; }
                }
                stage = 1;
                if (bd < 1e8f) {
                    target = best.id; tkind = best.kind;
                    const glm::vec3 post = best.o + best.ax * best.post_x[0];
                    target_at = post;
                    // (the car comes at it square across its post, from the road's side - along the eye's look)
                    run_dir = want.empty() ? glm::normalize(glm::vec3(fw.x, 0.0f, fw.z)) : -best.az;      // (a kind asked for: from the road's side)
                    run_from = post - run_dir * 14.0f;
                    glm::vec3 head = run_dir;
                    clip_run = 14.0f; v_held = -1.0f; a_coast = 0.0f;
                    if (clip) {
                        // along the road (its own x, the way that takes it in front of the face) turned in by clip_deg; the
                        // car's nose turned back to the road by its yaw (wing, side: 12 degrees; sliding: 70) so that part leads
                        const glm::vec3 along = glm::dot(best.ax, fw) >= 0.0f ? best.ax : -best.ax;
                        const float a = glm::radians(clip_deg), b = glm::radians(clip == 4 ? 70.0f : clip >= 2 ? 12.0f : 0.0f);
                        run_dir = glm::normalize(along * std::cos(a) - best.az * std::sin(a));
                        auto turn = [](glm::vec3 v, glm::vec3 to, float ang) { return glm::normalize(v * std::cos(ang) + to * std::sin(ang)); };
                        const glm::vec3 to_road = glm::normalize(best.az - run_dir * glm::dot(best.az, run_dir));
                        head = turn(run_dir, to_road, b);
                        glm::vec3 sv(-head.z, 0.0f, head.x); if (glm::dot(sv, -best.az) < 0.0f) sv = -sv;       // (the car's side towards the post)
                        float hx, z0, z1; J.body_box(hx, z0, z1);
                        const float front = -z0, mid = -0.5f * (z0 + z1);          // (along the heading from the car's origin)
                        const glm::vec3 part = clip == 1 ? head * front + sv * (hx - 0.15f) : clip == 2 ? head * (front - 0.6f) + sv * hx : head * mid + sv * hx;
                        clip_cl = clip == 1 ? 1.0f : std::max(0.0f, glm::dot(run_dir, sv));       // (the share of the speed that closes on it)
                        clip_run = 16.0f;
                        run_from = post - part - run_dir * clip_run;
                    }
                    clip_head = head;
                    // (each drive in a car as new: the blows of the drives before - a wheel torn off, a bent cage - held later
                    //  drives up where nothing stood; the cage's shape and the wheels put back as the kicker test does)
                    eng.sys<CarCrashSys>().car_damage_reset(J);
                    if (eng.cdmg_) if (auto* C = eng.cdmg_->car(J, false); C && C->model) {
                        std::vector<float> rest; for (const auto& bm : C->model->cage.beams) rest.push_back(bm.rest);
                        eng.physics_->vehicle_set_cage_shape(rest, C->model->cage.rest);
                    }
                    for (int w = 0; w < 4; ++w) eng.physics_->vehicle_wheel_off(w, false);
                    // (the simulated car is moved in the physics - car_settle is for a parked one and would park it)
                    eng.physics_->vehicle_teleport(glm::vec3(run_from.x, ground(run_from.x, run_from.z) + 0.6f, run_from.z), std::atan2(-head.x, -head.z));
                    eng.physics_->vehicle_state(J.st);
                    J.body_prev = J.st.body; J.patch_valid = false; J.patch_centre = glm::vec2(1e9f); J.obst_centre = glm::vec2(1e9f);      // (its ground and obstacles where it now is)
                    if (eng.cdmg_) eng.cdmg_->blow_skip = 3;
                    stage = 2;
                    log::infof("[break] test: the car (%s, %.0f kg) put %.0f m before %s %u at (%.1f, %.1f, %.1f), driven at it at %.0f km/h%s", J.dir.c_str(), double(J.tune.mass), double(clip_run), prop_break::spec(best.kind).name, best.id, double(post.x), double(post.y), double(post.z), double(kmh), clip ? " (glancing)" : "");
                } else { log::infof("[break] test: nothing breakable (%s) ahead of the eye within 80 m (2.5 km for a kind)", want.c_str()); stage = next ? 0 : 3; start = int(eng.frame_number_) + 30; }
                }      // (!rail)
            }
            if (stage == 2 && rail) {
                // (the guard rail: held on its line until just before, then let go; the first touch is the car's body box
                //  reaching the rail's face. Logged: the speed, along the rail and away from it, and the side contacts, for
                //  0.15 s; the result 0.3 s and 0.6 s after the touch)
                const glm::vec3 vh(J.st.velocity.x, 0.0f, J.st.velocity.z);
                const float gone = glm::dot(glm::vec3(J.st.body[3]) - run_from, run_dir), v = glm::length(vh);
                run_t += dt;
                float hx, z0, z1; J.body_box(hx, z0, z1);
                float gap = 1e9f;
                for (float cx : { -hx, hx }) for (float cz : { z0, z1 }) gap = std::min(gap, glm::dot(glm::vec3(J.st.body * glm::vec4(cx, 0.0f, cz, 1.0f)) - rail_p, rail_n));
                if (after_t < 0.0f && (gap < 0.02f || (want=="wall" && gone>=clip_run))) { after_t = 0.0f; v_before = v_last; v_low = v; v_soon = -1.0f; }
                std::vector<std::string> walls; eng.physics_->vehicle_debug_walls(walls);
                bool done = false;
                if (after_t >= 0.0f) {
                    after_t += dt; v_low = std::min(v_low, v);
                    if (after_t < 0.15f) {
                        log::infof("[break] test: rail +%.3f s: %.1f km/h (along it %.1f, away from it %.1f), the body %.2f m off its face", double(after_t), double(v * 3.6f), double(glm::dot(vh, rail_ax) * 3.6f), double(glm::dot(vh, rail_n) * 3.6f), double(gap));
                        for (size_t k = 0; k < walls.size() && k < 8; ++k) log::infof("[break] test:   %s", walls[k].c_str());
                    }
                    if (v_soon < 0.0f && after_t >= 0.3f) v_soon = v;
                    if (after_t >= 0.6f) {
                        log::infof("[break] test result: %s at %.0f km/h, %.0f deg: before %.1f km/h, 0.3 s after %.1f km/h, 0.6 s after %.1f km/h (lost %.0f %%), lowest %.1f km/h; along it %.1f km/h, away from it %.1f km/h, the body %.2f m off its face",
                                   want=="wall" ? "ramp wall":"guard rail",double(kmh), double(clip_deg), double(v_before * 3.6f), double(v_soon * 3.6f), double(v * 3.6f), double(100.0f * (1.0f - v / std::max(v_before, 0.1f))), double(v_low * 3.6f),
                                   double(glm::dot(vh, rail_ax) * 3.6f), double(glm::dot(vh, rail_n) * 3.6f), double(gap));
                        done = true;
                    }
                } else if (gone > clip_run + 10.0f || run_t > 6.0f) { log::infof("[break] test result: guard rail at %.0f km/h, %.0f deg: MISSED (%.2f m off it)", double(kmh), double(clip_deg), double(gap)); done = true; }
                if (done) {
                    stage = next ? 0 : 3; start = int(eng.frame_number_) + 30;
                    eng.physics_->vehicle_teleport(glm::vec3(run_from.x, ground(run_from.x, run_from.z) + 0.6f, run_from.z), std::atan2(-run_dir.x, -run_dir.z));
                    eng.physics_->vehicle_state(J.st);
                    J.body_prev = J.st.body; J.patch_valid = false; J.patch_centre = glm::vec2(1e9f); J.obst_centre = glm::vec2(1e9f);
                    if (eng.cdmg_) eng.cdmg_->blow_skip = 3;
                }
                if (!done && after_t < 0.0f && gone < clip_run - std::max(1.0f, v * 0.08f)) eng.physics_->vehicle_push((run_dir * (kmh / 3.6f) - vh) * J.tune.mass);
                v_last = v;
            }
            if (stage == 2 && !rail) {
                const glm::vec3 p(J.st.body[3]);
                const float gone = glm::dot(p - run_from, run_dir), v = clip ? glm::length(glm::vec2(J.st.velocity.x, J.st.velocity.z)) : glm::dot(J.st.velocity, run_dir);
                run_t += dt;
                if (gone >= 7.0f && t_coast < 0.0f) { t_coast = run_t; v_coast = v; }      // (the push ends: from here it coasts)
                const bool fell = prop_break::session().phase(target) == Phase::Fallen;
                if (fell && v_before < 0.0f) { v_before = v_last; v_low = v; after_t = 0.0f; if (v_held > 0.0f && run_t - dt > t_held + 0.01f) a_coast = (v_held - v_last) / (run_t - dt - t_held); }     // (v_last: this car's speed the frame before the blow)
                if (after_t >= 0.0f) { v_low = std::min(v_low, v); after_t += dt; if (v_soon < 0.0f && after_t >= 0.05f) { v_soon = v; after_t_soon = after_t; } }
                std::vector<std::string> walls; eng.physics_->vehicle_debug_walls(walls);      // (the cage's side contacts of this frame's steps)
                auto tell_walls = [&]() { for (size_t k = 0; k < walls.size() && k < 6; ++k) log::infof("[break] test:   %s", walls[k].c_str()); };
                // (what the car's body met that was solid, and the boxes the car is given there - a drive that held is told why)
                if (static int told = 0; eng.cdmg_ && run_t > 0.2f) {
                    if (run_t <= dt + 0.2f) told = 0;
                    for (const auto& ct : eng.cdmg_->contacts) {
                        if (!ct.fresh || ct.closing < 1.0f || ct.other_car || told >= 4) continue;
                        ++told;
                        log::infof("[break] test: the car met something at (%.2f, %.2f, %.2f), normal (%.2f, %.2f, %.2f), closing %.1f m/s, %.2f m from the post; the post %s", double(ct.point.x), double(ct.point.y), double(ct.point.z),
                                   double(ct.normal.x), double(ct.normal.y), double(ct.normal.z), double(ct.closing), double(glm::length(glm::vec2(ct.point.x - target_at.x, ct.point.z - target_at.z))),
                                   fell ? "fallen" : prop_break::session().car_clear(target) ? "cleared" : "standing (its box in the car's way)");
                        log::infof("[break] test:   the ground there %.2f m drawn, %.2f m the cars' (car_ground) (the contact %.2f m above the drawn)", double(ground(ct.point.x, ct.point.z)), double(eng.sys<CarGroundSys>().car_ground(ct.point.x, ct.point.z)), double(ct.point.y - ground(ct.point.x, ct.point.z)));
                        {      // (the bodies of the physics there: which one it was - PhysicsWorld::debug_bodies_near)
                            std::vector<std::string> bl; eng.physics_->debug_bodies_near(ct.point, 0.7f, bl);
                            for (const std::string& s : bl) log::infof("[break] test:   %s", s.c_str());
                            tell_walls();
                        }
                        std::vector<PhysicsWorld::OrientedBox> near_b; hw_rail_boxes(ct.point, 12.0f, near_b);      // (12: a rail is found by its road's centre line, 6.35 m from it)
                        const size_t n_road = near_b.size();
                        std::vector<std::pair<const char*, const std::vector<collision::AABB>*>> lists = { { "level", &eng.world_.aabbs }, { "objects", &eng.obj_cols_ }, { "trees", &eng.wv_cols_ },
                            { "places", &eng.sys<PackagesSys>().pkg_colliders() } };
                        std::vector<const char*> from(n_road, "road (rails, posts, lamps, track)");
                        for (const auto& L : lists) for (const auto& a : *L.second) { near_b.push_back({ 0.5f * (a.min + a.max), 0.5f * (a.max - a.min), 0.0f }); from.push_back(L.first); }
                        for (size_t bi = 0; bi < near_b.size(); ++bi) {
                            const auto& b = near_b[bi];
                            const glm::vec3 q = glm::clamp(ct.point, b.center - b.half_extents, b.center + b.half_extents);
                            if (glm::length(q - ct.point) < 0.5f) log::infof("[break] test:   a box there (%s): centre (%.2f, %.2f, %.2f) half (%.2f, %.2f, %.2f), %.2f m off", from[bi], double(b.center.x), double(b.center.y), double(b.center.z), double(b.half_extents.x), double(b.half_extents.y), double(b.half_extents.z), double(glm::length(q - ct.point)));
                        }
                    }
                }
                // (a slow loss while it coasts - more than 0.3 m/s in a frame, no blow: speed, height, wheels on the ground,
                //  their springs and slip - so a car that is held by no contact is told why; at most 30 lines a drive)
                static int slow_told = 0, lost_told = 0;
                if (run_t <= dt + 1e-4f) slow_told = lost_told = 0;          // (a new drive)
                if (!clip && gone > 7.0f && after_t < 0.0f && v_last - v > 0.3f) {
                    if (slow_told++ < 30)
                        log::infof("[break] test: coasting %.1f m on: %.1f -> %.1f km/h, at (%.2f, %.2f, %.2f) over the drawn %.2f; wheels %d%d%d%d, springs %.2f %.2f %.2f %.2f, slip %.2f %.2f %.2f %.2f, gear %d",
                                   double(gone), double(v_last * 3.6f), double(v * 3.6f), double(J.st.body[3].x), double(J.st.body[3].y), double(J.st.body[3].z), double(ground(J.st.body[3].x, J.st.body[3].z)),
                                   int(J.st.wheel_contact[0]), int(J.st.wheel_contact[1]), int(J.st.wheel_contact[2]), int(J.st.wheel_contact[3]),
                                   double(J.st.suspension[0]), double(J.st.suspension[1]), double(J.st.suspension[2]), double(J.st.suspension[3]),
                                   double(J.st.wheel_slip[0]), double(J.st.wheel_slip[1]), double(J.st.wheel_slip[2]), double(J.st.wheel_slip[3]), J.st.gear);
                }
                // (a sudden loss that no blow of the breaking dealt - more than 1.5 m/s in a frame: the car's pose, the ground
                //  under and ahead of its nose as drawn and as the cars' physics has it, and the bodies there - once a drive)
                if (run_t > 0.15f && v_last - v > 1.5f && !(after_t >= 0.0f && after_t < 0.05f)) {
                    if (lost_told++ < 2) {
                        float hx, z0, z1; J.body_box(hx, z0, z1);
                        const glm::vec3 org(J.st.body[3]), f = -glm::normalize(glm::vec3(J.st.body[2])), up = glm::normalize(glm::vec3(J.st.body[1]));
                        const glm::vec3 nose(J.st.body * glm::vec4(0.0f, 0.0f, z0, 1.0f));
                        log::infof("[break] test: SUDDEN LOSS %.1f -> %.1f km/h in a frame, %.1f m on: the car at (%.2f, %.2f, %.2f), forward (%.2f, %.2f, %.2f), up (%.2f, %.2f, %.2f); its nose at (%.2f, %.2f, %.2f), %.2f m over the drawn ground",
                                   double(v_last * 3.6f), double(v * 3.6f), double(gone), double(org.x), double(org.y), double(org.z), double(f.x), double(f.y), double(f.z), double(up.x), double(up.y), double(up.z),
                                   double(nose.x), double(nose.y), double(nose.z), double(nose.y - ground(nose.x, nose.z)));
                        for (float a = -1.0f; a <= 2.01f; a += 0.5f) {
                            const glm::vec3 q = nose + glm::normalize(glm::vec3(J.st.velocity.x, 0.0f, J.st.velocity.z) + glm::vec3(1e-6f, 0.0f, 0.0f)) * a;
                            log::infof("[break] test:   %+.1f m along its way: the ground %.2f drawn, %.2f the cars'", double(a), double(ground(q.x, q.z)), double(eng.sys<CarGroundSys>().car_ground(q.x, q.z)));
                        }
                        std::vector<std::string> bl; eng.physics_->debug_bodies_near(nose, 0.9f, bl);
                        for (const std::string& s : bl) log::infof("[break] test:   %s", s.c_str());
                        tell_walls();
                    }
                }
                // (a stall of 60 ms in the frame before the car reaches it - a hitch, as streaming makes them: "<kind>!")
                if (stall && !fell && v > 1.0f) {
                    float hx, z0, z1; J.body_box(hx, z0, z1);
                    const glm::vec3 c(J.st.body * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f));
                    const float nose = glm::dot(target_at - c, run_dir) - 0.5f * (z1 - z0);
                    if (nose > 0.0f && nose < v * 0.05f + 0.2f) { stall = false; std::this_thread::sleep_for(std::chrono::milliseconds(60)); log::infof("[break] test: a 60 ms stall with the car's nose %.2f m from it", double(nose)); }
                }
                bool done = false;
                if (after_t >= 0.3f) {
                    // (just after: the blow's own loss; 0.3 s after and the lowest: what came of it - the ground beyond, off the road, costs some too)
                    if (clip) {      // (glancing: the speed it lost beyond what it lost coasting, sliding just before the blow; the rule on the share that closes)
                        const float M = std::max(J.tune.mass, 300.0f), cl = v_before * clip_cl, tg = std::sqrt(std::max(0.0f, v_before * v_before - cl * cl));
                        const prop_break::Strike s = prop_break::car_strike(tkind, M, cl);
                        log::infof("[break] test result: %s %u at %.0f km/h, %.0f deg, %s: before %.1f km/h, just after %.1f km/h (lost %.1f, %.1f beyond coasting at %.1f m/s2), 0.3 s after %.1f km/h, lowest %.1f km/h; the rule says %.1f km/h after it%s",
                                   prop_break::spec(tkind).name, target, double(kmh), double(clip_deg), clip == 1 ? "front corner" : clip == 2 ? "wing" : clip == 3 ? "side" : "sliding sideways",
                                   double(v_before * 3.6f), double(v_soon * 3.6f), double((v_before - v_soon) * 3.6f), double((v_before - a_coast * after_t_soon - v_soon) * 3.6f), double(a_coast),
                                   double(v * 3.6f), double(v_low * 3.6f), double(std::sqrt(tg * tg + s.car_v * s.car_v) * 3.6f), s.breaks ? "" : " (too slow across it to snap it by the rule)");
                    } else
                    log::infof("[break] test result: %s %u at %.0f km/h%s: before %.1f km/h, just after %.1f km/h (lost %.1f), 0.3 s after %.1f km/h, lowest %.1f km/h; the rule says %.1f km/h after it",
                               prop_break::spec(tkind).name, target, double(kmh), stalled ? " with a 60 ms stall" : "", double(v_before * 3.6f), double(v_soon * 3.6f), double((v_before - v_soon) * 3.6f), double(v * 3.6f), double(v_low * 3.6f),
                               double(prop_break::car_strike(tkind, std::max(J.tune.mass, 300.0f), v_before).car_v * 3.6f));
                    done = true;
                } else if (clip && !fell && gone > clip_run + 6.0f) {
                    log::infof("[break] test result: %s %u at %.0f km/h, %.0f deg: MISSED - it stands; the car went by at %.1f km/h", prop_break::spec(tkind).name, target, double(kmh), double(clip_deg), double(v * 3.6f));
                    done = true;
                } else if (!fell && (run_t > 6.0f || (gone > 8.0f && v < 0.5f * kmh / 3.6f))) {
                    log::infof("[break] test result: %s %u at %.0f km/h%s: IT HELD - the car stopped %.1f m on at %.1f km/h (it came in at %.1f km/h)", prop_break::spec(tkind).name, target, double(kmh), stalled ? " with a 60 ms stall" : "",
                               double(gone), double(v * 3.6f), double(v_coast * 3.6f));
                    done = true;
                }
                if (done) {
                    stage = next ? 0 : 3; start = int(eng.frame_number_) + 30;
                    // (stopped where it started: what stands behind the thing is no part of the test)
                    eng.physics_->vehicle_teleport(glm::vec3(run_from.x, ground(run_from.x, run_from.z) + 0.6f, run_from.z), std::atan2(-clip_head.x, -clip_head.z));
                    eng.physics_->vehicle_state(J.st);
                    J.body_prev = J.st.body; J.patch_valid = false; J.patch_centre = glm::vec2(1e9f); J.obst_centre = glm::vec2(1e9f);
                    if (eng.cdmg_) eng.cdmg_->blow_skip = 3;
                }
                // (glancing: held on its line at its speed until just before - the tyres of a car turned to its way pull it off)
                if (!done && clip && !fell && gone < clip_run - std::max(1.0f, v * 0.08f)) {
                    const glm::vec3 vh(J.st.velocity.x, 0.0f, J.st.velocity.z);
                    eng.physics_->vehicle_push((run_dir * (kmh / 3.6f) - vh) * J.tune.mass);
                    v_held = kmh / 3.6f; t_held = run_t;
                }
                // (pushed to its speed for the first 7 m only: from there it coasts in - what it loses at the blow is the blow's)
                if (!done && !clip && gone < 7.0f && v < kmh / 3.6f) eng.physics_->vehicle_push(run_dir * (J.tune.mass * std::min(kmh / 3.6f - v, 3.0f)));
                v_last = v;
                if (static float lt = 0.0f; (lt += dt) > 0.25f) { lt = 0.0f; log::infof("[break] test: the car %.1f m on, %.1f m/s (%.0f km/h)", double(gone), double(v), double(v * 3.6f)); }
            }
        }
        });
        // The world keeps the scrape while the car drives away. Reuse the
        // projected decal ring for its lifetime, culling and chart shifts.
        structure_impact::Mark scar;
        if (eng.cdmg_ && eng.gpu_decals_on() && R.wall.sample(eng.cdmg_->contacts,J.tune.mass,scar)) {
            glm::vec3 paint(.13f);
            for (size_t i=0;i<J.painted.size() && J.draw_first+i<eng.jeep_draw_.size();++i) {
                if (!J.painted[i]) continue;
                paint=eng.jeep_draw_[J.draw_first+i].tint;
                break;
            }
            GpuDecalSpec mark;
            mark.c=scar.centre;
            mark.ax=scar.along;
            mark.ay=scar.normal;
            mark.az=scar.across;
            mark.look=14+int(scar.material);  // gd_structure in gpu_decal_apply.comp
            mark.flags=1u|2u|4u;             // albedo, normal and roughness
            mark.tint=glm::vec4(glm::clamp(paint,0.f,1.f),0.f);
            mark.strength=scar.strength;
            mark.ratio=scar.crush;
            mark.seed=float(eng.frame_number_%317u)*.173f;
            mark.life=300.f;
            mark.fade_out=50.f;
            eng.gpu_decal_add(mark);
            if (log_on()) log::infof("[break] wall mark material %d, crush %.2f, length %.2f m",
                int(scar.material),double(scar.crush),double(2.f*glm::length(scar.along)));
        }
        // Use the normal closing speed recorded at impact, before the
        // barrier slows the chassis. One deformation per fresh contact patch.
        const bool localDamage=!eng.net_ || eng.net_->role()==net::Role::Solo || eng.net_->role()==net::Role::Off;
        std::vector<uint32_t> updates;
        bool railBent=false;
        if (eng.cdmg_) for (const auto& ct:eng.cdmg_->contacts) {
            if (!ct.fresh || ct.other_car || ct.closing<2.f) continue;
            // VehicleContact points into the barrier. Match its road-facing normal.
            const float work=.5f*J.tune.mass*ct.closing*ct.closing;
            if (!railBent && roadside::bend_rail(ct.point,-ct.normal,work,R.remake,updates)) {
                J.obst_sig=~size_t(0);
                changed=railBent=true;
                if (log_on()) log::infof("[break] rail yielded at %.2f m/s",double(ct.closing));
                continue;
            }
            // Count a blow against a standing lamp even when the
            // chassis has already come to rest against the post.
            if (std::abs(ct.normal.y)>.45f) continue;
            R.scratch.clear();
            roadside::items_near(ct.point,2.f,R.scratch);
            for (const auto& it:R.scratch) {
                if (it.kind!=Kind::LampPost || prop_break::session().phase(it.id)==Phase::Fallen) continue;
                const auto diff=ct.point-it.o;
                if (std::abs(diff.y)>3.5f || diff.x*diff.x+diff.z*diff.z>.36f) continue;
                if (auto id=prop_break::session().strain_post(it.id,work)) updates.push_back(id);
                break;
            }
        }
        if (!localDamage) for (auto id:updates) {
            net::Event e{};
            e.kind=net::Event::PropBreak;
            e.from=eng.net_->id();
            e.to=id;
            eng.net_->send_event(e);
        }
        const glm::vec3 cv = J.st.velocity;
        const float sp = glm::length(glm::vec2(cv.x, cv.z));
        vibe::fn_part([&] {
        if (sp > 0.3f && std::isfinite(sp)) {
            float hx, z0, z1; J.body_box(hx, z0, z1);
            const float hl = 0.5f * (z1 - z0);
            const glm::vec3 c(J.st.body * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f));
            // Clearance under the canopy depends on the actual vehicle
            // and its pose, including when a car is rolling or airborne.
            float bottom=c.y, top=c.y;
            const glm::vec3 vertical(J.st.body[0].y,J.st.body[1].y,J.st.body[2].y);
            for (const auto& box:J.boxes) {
                const float y=J.st.body[3].y+glm::dot(vertical,box.center);
                const float r=glm::dot(glm::abs(vertical),box.half_extents);
                bottom=std::min(bottom,y-r);
                top=std::max(top,y+r);
            }
            auto flat = [](glm::vec3 v, glm::vec3 fb) { v.y = 0.0f; const float l = glm::length(v); return l > 1e-4f ? v / l : fb; };
            const glm::vec3 right = flat(glm::vec3(J.st.body[0]), glm::vec3(1.0f, 0.0f, 0.0f)), fwd = flat(-glm::vec3(J.st.body[2]), glm::vec3(0.0f, 0.0f, -1.0f));
            // (2026-12-05) TWO DISTANCES. Within `reach` - as far as the car can go in the longest next frame, and what the
            // cage's contact query sees ahead (prop_break::clear_reach) - a thing the car is fast enough to snap is taken
            // out of the car's obstacles at once (session car_clear: hw_rail_boxes and track_boxes leave its box out), so
            // the car never meets its box as a wall; within `touch` - what the car goes in this frame's time: it is
            // reached in the next physics - the blow is dealt (the car pays what the thing takes, the piece flies). One
            // the car no longer goes at (turned away, or braked below what snaps it while still short of it) gets its box back.
            const float reach = prop_break::clear_reach(sp);
            const float touch = sp * std::clamp(dt, 1.0f / 120.0f, 0.1f) + 0.05f;
            const float M = std::max(J.tune.mass, 300.0f);
            R.scratch.clear();
            roadside::items_near(c, hl + 6.0f + reach, R.scratch);
            for (const roadside::Item& it : R.scratch) {
                if (prop_break::session().phase(it.id) == Phase::Fallen) continue;
                if (std::abs(it.o.y - c.y) > 3.5f) continue;
                if (it.kind==Kind::AwningRoof &&
                    (top<it.o.y+it.plate_c.y-it.plate_h.y || bottom>it.o.y+it.plate_c.y+it.plate_h.y)) continue;
                if (it.kind==Kind::AwningLeg && bottom>it.o.y+it.post_y1) continue;
                if (prop_break::source_of(it.id)==Source::Shelter &&
                    !stop_damage::overlaps(stop_damage::part(it.id),it.o.y,bottom,top)) continue;
                // what of it a car meets: its posts - the round that holds the box the car is given (roadside::car_round) -
                // or a low box (a board, a bale: the round that holds it)
                glm::vec3 pts[8]; float rad[8]; int np = 0;
                for (int k = 0; k < it.posts; ++k) { pts[np] = it.o + it.ax * it.post_x[k]; rad[np++] = roadside::car_round(it); }
                if (it.posts == 0 && it.plate_h.x > 0.0f && it.plate_c.y - it.plate_h.y < 1.2f) {
                    // (2026-12-06: a long thin one - a hoarding 3 m long, a fence panel - is a ROW of rounds along it: its one
                    //  round, 1.5 m about its middle, broke it for a car that passed a metre in front of its face)
                    const float hx = it.plate_h.x, hz = std::max(it.plate_h.z, 0.12f);
                    const int n = hx > 1.6f * hz ? std::min(8, int(std::ceil(hx / (1.2f * hz)))) : 1;
                    const float half = hx / float(n);
                    for (int q = 0; q < n; ++q) {
                        pts[np] = it.o + it.ax * (it.plate_c.x - hx + half * float(2 * q + 1)) + it.az * it.plate_c.z;
                        rad[np++] = n == 1 ? glm::length(glm::vec2(it.plate_h.x, it.plate_h.z)) : glm::length(glm::vec2(half, hz));
                    }
                }
                const bool cleared = prop_break::session().car_clear(it.id);
                for (int k = 0; k < np; ++k) {
                    const glm::vec3 d = pts[k] - c;
                    const float lx = glm::dot(d, right), lz = glm::dot(d, fwd);
                    const float qx = glm::clamp(lx, -hx, hx), qz = glm::clamp(lz, -hl, hl);
                    const float gap = glm::length(glm::vec2(lx - qx, lz - qz)) - rad[k];
                    if (gap > reach) continue;
                    const glm::vec3 n = gap > -0.2f ? flat(right * (lx - qx) + fwd * (lz - qz), flat(cv, fwd)) : flat(cv, fwd);
                    const float closing = glm::dot(glm::vec3(cv.x, 0.0f, cv.z), n);
                    const bool panel=localDamage && (it.kind==Kind::FencePanel || it.kind==Kind::Pickets);
                    const bool lamp=it.kind==Kind::LampPost;
                    prop_break::Strike s = prop_break::car_strike(it.kind,M,closing,
                        (panel || lamp) ? prop_break::session().panel_strength(it.id):1.f);
                    // (the track's boards and bales also stand in the level's boxes for walkers, which the car is given too:
                    //  for them the blow is dealt as soon as they are within reach - both boxes go at once)
                    if (gap > touch && !(roadside::is_track(it.id) && roadside::track_walk_col(it.id) >= 0)) {
                        // not reached yet: out of the car's way while the car can snap it
                        if (closing >= 0.3f && s.breaks) {
                            R.keep_clear.push_back(it.id);
                            if (!cleared) { prop_break::session().set_car_clear(it.id, true); J.obst_sig = ~size_t(0); }
                        }
                        continue;
                    }
                    if (closing < 0.3f) { if (cleared) R.keep_clear.push_back(it.id); continue; }
                    if (!s.breaks) {
                        if (!cleared) continue;                 // (too slow: the post stands - its box stops the car)
                        s = prop_break::car_push_over(it.kind, M, closing);      // (it had the speed and braked since: it stops against it, pushing it over)
                    }
                    const glm::vec3 at = c + right * qx + fwd * qz + glm::vec3(0.0f, 0.5f, 0.0f);
                    // the car: the blow's momentum and the post's energy, then the dent of what it absorbed
                    eng.physics_->vehicle_impulse(-n * (M * (closing - s.car_v)), at);
                    if (eng.cdmg_) {
                        eng.cdmg_->struck_t = 0.3f;                                 // (not dented again by the speed it lost: below)
                        if (eng.cdmg_->bangs.size() < 32) eng.cdmg_->bangs.push_back({ at, std::min(s.dent_speed + 0.15f * closing, 9.0f), 0.0f });
                        if (s.dent_speed > 1.5f) eng.cdmg_->hit(J, at, n, s.dent_speed, 0.0f, prop_break::spec(it.kind).name);
                    }
                    // the loose part: along the blow at its speed, some of the car's slide, a little up; the spin that
                    // turns its top back over the car (struck under its middle)
                    const glm::vec3 tang = glm::vec3(cv.x, 0.0f, cv.z) - n * closing;
                    const glm::vec3 v = n * s.piece_v + tang * 0.3f + glm::vec3(0.0f, 0.4f + 0.05f * s.piece_v, 0.0f);
                    const float hit_h = (c.y + 0.5f) - (it.o.y + it.post_y0);
                    const glm::vec3 spin = glm::cross(n, glm::vec3(0.0f, 1.0f, 0.0f)) * prop_break::strike_spin(it.kind, s.piece_v, it.com_h, hit_h, it.len,impact_depth(it,n));
                    // what flies off its foot: earth and splinters
                    if (gpup::on() && it.kind!=Kind::StopGlass) {
                        gpup::Burst b; b.kind = gpup::Debris; b.count = it.kind == Kind::LampPost ? 26u : it.kind == Kind::StrawBale ? 36u : 12u;      // (a straw bale bursts a cloud of straw)
                        b.pos = pts[k] + glm::vec3(0.0f, 0.15f, 0.0f); b.pos_jit = glm::vec3(0.12f, 0.08f, 0.12f);
                        b.vel = n * (0.6f * closing) + glm::vec3(0.0f, 2.0f, 0.0f); b.cone = 0.7f; b.speed_jit = 0.6f;
                        b.size = 0.02f; b.size_jit = 0.6f; b.life = 2.0f; b.life_jit = 0.4f;
                        b.color = (it.kind == Kind::Bale || it.kind == Kind::StrawBale) ? glm::vec3(0.62f, 0.52f, 0.28f) : glm::vec3(0.30f, 0.26f, 0.20f);
                        b.floor_y = ground(pts[k].x, pts[k].z) - 0.02f;
                        gpup::emit(b);
                    }
                    ++R.n_car;
                    if (log_on()) log::infof("[break] the car (%.0f kg) struck a %s at %.1f m/s (%.0f km/h): it snapped; the car keeps %.1f m/s (%.0f km/h), lost %.1f kJ, dented as at %.1f m/s; the piece leaves at %.1f m/s",
                                             double(M), prop_break::spec(it.kind).name, double(closing), double(closing * 3.6f), double(s.car_v), double(s.car_v * 3.6f), double(s.absorbed / 1000.0f), double(s.dent_speed), double(s.piece_v));
                    // (born clear of the car's own boxes: one born inside it is thrown out hard and kicks the car)
                    if (auto* Pp = RoadBreakState::piece_of(R, it.id, true)) Pp->xf[3] += glm::vec4(n * std::max(0.0f, 0.3f - gap), 0.0f);
                    if (panel) {
                        // Pull on the fasteners shared with adjoining boards.
                        for (const auto& next:R.scratch) {
                            if (next.kind!=it.kind || it.id==next.id ||
                                std::abs(glm::dot(next.ax,it.ax))<.88f) continue;
                            const auto delta=next.o-it.o;
                            const float spacing=std::abs(glm::dot(delta,it.ax));
                            if (std::abs(spacing-it.plate_h.x-next.plate_h.x)>.45f ||
                                glm::length(delta-it.ax*glm::dot(delta,it.ax))>.55f) continue;
                            prop_break::session().strain_panel(next.id,.25f*s.absorbed);
                        }
                    }
                    RoadBreakState::fall(eng, it.id, v, spin, 0, true, "struck by a car",at);
                    J.obst_sig = ~size_t(0);           // (the car's obstacles are gathered again: that box is gone - jeep.cpp jeep_feed_world)
                    changed = true;
                    break;
                }
            }
            // WHAT LIES LOOSE (2026-12-06): a piece that fell - at rest where it came to lie, or still rolling - was drawn
            // only: the car drove through a bale, a drum, a lamp post lying on the track. The physics' loose bodies are
            // not the cage's (a moving layer it does not meet), so the blow is dealt here as two bodies' (prop_break::
            // car_knock): the piece is knocked on from where it lies, the car pays its momentum - nothing for a cone, a
            // km/h for a drum, a real shove for a quarter-tonne bale.
            for (auto& P : R.pieces) {
                if (!P.fallen || P.parts.empty()) continue;
                const float cut=P.remains.damage.cut;
                for (int i=0;i<(cut>0 ? 2:1);++i) {
                    const bool secondary=i==1;
                    auto& cooldown=P.knock_t[i];
                    if (cooldown>0.f) continue;
                    auto& xf=secondary ? P.remains.right:P.xf;
                    const auto& prev=secondary ? P.right_prev:P.xf_prev;
                    const auto lo=secondary ? P.right_lo:P.lo;
                    const auto hi=secondary ? P.right_hi:P.hi;
                    const glm::vec4 centre(.5f*(lo+hi),1.f);
                    const glm::vec3 wc(xf*centre);
                    const float radius=.5f*glm::length(hi-lo);
                    const auto d=wc-c;
                    const float range=radius+hx+hl+touch+2.f;
                    if (glm::dot(d,d)>range*range) continue;
                    const float step=std::clamp(dt,1.f/240.f,.1f);
                    const glm::vec3 pv=(wc-glm::vec3(prev*centre))/step;
                    const glm::vec3 relative(cv.x-pv.x,0.f,cv.z-pv.z);
                    // A long pole can catch the car at its tip. A roof above
                    // the bonnet must clear it until the roof actually drops.
                    structure_impact::Sweep sweep{c,right,fwd,hx,hl,std::min(bottom,c.y-.36f),top,
                                                   relative*std::max(step,1.f/120.f)};
                    if (cut>0.f)
                        sweep.test(xf,prop_break::timber_box(P.it.plate_c,P.it.plate_h,cut,secondary));
                    else for (const auto& box:P.boxes) sweep.test(xf,box);
                    if (sweep.time>1.f) continue;
                    const auto n=sweep.normal;
                    const auto at=sweep.point;
                    const float closing=glm::dot(relative,n);
                    if (closing<.8f) continue;
                    const float share=cut<=0 ? 1.f:(secondary ? 1.f-cut:cut);
                    // Off-centre blows turn long pieces instead of transferring
                    // the entire impulse to the centre of mass.
                    const glm::vec3 arm=at+sweep.time*sweep.travel-wc;
                    const auto twist=glm::cross(arm,n);
                    const float inertia=std::max(.08f,radius*radius/3.f);
                    const float transfer=inertia/(inertia+glm::dot(twist,twist));
                    const prop_break::Strike s=prop_break::car_knock(P.it.kind,M,closing,share*transfer);
                    eng.physics_->vehicle_impulse(-n * (M * (closing - s.car_v)), at);
                    if (eng.cdmg_) {
                        eng.cdmg_->struck_t = 0.3f;
                        if (eng.cdmg_->bangs.size() < 32) eng.cdmg_->bangs.push_back({ at, std::min(s.dent_speed + 0.1f * closing, 9.0f), 0.0f });
                        if (s.dent_speed > 1.5f) eng.cdmg_->hit(J, at, n, s.dent_speed, 0.0f, prop_break::spec(P.it.kind).name);
                    }
                    const float shove=s.piece_v*transfer;
                    const auto tang=relative-n*closing;
                    const float drag=std::min(.18f,.3f*shove/std::max(.01f,glm::length(tang)));
                    const glm::vec3 v=glm::vec3(pv.x,0.f,pv.z)+n*shove+tang*drag+glm::vec3(0,.25f+.04f*shove,0);
                    const glm::vec3 spin=twist*std::min(shove/inertia,18.f/std::max(.01f,glm::length(twist)));
                    xf[3]+=glm::vec4(n*.12f+glm::vec3(0,.03f,0),0.f);
                    RoadBreakState::launch(eng, P, v, spin,false,secondary);
                    cooldown = 0.3f; P.moved = true;
                    ++R.n_car;
                    if (log_on()) log::infof("[break] the car (%.0f kg) knocked a lying %s on at %.1f m/s (%.0f km/h): the car keeps %.2f m/s less, the piece leaves at %.1f m/s",
                                             double(M), prop_break::spec(P.it.kind).name, double(closing), double(closing * 3.6f), double(closing - s.car_v), double(glm::length(v)));
                    changed = true;
                }
            }
        }
        });
    }
    });
    // (what was out of the car's way and is not any more - it fell, the car went another way, nobody drives: its box back)
    for (size_t q = prop_break::session().car_cleared().size(); q-- > 0;) {
        const uint32_t id = prop_break::session().car_cleared()[q];
        if (std::find(R.keep_clear.begin(), R.keep_clear.end(), id) != R.keep_clear.end()) continue;
        prop_break::session().set_car_clear(id, false);
        if (eng.jeep_ && prop_break::session().phase(id) != Phase::Fallen) eng.jeep_->obst_sig = ~size_t(0);
    }

    // ---- the pieces
    R.hole_t -= dt;
    vibe::fn_part([&] {
    for (size_t i = 0; i < R.pieces.size();) {
        RoadBreakState::Piece& P = R.pieces[i];
        P.xf_prev = P.xf;
        P.moved = false;
        for (auto& cooldown:P.knock_t) cooldown=std::max(0.f,cooldown-dt);
        prop_break::State& st = prop_break::session().at(P.id);
        P.right_prev=P.remains.right;
        if (P.right_body && eng.physics_) {
            glm::mat4 m(1.f);
            if (eng.physics_->get_body_world_matrix(P.right_body,m) && std::isfinite(m[3].x+m[3].y+m[3].z)) {
                P.remains.right=m;
                P.moved=true;
            }
            const auto p=glm::vec3(P.remains.right[3]);
            const float floor=ground(p.x,p.z);
            const bool below=p.y<floor-2.f;
            if (below || P.t>20.f || (P.t>.5f && !eng.physics_->is_body_active(P.right_body))) {
                if (below) P.remains.right[3].y=floor+.1f;
                eng.physics_->remove_body(P.right_body);
                P.right_body=0;
                if (!P.body) R.release_ground(P,eng.physics_.get());
            }
        }
        if (P.body || P.right_body) P.t+=dt;
        if (P.body && eng.physics_) {
            glm::mat4 m;
            if (eng.physics_->get_body_world_matrix(P.body, m) && std::isfinite(m[3].x + m[3].y + m[3].z)) { P.xf = m; P.moved = true; }
            const glm::vec3 p(P.xf[3]);
            const float g = ground(p.x, p.z);
            const bool below = p.y < g - 2.0f;
            if ((!eng.physics_->is_body_active(P.body) && P.t > 0.5f) || P.t > 20.0f || below) {
                // come to rest (or through the ground: laid on it where it went through)
                if (below) P.xf[3].y = g + 0.1f;
                eng.physics_->remove_body(P.body); P.body = 0;
                if (!P.right_body) R.release_ground(P,eng.physics_.get());
                prop_break::session().rest(P.id, glm::vec3(P.xf[3]), glm::normalize(glm::quat_cast(glm::mat3(P.xf))));
                if (eng.net_ && eng.net_->role()==net::Role::Host) {
                    net::Event e{};
                    e.kind=net::Event::PropBreak; e.from=eng.net_->id(); e.to=P.id|net::kRestFlag;
                    net::write_pose(e,st.rest_p,st.rest_q);
                    eng.net_->send_event(e);
                }
                if (log_on()) log::infof("[break] %s %u came to rest after %.1f s, %.1f m from where it stood", prop_break::spec(P.it.kind).name, P.id, double(P.t), double(glm::distance(glm::vec3(P.xf[3]), P.it.o)));
            }
        } else if (P.fallen && st.rest_known) {
            const auto pose=glm::translate(glm::mat4(1),st.rest_p)*glm::mat4_cast(st.rest_q);
            if (pose!=P.xf) {P.xf=pose; P.xf_prev=pose; P.moved=true;}
        } else if (!P.fallen && st.phase == Phase::Loose) {
            // standing loose: the swing on the post (bend about its own x and z at the foot, the plate's turn about it)
            prop_break::swing_step(st.swing, P.it.kind, dt);
            const glm::vec2 a = st.swing.a + st.lean;
            const glm::vec3 foot(P.it.posts == 1 ? P.it.post_x[0] : 0.0f, P.it.post_y0, 0.0f);
            glm::mat4 L = glm::translate(glm::mat4(1.0f), foot);
            L = glm::rotate(L, a.x, glm::vec3(1.0f, 0.0f, 0.0f));
            L = glm::rotate(L, a.y, glm::vec3(0.0f, 0.0f, 1.0f));
            L = glm::rotate(L, st.swing.t, glm::vec3(0.0f, 1.0f, 0.0f));
            L = glm::translate(L, -foot);
            const glm::mat4 nx = frame_of(P.it) * L;
            if (nx != P.xf) { P.xf = nx; P.moved = true; }
        }
        // far: freed (the session keeps it); a moving one stops where it is
        const glm::vec3 p(P.xf[3]);
        if (glm::distance(glm::vec2(p.x, p.z), glm::vec2(eye.x, eye.z)) > kKeep) {
            if (P.body && eng.physics_) { prop_break::session().rest(P.id, p, glm::normalize(glm::quat_cast(glm::mat3(P.xf)))); eng.physics_->remove_body(P.body); }
            R.retire_split(P,eng.physics_.get());
            R.release_ground(P,eng.physics_.get());
            if (!P.parts.empty()) R.retired.emplace_back(12, std::move(P.parts));
            R.pieces.erase(R.pieces.begin() + std::ptrdiff_t(i));
            changed = true;
            continue;
        }
        // its parts: made when it has none or its mesh changed (a hole: at most ten times a second)
        if (P.parts.empty() || (P.rev != st.rev && (R.hole_t <= 0.0f || P.rev == ~0u))) {
            std::vector<game::LevelMesh> lms,right;
            RoadBreakState::piece_mesh(P,lms,right);
            std::vector<CastleMeshGpu> parts;
            auto append=[&](auto& meshes) {
                for (auto& lm:meshes) {
                    if (lm.idx.empty()) continue;
                    CastleMeshGpu g=eng.sys<PackagesSys>().make_mesh_part(lm);
                    g.lod_levels=0;
                    parts.push_back(std::move(g));
                }
            };
            append(lms);
            P.right_part=parts.size();
            append(right);
            eng.sys<PackagesSys>().build_mesh_part_blas(parts);
            if (!P.parts.empty()) R.retired.emplace_back(12, std::move(P.parts));
            P.parts = std::move(parts);
            R.hole_t = 0.1f;
            changed = true;
            P.moved = true;
            P.xf_prev = P.xf;
        }
        if (P.moved || changed) {
            // the parts' transform and their box in the world
            auto place=[&](size_t first,size_t end,glm::vec3 lo,glm::vec3 hi,const glm::mat4& xf,const glm::mat4& prev) {
                const glm::vec3 c(xf*glm::vec4(.5f*(lo+hi),1.f));
                const auto h=.5f*(hi-lo);
                const auto r=glm::abs(glm::vec3(xf[0]))*h.x+glm::abs(glm::vec3(xf[1]))*h.y+glm::abs(glm::vec3(xf[2]))*h.z;
                for (size_t j=first;j<end;++j) {
                    auto& g=P.parts[j];
                    g.xf=xf; g.xf_prev=prev; g.bmin=c-r; g.bmax=c+r;
                }
            };
            place(0,P.right_part,P.lo,P.hi,P.xf,P.xf_prev);
            if (P.right_part<P.parts.size())
                place(P.right_part,P.parts.size(),P.right_lo,P.right_hi,P.remains.right,P.right_prev);
            if (P.moved) changed = true;
        } else for (CastleMeshGpu& g : P.parts) g.xf_prev = g.xf;
        ++i;
    }
    });
    // ---- what the session has that is not here: brought back when the eye comes near (twice a second)
    if ((R.scan_t -= dt) <= 0.0f) {
        R.scan_t = 0.5f;
        prop_break::session().each([&](uint32_t id, const prop_break::State& st) {
            if (st.phase == Phase::Intact) return;
            for (const auto& P : R.pieces) if (P.id == id) return;
            roadside::Item it;
            if (!roadside::item(id, it)) return;
            const glm::vec3 at = st.rest_known ? st.rest_p : it.o;
            if (glm::distance(glm::vec2(at.x, at.z), glm::vec2(eye.x, eye.z)) > kBring) return;
            if (RoadBreakState::piece_of(R, id, true)) changed = true;
        });
    }
    // (a chunk whose things were put on the ground again - the region tiles came in: one a frame, no hitch)
    if (!R.remake_slow.empty()) { R.remake.push_back(R.remake_slow.back()); R.remake_slow.pop_back(); }
    // ---- the roadside's chunks that lost or got back something
    if (!R.remake.empty()) {
        std::sort(R.remake.begin(), R.remake.end());
        R.remake.erase(std::unique(R.remake.begin(), R.remake.end()), R.remake.end());
        for (int ch : R.remake) {
            bool loaded = false;
            for (const auto& c : eng.hw_chunks_) loaded = loaded || c.first == ch;
            if (loaded) hw_chunk_remake(ch);          // (not loaded: it is made without it when it is)
        }
        R.remake.clear();
    }
    if (changed) ++eng.hw_gen_;          // (the ray-tracing structure takes the pieces where they are now: rt.cpp)
    if (log_on() && eng.frame_number_ % 600 == 0 && !R.pieces.empty())
        log::infof("[break] %zu pieces drawn (%zu things touched this session, %zu fallen); breaks: %d by cars, %d by shots, %d by blasts, %d told by others",
                   R.pieces.size(), prop_break::session().size(), prop_break::session().fallen(), R.n_car, R.n_shot, R.n_blast, R.n_told);
}

// What a bolt meets, for its sparks (impact_sparks.h): the plastic posts chip, the bales are straw, a lamp's head is
// glass; signs, boards and lamp poles are steel.
static impact_sparks::Mat struck_material(Kind k, int part) {
    if (k==Kind::StopGlass) return impact_sparks::Mat::Glass;
    if (k==Kind::Pickets || k==Kind::StopBench) return impact_sparks::Mat::Wood;
    if (k == Kind::MarkerPost || k == Kind::ReflectorPost || k == Kind::Cone || k == Kind::WheelieBin) return impact_sparks::Mat::Plastic;
    if (k == Kind::Bale || k == Kind::StrawBale) return impact_sparks::Mat::Earth;
    if (k == Kind::Crate || k == Kind::Pallet || k == Kind::Hoarding || k == Kind::FencePanel || k == Kind::FlagPole) return impact_sparks::Mat::Wood;
    if (k == Kind::LightPole) return part == 0 ? impact_sparks::Mat::Wood : impact_sparks::Mat::Metal;
    if (k == Kind::LampPost && part == 2) return impact_sparks::Mat::Glass;
    return impact_sparks::Mat::Metal;
}

// Clip the step before testing scenery and people beyond the shelter.
// The impact itself waits until the nearer tests have had their turn.
void RoadFurnitureSys::shelter_trace(glm::vec3 from, glm::vec3 step, roadside::stops::Hit& hit) const {
    if (off() || !globe::current().home || roadside::stops::items.empty()) return;
    const auto mid=from+step*.5f;
    const float reach=glm::length(step)*.5f+4.f;
    roadside::stops::nearby(mid,reach,[&](const roadside::Item& it) {
        if (roadside::stops::standing(it.id))
            roadside::stops::consider(hit,it.id,frame_of(it),from,step);
    });
    if (eng.rbreak_) for (const auto& p:eng.rbreak_->pieces) {
        if (prop_break::source_of(p.id)==Source::Shelter && glm::distance(mid,glm::vec3(p.xf[3]))<reach+2.f)
            roadside::stops::consider(hit,p.id,p.xf,from,step);
    }
}

// A decal stays in the assembly frame across the handoff to a moving
// physics body. Don't leave marks hanging in mid-air while it's streamed out.
bool RoadFurnitureSys::shelter_pose(uint32_t id, glm::mat4& world) const {
    if (!globe::current().home) return false;
    if (roadside::stops::standing(id)) {
        const auto* it=roadside::stops::find(id);
        if (!it) return false;
        world=frame_of(*it);
        return true;
    }
    if (eng.rbreak_) for (const auto& p:eng.rbreak_->pieces) if (p.id==id) {
        world=p.xf;
        return true;
    }
    return false;
}

// A bolt's way since the last physics step (from a, along seg): the nearest breakable thing it meets before
// t_best (0..1 of seg) - a post, a plate, a lamp's head, a loose piece. What it does to it; t_best is moved there.
bool RoadFurnitureSys::rbreak_bolt(glm::vec3 a, glm::vec3 seg, float& t_best, uint8_t* mat, float scale, const roadside::stops::Hit& shelter_hit) {
    if (off() || !globe::current().home) return false;
    if (!eng.rbreak_) eng.rbreak_ = new RoadBreakState();
    RoadBreakState& R = *eng.rbreak_;
    const float len = glm::length(seg);
    if (len < 1e-5f) return false;
    if (RoadBreakState::tyres_bolt(eng, a, seg, t_best, mat)) return true;      // (a tyre of the race track's walls: tyre_walls.cpp)
    // what is hit: thing, which part (0 post, 1 plate, 2 head, 3 a loose piece's box), where in its own frame
    // (the road's boxes the bolt was tested against first are thicker than the posts - a car's corner must not pass
    //  them between two steps: what is within 30 cm behind that is still this one's)
    float tb = std::min(t_best + 0.3f / len, 2.0f); uint32_t hid = 0; int part = -1; glm::vec3 lp(0.0f), ld(0.0f); roadside::Item hit_it;
    bool hit_right=false;
    if (const auto* it=roadside::stops::find(shelter_hit.id); it && t_best>1.f) {
        // The clipped segment now ends exactly on this face.
        tb=1.f; hid=shelter_hit.id;
        hit_it=*it;
        lp=shelter_hit.point;
        ld=shelter_hit.incoming;
    }
    auto test = [&](const roadside::Item& it, const glm::mat4& xf, bool piece_boxes, const std::vector<PhysicsWorld::StaticBox>* boxes, float right_cut=0.f) {
        if (prop_break::source_of(it.id)==Source::Shelter) return;
        const glm::mat4 inv = glm::inverse(xf);
        const glm::vec3 la(inv * glm::vec4(a, 1.0f)), lsg(inv * glm::vec4(seg, 0.0f));
        auto one = [&](glm::vec3 c, glm::vec3 h, int what) {
            const float t = roadside::seg_box(la, lsg, c, h);
            if (t < tb) { tb = t; hid = it.id; part = what; lp = la + lsg * t; ld = lsg / len; hit_it = it; hit_right=right_cut>0; }
        };
        if (right_cut>0) {
            const auto box=prop_break::timber_box(it.plate_c,it.plate_h,right_cut,true);
            one(box.center,box.half_extents,1);
            return;
        }
        if (piece_boxes && boxes) {
            for (const auto& b : *boxes) one(b.center, b.half_extents, b.half_extents.x > 0.1f || b.half_extents.z > 0.1f ? 1 : 0);
            return;
        }
        for (int k = 0; k < it.posts; ++k) one(glm::vec3(it.post_x[k], 0.5f * (it.post_y0 + it.post_y1), 0.0f), glm::vec3(it.post_r, 0.5f * (it.post_y1 - it.post_y0), it.post_r), 0);
        if (it.plate_h.x > 0.0f) one(it.plate_c, it.plate_h, 1);
        if (it.head_h.x > 0.0f) one(it.head_c, it.head_h, 2);
        if (it.kind == Kind::LampPost) one(glm::vec3(0.0f, it.post_y1, 1.2f), glm::vec3(0.05f, 0.04f, 1.2f), 0);
    };
    R.scratch.clear();
    roadside::items_near(a + 0.5f * seg, 0.5f * len + 4.0f, R.scratch);
    for (const roadside::Item& it : R.scratch)
        if (prop_break::session().phase(it.id) == Phase::Intact) test(it, frame_of(it), false, nullptr);
    for (const auto& P : R.pieces) {
        const auto mid=a+.5f*seg;
        if (glm::distance(glm::vec3(P.xf[3]),mid)<=.5f*len+10.f)
            test(P.it, P.xf, !P.boxes.empty(), &P.boxes);
        if (P.remains.damage.cut>0 && glm::distance(glm::vec3(P.remains.right[3]),mid)<=.5f*len+10.f)
            test(P.it,P.remains.right,false,nullptr,P.remains.damage.cut);
    }
    if (!hid) return false;
    t_best = tb;
    ++R.n_shot;
    const Kind k = hit_it.kind;
    const bool shelter=prop_break::source_of(hid)==prop_break::Source::Shelter;
    if (mat) *mat=uint8_t(shelter ? shelter_hit.material : struck_material(k,part));
    prop_break::State& st = prop_break::session().at(hid);
    const auto o=shelter ? stop_damage::strike(prop_break::session(),hid,lp,shelter_hit.normal,shelter_hit.lamp,scale)
                         : prop_break::shot(st,k,part==0,part==2);
    if (shelter) {
        if (k!=Kind::StopGlass) {
            Decal d;
            d.shelter=hid;
            d.mark=bullet_mark::make(lp,shelter_hit.normal,ld,bullet_mark::Surface(shelter_hit.material),
                                     scale,frand(eng.spawn_rng_state_));
            // Don't project through a thin board onto the pane behind it.
            d.mark.y=shelter_hit.normal*.018f;
            eng.sys<CombatSys>().add_impact_decal(d);
        }
        if (log_on()) log::infof("[break] shelter %u %s hit at (%.3f %.3f %.3f), material %u",
            stop_damage::index(hid),stop_damage::mounts[stop_damage::part(hid)].name,
            lp.x,lp.y,lp.z,unsigned(shelter_hit.material));
    }
    RoadBreakState::Piece* P = nullptr;
    for (auto& q : R.pieces) if (q.id == hid) P = &q;
    const glm::vec3 wdir = glm::normalize(seg);
    if (o.dark) {
        const int ch = roadside::road_chunk_of(hid);
        if (ch >= 0) R.remake.push_back(ch);
        if (eng.net_ && eng.net_->role() != net::Role::Off && eng.net_->role() != net::Role::Solo) {
            prop_break::Told t; t.id = hid; t.why = 3;
            net::Event e{}; e.kind = net::Event::PropBreak; e.from = eng.net_->id(); prop_break::pack(t, e.to, e.a, e.b, e.v); eng.net_->send_event(e);
        }
        if (gpup::on()) {      // (its glass and the lamp's last light)
            gpup::Burst b; b.kind = gpup::Debris; b.count = 14; b.pos = a + seg * tb; b.pos_jit = glm::vec3(0.1f);
            b.vel = glm::vec3(0.0f, -1.0f, 0.0f) + wdir * 1.5f; b.cone = 0.9f; b.speed_jit = 0.6f; b.size = 0.012f; b.size_jit = 0.5f;
            b.life = 2.0f; b.color = glm::vec3(0.75f, 0.78f, 0.80f); b.floor_y = eng.sample_terrain_height(b.pos.x, b.pos.z);
            gpup::emit(b);
        }
        if (log_on()) log::infof("[break] lamp %u shot dark", hid);
        return true;
    }
    if (o.hole && part == 1) {
        prop_break::Hole h; h.p = lp; h.n = glm::vec3(0.0f, 0.0f, ld.z < 0.0f ? 1.0f : -1.0f);       // (came in by the face it is moving against)
        prop_break::session().add_hole(hid, h);
    }
    if (st.phase == Phase::Fallen) {
        if (P && eng.physics_) {
            const auto body=hit_right ? P->right_body:P->body;
            if (body) eng.physics_->apply_impulse(body,wdir*prop_break::kBullet*(shelter ? scale*scale : 1.f));
        }
        return true;
    }
    if (o.falls) {
        // weakened through: it goes over the way it was shot, slowly
        const float m = prop_break::spec(k).mass;
        const glm::vec3 v = wdir * (prop_break::kBullet / m);
        const glm::vec3 flat = glm::normalize(glm::vec3(wdir.x, 0.0f, wdir.z) + glm::vec3(1e-4f));
        RoadBreakState::fall(eng, hid, v, glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), flat) * 0.6f, 1, true, "shot through", a + seg*tb);
        return true;
    }
    // a plate that swings: the sign stands loose from now on, kicked by the bullet about its foot and its post
    if (swings(k)) {
        if (prop_break::session().loosen(hid)) {
            const int ch = roadside::road_chunk_of(hid);
            if (ch >= 0) R.remake.push_back(ch);
            P = RoadBreakState::piece_of(R, hid, true);
        }
        const glm::vec3 J = ld * prop_break::kBullet;                          // own frame
        const glm::vec3 foot(hit_it.posts == 1 ? hit_it.post_x[0] : 0.0f, hit_it.post_y0, 0.0f);
        const glm::vec3 L = glm::cross(lp - foot, J);                          // angular impulse about the foot
        const float twist = hit_it.posts == 1 ? glm::cross(glm::vec3(lp.x - foot.x, 0.0f, lp.z), J).y : 0.0f;
        prop_break::swing_kick(st.swing, k, glm::vec2(L.x, L.z), twist);
        st.lean += glm::vec2(L.x, L.z) * 0.0004f;                              // (bent a little for good by each)
        st.lean = glm::clamp(st.lean, glm::vec2(-0.12f), glm::vec2(0.12f));
    }
    return true;
}

// A blast at `pos` of reach `radius`: what stands within it goes over, away from it - a lamp only close by.
void RoadFurnitureSys::rbreak_blast(glm::vec3 pos, float radius) {
    if (off() || !globe::current().home || radius <= 0.0f) return;
    RoadBreakState::tyres_blast(eng, pos, radius);      // (the race track's tyre walls: tyre_walls.cpp)
    if (!eng.rbreak_) eng.rbreak_ = new RoadBreakState();
    RoadBreakState& R = *eng.rbreak_;
    R.scratch.clear();
    roadside::items_near(pos, radius * 1.2f, R.scratch);
    for (const roadside::Item& it : R.scratch) {
        if (prop_break::session().phase(it.id) == Phase::Fallen) continue;
        const glm::vec3 mid = it.o + glm::vec3(0.0f, it.com_h, 0.0f);
        const float d = glm::distance(mid, pos);
        const float reach = radius * (it.kind == Kind::LampPost || it.kind == Kind::SignBoard ? 0.45f : 0.9f);
        if (d > reach) continue;
        const float s = 1.0f - d / reach;
        glm::vec3 away = mid - pos; away.y = std::max(away.y, 0.0f);
        away = glm::length(away) > 1e-3f ? glm::normalize(away + glm::vec3(0.0f, 0.35f, 0.0f)) : glm::vec3(0.0f, 1.0f, 0.0f);
        // (a blast's push grows with the face it meets and falls with the mass: up to 9 m/s for a light post)
        const float v = std::min(9.0f, 9.0f * s * std::sqrt(10.0f / std::max(prop_break::spec(it.kind).mass, 1.0f)) + 1.0f);
        ++R.n_blast;
        RoadBreakState::fall(eng, it.id, away * v, glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), glm::normalize(glm::vec3(away.x, 0.0f, away.z) + glm::vec3(1e-4f))) * (2.0f * s), 2, true, "a blast");
    }
}

// Another machine says something fell (or a lamp went dark): the same here, from how it left there.
void RoadFurnitureSys::rbreak_told(uint32_t to, const float* a, const float* b, float v, uint32_t from) {
    if (off()) return;
    if (eng.net_ && from == eng.net_->id()) return;
    if (net::prop_rest(to)) {
        const uint32_t id=to & ~net::kRestFlag;
        glm::vec3 centre;
        glm::quat rotation;
        if (!eng.net_ || eng.net_->role()!=net::Role::Client || !net::read_pose(a,b,v,centre,rotation) ||
            prop_break::session().phase(id)!=Phase::Fallen) return;
        if (eng.rbreak_ && eng.physics_) for (auto& P:eng.rbreak_->pieces) if (P.id==id) {
            if (P.body) {eng.physics_->remove_body(P.body); P.body=0;}
            if (!P.right_body) eng.rbreak_->release_ground(P,eng.physics_.get());
            break;
        }
        prop_break::session().rest(id,centre,rotation);
        if (log_on()) log::infof("[break] host rest %u at %.2f %.2f %.2f",id,double(centre.x),double(centre.y),double(centre.z));
        return;
    }
    if (tyre_wall::is_tyre(to)) { RoadBreakState::tyres_told(eng, to, a, b, v, from); return; }      // (the tyre walls' word: tyre_walls.cpp)
    if (prop_break::is_set(to)) {
        if (!eng.rbreak_) eng.rbreak_ = new RoadBreakState();
        if (roadside::apply_set(to,eng.rbreak_->remake))
            for (auto* c:eng.jeep_all_) if (c) c->obst_sig=~size_t(0);
        return;
    }
    prop_break::Told t;
    if (!prop_break::unpack(to, a, b, v, t)) return;
    if (!eng.rbreak_) eng.rbreak_ = new RoadBreakState();
    RoadBreakState& R = *eng.rbreak_;
    ++R.n_told;
    if (t.why == 3) {
        prop_break::State& st = prop_break::session().at(t.id);
        if (!st.dark) { st.dark = true; const int ch = roadside::road_chunk_of(t.id); if (ch >= 0) R.remake.push_back(ch); }
        return;
    }
    // (on another chart, or far away, it is only noted: it falls here, unseen, and is brought back lying at its foot)
    roadside::Item it;
    if (!globe::current().home || !roadside::item(t.id, it) || glm::distance(glm::vec2(it.o.x, it.o.z), glm::vec2(eng.player_.eye_position().x, eng.player_.eye_position().z)) > kKeep) {
        if (prop_break::session().fall(t.id) && roadside::road_chunk_of(t.id) >= 0) R.remake.push_back(roadside::road_chunk_of(t.id));
        walk_box_off(eng.world_.aabbs, t.id, eng.physics_.get(), eng.lamp_lights_);
        if (roadside::is_track(t.id)) for (JeepState* c : eng.jeep_all_) if (c) c->obst_sig = ~size_t(0);
        return;
    }
    RoadBreakState::fall(eng, t.id, t.v, t.spin, t.why, false, "told by another machine",{},false,t.cut);
}

// A LATE JOINER (2026-12-05 review; engine/net/join_state.h, protocol 39): every Event PropBreak of the session was
// before he came, so the host tells him what fell (and where it lies) and which lamps went dark.
void RoadFurnitureSys::rbreak_join_collect(join_state::Extra& x) const {
    prop_break::session().each([&](uint32_t id, const prop_break::State& st) {
        if (!prop_break::known_source(prop_break::source_of(id)) || (st.phase != prop_break::Phase::Fallen && !st.dark)) return;      // (the tyre walls are the host's: tyre_walls.cpp)
        join_state::Prop p; p.id = id; p.fallen = st.phase == prop_break::Phase::Fallen; p.dark = st.dark;
        p.rest_known = p.fallen && st.rest_known; p.p = st.rest_p; p.q = st.rest_q;
        x.props.push_back(p);
    });
    prop_break::session().each_set([&](uint32_t id) {
        if (id) x.props.push_back(join_state::Prop{id});
    });
}
void RoadFurnitureSys::rbreak_join_apply(const join_state::Extra& x) {
    if (off() || x.props.empty()) return;
    if (!eng.rbreak_) eng.rbreak_ = new RoadBreakState();
    RoadBreakState& R = *eng.rbreak_;
    size_t fell = 0, dark = 0;
    for (const join_state::Prop& p : x.props) {
        if (prop_break::is_set(p.id)) {
            if (roadside::apply_set(p.id,R.remake))
                for (auto* c:eng.jeep_all_) if (c) c->obst_sig=~size_t(0);
            continue;
        }
        if (!prop_break::known_source(prop_break::source_of(p.id))) continue;
        const int ch = roadside::road_chunk_of(p.id);
        if (p.fallen) {
            // (as one told far away: noted, its box out of the way, brought back lying where the host has it)
            if (p.rest_known && std::isfinite(p.p.x + p.p.y + p.p.z)) prop_break::session().rest(p.id, p.p, p.q);
            if (prop_break::session().fall(p.id)) { ++fell; if (ch >= 0) R.remake.push_back(ch); }
            walk_box_off(eng.world_.aabbs, p.id, eng.physics_.get(), eng.lamp_lights_);
            if (roadside::is_track(p.id)) for (JeepState* c : eng.jeep_all_) if (c) c->obst_sig = ~size_t(0);
        } else if (p.dark) {
            prop_break::State& st = prop_break::session().at(p.id);
            if (!st.dark) { st.dark = true; ++dark; if (ch >= 0) R.remake.push_back(ch); }
        }
    }
    log::infof("[roadside] joined late: %zu things fallen and %zu lamps dark in this session, as the host has them", fell, dark);
}

}  // namespace vibe
