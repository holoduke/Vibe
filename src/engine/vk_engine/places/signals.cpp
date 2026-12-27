// TRAFFIC LIGHTS (2026-12-02, the owner: "huge traffic jam at the entrance of the skyscraper ... what about
// traffic lights. Real working ones").
//
// The T junction of the tower's side road with the south highway was run on give-way rules alone: a left
// turn out across one lane into the other, among commuters, lorries and ambulances that each drive by their
// own system. One car caught half across was enough to lock the junction for good. Lights take the
// decision away from the cars: only one stream moves at a time.
//
//   THE MODEL    tools/signal/make_signal.py (Blender) -> assets/signal: a pole with a mast arm over the
//                lane and two heads; the three lit lenses are parts of their own - the one that is on is drawn.
//   WHO DECIDES  the traffic centre (npc/traffic_centre.h): it measures the queues from the one space of all
//                vehicles and gives each stream the green it needs; it clears the middle before the next green
//                and gives a siren its way. Here: where the lights stand, their models, and the bars.
//   WHO STOPS    every system looks for what stands on its way. A red light is a low bar across the lane at
//                the stop line: given to the traffic and the commuters with the players' cars (npc::Obstacle)
//                and put in the one space of all vehicles (npc/vehicle_space.h) for the lorries and the
//                ambulances - they brake for it and queue behind it as behind a car that stands. It is put
//                down only where nothing stands on the line (a car over it when the light changes drives on).
//                Players are not held by it.
// VIBE_NO_SIGNALS=1: none. VIBE_LOG_SIGNALS=1: every change of the lights. VIBE_LOG_TRAFFIC=1: the centre's
// report, every 30 s.
#include "engine/resource.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/tower.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/systems/doors.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/server_world.h"
#include "engine/highway.h"
#include "engine/vk_engine/road_tone.h"
#include "engine/log.h"
#include "npc/npc.h"
#include "npc/traffic_centre.h"
#include "npc/crossing.h"
#include "engine/place_marks.h"
#include "engine/place_package.h"
#include "engine/paint.h"
#include "engine/world_places.h"
#include "npc/vehicle_space.h"
#include "engine/road_signs.h"
#include "engine/signal_plan.h"
#include "engine/hotel_paint.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace vibe {

void dress_group(game::LevelMesh& m, const std::string& name);       // rocket.cpp: a model part's material
std::vector<place_marks::Mark> place_marks_read(const char* uri, glm::vec3 base);      // places/crossings.cpp
std::vector<place_marks::Mark> depot_arm_marks();                                       // places/crossings.cpp
void crossings_setup();
void crossings_obstacles(std::vector<npc::Obstacle>& obs);
void crossings_report(float dt);

namespace {
struct Sig {
    glm::vec3 foot{0.0f};     // the pole's foot
    float     yaw = 0.0f;     // the way the traffic it faces drives (as a View's)
    glm::vec3 bar{0.0f};      // the bar's middle (2 m past the stop line, in the lane)
    int       junction = 0, approach = 0;      // the centre's
    bool      barred = false;
    float     half_w = 0.5f;   // the bar's half width
};
// A walkers' head at a junction's zebra (the mall's): red or green with the junction's phase (npc/crossing.h cx_walk_green).
struct Ped { glm::vec3 foot{0.0f}; int junction = 0; size_t body = 0, lamp = 0; glm::mat4 xf{1.0f}; uint32_t walk = npc::kCxWalkSide; };      // (body: its parts in sig_pole_; lamp: red, then green, in sig_lamp_ - after every light's)
// A second head of an approach on another pole (the mall's far way: its head on the far verge, this one on the corner
// past the mouth). Shown only - the approach's own head lays the bar.
struct Rep { glm::vec3 foot{0.0f}; int junction = 0, approach = 0; size_t body = 0, lamp = 0; glm::mat4 xf{1.0f}; };
struct Signals {
    std::vector<Ped> peds;
    std::vector<Rep> reps;
    bool tried = false;
    std::vector<Sig> sigs;
    signal_plan::T tower;      // (the tower's T as planned from its junction record; zebra.on: the crossing over its mouth)
    int tower_junction = -1;
    float tower_zebra_y = 0.0f;
    npc::TrafficCentre& centre = srv_world().centre;      // (the server module's world: its Server steps it on the host, a client is told its phases - src/server)
    float dt = 0.0f, t_report = 0.0f;
    std::vector<int> last;      // (per junction: its phase and stage as last logged)
    int light(const Sig& s) const { return centre.light(s.junction, s.approach); }      // 0 green, 1 amber, 2 red
};
Signals& S() { static Signals s; return s; }
bool sig_off() { static const bool off = std::getenv("VIBE_NO_SIGNALS") != nullptr; return off; }
// The bar is narrow and in the outer half of its lane: whoever drives in that lane meets it, and the lane beside it
// stays free (a commuter brakes for what lies within its half width + the thing's + 0.3 m of its path: a bar as
// wide as the lane stopped the cars turning in past it, in the other lane - the junction locked again).
constexpr float kBarW = 0.5f;
uint32_t bar_key(size_t k) { return npc::vs_key(npc::VSys::None, 0xFFF000u + uint32_t(k)); }
}  // namespace

// Once the roads are there: where the lights stand, and their models.
void RoadFurnitureSys::signals_setup() {
    Signals& G = S();
    if (G.tried) return;
    float len = 0.0f, lo = 0.0f, hi = 0.0f, steep = 0.0f; int bl = -1;
    if (!highway::south_highway(len, lo, hi, steep, bl) || highway::road_line("tower") < 0) return;
    G.tried = true;
    const std::vector<glm::vec3>& B = highway::line_points(bl);
    const std::vector<glm::vec3>& T = highway::line_points(highway::tower_road_line());
    if (B.size() < 8 || T.size() < 8) return;
    auto xz = [](glm::vec3 p) { return glm::vec2(p.x, p.z); };
    // the junction: the highway's point nearest the side road's end at it
    float df = 1e30f, db = 1e30f;
    for (const glm::vec3& p : B) { df = std::min(df, glm::distance(xz(p), xz(T.front()))); db = std::min(db, glm::distance(xz(p), xz(T.back()))); }
    const bool t_front = df <= db;
    const glm::vec3 t_end = t_front ? T.front() : T.back();
    size_t bi = 0; float bd = 1e30f;
    for (size_t i = 0; i < B.size(); ++i) { const float d = glm::distance(xz(B[i]), xz(t_end)); if (d < bd) { bd = d; bi = i; } }
    bi = std::clamp<size_t>(bi, 1, B.size() - 2);
    glm::vec2 jc = xz(B[bi]);
    glm::vec2 d_sb = glm::normalize(xz(B[bi + 1]) - xz(B[bi - 1]));
    if (d_sb.y < 0.0f) d_sb = -d_sb;                                   // (southbound: toward +z)
    auto right_of = [](glm::vec2 f) { return glm::vec2(-f.y, f.x); };
    // the side road: its point 11 m from the highway's middle, and the way out along it
    glm::vec2 t_at = xz(t_end), t_dir(1.0f, 0.0f);
    for (size_t k = 0; k < T.size(); ++k) {
        const glm::vec3& p = t_front ? T[k] : T[T.size() - 1 - k];
        if (glm::distance(xz(p), jc) >= 11.0f) { t_at = xz(p); t_dir = glm::normalize(jc - xz(p)); break; }
    }
    // (2026-12-11, agent "jx": THE JUNCTION RECORD says where the T is - engine/signal_plan.h. The highway's nearest 8 m
    //  point, above, lay up to 4 m along the highway from where the side road really meets it: the two stop lines stood
    //  unevenly about the mouth, the corner posts beside it. The search above is only for a build without the record,
    //  VIBE_NO_SIDE_MOUTH. With the road's pavements - home.signs `walk` - the plan has the crossing over the mouth too.)
    G.tower = signal_plan::T{};
    signal_plan::T6 hotel;
    bool planned = false;
    {
        highway::Junction M;
        float walk = 0.0f;
        if (!std::getenv("VIBE_NO_ROAD_WALKS")) {      // (no pavements laid: no dropped kerbs, no crossing)
            std::ifstream f(res::where("asset:world/home.signs"), std::ios::binary);
            std::stringstream ss; ss << f.rdbuf();
            road_signs::Rules R;
            if (f && road_signs::parse(ss.str(), R, nullptr)) for (const road_signs::RoadRule& rr : R.roads) if (rr.name == "tower_road") walk = rr.walk;
        }
        if (signal_plan::mouth_of(highway::tower_road_line(), M)) {
            // (2026-12-27: two lanes each way in, six lights - engine/hotel_junction.h)
            hotel = signal_plan::plan_lanes(M, hotel_junction::kInner, hotel_junction::kOuter, walk, hotel_junction::kWiden, hotel_junction::kMainBack);
            G.tower = hotel.t;
            planned = true;
            log::infof("[signals] the tower's T by its junction record: J (%.1f, %.1f), %.1f m along the highway from its nearest point; the side road's stop line %.1f m from J%s",
                       double(G.tower.jc.x), double(G.tower.jc.y), double(glm::dot(G.tower.jc - jc, G.tower.d_sb)), double(glm::dot(G.tower.app[2].stop - G.tower.jc, G.tower.out)),
                       G.tower.zebra.on ? ", behind the crossing over its mouth" : "");
            jc = G.tower.jc; d_sb = G.tower.d_sb; t_dir = -G.tower.out; t_at = jc + G.tower.out * signal_plan::kSideBack;
        }
    }
    auto load = [&](const char* file, std::vector<CastleMeshGpu>& out) {
        for (auto& g : game::load_mesh_groups(file)) {
            dress_group(g.mesh, g.name);
            std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(g.mesh) };
            eng.sys<PackagesSys>().build_mesh_part_blas(one);
            out.push_back(one[0]);
        }
    };
    // THE CORNERS (2026-12-02, the owner: "the exit to the main road nicer"): marker posts round both corners of the
    // mouth, and a parking sign with an arrow before the junction on each side of the highway. (Tried and
    // dropped: a sheet of asphalt over the mouth with rounded corners, as the ramps have - lying on the road the
    // field draws it read as a patch: matt beside the road's sheen, a lip along its edge. The road's own drawing
    // stays.)
    {
        std::vector<CastleMeshGpu> post, sign_r, sign_l;
        load("assets/signal/post.mesh", post);
        load("assets/signal/psign_r.mesh", sign_r);
        load("assets/signal/psign_l.mesh", sign_l);
        auto put = [&](const std::vector<CastleMeshGpu>& parts, glm::vec2 at, glm::vec2 f, float solid_r) {      // (f: the way its traffic drives)
            const glm::vec3 o(at.x, eng.sys<CarGroundSys>().people_ground(at.x, at.y), at.y), fw3(f.x, 0.0f, f.y), rt3(-f.y, 0.0f, f.x);
            const glm::mat4 M(glm::vec4(rt3, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fw3, 0.0f), glm::vec4(o, 1.0f));
            for (CastleMeshGpu g : parts) { g.xf = g.xf_prev = M; g.bmin = o - glm::vec3(2.5f, 0.5f, 2.5f); g.bmax = o + glm::vec3(2.5f, 5.0f, 2.5f); eng.sig_dress_.push_back(g); }
            if (solid_r > 0.0f && !parts.empty()) eng.world_.aabbs.push_back({ o - glm::vec3(solid_r, 0.0f, solid_r), o + glm::vec3(solid_r, 3.2f, solid_r) });
        };
        const glm::vec2 u = t_dir, pu(-u.y, u.x);                       // the side road: toward the highway, and across it
        glm::vec2 n = right_of(d_sb); if (glm::dot(n, -u) < 0.0f) n = -n;      // the highway's side the road comes from
        const float un = glm::dot(u, n);
        if (std::abs(un) > 0.3f) {
            // (with pavements round the corners - road_walk.h - the kerb marks them: no posts, which stood on the footway)
            if (!G.tower.zebra.on) for (float s : { -1.0f, 1.0f }) {
                // the corner of the two verges (2.4 m off each road's asphalt: the asphalt flares in the corners), and five posts round it
                const glm::vec2 q = t_at + pu * ((3.0f + 2.4f) * s);
                const glm::vec2 C = q + u * ((highway::kPaved + 2.4f - glm::dot(q - jc, n)) / un);
                const glm::vec2 a = d_sb * (glm::dot(d_sb, pu * s) > 0.0f ? 1.0f : -1.0f), b = -u;
                for (int i = -2; i <= 2; ++i) {
                    const glm::vec2 p = i < 0 ? C + a * (2.6f * float(-i)) : C + b * (2.6f * float(i));
                    put(post, p, i < 0 ? -a : u, 0.0f);
                }
            }
            // the signs: 45 m before the junction, on the right-hand verge of each way
            // (2026-12-27: before the lanes divide, where the highway begins to widen - and clear of it)
            for (float s : { -1.0f, 1.0f }) {
                constexpr float back = hotel_junction::kFull + hotel_junction::kTaper * 0.5f;
                glm::vec2 t; const float u = cm_u_near(B, jc) + (glm::dot(xz(B.back()) - xz(B.front()), d_sb) > 0.0f ? s : -s) * back;
                const glm::vec2 c = xz(cm_at(B, u, t)), f = glm::dot(t, d_sb) * -s > 0.0f ? t : -t;
                put(s < 0.0f ? sign_r : sign_l, c + right_of(f) * (highway::kPaved + hotel_junction::widen(back) + 2.2f), f, 0.12f);
            }
        }
    }
    if (sig_off()) return;
    std::vector<CastleMeshGpu> proto, lamp[3], line;
    load("assets/signal/stopline.mesh", line);
    // THE STOP LINES ARE PAINT (2026-12-11, engine/paint.h): a stripe 0.45 m deep across the lane, laid with the lights and
    // projected onto the road by render/paint.cpp; the old 1 m model stretched over the road only with VIBE_NO_PAINT=1.
    const bool paint_lines = !(std::getenv("VIBE_NO_PAINT") && std::atoi(std::getenv("VIBE_NO_PAINT")) != 0);
    std::vector<paint::Item> stop_paint;
    auto stop_line = [&](glm::vec2 c, glm::vec3 fw, glm::vec3 rt, float w) {
        paint::Item it;
        it.kind = paint::Kind::kLine;
        paint::colour_named("white", it.colour);
        const glm::vec3 m(c.x, eng.sys<CarGroundSys>().people_ground(c.x, c.y), c.y);
        it.pts = { m + fw * 0.225f - rt * (0.5f * w), m + fw * 0.225f + rt * (0.5f * w) };
        it.width = 0.45f;
        stop_paint.push_back(it);
    };
    load("assets/signal/signal.mesh", proto);
    load("assets/signal/lamp_r.mesh", lamp[0]);
    load("assets/signal/lamp_y.mesh", lamp[1]);
    load("assets/signal/lamp_g.mesh", lamp[2]);
    if (proto.empty() || lamp[0].empty() || lamp[1].empty() || lamp[2].empty()) { log::warnf("[signals] assets/signal is incomplete - no traffic lights"); return; }
    // A T JUNCTION WITH LIGHTS: a highway (d_sb: its southbound way) and a side road coming in (t_at: its point 11 m
    // from the middle, t_dir: toward it; side_lane: its lanes' distance from its middle); `group`: the phase of each
    // approach - southbound, northbound, out of the side road.
    static const char* an[3] = { "southbound", "northbound", "side road" };
    // Resolve once before creating either a mesh or a collider. Never move
    // the stop line, AI bar or phase to accommodate roadside furniture.
    auto site = [&](glm::vec2 p, glm::vec2 f, glm::vec2 out, bool walk = false) {
        const auto q = signal_plan::site(p,f,out,walk);
        if (!q) log::warnf("[signals] no clear verge at (%.2f, %.2f)", p.x, p.y);
        else if (*q != p) log::infof("[signals] moved a post off paving (%.2f, %.2f) -> (%.2f, %.2f)", p.x,p.y,q->x,q->y);
        return q;
    };
    // `ins`: each approach's stop line (the lane's middle there), its way, its pole - southbound, northbound, out of the side road.
    // `turner` (-1: none): the approach whose turn into the side road crosses the oncoming lane - it gets the protected turn of the
    // shopping centre's lights (npc/crossing.h: the main road, that way alone, the side road).
    auto junction = [&](const char* name, glm::vec2 jc, signal_plan::Approaches ins, const int (&group)[3], int turner = -1) {
    for (auto& in : ins) {
        const auto q = site(in.foot,in.f,right_of(in.f));
        if (!q) return -1;
        in.foot = *q;
    }
    npc::TcJunction J; J.name = name; J.centre = jc; J.box_r = 10.0f; J.n_phase = 1 + std::max({ group[0], group[1], group[2] });
    for (int a = 0; a < 3; ++a) {
        npc::TcApproach A; A.name = an[a]; A.dir = ins[size_t(a)].f; A.phase = group[a];
        A.stop = ins[size_t(a)].stop;
        if (turner >= 0) {
            A.phase = a == 2 ? npc::kPhSide : npc::kPhMain;
            if (a == turner) { A.also = 1u << npc::kPhTurn; A.turn = npc::kPhTurn; }
            A.keep_clear = a < 2;
            J.n_phase = 3;
        }
        J.app.push_back(A);
    }
    const int ji = G.centre.add(J);
    int ai = 0;
    for (const signal_plan::Approach& in : ins) {
        Sig s;
        s.junction = ji; s.approach = ai++;
        const glm::vec2 r = right_of(in.f);
        const glm::vec2 lane_c = in.stop;
        const glm::vec2 foot = in.foot, bar = lane_c + r * 0.5f + in.f * 2.0f;      // (the bar: 1 m wide, in the lane's outer half - see kBarW)
        s.foot = glm::vec3(foot.x, eng.sys<CarGroundSys>().people_ground(foot.x, foot.y), foot.y);
        s.bar = glm::vec3(bar.x, eng.sys<CarGroundSys>().people_ground(bar.x, bar.y), bar.y);
        s.yaw = std::atan2(in.f.x, -in.f.y);
        // (the model: the traffic toward its -z, the arm toward -x - the lane lies left of the pole)
        const glm::vec3 fw(in.f.x, 0.0f, in.f.y), rt(r.x, 0.0f, r.y);
        const glm::mat4 M(glm::vec4(rt, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fw, 0.0f), glm::vec4(s.foot, 1.0f));
        auto place = [&](std::vector<CastleMeshGpu> parts) {
            for (CastleMeshGpu& g : parts) { g.xf = g.xf_prev = M; g.bmin = s.foot - glm::vec3(5.0f, 0.5f, 5.0f); g.bmax = s.foot + glm::vec3(5.0f, 7.0f, 5.0f); }
            return parts;
        };
        eng.sig_pole_.push_back(place(proto));
        // the stop line: painted across the lane (the model is 1 m wide)
        {
            const float w = in.lane * 2.0f - 0.3f;
            if (paint_lines) stop_line(lane_c, fw, rt, w); else {
            const glm::vec3 lp(lane_c.x, eng.sys<CarGroundSys>().people_ground(lane_c.x, lane_c.y) + 0.03f, lane_c.y);
            const glm::mat4 L(glm::vec4(rt * w, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fw, 0.0f), glm::vec4(lp, 1.0f));
            for (CastleMeshGpu g : line) { g.xf = g.xf_prev = L; g.bmin = lp - glm::vec3(3.0f, 0.5f, 3.0f); g.bmax = lp + glm::vec3(3.0f, 0.5f, 3.0f); eng.sig_dress_.push_back(g); }
            }
        }
        for (int k = 0; k < 3; ++k) eng.sig_lamp_.push_back(place(lamp[k]));      // (per light: red, amber, green)
        eng.world_.aabbs.push_back({ s.foot - glm::vec3(0.16f, 0.0f, 0.16f), s.foot + glm::vec3(0.16f, 6.2f, 0.16f) });      // (the pole is solid)
        log::infof("[signals] a light at (%.0f, %.1f, %.0f) for the %s, its stop line at (%.0f, %.0f)", s.foot.x, s.foot.y, s.foot.z,
                   an[s.approach], lane_c.x, lane_c.y);
        srv_world().lights.push_back({ s.foot, s.bar, s.yaw, s.junction, s.approach, false });      // (the same list, for the server module: light k is light k)
        G.sigs.push_back(std::move(s));
    }
    return ji;
    };
        // the walkers' head (no model in assets/signal: made here - a post, a head, a red and a green field)
        std::vector<CastleMeshGpu> ped_body, ped_lamp[2];
        {
            auto quad = [](game::LevelMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n) {
                const uint32_t i0 = uint32_t(m.verts.size());
                for (const glm::vec3& p : { a, b, c, d }) { m.verts.push_back({ p, n, p.x, p.y }); m.bmin = glm::min(m.bmin, p); m.bmax = glm::max(m.bmax, p); }
                const bool ok = glm::dot(glm::cross(b - a, c - a), n) > 0.0f;
                if (ok) m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 }); else m.idx.insert(m.idx.end(), { i0, i0 + 2, i0 + 1, i0, i0 + 3, i0 + 2 });
            };
            auto box = [&](game::LevelMesh& m, glm::vec3 lo, glm::vec3 hi) {
                quad(m, { lo.x, lo.y, hi.z }, { hi.x, lo.y, hi.z }, { hi.x, hi.y, hi.z }, { lo.x, hi.y, hi.z }, { 0, 0, 1 });
                quad(m, { lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { hi.x, hi.y, lo.z }, { lo.x, hi.y, lo.z }, { 0, 0, -1 });
                quad(m, { hi.x, lo.y, lo.z }, { hi.x, lo.y, hi.z }, { hi.x, hi.y, hi.z }, { hi.x, hi.y, lo.z }, { 1, 0, 0 });
                quad(m, { lo.x, lo.y, lo.z }, { lo.x, lo.y, hi.z }, { lo.x, hi.y, hi.z }, { lo.x, hi.y, lo.z }, { -1, 0, 0 });
                quad(m, { lo.x, hi.y, lo.z }, { hi.x, hi.y, lo.z }, { hi.x, hi.y, hi.z }, { lo.x, hi.y, hi.z }, { 0, 1, 0 });
                quad(m, { lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { hi.x, lo.y, hi.z }, { lo.x, lo.y, hi.z }, { 0, -1, 0 });
            };
            auto gpu = [&](game::LevelMesh& m, const char* mat, std::vector<CastleMeshGpu>& out) {
                dress_group(m, mat);
                std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(m) };
                eng.sys<PackagesSys>().build_mesh_part_blas(one);
                out.push_back(one[0]);
            };
            game::LevelMesh post, head, off, r, g;      // (local: x right, y up, the lenses look along +z)
            box(post, { -0.05f, 0.0f, -0.05f }, { 0.05f, 2.15f, 0.05f });
            box(head, { -0.17f, 2.15f, -0.09f }, { 0.17f, 2.87f, 0.09f });
            box(head, { -0.20f, 2.87f, -0.09f }, { 0.20f, 2.90f, 0.16f });      // (a hood)
            quad(off, { -0.12f, 2.54f, 0.092f }, { 0.12f, 2.54f, 0.092f }, { 0.12f, 2.80f, 0.092f }, { -0.12f, 2.80f, 0.092f }, { 0, 0, 1 });
            quad(off, { -0.12f, 2.22f, 0.092f }, { 0.12f, 2.22f, 0.092f }, { 0.12f, 2.48f, 0.092f }, { -0.12f, 2.48f, 0.092f }, { 0, 0, 1 });
            // (the red: a standing figure's block - head and body; the green: a striding one's - told apart by shape too)
            quad(r, { -0.05f, 2.72f, 0.096f }, { 0.05f, 2.72f, 0.096f }, { 0.05f, 2.79f, 0.096f }, { -0.05f, 2.79f, 0.096f }, { 0, 0, 1 });
            quad(r, { -0.07f, 2.55f, 0.096f }, { 0.07f, 2.55f, 0.096f }, { 0.07f, 2.70f, 0.096f }, { -0.07f, 2.70f, 0.096f }, { 0, 0, 1 });
            quad(g, { -0.03f, 2.40f, 0.096f }, { 0.05f, 2.40f, 0.096f }, { 0.05f, 2.47f, 0.096f }, { -0.03f, 2.47f, 0.096f }, { 0, 0, 1 });
            quad(g, { -0.06f, 2.31f, 0.096f }, { 0.06f, 2.31f, 0.096f }, { 0.08f, 2.39f, 0.096f }, { -0.04f, 2.39f, 0.096f }, { 0, 0, 1 });
            quad(g, { -0.11f, 2.23f, 0.096f }, { -0.05f, 2.23f, 0.096f }, { 0.0f, 2.31f, 0.096f }, { -0.06f, 2.31f, 0.096f }, { 0, 0, 1 });
            quad(g, { 0.05f, 2.23f, 0.096f }, { 0.11f, 2.23f, 0.096f }, { 0.07f, 2.31f, 0.096f }, { 0.01f, 2.31f, 0.096f }, { 0, 0, 1 });
            gpu(post, "g_metal", ped_body); gpu(head, "g_black", ped_body); gpu(off, "g_sig_off", ped_body);
            gpu(r, "g_sig_r", ped_lamp[0]); gpu(g, "g_sig_g", ped_lamp[1]);
        }
    {
        // THE HOTEL'S JUNCTION (2026-12-27, the owner: "4 lane exit at the hotel, 2 in from 2 directions, same for out; widen the
        // highway there to 4 lanes, a waiting lane for the exit and a straight lane"): six lanes, a light each - which and when:
        // engine/signal_plan.h plan_lanes; where the lanes run: engine/hotel_lanes.h. A way's two heads hang over their lanes from
        // one long mast and show arrows (tools/signal/make_mast.py). Without the junction's record (VIBE_NO_SIDE_MOUTH): no lights.
        if (planned) {
            using namespace hotel_junction;
            const Lanes L = lanes(B, T, jc, places::home().origin("tower", glm::vec3(kTowerX, kTowerH, kTowerZ)), kTowerH + 0.06f);
            std::vector<CastleMeshGpu> mast, head, lit[3][3];
            load("assets/signal/mast2.mesh", mast);
            load("assets/signal/head1.mesh", head);
            for (int c = 0; c < 3; ++c) for (int w = 0; w < 3; ++w) load((std::string("assets/signal/lamp1_") + "ryg"[c] + "_" + "slr"[w] + ".mesh").c_str(), lit[c][w]);
            std::optional<glm::vec2> foot[3];
            bool room = L.ok && !mast.empty() && !head.empty();
            for (int m = 0; m < 3 && room; ++m) { foot[m] = site(G.tower.app[m].foot, G.tower.app[m].f, right_of(G.tower.app[m].f)); room = foot[m].has_value(); }
            if (room) {
                npc::TcJunction J; J.name = "tower"; J.centre = jc; J.box_r = 14.0f; J.n_phase = 3;
                for (const signal_plan::Lane6& l : hotel.lane) {
                    npc::TcApproach A; A.name = l.name; A.dir = l.a.f; A.stop = l.a.stop; A.phase = l.phase; A.also = l.also;
                    A.half = 1.75f; A.keep_clear = l.mast < 2 && l.arrow == signal_plan::Arrow::Straight;
                    J.app.push_back(A);
                }
                // (the three whose way through the middle meets nobody's: npc/traffic_centre.h TcApproach::aside)
                auto past = [&](const Way& w) { std::vector<glm::vec2> q; for (const glm::vec3& p : w) if (glm::distance(xz(p), jc) < 34.0f) q.push_back(xz(p)); return q; };
                J.app[1].aside = past(L.in[0]); J.app[3].aside = past(L.north); J.app[5].aside = past(L.out[1]);
                G.tower_junction = G.centre.add(J);
                for (size_t a = 0; a < hotel.lane.size(); ++a) {
                    const signal_plan::Lane6& l = hotel.lane[a];
                    const glm::vec2 r = right_of(l.a.f), ft = *foot[l.mast], bar = l.a.stop + r * 0.3f + l.a.f * 2.0f;
                    Sig s; s.junction = G.tower_junction; s.approach = int(a);
                    s.foot = glm::vec3(ft.x, eng.sys<CarGroundSys>().people_ground(ft.x, ft.y), ft.y);
                    s.bar = glm::vec3(bar.x, eng.sys<CarGroundSys>().people_ground(bar.x, bar.y), bar.y);
                    s.yaw = std::atan2(l.a.f.x, -l.a.f.y);
                    const glm::vec3 fw(l.a.f.x, 0.0f, l.a.f.y), rt(r.x, 0.0f, r.y);
                    const glm::mat4 M(glm::vec4(rt, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fw, 0.0f), glm::vec4(s.foot, 1.0f));
                    const glm::mat4 over = M * glm::translate(glm::mat4(1.0f), glm::vec3(glm::dot(l.a.stop - ft, r), 0.0f, 0.0f));
                    auto at = [&](std::vector<CastleMeshGpu> parts, const glm::mat4& X) {
                        for (CastleMeshGpu& g : parts) { g.xf = g.xf_prev = X; g.bmin = s.foot - glm::vec3(10.0f, 0.5f, 10.0f); g.bmax = s.foot + glm::vec3(10.0f, 8.0f, 10.0f); }
                        return parts;
                    };
                    std::vector<CastleMeshGpu> pole = at(head, over);
                    if (a % 2 == 0) {      // (the mast comes with its first head)
                        for (const CastleMeshGpu& g : at(mast, M)) pole.push_back(g);
                        eng.world_.aabbs.push_back({ s.foot - glm::vec3(0.18f, 0.0f, 0.18f), s.foot + glm::vec3(0.18f, 7.2f, 0.18f) });
                    }
                    eng.sig_pole_.push_back(std::move(pole));
                    const int w = l.arrow == signal_plan::Arrow::Left ? 1 : l.arrow == signal_plan::Arrow::Right ? 2 : 0;
                    for (int c = 0; c < 3; ++c) eng.sig_lamp_.push_back(at(lit[c][w], over));
                    log::infof("[signals] tower: a light at (%.0f, %.1f, %.0f) for the lane %s, its stop line at (%.0f, %.0f)", s.foot.x, s.foot.y, s.foot.z, l.name, l.a.stop.x, l.a.stop.y);
                    srv_world().lights.push_back({ s.foot, s.bar, s.yaw, s.junction, s.approach, false });
                    G.sigs.push_back(std::move(s));
                }
                if (paint_lines)
                    for (paint::Item& it : markings(B, T, L, hotel, places::home().origin("tower", glm::vec3(kTowerX, kTowerH, kTowerZ)), [&](float x, float z) { return eng.sys<CarGroundSys>().people_ground(x, z); }))
                        stop_paint.push_back(std::move(it));
            } else log::warnf("[signals] tower: no lanes, no models or no room for a mast - no lights");
        }
        // THE CROSSING OVER THE TOWER ROAD'S MOUTH (2026-12-11: the pavements' dropped kerbs - engine/road_walk.h; the plan:
        // engine/signal_plan.h): its zebra is paint, a walkers' head stands behind each kerb, and it is a crossing of this
        // junction (crossings.cpp, signals_tower_crossing): the walkers go with the highway's green, a car turning in gives way.
        if (G.tower_junction >= 0 && planned && G.tower.zebra.on) {
            const signal_plan::Zebra& Z = G.tower.zebra;
            G.tower_zebra_y = eng.sys<CarGroundSys>().people_ground(Z.c.x, Z.c.y);
            if (paint_lines) {
                paint::Item it;
                it.kind = paint::Kind::kZebra;
                paint::colour_named("white", it.colour);
                it.pts = { glm::vec3(Z.c.x, eng.sys<CarGroundSys>().people_ground(Z.c.x, Z.c.y), Z.c.y) };
                it.yaw = std::atan2(Z.walk.x, -Z.walk.y);      // (along the walk: the bars repeat over the road, each lying along it - as the shopping centre's zebras, mall.paint)
                it.length = Z.across; it.width = Z.width; it.stripe = 0.5f; it.gap = 0.5f;
                stop_paint.push_back(it);
            }
            for (int k = 0; k < 2; ++k) {
                Ped pd; pd.junction = G.tower_junction; pd.walk = npc::kCxWalkSide;
                const glm::vec2 face = Z.walk * (k ? 1.0f : -1.0f);      // (it looks across the zebra, at who waits on the other side)
                const auto q = site(Z.head[k],face,-face,true);
                if (!q) continue;
                pd.foot = glm::vec3(q->x, eng.sys<CarGroundSys>().people_ground(q->x,q->y), q->y);
                const glm::vec3 fz(face.x, 0.0f, face.y), fx(fz.z, 0.0f, -fz.x);
                pd.xf = glm::mat4(glm::vec4(fx, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(fz, 0.0f), glm::vec4(pd.foot, 1.0f));
                eng.world_.aabbs.push_back({ pd.foot - glm::vec3(0.07f, 0.0f, 0.07f), pd.foot + glm::vec3(0.07f, 2.9f, 0.07f) });
                G.peds.push_back(std::move(pd));
            }
            log::infof("[signals] the tower road's crossing at (%.1f, %.1f): %.1f m over the road, a zebra %.1f m wide, the stop lines %.1f m from its middle", double(Z.c.x), double(Z.c.y), double(Z.across), double(Z.width), double(Z.line));
        }
    }
    // THE AIRFIELD'S MOUTH on the coast road (2026-12-07, the owner: "the entrance to the airfield is causing major
    // traffic jams. add traffic lights. same intersection as at the skyscraper"). The cause (VIBE_LOG_JAM with
    // VIBE_JAM_AT at the mouth): those who live at the airfield come home from the south and turn LEFT into it across
    // the southbound lane; each gave way there, in the one northbound lane, and the northbound traffic stood behind
    // it, and the side road's way out waited for gaps in both ways. The tower's two phases (the highway, then the side
    // road) measured best: the longest stand at the mouth 66 s -> 31 s (docs/ARCHITECTURE.md "The airfield round"). Split
    // phases (northbound with the way out, then southbound: the left turn never opposed) were tried and measured worse -
    // a southbound car caught in the middle at the change held the way out. VIBE_NO_AIRFIELD_SIGNALS=1: no lights there.
    if (!std::getenv("VIBE_NO_AIRFIELD_SIGNALS") && !std::getenv("VIBE_NO_AIRFIELD"))
        for (const highway::Junction& M : highway::junctions()) {
            if (!M.on || M.kind != highway::Junction::kMouth || M.tag != highway::Junction::kTagAirfield) continue;
            const std::vector<glm::vec3>& C = highway::line_points(0);
            size_t ci = 0; float cd = 1e30f;
            for (size_t i = 0; i < C.size(); ++i) { const float d = glm::distance(xz(C[i]), M.j); if (d < cd) { cd = d; ci = i; } }
            if (C.size() < 8 || cd > 30.0f) break;
            ci = std::clamp<size_t>(ci, 1, C.size() - 2);
            glm::vec2 sb = glm::normalize(xz(C[ci + 1]) - xz(C[ci - 1]));
            if (sb.y < 0.0f) sb = -sb;
            const glm::vec2 into = -glm::normalize(M.w);                 // (M.w: the way the side road leaves the highway)
            // SPLIT PHASES (2026-12-07, the third round, agent "gate"): the northbound approach with the way out, then the
            // southbound. The left turn in is never opposed - in the tower's phases it waited for gaps INSIDE the box (its
            // nose toward the southbound lane, one car lane, nowhere else to wait); a southbound car (the bus off its stop 70 m
            // north) came on, met it turning and stopped on its way, each waited for the other until one gave up and turned
            // round; the way out, merging past, waited behind them both (VIBE_TRACE_CAR, docs/ARCHITECTURE.md "the third
            // round"). Measured worse in the first round, when the gate was the limit; with the staff lane, mean standing at the
            // mouth 14 -> 0.7 (17:30), 19.6 -> 0.4 (08:00).
            static const int kSplit[3] = { 1, 0, 0 }, kTower[3] = { 0, 0, 1 };
            const bool tower_like = std::getenv("VIBE_AIRFIELD_LIGHTS_TOWER") != nullptr;      // VIBE_AIRFIELD_LIGHTS_TOWER=1: the airfield's lights in the tower's two phases (the highway, then the side road; the left turn in gives way) as in the first two rounds - split phases since the third (below)
            junction("airfield", M.j, signal_plan::approaches(M.j, sb, M.j - into * 11.0f, into, 2.5f), tower_like ? kTower : kSplit);
            break;
        }
    // SHORESIDE'S MOUTH on the south highway (2026-12-26, the owner: "fix rush hour, improve road works"). A third of the commuters
    // live down that road. On give-way rules alone a car that turned left into it stood in the one southbound lane until the
    // northbound rush had a gap, the whole highway behind it, and the way out needed a gap in both ways: its head stood 40 s and
    // more with up to eight behind it. The shopping centre's phases: the highway both ways, the left turn in alone when somebody
    // waits for it, the side road when somebody waits there. VIBE_NO_SHORE_SIGNALS=1: no lights there.
    if (highway::Junction M; !std::getenv("VIBE_NO_SHORE_SIGNALS") && !std::getenv("VIBE_NO_SHORESIDE") && signal_plan::mouth_of(highway::shoreside_road_line(), M)) {
        const signal_plan::T P = signal_plan::plan(M, 1.5f, 0.0f);
        static const int kPh[3] = { 0, 0, 1 };
        junction("shoreside", P.jc, { P.app[0], P.app[1], P.app[2] }, kPh, signal_plan::turner(P));
    }
    // THE SHOPPING CENTRE'S TWO JUNCTIONS (2026-12-10, the owner: "the entrance to the shopping mall must be much more
    // serious, also from the other side ... including stoplights"): mall/main on the coast road, mall/east on the south
    // highway. The poles stand at the marks of the place's sidecar (engine/place_marks.h; the way out's stop line is
    // painted by its model), the stop lines on the public road are laid here, 20 m before the mouth's middle.
    //   PHASES (npc/crossing.h kPhMain / kPhTurn / kPhSide; the centre: npc/traffic_centre.h)
    //     0  the public road, both ways - the rest. The left turn into the side road gives way to the oncoming lane.
    //        The walkers over the side road have green with it; a car turning in gives way to who is on the zebra.
    //     1  THE PROTECTED TURN: called when the lane of the way whose turn crosses the oncoming one stands at green
    //        (somebody at its head waits to turn) - that way alone, the oncoming one has red.
    //     2  the side road out, called by who waits there (and by who waits behind him).
    //   THE CROSSROADS on the south highway (2026-12-11, agent "mallx": the road works depot's road opposite mall/main) has
    //   two more (npc/crossing.h kPhTurn2 / kPhSide2): 3 the near way's protected turn (into the depot, across the far way),
    //   4 the depot's way out - each side road goes out ALONE (their turns would cross). Its zebra over the highway's north
    //   arm (`main:north`) has the walkers' green with 2 and 4 (the one turn onto that arm gives way to them); the zebras
    //   over the two side roads with 0. A walker waiting calls his zebra's phase.
    //   Amber 3 s and all red 2 s between them; the all red lasts until the middle is empty and nobody walks on a zebra.
    // A lane with a SLIP LANE beside it (the interchange's, on the coast road) has one bar across both.
    // VIBE_NO_MALL_SIGNALS=1: no lights at the shopping centre's junctions (its turns out give way).
    if (!std::getenv("VIBE_NO_MALL_SIGNALS") && !std::getenv("VIBE_NO_PLACE_PACKAGES") && !place_package::hook_names(std::getenv("VIBE_NO_PLACE"), "mall")) {
        const glm::vec3 O = places::home().origin("mall", glm::vec3(0.0f));
        const std::vector<place_marks::Mark> marks = place_marks_read("pkg:mall/mall.col", O);
        // (2026-12-10, third round of the place's data: every `mark signal` yaw is the way the traffic its head controls drives;
        //  the far way's head stands on `<mk>:far`, a pole on the public road's far verge a metre past that way's stop line, and
        //  the corner pole past the mouth carries a second head of it. The heads face along the marks' yaws.)
        // `arm`, `amk`: a fourth arm opposite the side road (a crossroads) - its marks and their name; null: a T.
        auto mall_junction = [&](const char* name, const char* mk, const std::vector<glm::vec3>& H, const std::vector<glm::vec3>* Rp, const char* near_pole, const char* far_corner,
                                 const std::vector<place_marks::Mark>* arm = nullptr, const char* amk = "") {
            const place_marks::Mark* sl = place_marks::find(marks, "stopline", mk);
            if (!Rp || Rp->size() < 6 || H.size() < 8 || !sl) { log::warnf("[signals] %s: no road or no stop line mark - no lights", name); return; }
            // the side road's end on the public road, the public road's point there, and the way of the lane the side road leaves from
            std::vector<glm::vec3> R = *Rp;
            { float df = 1e30f, db = 1e30f; for (const glm::vec3& p : H) { df = std::min(df, glm::distance(xz(p), xz(R.front()))); db = std::min(db, glm::distance(xz(p), xz(R.back()))); } if (db < df) std::reverse(R.begin(), R.end()); }
            size_t hi = 0; float hd = 1e30f;
            for (size_t i = 0; i < H.size(); ++i) { const float d = glm::distance(xz(H[i]), xz(R.front())); if (d < hd) { hd = d; hi = i; } }
            if (hd > 30.0f) { log::warnf("[signals] %s: its road does not meet the public road", name); return; }
            const size_t ha = hi > 0 ? hi - 1 : H.size() - 1, hb = hi + 1 < H.size() ? hi + 1 : 0;
            const glm::vec2 jc = xz(H[hi]);
            glm::vec2 d = glm::normalize(xz(H[hb]) - xz(H[ha]));
            const glm::vec2 into = glm::normalize(xz(R[std::min<size_t>(4, R.size() - 1)]) - jc);
            if (glm::dot(right_of(d), into) < 0.0f) d = -d;                    // (d: the near lane's way - the side road is on its right)
            // a slip lane beside the lane at a stop line: a ramp's line 3 - 10 m right of the middle, at the road's height
            auto slip = [&](glm::vec2 c, glm::vec2 f) {
                float best = 0.0f;
                const float cy = H[hi].y;      // (a flyover's line overhead is no slip lane)
                for (int r = 0; r < 4; ++r) {
                    const int li = highway::ramp_line(r);
                    if (li < 0) continue;
                    for (const glm::vec3& p : highway::line_points(li)) {
                        const glm::vec2 rel = xz(p) - c;
                        const float lat = glm::dot(rel, right_of(f));
                        if (std::abs(glm::dot(rel, f)) < 3.0f && lat > 3.0f && lat < 10.0f && std::abs(p.y - cy) < 1.5f) best = std::max(best, lat);
                    }
                }
                return best;
            };
            constexpr float kBack = 20.0f;
            struct Ap { const char* nm; glm::vec2 c, f; const place_marks::Mark* pole; bool side; };      // (in npc::cx_plan's order: near, far, out, the other out)
            const place_marks::Mark* far_pole = place_marks::find(marks, "signal", (std::string(mk) + ":far").c_str());
            const place_marks::Mark* corner2 = place_marks::find(marks, "signal", far_corner);
            // (the far way's stop line a metre before its pole on the far verge - the place puts the pole ~19 m up the road, which
            //  the road's bends make 18.6 - 21.4 m along our straight; at the east junction the head stood 1.4 m before a line at 20)
            float back_far = kBack;
            if (far_pole) back_far = std::clamp(glm::dot(glm::vec2(far_pole->p.x, far_pole->p.z) - jc, d) + 1.0f, 16.0f, 26.0f);
            // (the public road's own stop lines where the place marks them - `<mk>:sb` / `<mk>:nb` at the crossroads, the lane's
            //  middle: its line is laid there, where the place's model has its zebra behind it)
            auto line_mark = [&](glm::vec2 f) -> const place_marks::Mark* {
                const std::string pre = std::string(mk) + ":";
                for (const place_marks::Mark& m : marks)
                    if (m.kind == "stopline" && m.name.rfind(pre, 0) == 0 && glm::dot(m.fwd(), f) > 0.9f && glm::distance(glm::vec2(m.p.x, m.p.z), jc) < 30.0f) return &m;
                return nullptr;
            };
            const place_marks::Mark* l_near = line_mark(d);
            // (the near way's head: on `<mk>:near` - a pole on its own verge a metre past its stop line, as `<mk>:far` for the far way -
            //  when the place has one, its corner pole then a second head; else on the corner pole only)
            const place_marks::Mark* near_own = place_marks::find(marks, "signal", (std::string(mk) + ":near").c_str());
            const place_marks::Mark* corner1 = place_marks::find(marks, "signal", near_pole);
            const place_marks::Mark* l_far = line_mark(-d);
            // THE CROSSROADS' FOURTH ARM (the depot's road opposite: its marks `<amk>*` in its own sidecar): its way out is
            // phase 4 (alone), and the near way's turn into it crosses the far way - the near way gets a protected turn too (3)
            const place_marks::Mark* asl = arm ? place_marks::find(*arm, "stopline", amk) : nullptr;
            if (asl && glm::distance(glm::vec2(asl->p.x, asl->p.z), jc) > 30.0f) { log::warnf("[signals] %s: the %s arm's stop line is %.0f m from the middle - run as a T", name, amk, double(glm::distance(glm::vec2(asl->p.x, asl->p.z), jc))); asl = nullptr; }
            std::vector<Ap> aps = {
                { asl ? "near way (turns across)" : "near way", l_near ? glm::vec2(l_near->p.x, l_near->p.z) - right_of(d) * 1.9f : jc - d * kBack, d, near_own ? near_own : corner1, false },
                { "far way (turns across)", l_far ? glm::vec2(l_far->p.x, l_far->p.z) + right_of(d) * 1.9f : jc + d * back_far, -d, far_pole ? far_pole : corner2, false },
                { "way out", glm::vec2(sl->p.x, sl->p.z), sl->fwd(), place_marks::find(marks, "signal", (std::string(mk) + ":out").c_str()), true },
            };
            if (asl) aps.push_back({ "the other side road's way out", glm::vec2(asl->p.x, asl->p.z), asl->fwd(), place_marks::find(*arm, "signal", (std::string(amk) + ":out").c_str()), true });
            const int na = int(aps.size());
            npc::TcJunction J; J.name = name; J.centre = jc; J.box_r = 14.0f;
            struct Geo { glm::vec2 lane_c, bar; float half_w; glm::vec2 foot{}, head_dir{}; };
            Geo geo[4];
            for (int a = 0; a < na; ++a) {
                const Ap& p = aps[size_t(a)];
                const glm::vec2 r = right_of(p.f);
                npc::TcApproach A; A.name = p.nm; A.dir = p.f;
                A.keep_clear = !p.side && !std::getenv("VIBE_NO_KEEP_CLEAR");      // VIBE_NO_KEEP_CLEAR=1: the public road's ways enter the box whatever stands beyond it
                if (p.side) { geo[a] = { p.c, p.c + r * 0.5f + p.f * 2.0f, server::kLightBarW }; A.stop = p.c; }
                else {
                    const float sp = slip(p.c, p.f);
                    if (sp > 0.0f) {
                        geo[a] = { p.c + r * 1.9f, p.c + r * (0.5f * (0.9f + sp + 1.6f)) + p.f * 2.0f, 0.5f * (sp + 1.6f - 0.9f) };
                        A.stop = p.c + r * (0.5f * (1.9f + sp)); A.half = 0.5f * (sp - 1.9f) + 2.2f;
                        log::infof("[signals] %s, %s: a slip lane %.1f m right of the middle - one bar across both", name, p.nm, double(sp));
                    } else { geo[a] = { p.c + r * 1.9f, p.c + r * 2.4f + p.f * 2.0f, server::kLightBarW }; A.stop = p.c + r * 1.9f; }
                }
                const auto anchor = p.pole ? xz(p.pole->p) : geo[a].lane_c + r * signal_plan::kMainVerge + p.f * .45f;
                const auto hf = p.pole && glm::dot(p.pole->fwd(),p.f)>.7f ? p.pole->fwd() : p.f;
                const auto q = site(anchor,hf,right_of(hf));
                if (!q) return;
                geo[a].foot = *q;
                geo[a].head_dir = hf;
                J.app.push_back(A);
            }
            J.n_phase = npc::cx_plan(J.app);      // (the phases: npc/crossing.h)
            const int ji = G.centre.add(J);
            for (int a = 0; a < na; ++a) {
                const Ap& p = aps[size_t(a)];
                const glm::vec2 r = right_of(p.f);
                Sig s;
                s.junction = ji; s.approach = a; s.half_w = geo[a].half_w;
                const glm::vec2 foot = geo[a].foot;
                s.foot = glm::vec3(foot.x, eng.sys<CarGroundSys>().people_ground(foot.x, foot.y), foot.y);
                s.bar = glm::vec3(geo[a].bar.x, eng.sys<CarGroundSys>().people_ground(geo[a].bar.x, geo[a].bar.y), geo[a].bar.y);
                s.yaw = std::atan2(p.f.x, -p.f.y);
                const glm::vec3 fw(p.f.x, 0.0f, p.f.y), rt(r.x, 0.0f, r.y);
                // (the head faces along its mark's yaw - the traffic's way where the pole stands; the bar lies across the lane at the line)
                const glm::vec2 hf = geo[a].head_dir;
                if (p.pole) {
                    const glm::vec2 mf = p.pole->fwd();
                    if (glm::dot(mf,p.f)<=.7f) log::warnf("[signals] %s, %s: its pole's mark points %.0f degrees off the lane's way - the head faces the lane", name, p.nm, double(glm::degrees(std::acos(std::clamp(glm::dot(mf, p.f), -1.0f, 1.0f)))));
                    const glm::vec2 rel = foot - (p.side ? p.c : geo[a].lane_c);
                    log::infof("[signals] %s, %s: the head %.1f m past its stop line, %.1f m right of the lane's middle", name, p.nm, double(glm::dot(rel, p.f)), double(glm::dot(rel, r)));
                }
                const glm::vec3 hfw(hf.x, 0.0f, hf.y), hrt(-hf.y, 0.0f, hf.x);
                const glm::mat4 M(glm::vec4(hrt, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-hfw, 0.0f), glm::vec4(s.foot, 1.0f));
                auto place = [&](std::vector<CastleMeshGpu> parts) {
                    for (CastleMeshGpu& g : parts) { g.xf = g.xf_prev = M; g.bmin = s.foot - glm::vec3(5.0f, 0.5f, 5.0f); g.bmax = s.foot + glm::vec3(5.0f, 7.0f, 5.0f); }
                    return parts;
                };
                eng.sig_pole_.push_back(place(proto));
                if (!p.side) {      // (the stop line on the public road: painted across its lane)
                    const glm::vec2 lc = geo[a].lane_c;
                    if (paint_lines) stop_line(lc, fw, rt, 3.5f); else {
                    const glm::vec3 lp(lc.x, eng.sys<CarGroundSys>().people_ground(lc.x, lc.y) + 0.03f, lc.y);
                    const glm::mat4 L(glm::vec4(rt * 3.5f, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fw, 0.0f), glm::vec4(lp, 1.0f));
                    for (CastleMeshGpu g : line) { g.xf = g.xf_prev = L; g.bmin = lp - glm::vec3(3.0f, 0.5f, 3.0f); g.bmax = lp + glm::vec3(3.0f, 0.5f, 3.0f); eng.sig_dress_.push_back(g); }
                    }
                }
                for (int k = 0; k < 3; ++k) eng.sig_lamp_.push_back(place(lamp[k]));
                eng.world_.aabbs.push_back({ s.foot - glm::vec3(0.16f, 0.0f, 0.16f), s.foot + glm::vec3(0.16f, 6.2f, 0.16f) });
                log::infof("[signals] %s: a light at (%.0f, %.1f, %.0f) for the %s, its stop line at (%.0f, %.0f), the bar %.1f m wide", name, s.foot.x, s.foot.y, s.foot.z, p.nm, geo[a].lane_c.x, geo[a].lane_c.y, double(2.0f * s.half_w));
                server::LightHead lh{ s.foot, s.bar, s.yaw, s.junction, s.approach, false };
                lh.half_w = s.half_w;
                srv_world().lights.push_back(lh);
                G.sigs.push_back(std::move(s));
            }
            // A repeater can be on the opposite verge from the lane it faces.
            auto repeat = [&](const place_marks::Mark* mark, int a) {
                if (!mark) return;
                glm::vec2 hf = mark->fwd();
                if (glm::dot(hf,aps[a].f)<.7f) hf=aps[a].f;
                const auto p=xz(mark->p), right=right_of(hf);
                const auto q=site(p,hf,glm::dot(p-jc,right)>0.f ? right : -right);
                if (!q) return;
                Rep rp; rp.junction = ji; rp.approach = a;
                rp.foot = glm::vec3(q->x, eng.sys<CarGroundSys>().people_ground(q->x,q->y), q->y);
                const glm::vec3 hfw(hf.x, 0.0f, hf.y), hrt(-hf.y, 0.0f, hf.x);
                rp.xf = glm::mat4(glm::vec4(hrt, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-hfw, 0.0f), glm::vec4(rp.foot, 1.0f));
                eng.world_.aabbs.push_back({ rp.foot - glm::vec3(0.16f, 0.0f, 0.16f), rp.foot + glm::vec3(0.16f, 6.2f, 0.16f) });
                log::infof("[signals] %s: repeater %s at (%.2f, %.2f)",name,mark->name.c_str(),q->x,q->y);
                G.reps.push_back(rp);
            };
            if (near_own) repeat(corner1,0);
            if (far_pole) repeat(corner2,1);
            // The fourth arm faces the public road from the depot side.
            for (const char* cn : { ":corner_near", ":corner_far" }) {
                const place_marks::Mark* c = asl ? place_marks::find(*arm, "signal", (std::string(amk) + cn).c_str()) : nullptr;
                if (!c) continue;
                const glm::vec2 hf = c->fwd();
                const int a = glm::dot(hf, aps[0].f) >= glm::dot(hf, aps[1].f) ? 0 : 1;
                if (glm::dot(hf, aps[size_t(a)].f) < 0.7f) { log::warnf("[signals] %s: %s%s faces no way of the public road - no head there", name, amk, cn); continue; }
                repeat(c,a);
            }
            // the walkers' heads at the zebras: over the side road (`<mk>`, green with the public road), over the public road's
            // arm beside the mouth at a crossroads (`<mk>:north`, green with the side roads' way out), over the fourth arm
            // (`<amk>`): each head looks across its zebra
            struct Zb { const std::vector<place_marks::Mark>* from; std::string nm; uint32_t walk; };
            std::vector<Zb> zbs = { { &marks, mk, npc::kCxWalkSide }, { &marks, std::string(mk) + ":north", npc::kCxWalkMain } };
            if (asl) zbs.push_back({ arm, amk, npc::kCxWalkSide });
            for (const Zb& z : zbs) {
            const place_marks::Mark* zebra = place_marks::find(*z.from, "crossing", z.nm.c_str());
            for (int k = 0; k < 2 && zebra; ++k) {
                const place_marks::Mark* w = place_marks::find(*z.from, "signal", (z.nm + ":walk").c_str(), k);
                if (!w) break;
                Ped pd; pd.junction = ji; pd.walk = z.walk;
                glm::vec2 face = glm::vec2(zebra->p.x, zebra->p.z) - glm::vec2(w->p.x, w->p.z);
                const glm::vec2 wk = zebra->fwd();
                face = wk * (glm::dot(face, wk) >= 0.0f ? 1.0f : -1.0f);
                const auto q = site(xz(w->p),face,-face,true);
                if (!q) continue;
                pd.foot = glm::vec3(q->x, eng.sys<CarGroundSys>().people_ground(q->x,q->y), q->y);
                const glm::vec3 fz(face.x, 0.0f, face.y), fx(fz.z, 0.0f, -fz.x);
                const glm::mat4 M(glm::vec4(fx, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(fz, 0.0f), glm::vec4(pd.foot, 1.0f));
                pd.xf = M;
                eng.world_.aabbs.push_back({ pd.foot - glm::vec3(0.07f, 0.0f, 0.07f), pd.foot + glm::vec3(0.07f, 2.9f, 0.07f) });
                G.peds.push_back(std::move(pd));
            }
            }
        };
        // (2026-12-11, agent "mall4": the centre moved and turned - mall/main leaves the SOUTH HIGHWAY at the road works depot's
        //  crossroads, mall/west the coast road; the corner poles are named by role, `<j>:corner_near` / `<j>:corner_far`.
        //  Agent "mallx": the crossroads runs as one - the depot's arm, `access*` in depot.col, is its fourth approach.)
        const std::vector<place_marks::Mark> depot_arm = depot_arm_marks();
        mall_junction("mall-main", "main", B, highway::road_points("mall/main"), "main:corner_near", "main:corner_far", depot_arm.empty() ? nullptr : &depot_arm, "access");
        mall_junction("mall-west", "west", highway::line_points(0), highway::road_points("mall/west"), "west:corner_near", "west:corner_far");
    }
    {
        // (the second heads: a light's pole, mast arm and three lamps - after every light's parts, as the walkers' heads)
        for (Rep& rp : G.reps) {
            auto place = [&](std::vector<CastleMeshGpu> parts) {
                for (CastleMeshGpu& g : parts) { g.xf = g.xf_prev = rp.xf; g.bmin = rp.foot - glm::vec3(5.0f, 0.5f, 5.0f); g.bmax = rp.foot + glm::vec3(5.0f, 7.0f, 5.0f); }
                return parts;
            };
            rp.body = eng.sig_pole_.size(); eng.sig_pole_.push_back(place(proto));
            rp.lamp = eng.sig_lamp_.size();
            for (int k = 0; k < 3; ++k) eng.sig_lamp_.push_back(place(lamp[k]));
        }
        // (the walkers' heads' parts go after every light's: light k's lamps are sig_lamp_[3 k ..])
        for (Ped& pd : G.peds) {
            auto place = [&](std::vector<CastleMeshGpu> parts) {
                for (CastleMeshGpu& g : parts) { g.xf = g.xf_prev = pd.xf; g.bmin = pd.foot - glm::vec3(0.6f, 0.2f, 0.6f); g.bmax = pd.foot + glm::vec3(0.6f, 3.1f, 0.6f); }
                return parts;
            };
            pd.body = eng.sig_pole_.size(); eng.sig_pole_.push_back(place(ped_body));
            pd.lamp = eng.sig_lamp_.size(); eng.sig_lamp_.push_back(place(ped_lamp[0])); eng.sig_lamp_.push_back(place(ped_lamp[1]));
        }
    }
    if (!stop_paint.empty()) { eng.paint_code_set("signals", stop_paint); log::infof("[signals] %zu stop lines painted", stop_paint.size()); }
}

// (npc_tick, before the space is filled) the step the centre runs by. VIBE_NPC_FAST (tests): the world runs
// that much faster, so do the lights.
void RoadFurnitureSys::signals_tick(float dt) {
    signals_setup();
    if (S().tried) crossings_setup();      // (after the lights: a junction's zebra obeys them)
    static const float fast = std::getenv("VIBE_NPC_FAST") ? float(std::atof(std::getenv("VIBE_NPC_FAST"))) : 1.0f;
    S().dt = dt * fast;
}

// (vspace_tick) the bars of the red lights in the one space of all vehicles
void RoadFurnitureSys::signals_space(npc::VehicleSpace& V) {
    Signals& G = S();
    eng.sys<DoorsSys>().gates_space(V, G.dt);                  // (the gates' booms: gates.cpp)
    crossings_report(G.dt);
    if (G.sigs.empty()) { if (srv_world().crossings.count() > 0) srv().step_lights(G.dt); return; }
    // THE CENTRE: it sees the space as the last step left it (every system's vehicles; the bars are no vehicles)
    // (2026-12-03: the server module steps the centre and the bars - server::Server::step_lights)
    srv().step_lights(G.dt);
    static const bool lg = std::getenv("VIBE_LOG_SIGNALS") != nullptr, lt = lg || std::getenv("VIBE_LOG_TRAFFIC") != nullptr;
    if (lg) {
        const auto& JS = G.centre.junctions();
        G.last.resize(JS.size(), -1);
        for (size_t j = 0; j < JS.size(); ++j) {
        const npc::TcJunction& J = JS[j];
        const int now = J.phase * 4 + J.stage;
        if (now != G.last[j]) { static const char* nm[3] = { "green", "amber", "all red" }; log::infof("[signals] %s: phase %d %s (%s; queues %d %d %d, %d in the middle, longest green %.0f s)", J.name.c_str(), J.phase, nm[J.stage], J.why, J.app[0].queued, J.app[1].queued, J.app[2].queued, J.box, double(J.max_green)); }
        G.last[j] = now;
        }
    }
    G.t_report += G.dt;
    if (G.t_report >= 30.0f) { const std::string r = G.centre.report(G.t_report); G.t_report = 0.0f; if (lt) log::infof("[traffic] %s", r.c_str()); }
    for (size_t k = 0; k < G.sigs.size(); ++k) {
        if (k < srv_world().lights.size()) G.sigs[k].barred = srv_world().lights[k].barred;
    }
}

// (npc_feed_obstacles) ... and as things that stand on the road, for the traffic and the commuters
void RoadFurnitureSys::signals_obstacles(std::vector<npc::Obstacle>& obs) const {
    const Signals& G = S();
    eng.sys<DoorsSys>().gates_obstacles(obs);
    for (size_t k = 0; k < G.sigs.size(); ++k) {
        const Sig& s = G.sigs[k];
        if (!s.barred) continue;
        npc::Obstacle o;
        o.id = 62000u + uint32_t(k); o.pos = s.bar; o.yaw = s.yaw; o.half_w = s.half_w; o.half_l = 0.35f;
        obs.push_back(o);
    }
    crossings_obstacles(obs);      // (the bars before the zebras: places/crossings.cpp)
}

void RoadFurnitureSys::signals_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!globe::current().home) return;
    const Signals& G = S();
    const glm::vec3 eye = eng.player_.eye_position();
    eng.sys<DoorsSys>().gates_parts(out);
    eng.sys<TownLifeSys>().beach_party_parts(out);      // (the beach bar's rig: places/beach.cpp)
    eng.sys<PartySys>().party_parts(out);            // (the party centre: pins, balls, the show - places/party_centre.cpp)
    eng.sys<TowerSys>().tower_parts(out);            // (the tower lifts' floor indicators: places/tower.cpp)
    for (const CastleMeshGpu& g : eng.sig_dress_) if (glm::distance(0.5f * (g.bmin + g.bmax), eye) < 1200.0f) out.push_back(&g);      // (the gate, the stop lines)
    for (size_t k = 0; k < G.sigs.size() && k < eng.sig_pole_.size(); ++k) {
        const Sig& s = G.sigs[k];
        if (glm::distance(s.foot, eye) > 900.0f) continue;
        for (const CastleMeshGpu& g : eng.sig_pole_[k]) out.push_back(&g);
        const int st = std::clamp(G.light(s), 0, 2);
        for (const CastleMeshGpu& g : eng.sig_lamp_[k * 3 + size_t(2 - st)]) out.push_back(&g);      // (state 0 green -> lamp 2, 2 red -> lamp 0)
    }
    for (const Rep& r : G.reps) {
        if (glm::distance(r.foot, eye) > 900.0f) continue;
        for (const CastleMeshGpu& g : eng.sig_pole_[r.body]) out.push_back(&g);
        const int st = std::clamp(G.centre.light(r.junction, r.approach), 0, 2);
        for (const CastleMeshGpu& g : eng.sig_lamp_[r.lamp + size_t(2 - st)]) out.push_back(&g);
    }
    for (const Ped& p : G.peds) {
        if (glm::distance(p.foot, eye) > 300.0f) continue;
        for (const CastleMeshGpu& g : eng.sig_pole_[p.body]) out.push_back(&g);
        const auto& JS = G.centre.junctions();
        const bool walk = p.junction < int(JS.size()) && npc::cx_walk_green(JS[size_t(p.junction)].phase, JS[size_t(p.junction)].stage, p.walk);
        for (const CastleMeshGpu& g : eng.sig_lamp_[p.lamp + (walk ? 1 : 0)]) out.push_back(&g);
    }
}


// (net_audit.cpp, VIBE_LOG_NET) each light: 0 green, 1 amber, 2 red
std::string signals_audit() {
    const Signals& G = S();
    std::string o = std::to_string(G.sigs.size()) + ":";
    for (const Sig& s : G.sigs) o += " " + std::to_string(G.light(s));
    return o;
}

// (crossings.cpp crossings_setup) the crossing over the tower road's mouth, when the road has pavements: false - none.
bool signals_tower_crossing(npc::CrossingDef& d) {
    const Signals& G = S();
    const signal_plan::Zebra& Z = G.tower.zebra;
    if (!Z.on || G.tower_junction < 0) return false;
    d.name = "mouth"; d.c = glm::vec3(Z.c.x, G.tower_zebra_y, Z.c.y); d.walk = Z.walk; d.across = Z.across; d.width = Z.width;
    d.line[0] = d.line[1] = Z.line;
    d.junction = G.tower_junction; d.walk_phases = npc::kCxWalkSide;
    return true;
}

}  // namespace vibe
