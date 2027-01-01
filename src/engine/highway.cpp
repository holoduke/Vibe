#include "engine/volcano.h"
#include "engine/highway.h"
#include "engine/highway_net.h"
#include "engine/highway_roadnet.h"
#include "engine/northbank.h"
#include "../../shaders/pavement.glsl"
#include "engine/bridge_deck.h"
#include "engine/water_course.h"

#include "engine/terrain.h"
#include "engine/road_wear.h"      // (its potholes: pothole)
#include "engine/road_surface.h"   // (a dirt road's apron: on_dirt)
#include "engine/cut_track.h"     // (the hill track: its plan, heights and cross-section - build_hill_track, ground_but)
#include "engine/gate_junction.h" // (the tower's junction and its gate plaza: how wide, where the road ends)
#include "engine/sea_cliffs.h"      // (the clifftop the package roads are planned on)
#include "engine/place_package.h"   // (the place packages' roads: build_package_roads)
#include "engine/place_roads.h"
#include "engine/resource.h"
#include "engine/world_sources.h"
#include "engine/log.h"
#include "engine/jobs.h"
#include <functional>

#include <glm/glm.hpp>

#include <algorithm>
#include <chrono>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <string_view>
#include <type_traits>
#include <mutex>
#include <unordered_map>

#undef min
#undef max

namespace vibe::highway {
using namespace net;

namespace {

// (8.5 m: a road's own shelf, level to 8 m, and no more. At 12 the ramp left the land between 8 and 12 m to the
//  road, whose cut has ended by there: a hillside stood through the ramp where it ran 10 m beside the south highway.)
constexpr float kMainFirst = 8.5f;

std::vector<Line> g_lines;
// Segments by 64 m cell: every cell a segment comes within kGridReach of. Value: line << 20 | segment.
constexpr float kCell = 64.0f, kGridReach = 66.0f;
std::unordered_map<uint64_t, std::vector<uint32_t>> g_grid;
std::atomic<bool> g_ready{false};
std::mutex g_build_mutex;
std::vector<Span> g_fly_spans;    // the flyovers the interchange asks for (build_interchange): added to g_spans when those are made
glm::vec4 g_ramp_box{ 1e9f, 1e9f, -1e9f, -1e9f };     // round all the ramps, 80 m wider (ramp_dist)
std::vector<Span> g_spans;        // bridges: line li from a to b (that line's Line::s)
bool in_span(uint32_t li, float s) { for (const Span& b : g_spans) if (b.kind != 3 && b.li == li && s >= b.a && s <= b.b) return true; return false; }
// THE ENDS OF A BRIDGE (2026-12-05; engine/bridge_deck.h - the owner's "weird bump" at the station's bridge, the land
// in the castle lane at its bridge): the field says "no road" only bridge_deck::kShelfIn metres inside a bridge over
// water (the shelf's fade lies under the deck), and the deck answers for its overrun onto the land. Kinds 1 / 2 as before.
// VIBE_OLD_BRIDGE_ENDS=1: as before 2026-12-05 (the field's "far" and the deck both from the span's very end).
bool old_bridge_ends() { static const bool o = std::getenv("VIBE_OLD_BRIDGE_ENDS") != nullptr; return o; }
bool in_span_far(uint32_t li, float s) { for (const Span& b : g_spans) if (b.li == li && bridge_deck::field_far(b.a, b.b, b.kind, s, old_bridge_ends())) return true; return false; }
bool in_deck(uint32_t li, float s) { for (const Span& b : g_spans) if (b.li == li && bridge_deck::on_deck(b.a, b.b, b.kind, s, old_bridge_ends())) return true; return false; }
// WHERE A ROAD GOES UP ONTO ITS FLYOVER IT ENDS SQUARE (2026-12-12, terr3; bridge_deck::square_end). The flyover's own
// segments are not in the ground (Line::fly), so the last segment before it answered for everything round its end
// point: a round end, 64 m of it - and all of it "far" (the end point is the span's first metre). A ramp has a texel
// where no road is within kMainFirst: so round the foot of a flyover the ramp held the land with "no road" - inside
// that round patch the ground was the natural land, outside it the cut or fill of the road beside it. Under R3's deck
// beside the south highway (z 1689 - 1696) that was a rock step of 2.3 m across and 4.2 m along the highway's cut,
// in a half circle ("the rock step under the flyover"). Now a segment does not answer beyond its end where its
// flyover begins: the land there is the next road's, or nobody's - and the shelf ends ACROSS the road at the span's
// end, where the deck's abutment stands (bridges.cpp). `u`: the place along segment i of line li, 0 .. 1 on it.
// VIBE_OLD_BRIDGE_ENDS=1: as before.
bool past_flyover_end(const Line& L, uint32_t li, uint32_t i, float u) {
    if (L.fly.empty() || (u >= 0.0f && u <= 1.0f) || old_bridge_ends()) return false;
    const bool up = u > 1.0f;
    if (up ? !(size_t(i) + 2 < L.p.size() && L.fly[i + 1]) : !(i > 0 && L.fly[i - 1])) return false;
    const float s = L.s[up ? i + 1 : i];
    for (const Span& b : g_spans) if (b.li == li && bridge_deck::square_end(b.a, b.b, b.kind, s)) return true;
    return false;
}
int   g_junction = -1;             // index into g_lines[0] where the spur leaves
glm::vec4 g_tightest(0.0f);        // the tightest bend of the coast road: where (xyz), its radius (w)

uint64_t cell_key(int cx, int cz) { return (uint64_t(uint32_t(cx)) << 32) | uint32_t(cz); }

void index_line(uint32_t li) {
    const Line& L = g_lines[li];
    for (size_t i = 0; i + 1 < L.p.size(); ++i) {
        const glm::vec2 a(L.p[i].x, L.p[i].z), b(L.p[i + 1].x, L.p[i + 1].z);
        const int x0 = int(std::floor((std::min(a.x, b.x) - kGridReach) / kCell)), x1 = int(std::floor((std::max(a.x, b.x) + kGridReach) / kCell));
        const int z0 = int(std::floor((std::min(a.y, b.y) - kGridReach) / kCell)), z1 = int(std::floor((std::max(a.y, b.y) + kGridReach) / kCell));
        for (int cz = z0; cz <= z1; ++cz)
            for (int cx = x0; cx <= x1; ++cx) g_grid[cell_key(cx, cz)].push_back((li << 20) | uint32_t(i));
    }
}

// One segment's answer for q: squared distance, and where on it.
struct Hit { float d2 = 1e30f; float t = 0.0f; uint32_t li = 0, i = 0; };
void test_segment(const glm::vec2 q, uint32_t li, uint32_t i, Hit& best) {
    const Line& L = g_lines[li];
    if (!L.fly.empty() && L.fly[i]) return;                     // (a flyover is not a road in the ground: Line::fly)
    const glm::vec2 a(L.p[i].x, L.p[i].z), ab = glm::vec2(L.p[i + 1].x, L.p[i + 1].z) - a;
    if (L.square0) { const glm::vec2 p0(L.p[0].x, L.p[0].z), p1(L.p[1].x, L.p[1].z); if (glm::dot(q - p0, p1 - p0) < 0.0f) return; }      // (behind its first point: no segment of it - the second's end would be a round end again)
    const float u = glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f);
    if (past_flyover_end(L, li, i, u)) return;                  // (beyond its end at a flyover's foot: no round end)
    const float t = std::clamp(u, 0.0f, 1.0f);
    const glm::vec2 dv = q - (a + ab * t);
    const float d2 = glm::dot(dv, dv) / (L.k * L.k);            // (in the road's own measure: highway.h nearest)
    if (d2 < best.d2) { best.d2 = d2; best.t = t; best.li = li; best.i = i; }
}
void resolve(const std::vector<Line>& lines, const glm::vec2 q, const Hit& b, float& d, float& h, float& s) {
    const Line& L = lines[b.li];
    const glm::vec3 pa = L.p[b.i], pb = L.p[b.i + 1];
    const glm::vec2 ab(pb.x - pa.x, pb.z - pa.z), rel(q.x - pa.x, q.y - pa.z);
    const float side = ab.x * rel.y - ab.y * rel.x;
    d = std::sqrt(b.d2) * (side < 0.0f ? -1.0f : 1.0f);
    h = glm::mix(pa.y, pb.y, b.t);
    s = glm::mix(L.s[b.i], L.s[b.i + 1], b.t);
}

// WHERE TWO ROADS JOIN, THE LAND BETWEEN THEM RUNS FROM THE ONE'S HEIGHT TO THE OTHER'S (2026-12-28). The land beside a road
// lies at the height of the NEAREST road. On a highway that climbs, a side road leaves level: ten metres out the two differ by
// half a metre and more, and along the line where the one is as near as the other the ground had a ledge of that height
// (0.5 - 1 m at every junction on a slope). The picture's field has a texel every 4 m and drew a slope there; wheels, feet and
// the models' pavements met the ledge; and over the mouth itself the highway's edge stood 10 - 45 cm over the side road.
// Now the surface is ONE function of how far outside each road's asphalt a point lies: the side road's share is nothing at the
// highway's edge (THE HIGHWAY'S OWN ASPHALT NEVER CHANGES), all of it 8 on along the side road, and beside both roads it goes
// over across the line between them, half and half on it.
// Only round a mouth's record (kSideMouth, kDirtMouth; not the hill track, whose cut follows its own line; not against a slip lane
// that runs past - its shelf carries a barrier; tried, and it pulled the mouth itself out of shape). The same function
// makes the field's texels (bake) and the ground's answer (nearest_but), so the shaders need nothing.
}  // namespace
float cross_fall(float ad);
namespace {
// What a line's metres are counted from in the field (bake): its own middle, a whole number of dash periods; false: too long for that, it goes by the window.
bool own_reference(const Line& L, float& ref) {
    if (L.s.empty() || L.s.back() - L.s.front() >= 16700.0f) return false;
    ref = std::round(0.5f * (L.s.front() + L.s.back()) / 12.0f) * 12.0f;
    return true;
}
struct Joint { glm::vec2 j{0.0f}; uint32_t line[2] = {}, i0[2] = {}, i1[2] = {}; };       // the road that goes through and the one that leaves it, and the segments of each near J
std::vector<Joint> g_joints;
constexpr float kJoinPass = 8.0f, kJoinFull = 30.0f, kJoinEnd = 45.0f;       // (the road's own measure; metres from J)
// BETWEEN TWO RAMPS THE LAND FOLLOWS THE LOWER ONE (2026-12-29). A ramp's land lies under its sheet and is its nearest ramp's; the picture's
// field has a texel every 4 m, so where two run side by side at different heights the higher one's land came out through the lower one's sheet
// up to there: grass on the asphalt beside the wall where the south highway begins. Under a sheet the land may lie lower - its side hides kSkirt.
float beside_lower_ramp(const std::vector<Line>& lines, const glm::vec2 q, uint32_t li, float h) {
    constexpr float kSkirt = 0.50f, kReach = kFieldCell;      // (the texels a sheet's edge is drawn from)
    const Line& own = lines[li];
    const float lowest = h - kSkirt;
    float low = h;
    for (const Line& L : lines) {
        if (!L.ramp || &L == &own) continue;
        const float reach = kPaved * L.k + kReach;
        for (size_t i = 0; i + 1 < L.p.size(); ++i) {
            if (std::min(L.p[i].y, L.p[i + 1].y) >= low || (!L.fly.empty() && L.fly[i])) continue;
            const glm::vec2 a(L.p[i].x, L.p[i].z), rel = q - a;
            if (std::abs(rel.x) > 24.0f || std::abs(rel.y) > 24.0f) continue;
            const glm::vec2 ab = glm::vec2(L.p[i + 1].x, L.p[i + 1].z) - a;
            const float t = std::clamp(glm::dot(rel, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
            const glm::vec2 v = rel - ab * t;
            if (glm::dot(v, v) < reach * reach) low = std::min(low, std::max(glm::mix(L.p[i].y, L.p[i + 1].y, t), lowest));
        }
    }
    return low;
}
float joined_height(const std::vector<Line>& lines, const Joint* js, size_t n, const glm::vec2 q, uint32_t li, float d, float h, bool texel = false) {
    // (no mouth's record joins a slip lane. Under its own sheet only a texel lies lower: whoever stands on the sheet asks for the land there)
    if (lines[li].ramp) return texel || std::abs(d) > kPaved ? beside_lower_ramp(lines, q, li, h) : h;
    float best_t = 0.0f, best_h = h;
    const float d1 = std::abs(d), here = h - cross_fall(d1);
    for (size_t k = 0; k < n; ++k) {
        const Joint& J = js[k];
        if (li != J.line[0] && li != J.line[1]) continue;
        const glm::vec2 r = q - J.j;
        const float r2 = glm::dot(r, r);
        if (r2 > kJoinEnd * kJoinEnd) continue;
        const int o = li == J.line[0] ? 1 : 0;
        const Line& L = lines[J.line[o]];
        float m2 = 1e30f, h2 = 0.0f;
        for (uint32_t i = J.i0[o]; i < J.i1[o]; ++i) {
            const glm::vec2 a(L.p[i].x, L.p[i].z), ab = glm::vec2(L.p[i + 1].x, L.p[i + 1].z) - a;
            const float t = std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
            const glm::vec2 v = q - (a + ab * t);
            const float e2 = glm::dot(v, v);
            if (e2 < m2) { m2 = e2; h2 = glm::mix(L.p[i].y, L.p[i + 1].y, t); }
        }
        const float d2 = std::sqrt(m2) / L.k;
        const float a = std::max((o ? d1 : d2) - kPaved, 0.0f), b = std::max((o ? d2 : d1) - kPaved, 0.0f);      // (outside the through road's asphalt, outside the side road's)
        const float side = sstep(-1.0f, 1.0f, (a - b) / std::max(std::min(kJoinPass, a + b), 1e-3f)) * sstep(0.0f, kJoinPass, a);
        const float t = (o ? side : 1.0f - side) * (1.0f - sstep(kJoinFull, kJoinEnd, std::sqrt(r2)));      // (the OTHER road's share)
        if (t > best_t) { best_t = t; best_h = h2 - cross_fall(d2); }
    }
    return best_t > 0.0f ? h + (best_h - here) * best_t : h;
}

// ROADS BY NAME (2026-12-09). A road used to be known by its line's number in a variable of its own (g_depot_road ..):
// whoever drives it - the repair teams, the beach's guests, the lorries - asked a function named after it. Now every
// road has a stable id, `<place>/<road>` for a place package's (its roads file), a plain word for the level's own
// (`course`, `south`, `tower`, `hospital`), and is asked for by it: highway::road_line(id). A line's number is an
// accident of the order roads are built in; the id is not.
std::vector<NamedRoad> g_named;
}  // namespace
namespace net {
void name_road(const std::string& id, int line) {
    for (NamedRoad& n : g_named) if (n.id == id) { n.line = line; return; }
    g_named.push_back({ id, line });
}
}  // namespace net
namespace {
// A line's points and metres as one number (millimetres, FNV-1a): two builds made the same road when this is the same.
uint64_t print_of(const Line& L) {
    uint64_t h = 1469598103934665603ull;
    auto put = [&](float v) { const int32_t q = int32_t(std::lround(double(v) * 1000.0)); for (int k = 0; k < 4; ++k) { h ^= uint64_t((q >> (8 * k)) & 0xff); h *= 1099511628211ull; } };
    for (size_t i = 0; i < L.p.size(); ++i) { put(L.p[i].x); put(L.p[i].y); put(L.p[i].z); put(i < L.s.size() ? L.s[i] : 0.0f); }
    put(L.k);
    return h;
}

glm::vec3 g_lane_end(0.0f), g_lane_end_dir(0.0f);
Junction g_jn;                                       // where it leaves the highway (highway.h)
float g_south_len = 0.0f;                             // the south highway (build_south_highway): its length, and lowest / highest / steepest / line
glm::vec4 g_south_info{0.0f};
int g_far_plain = -1;                                // far_is_plain's answer (-1: not asked since the junctions were made)
std::vector<Junction> g_jns;                         // every junction: the lane's, the airfield's mouth (build)

float g_ix_len[4] = {};        // the four ramps' lengths (the log)
int g_ix_line[4] = { -1, -1, -1, -1 };  // ... and their lines (ramp_line)
int g_tower_road = -1;               // the side road to the tower's car park (tower_road_line)
int g_hospital_road = -1;            // the side road to the hospital (hospital_road_line)
int g_shoreside_road = -1;           // the side road down to Shoreside, the residential quarter (shoreside_road_line)
int g_depot_road = -1;               // the side road to the road works depot (depot_road_line)
std::vector<glm::vec2> g_south_pts;      // the south highway's stations and their heights, for the roads that leave it
std::vector<float> g_south_hs;

// THE PLACE PACKAGES' ROADS (2026-12-09; engine/place_roads.h says the file). Every road that is not one of the level's
// highways is a package's: an ACCESS ROAD drawn through points (the shopping centre's, Shoreside's, the works depot's),
// or a SEARCHED one whose plan is the cheapest way over the land between its points (the quarry's dirt haul road, the
// power station's road round the bay). Until step E the last four were functions here (build_quarry_road,
// build_power_road, two blocks of build_south_highway) with their numbers in engine headers; the functions' rules
// are this one's, their numbers the files'. A road is known by its id, `<package>/<road>` (road_line).
//   WHERE IT LEAVES: the parent's point nearest `leave` (`from course`: a vertex of the course, its tangent there;
//   `from south`: a station of the south highway, the tangent across its neighbours), square off it for its first points.
//   ITS CHAINAGE: the file's (`chainage`); a road without one gets kPkgRoadS0 + kPkgRoadStep x its place among those.
//   Roads are built in the order of their chainage, each parent's after the parent.
// LEFT IN CODE, by the road's id: which hook leaves it out (road_off), and the junction records of the four that had
// their own before (the dirt mouth and the bus stop of `quarry/haul`, the side mouths of the other three - below, in
// build): they are made by the same lines as before from the variables set here.
// LIMITS (docs/ARCHITECTURE.md "Places as data"): every road is built at start-up with the network, and takes one or
// two of the kJnMax junction records.
int g_quarry_road = -1;
glm::vec2 g_mine_stop(0.0f); bool g_mine_stop_on = false, g_mine_stop_bay = false;      // the bus's place by the haul road (mine_stop)
glm::vec3 g_quarry_T(0.0f);        // where the haul road leaves the highway: the point on the highway's centre line (x, its height, z)
glm::vec2 g_quarry_out(0.0f);      // ... and the way it leaves (unit, square off the highway)
int g_power_road = -1;
constexpr float kPkgRoadS0 = 170000.0f, kPkgRoadStep = 4000.0f;
std::vector<PkgRoad> g_pkg_roads;
std::vector<RoadDef> g_road_defs;
std::vector<StopDef> g_stop_defs;          // (the packages' `busstop` blocks: read_road_defs)
std::vector<BusPlace> g_bus_places;        // (... as built: bus_places)
}  // namespace
namespace net {
void read_road_defs() {
    g_road_defs.clear(); g_pkg_roads.clear(); g_stop_defs.clear(); g_bus_places.clear();
    g_quarry_road = g_power_road = g_shoreside_road = g_depot_road = -1;
    int unkeyed = 0;
    for (const place_package::Record& pk : place_package::records()) {      // (a record holds its roads' text: no package's folder is opened for it)
        if (pk.roads_text.empty()) continue;
        std::vector<place_roads::AccessRoad> roads;
        std::string err;
        std::vector<place_roads::BusStop> stops;
        if (!place_roads::parse(pk.roads_text, roads, &err, &stops)) { log::warnf("[highway] package %s: its roads file - %s: no road", pk.id.c_str(), err.c_str()); continue; }
        for (place_roads::AccessRoad& R : roads) {
            if (R.chainage < 0.0f) R.chainage = kPkgRoadS0 + kPkgRoadStep * float(unkeyed++);
            g_road_defs.push_back({ pk.id, std::move(R) });
        }
        for (place_roads::BusStop& b : stops) g_stop_defs.push_back({ pk.id, std::move(b) });
    }
    std::stable_sort(g_road_defs.begin(), g_road_defs.end(), [](const RoadDef& a, const RoadDef& b) { return a.r.chainage < b.r.chainage; });
}
}  // namespace net
namespace {
// (behaviour by a road's id: the hooks that leave a place's road out)
bool road_off(const std::string& pkg, const std::string& id) {
    if (id == "quarry/haul") return std::getenv("VIBE_NO_QUARRY_ROAD") != nullptr;
    if (pkg == "power_station") return std::getenv("VIBE_NO_POWER") != nullptr;
    if (pkg == "shoreside") return std::getenv("VIBE_NO_SHORESIDE") != nullptr;
    if (pkg == "works_depot") return std::getenv("VIBE_NO_WORKS_DEPOT") != nullptr;
    return false;
}
}  // namespace
namespace net {
void build_data_roads(const std::string& parent, float wl) {
    if (g_lines.empty()) return;
    // (the land with the sea cliffs' clifftop on it: that is stored as height tiles, which the formula does not have - a road
    //  planned on the formula would run under the clifftop. Outside the cliffs' box it is the formula: sea_cliffs.h ground)
    auto Hn = [&](glm::vec2 p) { return sea_cliffs::ground(world_ground_height_natural(p.x, p.y, wl, 9), p.x, p.y); };
    for (const RoadDef& D : g_road_defs) {
        const place_roads::AccessRoad& R = D.r;
        if (R.from != parent) continue;
        const std::string id = D.pkg + "/" + R.name;
        if (road_off(D.pkg, id)) continue;
        // ---- where it leaves the parent: the point, the parent's direction and height there
        const glm::vec2 from = R.leave, gate(R.arrive.x, R.arrive.z);
        glm::vec2 q(0.0f), tg(1.0f, 0.0f); float h0 = 0.0f;
        if (parent == "south") {
            const std::vector<glm::vec2>& sp = g_south_pts;
            size_t si = 0; float sd = 1e18f;
            for (size_t i = 0; i < sp.size(); ++i) { const float d = glm::distance(sp[i], from); if (d < sd) { sd = d; si = i; } }
            if (!(sd < R.reach && si > 0 && si + 1 < sp.size())) { log::warnf("[highway] road %s: the south highway does not pass within %.0f m of its `leave` - no road", id.c_str(), double(R.reach)); continue; }
            q = sp[si]; tg = glm::normalize(sp[si + 1] - sp[si - 1]); h0 = g_south_hs[si];
        } else if (parent == "pass") {      // (the volcano's mountain road: its own line, volcano.h route - not one of g_lines)
            const std::vector<glm::vec3>& sp = volcano::route();
            size_t si = 0; float sd = 1e18f;
            for (size_t i = 0; i < sp.size(); ++i) { const float d = glm::distance(glm::vec2(sp[i].x, sp[i].z), from); if (d < sd) { sd = d; si = i; } }
            if (!(sd < R.reach && si > 0 && si + 1 < sp.size())) { log::warnf("[highway] road %s: the mountain pass does not come within %.0f m of its `leave` - no road", id.c_str(), double(R.reach)); continue; }
            q = glm::vec2(sp[si].x, sp[si].z); h0 = sp[si].y;
            tg = glm::normalize(glm::vec2(sp[si + 1].x - sp[si - 1].x, sp[si + 1].z - sp[si - 1].z));
        } else {
            int pl = -1;
            for (const NamedRoad& n : g_named) if (n.id == parent) pl = n.line;
            if (pl < 0 || g_lines[size_t(pl)].p.size() < 40) { log::warnf("[highway] road %s: no road `%s` to leave - no road", id.c_str(), parent.c_str()); continue; }
            const Line* course = &g_lines[size_t(pl)];
            size_t bi = 0; float bd = 1e30f;
            for (size_t i = 0; i < course->p.size(); ++i) {
                const float d = glm::distance(glm::vec2(course->p[i].x, course->p[i].z), from);
                if (d < bd) { bd = d; bi = i; }
            }
            if (bd > R.reach) { log::warnf("[highway] road %s: `%s` does not pass within %.0f m of its `leave` - no road", id.c_str(), parent.c_str(), double(R.reach)); continue; }
            const LineAt la = line_at(*course, course->s[bi]);
            q = la.p; tg = la.t; h0 = la.h;
        }
        glm::vec2 out(-tg.y, tg.x);
        if (glm::dot(out, gate - q) < 0.0f) out = -out;
        const float y0 = h0 - cross_fall(7.0f), y1 = R.arrive.y;
        std::vector<float> sq = R.square;
        if (sq.empty()) sq = R.search ? std::vector<float>{ 7.0f, 45.0f } : std::vector<float>{ 7.0f, 22.0f };
        Line S;
        S.k = R.dirt ? kDirtK : 0.5f * R.width / kPaved;      // (dirt: the ground shader lays no asphalt on this width class)
        float total = 0.0f;
        if (!R.search) {
            // AN ACCESS ROAD: a smooth curve through its points, climbing evenly (half an even grade, half eased)
            std::vector<glm::vec2> c;
            for (const float d : sq) c.push_back(q + out * d);
            for (const glm::vec2& v : R.via) c.push_back(v);
            c.push_back(gate);
            // (2026-12-11: a `square` stretch is STRAIGHT - with two points the old curve bent between them already (Shoreside's
            //  bent from 22 m in a 17 m radius); with three the stretch to the last but one already was, and the bend begins at
            //  the last as before, so the models laid along those roads - the mall's pavements - keep their place. A road with
            //  no `square` statement (the default 7 22) is drawn as before: the mall's west road, whose model follows its curve -
            //  junction_check.h known())
            const size_t n_sq = R.square.empty() ? 0 : sq.size() >= 3 ? sq.size() - 1 : sq.size();
            const std::vector<glm::vec2> pl = curve_through(c, n_sq, out, 4.0f);
            std::vector<float> run(pl.size(), 0.0f);
            for (size_t i = 1; i < pl.size(); ++i) run[i] = run[i - 1] + glm::distance(pl[i], pl[i - 1]);
            total = run.back();
            for (size_t i = 0; i < pl.size(); ++i) {
                const float u = std::clamp((run[i] - R.ease0) / std::max(total - R.ease1, 1.0f), 0.0f, 1.0f);
                S.p.push_back(glm::vec3(pl[i].x, glm::mix(y0, y1, glm::mix(u, u * u * (3.0f - 2.0f * u), 0.5f)), pl[i].y));
            }
        } else {
            // A SEARCHED ROAD: between the square-off point and each `via` the cheapest way over the land - 40 m stations
            // free to lie 150 m either side of the straight line, a station's cost its length, more where it climbs
            // (2.5 x at `grade`), where it turns, in water and in what it must avoid - then straight to `arrive`.
            const glm::vec2 a0 = q + out * sq[0], a1 = q + out * sq[1];
            std::vector<glm::vec2> anchors{ a1 };
            for (const glm::vec2& v : R.via) anchors.push_back(v);
            std::vector<glm::vec2> way{ a0, a1 };
            for (size_t leg = 0; leg + 1 < anchors.size(); ++leg) {
                const glm::vec2 a = anchors[leg], b = anchors[leg + 1];
                const float len = glm::distance(a, b);
                const int n = std::max(2, int(len / 40.0f));
                const glm::vec2 u = (b - a) / len, sd(-u.y, u.x);
                constexpr int K = 21, M = K / 2;                        // offsets: (j - 10) x 15 m
                std::vector<float> cost(size_t(n + 1) * K, 1e18f), hh(size_t(n + 1) * K);
                std::vector<int> from_j(size_t(n + 1) * K, -1);
                auto at = [&](int i, int j) { return a + u * (len * float(i) / float(n)) + sd * (float(j - M) * 15.0f); };
                for (int i = 0; i <= n; ++i) for (int j = 0; j < K; ++j) hh[size_t(i * K + j)] = Hn(at(i, j));
                cost[M] = 0.0f;
                for (int i = 1; i <= n; ++i)
                    for (int j = 0; j < K; ++j) {
                        if (i == n && j != M) continue;
                        const glm::vec2 p = at(i, j);
                        const float h = hh[size_t(i * K + j)];
                        float own = 0.0f;
                        for (const auto& w : R.water) if (h < wl + w.below) { own += w.cost; break; }
                        for (const auto& av : R.avoid) {
                            if (av.disc ? glm::distance(p, glm::vec2(av.a.x, av.a.y)) < av.a.z : (p.x > av.a.x && p.x < av.a.z && p.y > av.a.y && p.y < av.a.w)) own += 1.0e5f;
                        }
                        for (int k = std::max(0, j - 3); k <= std::min(K - 1, j + 3); ++k) {
                            const float c0 = cost[size_t((i - 1) * K + k)];
                            if (c0 > 1e17f) continue;
                            const float d = glm::distance(p, at(i - 1, k));
                            const float g = std::abs(h - hh[size_t((i - 1) * K + k)]) / d;
                            const float cc = c0 + own + d * (1.0f + 1.5f * (g / R.grade_ref) * (g / R.grade_ref)) + 0.6f * float((j - k) * (j - k)) * 15.0f;
                            if (cc < cost[size_t(i * K + j)]) { cost[size_t(i * K + j)] = cc; from_j[size_t(i * K + j)] = k; }
                        }
                    }
                std::vector<glm::vec2> rev;
                for (int i = n, j = M; i >= 1; --i) { rev.push_back(at(i, j)); j = from_j[size_t(i * K + j)]; if (j < 0) j = M; }
                for (size_t i = rev.size(); i-- > 0;) way.push_back(rev[i]);
            }
            way.push_back(gate);
            std::vector<glm::vec2> pts = resample(way, 8.0f);
            if (pts.size() < 12) { log::warnf("[highway] road %s: too short to be a searched road - no road", id.c_str()); continue; }
            {   // (bends: a running mean, eased in over 15 m either side of the square stretch's end - 30 .. 60 m for the default 45: a dirt mouth's record holds a straight first 30 m, highway.h kDirtMouth - and the last metres kept straight)
                std::vector<glm::vec2> sm = pts;
                smooth(sm, R.bend_r, R.bend_n);
                for (size_t i = 0; i < pts.size(); ++i)
                    pts[i] = glm::mix(pts[i], sm[i], sstep(sq[1] - 15.0f, sq[1] + 15.0f, glm::distance(pts[i], a0)) * sstep(R.straight0, R.straight1, glm::distance(pts[i], gate)));
            }
            const size_t m = pts.size();
            std::vector<float> hs(m), sa(m, 0.0f);
            std::vector<uint8_t> wet(m);
            for (size_t i = 0; i < m; ++i) { const float h = Hn(pts[i]); wet[i] = h < wl + 0.6f; hs[i] = std::max(h, wl + R.clear); }
            for (size_t i = 1; i < m; ++i) sa[i] = sa[i - 1] + glm::distance(pts[i], pts[i - 1]);
            if (R.level_water)
                for (size_t i = 0; i < m;) {                              // (level from bank to bank over the water)
                    if (!wet[i]) { ++i; continue; }
                    size_t j = i; while (j < m && wet[j]) ++j;
                    const size_t a = i >= 3 ? i - 3 : 0, b = std::min(j + 2, m - 1);
                    for (size_t k = a; k <= b; ++k) hs[k] = glm::mix(hs[a], hs[b], float(k - a) / float(std::max<size_t>(b - a, 1)));
                    i = j;
                }
            smooth(hs, R.prof_r, R.prof_n);
            const float g = R.max_grade;
            {   // NOWHERE STEEPER THAN `grade`: the mean of the land's lower and upper envelopes - cuts through the crests,
                // fill across the hollows.
                std::vector<float> lo2 = hs, hi2 = hs;
                for (size_t i = 1; i < m; ++i) { const float ds = sa[i] - sa[i - 1]; lo2[i] = std::min(lo2[i], lo2[i - 1] + g * ds); hi2[i] = std::max(hi2[i], hi2[i - 1] - g * ds); }
                for (size_t i = m - 1; i-- > 0;) { const float ds = sa[i + 1] - sa[i]; lo2[i] = std::min(lo2[i], lo2[i + 1] + g * ds); hi2[i] = std::max(hi2[i], hi2[i + 1] - g * ds); }
                for (size_t i = 0; i < m; ++i) hs[i] = 0.5f * (lo2[i] + hi2[i]);
            }
            {   // the two fixed heights as hard limits: cones on them
                std::vector<float> lo(m, -1e9f), hi(m, 1e9f);
                for (size_t i = 0; i < m; ++i) {
                    if (sa[i] < 12.0f) lo[i] = hi[i] = y0;
                    else if (glm::distance(pts[i], gate) < R.pin) lo[i] = hi[i] = y1;
                }
                for (size_t i = 1; i < m; ++i) { lo[i] = std::max(lo[i], lo[i - 1] - g * (sa[i] - sa[i - 1])); hi[i] = std::min(hi[i], hi[i - 1] + g * (sa[i] - sa[i - 1])); }
                for (size_t i = m - 1; i-- > 0;) { lo[i] = std::max(lo[i], lo[i + 1] - g * (sa[i + 1] - sa[i])); hi[i] = std::min(hi[i], hi[i + 1] + g * (sa[i + 1] - sa[i])); }
                for (size_t i = 0; i < m; ++i) hs[i] = lo[i] <= hi[i] ? std::clamp(hs[i], lo[i], hi[i]) : 0.5f * (lo[i] + hi[i]);
                smooth(hs, 2, 1);
                if (R.pin_again) for (size_t i = 0; i < m; ++i) { if (sa[i] < 12.0f) hs[i] = y0; else if (glm::distance(pts[i], gate) < R.pin) hs[i] = y1; }
            }
            auto P3 = [&](long i) { const size_t k = size_t(std::clamp(i, 0L, long(m) - 1)); return glm::vec3(pts[k].x, hs[k], pts[k].y); };
            for (long i = 0; i + 1 < long(m); ++i) {
                const glm::vec3 p0 = P3(i - 1), p1 = P3(i), p2 = P3(i + 1), p3 = P3(i + 2);
                for (int k = 0; k < 2; ++k) {
                    const float tt = float(k) / 2.0f, t2 = tt * tt, t3 = t2 * tt;
                    S.p.push_back(0.5f * ((2.0f * p1) + (-p0 + p2) * tt + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3));
                }
            }
            S.p.push_back(P3(long(m) - 1));
        }
        finish_line(S, R.chainage);
        if (R.search) total = S.s.back() - R.chainage;
        float steep = 0.0f;
        for (size_t i = 1; i < S.p.size(); ++i) steep = std::max(steep, std::abs(S.p[i].y - S.p[i - 1].y) / std::max(S.s[i] - S.s[i - 1], 0.5f));
        const int line = int(g_lines.size());
        // (the four roads whose junction records are made by their own lines in build: the variables those read)
        bool own_mouth = true;
        if (id == "quarry/haul") { g_quarry_road = line; g_quarry_T = glm::vec3(q.x, h0, q.y); g_quarry_out = out; }
        else if (id == "power_station/access") g_power_road = line;
        else if (id == "shoreside/access") g_shoreside_road = line;
        else if (id == "works_depot/access") g_depot_road = line;
        else own_mouth = parent == "pass";      // (no mouth record on the pass: its asphalt is the mountain's own, and the dirt runs up to its shoulder)
        g_pkg_roads.push_back({ line, R.end_width, D.pkg, own_mouth, R.mouth, R.lanes });
        name_road(id, line);
        log::infof("[highway] road %s (%s%s, off `%s`): %.0f m from (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f), %.1f %% on average, steepest %.1f %%", id.c_str(), R.dirt ? "dirt" : "asphalt", R.search ? ", searched" : "", parent.c_str(),
                   double(total), double(q.x), double(y0), double(q.y), double(gate.x), double(y1), double(gate.y), double(100.0f * std::abs(y1 - y0) / std::max(total, 1.0f)), double(steep * 100.0f));
        g_lines.push_back(std::move(S));
    }
}

// A JUNCTION WITH TWO LANES EACH WAY (2026-12-27; engine/gate_junction.h; the hotel's, and every package's road with `lanes 2`):
// both roads widened by one record - a kBay laid about the junction itself, both sides at once (kTagLanes).
// (`gates` false: Shoreside's - its narrow road has three lanes near the junction only: gate_junction.h kSideIn)
void add_lanes(const Junction& J, bool gates) {
    if (int(g_jns.size()) >= kJnMax) return;
    Junction W;
    W.on = true; W.kind = Junction::kBay; W.tag = Junction::kTagLanes; W.line = -1;
    W.j = J.j; W.w = J.w; W.k = gate_junction::kWiden;
    W.hs[0] = W.hs[1] = 0.0f; W.hs[2] = gate_junction::kFull; W.hs[3] = gate_junction::kTaper;
    g_jns.push_back(W);
    // (a record reaches 48 m to either side of the road it lies along: a side road longer than that has one of its own, along it)
    const Line& S = g_lines[size_t(J.line)];
    const float all = S.s.back() - J.s0;
    if (!gates && int(g_jns.size()) < kJnMax) {
        using namespace gate_junction;
        W.j = J.j + J.w * kFanAt; W.w = glm::vec2(-J.w.y, J.w.x); W.k = kFanWiden;
        W.hs[2] = kFanFull - kFanAt; W.hs[3] = kFanEnd - kFanFull;
        g_jns.push_back(W);
    }
    if (!gates || all < 46.0f || int(g_jns.size()) >= kJnMax) return;
    const LineAt m = line_at(S, J.s0 + 0.5f * all);
    W.j = m.p; W.w = glm::vec2(-m.t.y, m.t.x);
    W.hs[2] = 0.5f * all; W.hs[3] = 1.0f;
    g_jns.push_back(W);
}
}  // namespace net
namespace {

int g_road_count = -1, g_track_loop = -1, g_track_access = -1, g_track_pit = -1;
glm::vec3 g_track_T(0.0f); glm::vec2 g_track_out(0.0f);
int g_hill_track = -1;
float g_wl = 0.0f;                 // (the water level the roads were built with: in_track_works asks the land's height)
bool g_pull_on = false; glm::vec2 g_pull_c(0.0f), g_pull_along(0.0f), g_pull_out(0.0f);      // (the hill track's pull-out: hill_pullout)
glm::vec3 g_hill_T(0.0f);          // where it leaves the castle lane: the point on the lane's centre line (x, its height, z)
glm::vec2 g_hill_out(0.0f);        // ... and the way it leaves (unit, square off the lane)
float g_hill_km = kLaneWidth;      // ... and the lane's width class
// ---- THE BAKE (2026-12-10; engine/highway_roadnet.h) -------------------------------------------------------------------
// Every piece of state build() makes, visited in one order by one function for writing and for reading - so the two
// cannot drift apart. A NEW VARIABLE THAT build() SETS AND A QUERY READS GOES INTO walk(), and kBuilderVersion is
// bumped. Field by field (no struct is copied whole: padding bytes would make two equal networks differ).
// kBuilderVersion: bump it whenever the builder (or the land's formula under it) would make a different road from the
// same inputs - the shipped bake is then not used until `vibe_roadbake` has written it again (the test
// [roadbake] "the shipped bake" fails while a bake that claims today's inputs is not today's search).
// 6 adds the paved circuit and access roads branching off the power station road.
constexpr uint32_t kBuilderVersion = 15;         // (15: a ramp leans with its road through the whole paved wedge (2026-12-29); 14: the south highway climbs before the hospital's road (2026-12-29); 13: a ramp on a road's shoulder lies in that road's slope, and climbs when it is clear of it (2026-12-29); 12: a lane of its own for every turn at Shoreside's junction (2026-12-27); 11: `lanes 2` in a roads file, the airfield's road a road of its own (2026-12-27); 10: the tower's junction with four lanes, its road ends at the gate plaza (2026-12-27, gate_junction.h); 9: Shoreside's mouth has lights, no give-way dashes (2026-12-26); 8: package roads are planned on the sea cliffs' clifftop (2026-12-25); 7: home.paint - the ramps' lines run into the highway's own (2026-12-25, ramp_taper.h Merge); 5: home.paint - the slip lanes' outer lines taper out from the road's edge line, the gores are chevrons (2026-12-12, engine/ramp_taper.h); 2: a package road's `mouth` and the packages' bus stops - place_roads.h - are part of the state; 3: the bake also writes the ramps' paint, levels/city/world/home.paint - engine/road_paint.h; 4: the junctions round - drawn roads square and straight off their road (curve_through), the tower's and the hospital's side roads square with kSideMouth records)
constexpr uint32_t kBakeMagic = 0x42525656u;          // "VVRB"
constexpr uint32_t kBakeFormat = 1;
const char* g_source = "";                             // roadnet::source()

struct Writer {
    static constexpr bool reading = false;
    std::string b;
    bool ok = true;
    template <typename T> void v(T& x) { static_assert(std::is_trivially_copyable_v<T>); b.append(reinterpret_cast<const char*>(&x), sizeof(T)); }
    void flag(bool& x) { uint8_t u = x ? 1 : 0; v(u); }
    template <typename T> void vec(std::vector<T>& x) { uint32_t n = uint32_t(x.size()); v(n); if (n) b.append(reinterpret_cast<const char*>(x.data()), sizeof(T) * n); }
    void str(std::string& s) { uint32_t n = uint32_t(s.size()); v(n); b.append(s); }
    bool count(uint32_t& n, size_t) { v(n); return true; }
};
struct Reader {
    static constexpr bool reading = true;
    const char* p = nullptr; const char* e = nullptr;
    bool ok = true;
    bool need(size_t n) { if (!ok || size_t(e - p) < n) ok = false; return ok; }
    template <typename T> void v(T& x) { static_assert(std::is_trivially_copyable_v<T>); if (need(sizeof(T))) { std::memcpy(&x, p, sizeof(T)); p += sizeof(T); } }
    void flag(bool& x) { uint8_t u = 0; v(u); x = u != 0; }
    template <typename T> void vec(std::vector<T>& x) { uint32_t n = 0; v(n); if (!need(size_t(n) * sizeof(T))) return; x.resize(n); if (n) std::memcpy(x.data(), p, sizeof(T) * n); p += sizeof(T) * n; }
    void str(std::string& s) { uint32_t n = 0; v(n); if (!need(n)) return; s.assign(p, n); p += n; }
    bool count(uint32_t& n, size_t each) { v(n); return need(size_t(n) * each); }      // (a count no file of this size can hold: not read)
};
template <typename IO> void walk_jn(IO& io, Junction& J) {
    io.flag(J.on); io.v(J.kind); io.v(J.tag); io.v(J.stop_side); io.v(J.line); io.v(J.j); io.v(J.w); io.v(J.k); io.v(J.km); io.v(J.s0); io.v(J.flare);
    for (float& h : J.hs) io.v(h);
}
template <typename IO> void walk_spans(IO& io, std::vector<Span>& v) {
    uint32_t n = uint32_t(v.size());
    if (!io.count(n, 14)) return;
    if (IO::reading) v.resize(n);
    for (Span& s : v) { io.v(s.li); io.v(s.a); io.v(s.b); io.flag(s.land); io.v(s.kind); }
}
template <typename IO> void walk(IO& io) {
    uint32_t n = uint32_t(g_lines.size());
    if (!io.count(n, 20)) return;
    if (IO::reading) g_lines.assign(n, Line{});
    for (Line& L : g_lines) { io.vec(L.p); io.vec(L.s); io.v(L.k); io.vec(L.fly); io.flag(L.ramp); io.flag(L.square0); io.flag(L.flip); io.vec(L.sheet); io.vec(L.lean); }
    walk_spans(io, g_spans);
    walk_spans(io, g_fly_spans);
    io.v(g_ramp_box); io.v(g_junction); io.v(g_tightest);
    n = uint32_t(g_named.size());
    if (!io.count(n, 8)) return;
    if (IO::reading) g_named.assign(n, NamedRoad{});
    for (NamedRoad& r : g_named) { io.str(r.id); io.v(r.line); }
    io.v(g_lane_end); io.v(g_lane_end_dir); walk_jn(io, g_jn); io.v(g_south_len); io.v(g_south_info);
    n = uint32_t(g_jns.size());
    if (!io.count(n, 60)) return;
    if (IO::reading) g_jns.assign(n, Junction{});
    g_far_plain = -1;
    for (Junction& J : g_jns) walk_jn(io, J);
    for (int r = 0; r < 4; ++r) { io.v(g_ix_len[r]); io.v(g_ix_line[r]); }
    io.v(g_tower_road); io.v(g_hospital_road); io.v(g_shoreside_road); io.v(g_depot_road);
    io.vec(g_south_pts); io.vec(g_south_hs);
    io.v(g_quarry_road); io.v(g_mine_stop); io.flag(g_mine_stop_on); io.flag(g_mine_stop_bay); io.v(g_quarry_T); io.v(g_quarry_out); io.v(g_power_road);
    n = uint32_t(g_pkg_roads.size());
    if (!io.count(n, 17)) return;
    if (IO::reading) g_pkg_roads.assign(n, PkgRoad{});
    for (PkgRoad& r : g_pkg_roads) { io.v(r.line); io.v(r.end_width); io.str(r.id); io.flag(r.own_mouth); io.v(r.mouth); io.v(r.lanes); }
    n = uint32_t(g_bus_places.size());
    if (!io.count(n, 33)) return;
    if (IO::reading) g_bus_places.assign(n, BusPlace{});
    for (BusPlace& b : g_bus_places) { io.str(b.id); io.v(b.line); io.v(b.at); io.flag(b.bay); io.v(b.dest); }
    io.v(g_road_count); io.v(g_track_loop); io.v(g_track_access); io.v(g_track_pit); io.v(g_track_T); io.v(g_track_out);
    io.v(g_hill_track); io.v(g_wl); io.flag(g_pull_on); io.v(g_pull_c); io.v(g_pull_along); io.v(g_pull_out); io.v(g_hill_T); io.v(g_hill_out); io.v(g_hill_km);
}
std::string state_bytes() { Writer w; walk(w); return std::move(w.b); }
bool read_state(std::string_view bytes) {
    Reader r; r.p = bytes.data(); r.e = bytes.data() + bytes.size();
    walk(r);
    return r.ok && r.p == r.e;
}
// (the state before any build: what reset() goes back to - made at static initialisation, after every variable above)
const std::string g_pristine = state_bytes();

uint64_t fnv(uint64_t h, const void* data, size_t n) {
    const auto* c = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < n; ++i) { h ^= c[i]; h *= 1099511628211ull; }
    return h;
}
uint64_t fnv_str(uint64_t h, std::string_view s) { const uint64_t n = s.size(); h = fnv(h, &n, sizeof n); return fnv(h, s.data(), s.size()); }

// The hooks that change what build() makes (the test holds this file's getenv calls to this list).
const std::vector<const char*> kBakeHooks = {
    "VIBE_NO_AIRFIELD", "VIBE_NO_BRIDGES", "VIBE_NO_BUS_BAY", "VIBE_NO_DIRT_MOUTH", "VIBE_NO_HILL_PULLOUT",
    "VIBE_NO_HILL_TRACK", "VIBE_NO_HOSPITAL", "VIBE_NO_INTERCHANGE", "VIBE_NO_JUNCTION", "VIBE_NO_LANE", "VIBE_NO_LAUNCH_MOUTH",
    "VIBE_NO_MINE_STOP", "VIBE_NO_PIT_LANE", "VIBE_NO_POWER", "VIBE_NO_QUARRY_ROAD", "VIBE_NO_ROAD_END", "VIBE_NO_SHORESIDE",
    "VIBE_NO_SIDE_MOUTH", "VIBE_NO_SOUTH_HIGHWAY", "VIBE_NO_STATION_GAP", "VIBE_NO_WORKS_DEPOT", "VIBE_NO_TRACK",
};
// (not in it: VIBE_OLD_BRIDGE_ENDS - read by the queries, not by build; VIBE_ROAD_BAKE / _VERIFY - this file's own)

uint64_t inputs_signature(float water_level) {
    uint64_t h = 1469598103934665603ull;
    h = fnv(h, &kBuilderVersion, sizeof kBuilderVersion);
    h = fnv(h, &water_level, sizeof water_level);
    for (const char* k : kBakeHooks) { const char* e = std::getenv(k); h = fnv_str(h, k); h = fnv_str(h, e ? std::string_view(e) : std::string_view("\x01unset")); }
    // the land: home's level file (its ground shapes) and every place package's blocks and roads, in the order the
    // builder reads them (by id); the race track's file
    const res::Blob lvl = res::read("asset:world/home.places");
    h = fnv_str(h, lvl.ok ? lvl.text() : std::string_view("\x01none"));
    for (const place_package::Record& r : place_package::records()) { h = fnv_str(h, r.id); h = fnv_str(h, r.places_text); h = fnv_str(h, r.roads_text); }
    const res::Blob trk = res::read("asset:world/home.track");
    h = fnv_str(h, trk.ok ? trk.text() : std::string_view("\x01none"));
    const auto circuit=res::read(kCircuitFile);
    if (circuit.ok) h=fnv_str(h,circuit.text());
    h = fnv_str(h, wc::rivers_text());
    return h;
}

void log_named_roads() {
    for (const NamedRoad& n : g_named) {
        const Line& L = g_lines[size_t(n.line)];
        log::infof("[highway] road %-22s line %2d, %4zu points, %6.0f m from (%.3f, %.3f, %.3f), print %016llx", n.id.c_str(), n.line, L.p.size(), double(L.s.back() - L.s.front()), double(L.p.front().x), double(L.p.front().y), double(L.p.front().z), static_cast<unsigned long long>(print_of(L)));
    }
}

// The file: magic, format, the inputs' signature, the water level, the state's length, its FNV, the state.
struct BakeHead { uint32_t magic, format; uint64_t sig; float water; uint32_t pad; uint64_t len, sum; };
static_assert(sizeof(BakeHead) == 40);
bool load_bake(const std::vector<uint8_t>& file, float water_level, std::string* why, bool any_inputs = false) {
    auto fail = [&](const char* w) { if (why) *why = w; return false; };
    BakeHead H{};
    if (file.size() < sizeof H) return fail("not a road bake: too short");
    std::memcpy(&H, file.data(), sizeof H);
    if (H.magic != kBakeMagic) return fail("not a road bake");
    if (H.format != kBakeFormat) return fail("another format of bake");
    if (H.len != file.size() - sizeof H) return fail("cut short");
    const std::string_view st(reinterpret_cast<const char*>(file.data()) + sizeof H, size_t(H.len));
    if (fnv(1469598103934665603ull, st.data(), st.size()) != H.sum) return fail("damaged (its checksum)");
    if (H.water != water_level) return fail("made for another water level");
    if (!any_inputs && H.sig != inputs_signature(water_level)) return fail("its inputs changed: the builder's version, a hook, home.places, a place package's places or roads, or the race track");
    if (!read_state(st)) { read_state(g_pristine); return fail("its state could not be read"); }
    return true;
}

void join_roads();
void index_all() { g_grid.clear(); for (uint32_t li = 0; li < g_lines.size(); ++li) index_line(li); join_roads(); }

}  // namespace

bool ready() { return g_ready.load(std::memory_order_acquire); }

void add_line(const std::vector<glm::vec3>& pts, float s0, float width) {
    if (pts.size() < 2) return;
    Line L;
    L.p = pts;
    L.k = std::clamp(width, 0.1f, 2.0f);
    finish_line(L, s0);
    g_lines.push_back(std::move(L));
    index_line(uint32_t(g_lines.size() - 1));
}

net::Planner g_planner = nullptr;
static void search_network(float water_level);
static constexpr const char* kOwnBake = "cache:home.roadnet";

// THE NETWORK AT START-UP (2026-12-10): read from the bake (engine/highway_roadnet.h) when it was made from today's inputs,
// else searched as before - with a line in the log that says why.
void build(float water_level) {
    std::lock_guard<std::mutex> lk(g_build_mutex);
    if (g_ready.load()) return;
    if (res::no_level()) {      // (the planet alone: no roads, and nothing to search them between)
        read_state(g_pristine); g_grid.clear(); g_road_defs.clear();
        g_source = "no level";
        log::infof("[highway] no level: no roads");
        g_ready.store(true, std::memory_order_release);
        return;
    }
    const char* use = std::getenv("VIBE_ROAD_BAKE");          // VIBE_ROAD_BAKE=0: the road network is always searched, the baked file (levels/city/world/home.roadnet) is not read
    const bool verify = std::getenv("VIBE_ROAD_BAKE_VERIFY") != nullptr;      // VIBE_ROAD_BAKE_VERIFY=1: the roads are searched (timed), then read from the baked file as usual (timed) and the two states compared bit for bit in the log; the game goes on with the file's
    const bool outside = !world_sources::get().folders.empty() || !world_sources::get().remote.empty();
    std::string searched;
    if (verify) {
        search_network(water_level);
        searched = state_bytes();
        read_state(g_pristine); g_grid.clear(); g_road_defs.clear();
    }
    if (!(use && use[0] == '0')) {
        const auto t0 = std::chrono::steady_clock::now();
        res::Blob b = res::read(roadnet::kFile);
        std::string why = b.ok ? std::string() : "not there";
        bool read = b.ok && load_bake(b.bytes, water_level, &why);
        if (!read && outside) {      // (what this machine searched before for the same land: OUR OWN BAKE, below)
            if (res::Blob own = res::read(kOwnBake); own.ok && load_bake(own.bytes, water_level, nullptr)) { read = true; b = std::move(own); }
        }
        if (read) {
            index_all();
            g_source = "bake";
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            log_named_roads();
            double km = 0.0; size_t pts = 0;
            for (const Line& L : g_lines) { if (!L.s.empty()) km += double(L.s.back() - L.s.front()) * 0.001; pts += L.p.size(); }
            log::infof("[highway] the network: read from %s in %.1f ms (its inputs' signature checked, the cell index made; no search), %zu lines, %.1f km, %zu points, %zu junction records",
                       b.path.c_str(), ms, g_lines.size(), km, pts, g_jns.size());
            if (verify) {
                const std::string mine = state_bytes();
                size_t first = 0;
                while (first < mine.size() && first < searched.size() && mine[first] == searched[first]) ++first;
                log::infof("[highway] VERIFY: the searched network is %s the baked file's (%zu / %zu bytes of state)%s", mine == searched ? "BIT FOR BIT" : "NOT",
                           searched.size(), mine.size(), mine == searched ? "" : (" - first difference at byte " + std::to_string(first)).c_str());
            }
            g_ready.store(true, std::memory_order_release);
            return;
        }
        log::warnf("[highway] the baked road network %s is not used - %s: the roads are searched (vibe_roadbake writes it again)", res::where(roadnet::kFile).c_str(), why.c_str());
    }
    if (verify) read_state(g_pristine);
    search_network(water_level);
    g_source = "search";
    g_ready.store(true, std::memory_order_release);
    // OUR OWN BAKE (2026-12-25). A place from outside (engine/world_sources.h) shapes the land and may bring roads: the shipped file does not
    // hold for it, and the roads were searched at every start. What was found is kept beside the fetched places and read the next time.
    if (outside && !verify && !(use && use[0] == '0')) {
        const std::vector<uint8_t> file = roadnet::save(water_level);
        const std::filesystem::path p = std::filesystem::u8path(res::where(kOwnBake)), tmp = std::filesystem::path(p).concat(".new");
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        { std::ofstream f(tmp, std::ios::binary); f.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size())); if (!f) ec = std::make_error_code(std::errc::io_error); }
        if (!ec) std::filesystem::rename(tmp, p, ec);
        if (ec) log::warnf("[highway] the searched roads could not be kept in %s", p.string().c_str());
    }
}

static void search_network(float water_level) {
    g_wl = water_level;
    // (the route and its heights from the land as it was before the service station: terrain.h)
    struct NoStation { NoStation() { world_ground_without_station(true); } ~NoStation() { world_ground_without_station(false); } } no_station;
    const auto t_build = std::chrono::steady_clock::now();      // (what the network costs at start-up: the log line at the end - 2026-12-10, the streamed highways' "measure first")
    // THE LEVEL'S MAIN ROADS are its own code's (net::planned_by): their lines, the packages' roads along them, their junctions.
    if (g_planner) g_planner(water_level);
    else {
        log::warnf("[highway] nothing here knows how the level's main roads run (its code: engine/highway_net.h planned_by): the packages' roads alone");
        read_road_defs();
    }
    // ... and the place packages' roads (build_package_roads): a kSideMouth where each leaves the course, a kEnd where
    // it meets the plot's asphalt (a mesh). After everybody else's: if the records run out, it is these mouths that
    // are the field's alone.
    if (!std::getenv("VIBE_NO_JUNCTION")) for (const PkgRoad& R : g_pkg_roads) {
        if (R.own_mouth) continue;      // (made above, by its own lines)
        const Line& S = g_lines[size_t(R.line)];
        const bool end = R.end_width > 0.0f;
        if (S.p.size() > 3 && int(g_jns.size()) + (end ? 1 : 0) < kJnMax && !std::getenv("VIBE_NO_SIDE_MOUTH")) {
            const glm::vec2 p0(S.p[0].x, S.p[0].z), p1(S.p[1].x, S.p[1].z);
            Junction J;
            J.on = true; J.kind = Junction::kSideMouth; J.line = R.line;
            J.w = glm::normalize(p1 - p0); J.j = p0 - J.w * 7.0f;
            J.k = S.k; J.s0 = S.s[0] - 7.0f;
            if (R.id=="northbank" && g_power_road>=0) J.km=g_lines[size_t(g_power_road)].k;
            if (R.mouth > 0.0f) {       // (its corners' radius: the record's box is 16 m either side of the axis - road_field.glsl rm_jn_surf_in)
                J.flare = std::min(R.mouth, 14.5f - kPaved * S.k);
                if (J.flare < R.mouth) log::warnf("[highway] package %s: its road's `mouth %.1f` is cut to %.1f m (a mouth's record holds 14.5 m from the axis)", R.id.c_str(), double(R.mouth), double(J.flare));
            }
            for (float& h : J.hs) h = S.p[0].y;
            if (R.lanes > 1) { J.flare = gate_junction::kCorner; J.stop_side = 2.0f; }      // (its lights paint their stop lines: no give-way dashes)
            g_jns.push_back(J);
            if (R.lanes > 1) add_lanes(J);
            if (end && !std::getenv("VIBE_NO_ROAD_END")) {
                const glm::vec3 a = S.p[S.p.size() - 2], b = S.p.back();
                Junction E;
                E.on = true; E.kind = Junction::kEnd; E.line = -1;
                E.j = glm::vec2(b.x, b.z); E.w = glm::normalize(glm::vec2(b.x - a.x, b.z - a.z));
                E.k = (R.lanes > 1 ? 250.0f : R.end_width) / kPaved;      // (a gate plaza and what lies behind it: open paving all the way)
                for (float& h : E.hs) h = b.y;
                g_jns.push_back(E);
            }
        } else log::warnf("[highway] package %s: no junction record left (kJnMax %d): its road's mouth is the field's alone", R.id.c_str(), kJnMax);
    }
    // ... and the packages' bus stops (place_roads.h `busstop`): the place on its road's centre line, and with `bay` a kBay
    // record as the mine's stop has (the lay-bys either side, their kerbs: highway_furniture.cpp).
    for (const StopDef& D : g_stop_defs) {
        int li = -1;
        for (const NamedRoad& n : g_named) if (n.id == D.b.on) li = n.line;
        if (D.b.on == "course" && !g_lines.empty()) li = 0;
        if (li < 0 || g_lines[size_t(li)].p.size() < 8) { log::warnf("[highway] bus stop %s/%s: no road `%s` - no stop", D.pkg.c_str(), D.b.name.c_str(), D.b.on.c_str()); continue; }
        const std::vector<glm::vec3>& C = g_lines[size_t(li)].p;
        size_t at = 1; float bd = 1e30f;
        for (size_t i = 1; i + 1 < C.size(); ++i) { const float d = glm::distance(glm::vec2(C[i].x, C[i].z), D.b.at); if (d < bd) { bd = d; at = i; } }
        if (bd > 60.0f) { log::warnf("[highway] bus stop %s/%s: `%s` does not pass within 60 m of it - no stop", D.pkg.c_str(), D.b.name.c_str(), D.b.on.c_str()); continue; }
        BusPlace P;
        P.id = D.pkg + "/" + D.b.name; P.line = li; P.at = glm::vec2(C[at].x, C[at].z);
        P.dest = D.b.has_dest ? D.b.dest : glm::vec3(P.at.x, 0.0f, P.at.y);
        if (D.b.bay && !std::getenv("VIBE_NO_BUS_BAY") && int(g_jns.size()) < kJnMax) {
            const glm::vec2 f = glm::normalize(glm::vec2(C[at + 1].x - C[at - 1].x, C[at + 1].z - C[at - 1].z));
            Junction J;
            J.on = true; J.kind = Junction::kBay; J.line = -1;
            J.j = P.at; J.w = glm::vec2(-f.y, f.x);
            J.k = kBayDepth;
            for (float& h : J.hs) h = 0.0f;
            J.hs[0] = kBayStopOff; J.hs[1] = -kBayStopOff; J.hs[2] = kBayHalf; J.hs[3] = kBayTaper;
            g_jns.push_back(J);
            P.bay = true;
        }
        log::infof("[bus] stop %s: on `%s` at (%.0f, %.0f)%s", P.id.c_str(), D.b.on.c_str(), double(P.at.x), double(P.at.y), P.bay ? "; a bay either side" : "; no bay");
        g_bus_places.push_back(std::move(P));
    }
    log::infof("[highway] %zu of %d junction records in use", g_jns.size(), kJnMax);
    // (the roads by name: what highway::road_line answers - and each road's print, the same number while it is the same road)
    // (EVERY line has an id since 2026-12-10 - the API by (road id, chainage): highway.h RoadAt. The ramps, the hill track and
    //  the race track's lines had none; a line nobody named would be `line/<n>`, which no code should ask for.)
    {
        for (size_t li = 0; li < g_lines.size(); ++li)
            if (road_id(int(li)).empty()) { log::warnf("[highway] line %zu has no id: line/%zu", li, li); name_road("line/" + std::to_string(li), int(li)); }
    }
    log_named_roads();
    const auto t_lines = std::chrono::steady_clock::now();
    index_all();
    // Bridges: where the line runs well above the natural ground AND that ground is under
    // water somewhere in the run - a river's mouth, a cove. (A dry dip stays an embankment.)
    g_spans.clear();
    if (!g_lines.empty() && !std::getenv("VIBE_NO_BRIDGES")) {
      for (uint32_t li = 0; li < g_lines.size(); ++li) {
        const Line& H = g_lines[li];
        const size_t n = H.p.size();
        std::vector<uint8_t> low(n), wet(n);
        for (size_t i = 0; i < n; ++i) {
            const float hn = world_ground_height_natural(H.p[i].x, H.p[i].z, water_level, 9);
            low[i] = hn < H.p[i].y - 1.3f; wet[i] = hn < water_level + 0.15f;
            // (2026-12-24: over a river of the level's data - its channel is not in the ground the roads are planned on)
            const glm::vec2 q(H.p[i].x, H.p[i].z);
            const wc::At A = wc::at(wc::rivers(), q);
            if (A.on) { low[i] = low[i] || wc::carve(wc::rivers(), hn, q) < H.p[i].y - 1.3f; wet[i] = wet[i] || A.dist < wc::wet_reach(A); }
        }
        for (size_t i = 0; i < n;) {
            if (!low[i]) { ++i; continue; }
            size_t j = i; bool w = false;
            while (j < n && low[j]) { w = w || wet[j]; ++j; }
            // (the hill track leaves the castle lane straight onto its bridge: its first point stands over the lane's river bank)
            if (w && j < n && (i > 0 || int(li) == g_hill_track)) {
                // (its ends on the banks: half a point's spacing into the dry ground)
                const float a = i > 0 ? 0.5f * (H.s[i - 1] + H.s[i]) : H.s[0] + 0.6f, b = 0.5f * (H.s[j - 1] + H.s[j]);
                g_spans.push_back({ li, a, b });
            }
            i = j;
        }
      }
    }
    for (const Span& sp : g_fly_spans) g_spans.push_back(sp);
    g_ramp_box = glm::vec4(1e9f, 1e9f, -1e9f, -1e9f);
    for (const Line& L : g_lines) if (L.ramp) for (const glm::vec3& p : L.p) g_ramp_box = glm::vec4(std::min(g_ramp_box.x, p.x - 80.0f), std::min(g_ramp_box.y, p.z - 80.0f), std::max(g_ramp_box.z, p.x + 80.0f), std::max(g_ramp_box.w, p.z + 80.0f));
    for (const Span& sp : g_spans) {
        if (!sp.land || sp.li >= g_lines.size()) continue;
        Line& L = g_lines[sp.li];
        L.fly.assign(L.p.size(), 0);
    }
    for (const Span& sp : g_spans) {
        if (!sp.land || sp.li >= g_lines.size()) continue;
        Line& L = g_lines[sp.li];
        for (size_t i = 0; i + 1 < L.p.size(); ++i) if (L.s[i + 1] > sp.a && L.s[i] < sp.b) L.fly[i] = 1;
    }
    for (const Span& sp : g_spans) {
        if (sp.kind != 3 || sp.li >= g_lines.size()) continue;
        Line& L = g_lines[sp.li];
        if (L.sheet.empty()) L.sheet.assign(L.p.size(), 0);
        if (L.fly.empty()) L.fly.assign(L.p.size(), 0);
        for (size_t i = 0; i + 1 < L.p.size(); ++i) if (L.s[i + 1] > sp.a && L.s[i] < sp.b) L.sheet[i] = 1;
    }
    {   // THE COST OF THE NETWORK (2026-12-10): built at every start - the searches over the land, the lines, their index by
        // cell, the bridges - on the thread that asks first; what it holds a kilometre (the streamed highways' plan, step E)
        double km = 0.0; size_t bytes = 0, pts = 0;
        for (const Line& L : g_lines) {
            if (!L.s.empty()) km += double(L.s.back() - L.s.front()) * 0.001;
            pts += L.p.size();
            bytes += L.p.size() * sizeof(glm::vec3) + L.s.size() * sizeof(float) + L.fly.size() + L.sheet.size() + sizeof(Line);
        }
        size_t grid = 0;
        for (const auto& kv : g_grid) grid += kv.second.size() * sizeof(uint32_t) + 32;
        const auto t_end = std::chrono::steady_clock::now();
        log::infof("[highway] the network: %.1f ms to build (%.1f ms the lines - the searches and the roads from data -, %.1f ms their index and bridges), %zu lines, %.1f km, %zu points; %.0f KB in the lines + %.0f KB the cell index = %.1f KB a km",
                   std::chrono::duration<double, std::milli>(t_end - t_build).count(), std::chrono::duration<double, std::milli>(t_lines - t_build).count(),
                   std::chrono::duration<double, std::milli>(t_end - t_lines).count(), g_lines.size(), km, pts, double(bytes) / 1024.0, double(grid) / 1024.0,
                   km > 0.0 ? double(bytes + grid) / 1024.0 / km : 0.0);
    }
}

// ---- the network for whoever plans it (engine/highway_net.h) ----
namespace net {
void planned_by(Planner p) { g_planner = p; }
Net& of() {
    static Net n{ g_lines, g_fly_spans, g_junction, g_tightest, g_depot_road, g_named, g_lane_end, g_lane_end_dir, g_jn, g_south_len, g_south_info, g_far_plain, g_jns, g_ix_len, g_ix_line, g_tower_road, g_hospital_road, g_shoreside_road, g_south_pts, g_south_hs, g_quarry_road, g_mine_stop, g_mine_stop_on, g_mine_stop_bay, g_quarry_T, g_quarry_out, g_power_road, g_road_count, g_track_loop, g_track_access, g_track_pit, g_track_T, g_track_out, g_hill_track, g_pull_on, g_pull_c, g_pull_along, g_pull_out, g_hill_T, g_hill_out, g_hill_km };
    return n;
}
}  // namespace net

// ---- the bake's API (engine/highway_roadnet.h) ----
namespace roadnet {
uint64_t inputs(float water_level) { return inputs_signature(water_level); }
std::string state() { return state_bytes(); }
std::vector<uint8_t> save(float water_level) {
    if (!ready()) return {};
    const std::string st = state_bytes();
    BakeHead H{ kBakeMagic, kBakeFormat, inputs_signature(water_level), water_level, 0u, uint64_t(st.size()), fnv(1469598103934665603ull, st.data(), st.size()) };
    std::vector<uint8_t> out(sizeof H + st.size());
    std::memcpy(out.data(), &H, sizeof H);
    std::memcpy(out.data() + sizeof H, st.data(), st.size());
    return out;
}
bool load(const std::vector<uint8_t>& file, float water_level, std::string* why, bool any_inputs) {
    std::lock_guard<std::mutex> lk(g_build_mutex);
    if (g_ready.load()) { if (why) *why = "a network is built already"; return false; }
    if (!load_bake(file, water_level, why, any_inputs)) return false;
    index_all();
    g_source = "bake";
    g_ready.store(true, std::memory_order_release);
    return true;
}
void search(float water_level) {
    std::lock_guard<std::mutex> lk(g_build_mutex);
    if (g_ready.load()) return;
    search_network(water_level);
    g_source = "search";
    g_ready.store(true, std::memory_order_release);
}
void reset() {
    std::lock_guard<std::mutex> lk(g_build_mutex);
    g_ready.store(false, std::memory_order_release);
    read_state(g_pristine);
    g_grid.clear(); g_road_defs.clear();
    g_source = "";
}
const char* source() { return g_source; }
const std::vector<const char*>& hooks() { return kBakeHooks; }
}  // namespace roadnet

namespace {
// `skip`: a line left out of the search (-1: none).
bool nearest_but(float x, float z, float reach, float& d, float& h, float& s, int& line, int skip) {
    if (!ready() || g_lines.empty()) return false;
    const auto it = g_grid.find(cell_key(int(std::floor(x / kCell)), int(std::floor(z / kCell))));
    if (it == g_grid.end()) return false;
    const glm::vec2 q(x, z);
    Hit best;
    Hit bestR;
    for (uint32_t key : it->second) if (int(key >> 20) != skip) test_segment(q, key >> 20, key & 0xFFFFFu, g_lines[key >> 20].ramp ? bestR : best);
    // (a ramp yields to a road: Line::ramp)
    if (bestR.d2 < 1e29f && (best.d2 > 1e29f || (bestR.d2 < best.d2 && std::sqrt(best.d2) * g_lines[best.li].k > kMainFirst))) best = bestR;
    if (best.d2 > reach * reach) return false;
    resolve(g_lines, q, best, d, h, s);
    line = int(best.li);
    if (skip < 0) h = joined_height(g_lines, g_joints.data(), g_joints.size(), q, best.li, d, h);
    return true;
}
// (which roads meet at the mouths' records, and the stretch of each round it: joined_height)
void join_roads() {
    g_joints.clear();
    for (const Junction& J : g_jns) {
        if (!J.on || (J.kind != Junction::kSideMouth && J.kind != Junction::kDirtMouth)) continue;
        if (J.line < 0 || size_t(J.line) >= g_lines.size() || std::abs(g_lines[size_t(J.line)].k - kCutK) < 0.005f) continue;
        Hit main;
        for (uint32_t li = 0; li < g_lines.size(); ++li)
            if (int(li) != J.line && !g_lines[li].ramp)
                for (uint32_t i = 0; i + 1 < g_lines[li].p.size(); ++i)
                    if (std::abs(g_lines[li].p[i].x - J.j.x) < 40.0f && std::abs(g_lines[li].p[i].z - J.j.y) < 40.0f) test_segment(J.j, li, i, main);
        if (main.d2 > 12.0f * 12.0f) continue;
        Joint o;
        o.j = J.j; o.line[0] = main.li; o.line[1] = uint32_t(J.line);
        for (int e = 0; e < 2; ++e) {
            const Line& L = g_lines[o.line[e]];
            const uint32_t n = uint32_t(L.p.size()) - 1, at = e ? 0u : main.i;
            const float s = L.s[at];
            uint32_t a = at, b = at;
            while (a > 0 && s - L.s[a] < 2.0f * kJoinEnd && (L.fly.empty() || !L.fly[a - 1])) --a;
            while (b < n && L.s[b] - s < 2.0f * kJoinEnd && (L.fly.empty() || !L.fly[b])) ++b;
            o.i0[e] = a; o.i1[e] = b;
        }
        g_joints.push_back(o);
    }
}
// Metres from the nearest centre line that is not the junction's side road (64 when none is near).
float jn_main_dist(float x, float z, const Junction& J) {
    float d, h, s; int li = 0;
    return nearest_but(x, z, kFieldMaxD, d, h, s, li, J.kind != Junction::kMouth ? J.line : -1) ? std::abs(d) * g_lines[size_t(li)].k : kFieldMaxD;
}
glm::vec2 jn_uv(float x, float z, const Junction& J) {
    const glm::vec2 r = glm::vec2(x, z) - J.j;
    return glm::vec2(glm::dot(r, J.w), glm::dot(r, glm::vec2(-J.w.y, J.w.x)));
}
}  // namespace

bool nearest(float x, float z, float reach, float& d, float& h, float& s) { int li; return nearest(x, z, reach, d, h, s, li); }
bool nearest(float x, float z, float reach, float& d, float& h, float& s, int& line) { return nearest_but(x, z, reach, d, h, s, line, -1); }

const Junction& junction() { return g_jn; }
const std::vector<BusPlace>& bus_places() { return g_bus_places; }
const std::vector<Junction>& junctions() { return g_jns; }

// (terrain_rm_noise_road.glsl rm_highway's way out far from every road - the why is there and in highway.h.)
bool far_is_plain() {
    if (g_far_plain >= 0) return g_far_plain != 0;
    bool ok = true;
    for (const Junction& J : g_jns) {
        if (!J.on || J.kind != Junction::kLane) continue;
        const glm::vec2 side(-J.w.y, J.w.x);
        const float reach = 30.0f * J.k + 2.0f;
        for (float u = 0.0f; u <= 46.0f && ok; u += 2.0f)
            for (float v = -reach; v <= reach; v += 2.0f) {
                const glm::vec2 p = J.j + J.w * u + side * v;
                float d = 0.0f, h = 0.0f, s = 0.0f; int li = 0;
                // (without the lane itself: the field does not hold it this near its junction. 6 under the field's
                //  "far": a bilinear read of 4 m texels, some of them far, is not the distance itself)
                if (!nearest_but(p.x, p.y, kFieldMaxD, d, h, s, li, J.line) || std::abs(d) > kFieldMaxD - 6.0f || in_span_far(uint32_t(li), s)) { ok = false; break; }
            }
    }
    g_far_plain = ok ? 1 : 0;
    return ok;
}

// (terrain_rm_noise_road.glsl rm_jn_lane_h - keep in step.) The lane's line is a Catmull-Rom
// curve through its 8 m points, cut into four straight pieces a span (build_castle_lane): the
// same pieces here, so this is the line's own height to the last digit.
float junction_lane_h(const Junction& J, float u) {
    if (J.kind != Junction::kLane) return J.hs[0];
    u = std::clamp(u, 0.0f, 47.999f);
    const int i = int(u / 8.0f);
    auto cr = [](float p0, float p1, float p2, float p3, float t) {
        const float t2 = t * t, t3 = t2 * t;
        return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
    };
    const int a = std::max(i - 1, 0);
    const float h0 = J.hs[a], h1 = J.hs[i], h2 = J.hs[i + 1], h3 = J.hs[i + 2];
    const float u0 = 8.0f * float(a), u1 = 8.0f * float(i), u2 = u1 + 8.0f, u3 = u1 + 16.0f;
    float ua = u1, ha = h1;
    for (int k = 1; k <= 4; ++k) {
        const float t = 0.25f * float(k);
        const float ub = k == 4 ? u2 : cr(u0, u1, u2, u3, t), hb = k == 4 ? h2 : cr(h0, h1, h2, h3, t);
        if (u <= ub || k == 4) return glm::mix(ha, hb, std::clamp((u - ua) / std::max(ub - ua, 1e-4f), 0.0f, 1.0f));
        ua = ub; ha = hb;
    }
    return h2;
}

// (terrain_rm_noise_road.glsl rm_jn_ad - keep in step.)
float junction_ad(const Junction& J, float u, float v, float xh) {
    // (xh in metres; the road it leaves is J.km wide - a highway 1, the castle lane 0.364 for the hill track's mouth)
    const float a = xh - kPaved * J.km, b = u > 0.0f ? std::abs(v) - kPaved * J.k : 1e3f, r = J.flare > 0.0f ? J.flare : kJnFlare;      // (a package road's `mouth <r>`: place_roads.h)
    // (the two pavings' union with the corner between them rounded to r)
    const float sd = std::max(r, std::min(a, b)) - glm::length(glm::max(glm::vec2(r - a, r - b), glm::vec2(0.0f)));
    // (in the lane's measure where it is the lane's edge, in the highway's by the highway)
    const float lw = sstep(kPaved * J.km, kPaved * J.km + 4.0f, xh) * (1.0f - sstep(8.0f, 12.0f, std::abs(v)));
    return kPaved + sd / glm::mix(J.km, J.k, lw);
}

// (terrain_rm_noise_road.glsl rm_bay_w - keep in step.)
float bay_widen(float x, float z) {
    float w = 0.0f;
    for (const Junction& J : g_jns) {
        if (J.kind != Junction::kBay) continue;
        const glm::vec2 uv = jn_uv(x, z, J);
        const float av = std::abs(uv.y - (uv.x > 0.0f ? J.hs[0] : J.hs[1]));
        if (std::abs(uv.x) < 48.0f && av < J.hs[2] + J.hs[3]) w = std::max(w, J.k * (1.0f - sstep(J.hs[2], J.hs[2] + J.hs[3], av)));
    }
    return w;
}
bool mine_stop(glm::vec2& at, bool* bay) {
    if (bay) *bay = g_mine_stop_bay;
    at = g_mine_stop;
    return g_mine_stop_on;
}

// WHAT IS PUT IN THE WORLD MUST KEEP OFF A RAMP TOO (trees, rocks, walls). `nearest` does not tell of one: a
// flyover is not a road in the ground, and a ramp beside a road yields to it - a rock formation stood in the
// ramp where it came down beside the south highway, trees in others. ramp_dist: metres from the nearest ramp's
// centre line (any stretch of it: sheet or deck), its width and its height there; 1e9 when none is near.
float ramp_dist(float x, float z, float& k, float& h) {
    if (x < g_ramp_box.x || z < g_ramp_box.y || x > g_ramp_box.z || z > g_ramp_box.w) return 1e9f;
    const glm::vec2 q(x, z);
    float best = 1e18f;
    for (const Line& L : g_lines) {
        if (!L.ramp) continue;
        for (size_t i = 0; i + 1 < L.p.size(); ++i) {
            const glm::vec2 a(L.p[i].x, L.p[i].z), rel = q - a;
            if (std::abs(rel.x) > 80.0f || std::abs(rel.y) > 80.0f) continue;
            const glm::vec2 ab = glm::vec2(L.p[i + 1].x, L.p[i + 1].z) - a;
            const float tt = std::clamp(glm::dot(rel, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
            const glm::vec2 dv = rel - ab * tt;
            const float d2 = glm::dot(dv, dv);
            if (d2 < best) { best = d2; k = L.k; h = glm::mix(L.p[i].y, L.p[i + 1].y, tt); }
        }
    }
    return best < 1e17f ? std::sqrt(best) : 1e9f;
}
bool ramp_at(float x, float z, float reach, float& h) {
    if (!ready()) return false;
    float k = 1.0f;
    return ramp_dist(x, z, k, h) < kPaved * k + reach;
}
float distance(float x, float z) {
    float d, h, s;
    float r = nearest(x, z, kFieldMaxD, d, h, s) ? std::abs(d) : 1e9f;
    { float rk = 1.0f, rh = 0.0f; const float rd = ramp_dist(x, z, rk, rh); if (rd < 1e8f) r = std::min(r, rd / rk); }      // (a ramp: in its own measure)
    // (the junction's mouth is paved between the two roads' own asphalt)
     for (const Junction& J : g_jns) {
        if (J.kind == Junction::kBay || J.kind == Junction::kGap || J.kind == Junction::kEnd) continue;
        const glm::vec2 uv = jn_uv(x, z, J);
        const float ue = J.kind != Junction::kLane ? kJnMouthU : 16.0f;
        if (uv.x > 0.0f && uv.x < std::max(ue, kPaved * J.km + J.flare + 2.5f) && std::abs(uv.y) < std::max(12.0f, kPaved * J.k + J.flare + 2.5f)) r = std::min(r, junction_ad(J, uv.x, uv.y, jn_main_dist(x, z, J)));
    }
    return bay_ad(r, bay_widen(x, z));                 // (a bus bay: the paving reaches further out)
}

// The road is not flat across: the asphalt falls 2 % from the crown to its edge (the rain
// runs off), the verge 5 % beyond. (shaders: rm_highway - keep in step.)
float cross_fall(float ad) { return 0.02f * std::min(ad, kPaved) + 0.05f * std::clamp(ad - kPaved, 0.0f, kVerge - kPaved); }

namespace { float ground_but(float h_nat, float x, float z, int skip); }

float ground(float h_nat, float x, float z) {
    const Junction& J = g_jn;
    if (!J.on) return ground_but(h_nat, x, z, -1);
    const glm::vec2 uv = jn_uv(x, z, J);
    const float u = uv.x, av = std::abs(uv.y);
    if (!(u > kJnU0 && u < kJnU1 && av < kJnV)) return ground_but(h_nat, x, z, -1);
    // At the junction (highway.h Junction; terrain_rm_noise_road.glsl rm_jn_ground - keep in
    // step): the highway's ground first, as if the lane were not there ...
    float hh = ground_but(h_nat, x, z, J.line);
    // (... which the field does not hold beyond kJnFieldU in the lane's corridor: it has ended by there)
    hh = glm::mix(hh, h_nat, sstep(25.0f, 29.0f, u) * (1.0f - sstep(16.0f, 20.0f, av)));
    float res = hh;
    // ... then the lane laid over it: nothing of it inside the highway's asphalt, all of it 8 m on.
    const float adl = av / J.k;
    if (u > 0.0f && adl < kBlend) {
        const float m = u > 20.0f ? 1.0f : sstep(kPaved, kPaved + 8.0f, jn_main_dist(x, z, J));
        res = glm::mix(hh, junction_lane_h(J, u) - cross_fall(adl), (1.0f - sstep(kVerge, kBlend, adl)) * m);
    }
    // (and back to the field's lane)
    if (u > 41.0f) res = glm::mix(res, ground_but(h_nat, x, z, -1), std::min((u - 41.0f) / 5.0f, 1.0f));
    return res;
}

namespace {
float ground_but(float h_nat, float x, float z, int skip) {
    float d, h, s; int li = 0;
    // (as far as the field reaches: a CUT TRACK's banks go further out than a shelf's 30 - cut_track.h carve)
    if (!nearest_but(x, z, kFieldMaxD, d, h, s, li, skip)) return h_nat;
    // Near a bridge's end the ground is worked out AS THE SHADER READS IT: from the field's
    // texels (4 m apart, their centres at 4 k + 2 in home coordinates - the window's centre
    // is a multiple of 256), read bilinearly. The exact answer switches from shelf to bare
    // land on a line across the road; the shader's read of "far" beside real distances slides
    // from one to the other over a texel. For 4 m either side of every bridge's end the two
    // grounds differed by up to the shelf's whole height: grass, stones and the player stood
    // on the one while the other was drawn (seen at the bridge by the service station).
    bool by_span = false;
    for (const Span& b : g_spans) if (b.kind != 3 && b.li == uint32_t(li) && s > b.a - 14.0f && s < b.b + 14.0f) { by_span = true; break; }
    bool cut = std::abs(g_lines[size_t(li)].k - kCutK) < 0.005f;
    // (2026-12-24: the same along a CUT TRACK. Its banks climb 1 : 1.5 by the distance to the line, and in its bends the texels'
    // distance is some 10 cm off the exact one: the drawn bank lay up to 7 cm over this ground and swallowed the small stones)
    if (by_span || cut) {
        const float fx = (x - 0.5f * kFieldCell) / kFieldCell, fz = (z - 0.5f * kFieldCell) / kFieldCell;
        const float ix = std::floor(fx), iz = std::floor(fz), tx = fx - ix, tz = fz - iz;
        float dd[4], hh[4], width[4];
        for (int k = 0; k < 4; ++k) {
            const float cx = (ix + float(k & 1)) * kFieldCell + 0.5f * kFieldCell, cz = (iz + float(k >> 1)) * kFieldCell + 0.5f * kFieldCell;
            float cd, ch, cs; int cl = 0;
            if (nearest_but(cx, cz, kFieldMaxD, cd, ch, cs, cl, skip)) {
                cd = std::clamp(cd, -kFieldMaxD, kFieldMaxD);
                if (in_span_far(uint32_t(cl), cs)) cd = cd < 0.0f ? -kFieldMaxD : kFieldMaxD;
                if (g_lines[size_t(cl)].flip) cd = -cd;
                width[k] = std::round(g_lines[size_t(cl)].k * 255.0f) / 255.0f;
            } else { cd = kFieldMaxD; ch = 0.0f; width[k] = 1.0f; }
            dd[k] = cd; hh[k] = ch;
        }
        // (all four "far", some on each side of the centre line: read bilinearly that goes through
        //  zero along the line - a wall of shelf under the whole deck. No road: rm_hw_dh, the same.)
        if (std::abs(dd[0]) > kFieldMaxD - 0.25f && std::abs(dd[1]) > kFieldMaxD - 0.25f && std::abs(dd[2]) > kFieldMaxD - 0.25f && std::abs(dd[3]) > kFieldMaxD - 0.25f) return h_nat;
        // At the edge of a span, a signed "far" can meet the opposite
        // bank road's distance. With no sample near a centre line, blend
        // magnitudes as in road_field.glsl rm_hw_dh. Otherwise a false
        // embankment carries rocks and plants above the water.
        if (std::abs(dd[0]) > 16.5f && std::abs(dd[1]) > 16.5f && std::abs(dd[2]) > 16.5f && std::abs(dd[3]) > 16.5f)
            for (float& v : dd) v = std::abs(v);
        d = glm::mix(glm::mix(dd[0], dd[1], tx), glm::mix(dd[2], dd[3], tx), tz);
        h = glm::mix(glm::mix(hh[0], hh[1], tx), glm::mix(hh[2], hh[3], tx), tz);
        // rm_hw_width reads the bilinear UNORM8 width, too. At the join
        // with Castle Lane the nearest line alone extends the track's fill.
        const float wk = glm::mix(glm::mix(width[0], width[1], tx), glm::mix(width[2], width[3], tx), tz);
        cut = std::abs(wk - kCutK) < 0.006f;
    }
    const float ad_line = std::abs(d);
    // (a bus bay: the shelf moves out with the paving, the 2 % fall runs on over the bay - rm_highway, keep in step)
    const float bay_e = ad_line - bay_ad(ad_line, bay_widen(x, z));
    const float ad = ad_line - bay_e;
    // A CUT TRACK (kCutK, the hill track): its own cross-section - the bed, the ditch and cut bank uphill, the fill downhill
    // (cut_track.h carve; terrain_rm_noise_road.glsl rm_highway - keep in step).
    if (cut) return cut_track::carve(h_nat, h, std::min(ad, kFieldMaxD), kCutK);
    if (ad >= kBlend) return h_nat;
    float hr = glm::mix(h_nat, h - cross_fall(ad) - 0.02f * bay_e, 1.0f - sstep(kVerge, kBlend, ad));
    const auto& road=g_lines[size_t(li)];
    hr+=pavement::roadRelief({x,z},ad,road.k);
    if (road.s.front()==northbank::start) hr+=northbank::kerb(s-northbank::start,d*road.k);
    // Beside the service station (terrain.h kStationEdge; terrain_rm_noise_road.glsl rm_highway -
    // keep in step): the terrace up to the plot's edge, then a straight ramp to the road's verge.
    // (it ends before the bridge south of the station begins: z 565..573 - as the shader)
    // (and only there, x over 1560: until 2027-01-01 the strip z 503..573 had no western end, and every road in it stood on a shelf
    //  without banks - the castle lane beside the river, between walls of bare ground cut sheer, up to 9 m)
    if (z > 503.0f && z < 573.0f && x < 1654.0f && x > 1560.0f && ad > kVerge) {
        const float a = x - kStationEdge, b = ad - kVerge;
        const float k = a <= 0.0f ? 0.0f : sstep(0.0f, 1.0f, a / (a + b));
        const float hz = a <= 0.0f ? h_nat : glm::mix(kStationH, h - cross_fall(ad), k);
        hr = glm::mix(hr, hz, sstep(503.0f, 509.0f, z) * (1.0f - sstep(565.0f, 573.0f, z)));
    }
    return hr;
}
}  // namespace

bool bake(glm::vec2 center, std::vector<uint8_t>& A, std::vector<uint8_t>& B, glm::vec4& bbox, const globe::Ring& ring, glm::vec4* jn, bool wide) {
    const int N = kFieldN;
    // (a row writes its own texels and reads the roads alone: over the frame's workers when the frame waits for it, on this thread otherwise)
    const auto rows = [&](const std::function<void(int, int)>& fn) { if (wide) jobs::parallel_for(N, 32, fn); else fn(0, N); };
    A.assign(size_t(N) * N * 4, 0);
    B.assign(size_t(N) * N * 4, 255);
    bbox = glm::vec4(0.0f);
    if (jn) for (int i = 0; i < 4 * kJnMax; ++i) jn[i] = glm::vec4(0.0f);
    if (!ready() || g_lines.empty()) return false;
    // The junction in the coordinates the field is laid out in (highway.h Junction).
    glm::vec2 cj = g_jn.j, cw = g_jn.w;
    if (g_jn.on && ring.on) {
        const glm::dmat2 Ji = glm::inverse(ring.J);
        const glm::dvec2 c = ring.wp0 + Ji * (glm::dvec2(cj) - ring.h0), w = Ji * glm::dvec2(cw);
        cj = glm::vec2(c); cw = glm::normalize(glm::vec2(w));
    }
    // The lines in the coordinates the field is laid out in.
    std::vector<Line> carried;
    if (ring.on) {
        carried = g_lines;
        const glm::dmat2 Ji = glm::inverse(ring.J);
        for (Line& L : carried)
            for (glm::vec3& p : L.p) {
                const glm::dvec2 c = ring.wp0 + Ji * (glm::dvec2(p.x, p.z) - ring.h0);
                p.x = float(c.x); p.z = float(c.y);
            }
    }
    const std::vector<Line>& lines = ring.on ? carried : g_lines;
    std::vector<Joint> joints = g_joints;
    if (ring.on) {
        const glm::dmat2 Ji = glm::inverse(ring.J);
        for (Joint& o : joints) o.j = glm::vec2(ring.wp0 + Ji * (glm::dvec2(o.j) - ring.h0));
    }
    const glm::vec2 org = center - glm::vec2(0.5f * kFieldSide);          // (texel i's centre: org + (i + 0.5) * cell)
    std::vector<float> D2(size_t(N) * N, 1e30f);
    std::vector<uint32_t> W(size_t(N) * N, 0);                            // the winning segment (line << 20 | i) + 1
    std::vector<float> D2r(size_t(N) * N, 1e30f);                         // ... among the ramps (Line::ramp)
    std::vector<uint32_t> Wr(size_t(N) * N, 0);
    std::atomic<bool> ramp_seen{false};
    struct Piece { uint32_t li, i; int i0, i1, j0, j1; };
    std::vector<Piece> pieces;                                            // (the segments that reach the window, in the lines' order)
    glm::vec2 lo(1e30f), hi(-1e30f);
    float s_near = 0.0f, s_best = 1e30f;
    bool any = false;
    for (uint32_t li = 0; li < lines.size(); ++li) {
        const Line& L = lines[li];
        for (uint32_t i = 0; i + 1 < L.p.size(); ++i) {
            const glm::vec2 a(L.p[i].x, L.p[i].z), b(L.p[i + 1].x, L.p[i + 1].z);
            const glm::vec2 mn = glm::min(a, b) - glm::vec2(kFieldMaxD), mx = glm::max(a, b) + glm::vec2(kFieldMaxD);
            if (mx.x < org.x || mx.y < org.y || mn.x > org.x + kFieldSide || mn.y > org.y + kFieldSide) continue;
            any = true;
            lo = glm::min(lo, glm::min(a, b)); hi = glm::max(hi, glm::max(a, b));
            const float dc = glm::dot(a - center, a - center);
            if (li == 0 && dc < s_best) { s_best = dc; s_near = L.s[i]; }
            const int i0 = std::max(0, int(std::floor((mn.x - org.x) / kFieldCell))), i1 = std::min(N - 1, int(std::floor((mx.x - org.x) / kFieldCell)));
            const int j0 = std::max(0, int(std::floor((mn.y - org.y) / kFieldCell))), j1 = std::min(N - 1, int(std::floor((mx.y - org.y) / kFieldCell)));
            if (!L.fly.empty() && L.fly[i]) continue;             // (a flyover: not written - the road under it is)
            pieces.push_back({ li, i, i0, i1, j0, j1 });
        }
    }
    if (!any) return false;
    rows([&](int r0, int r1) {
        bool any_ramp = false;
        for (const Piece& piece : pieces) {
            const auto [li, i, i0, i1, p0_, p1_] = piece;
            const int j0 = std::max(p0_, r0), j1 = std::min(p1_, r1 - 1);
            if (j0 > j1) continue;
            const Line& L = lines[li];
            const glm::vec2 a(L.p[i].x, L.p[i].z), b(L.p[i + 1].x, L.p[i + 1].z);
            const glm::vec2 ab = b - a;
            const float inv = 1.0f / std::max(glm::dot(ab, ab), 1e-6f);
            // (round the junction the field holds the highway alone: the side road is not written there)
            const bool side_road = g_jn.on && int(li) == g_jn.line && L.s[i] < g_jn.s0 + 160.0f;
            for (int j = j0; j <= j1; ++j)
                for (int ii = i0; ii <= i1; ++ii) {
                    const glm::vec2 q = org + (glm::vec2(float(ii), float(j)) + 0.5f) * kFieldCell;
                    if (side_road) {
                        const glm::vec2 r = q - cj;
                        const float u = glm::dot(r, cw), v = glm::dot(r, glm::vec2(-cw.y, cw.x));
                        if (u > kJnU0 && u < kJnFieldU && std::abs(v) < kJnV) continue;
                    }
                    if (L.square0) { const glm::vec2 p0(L.p[0].x, L.p[0].z), p1(L.p[1].x, L.p[1].z); if (glm::dot(q - p0, p1 - p0) < 0.0f) continue; }
                    const float u = glm::dot(q - a, ab) * inv;
                    if (past_flyover_end(L, li, uint32_t(i), u)) continue;      // (as test_segment: no round end at a flyover's foot)
                    const float t = std::clamp(u, 0.0f, 1.0f);
                    const glm::vec2 dv = q - (a + ab * t);
                    const float d2 = glm::dot(dv, dv) / (L.k * L.k);       // (the road's own measure)
                    const size_t k = size_t(j) * N + size_t(ii);
                    if (L.ramp) { if (d2 < D2r[k]) { D2r[k] = d2; Wr[k] = ((li << 20) | i) + 1u; any_ramp = true; } }
                    else if (d2 < D2[k]) { D2[k] = d2; W[k] = ((li << 20) | i) + 1u; }
                }
        }
        if (any_ramp) ramp_seen = true;
    });
    const bool any_ramp = ramp_seen;
    const float s_ref = std::round(s_near / 12.0f) * 12.0f;               // (a whole number of dash periods: the pattern keeps its place)
    // EACH LINE'S METRES FROM ITS OWN MIDDLE (2026-12-25): the texel holds 24 bits of millimetres, +-8.4 km. Counted from
    // the course's metres at the window, a road whose count starts at 40000 (the south highway) or more was cut off at the
    // end of the range: one value all along it - its centre line's dashes ran together into a solid line and its
    // wear had no change along the road. A line's middle is also the same wherever the window lies. (Longer than
    // the range holds: from the window, as before.)
    auto ref_of = [&](int li) {
        if (li < 0 || size_t(li) >= g_lines.size() || g_lines[size_t(li)].s.empty()) return s_ref;
        float own = s_ref;
        return own_reference(g_lines[size_t(li)], own) ? own : s_ref;
    };
    // The records (highway.h Junction; scene_ubo.glsl hw_jn): [0] J and the way out, [1] kind, width,
    // the side road's metres at J as the field counts them, the stop line's side; [2], [3] its heights.
    for (size_t r = 0; jn && r < g_jns.size() && r < size_t(kJnMax); ++r) {
        const Junction& J = g_jns[r];
        glm::vec2 rj = J.j, rw = J.w;
        if (ring.on) {
            const glm::dmat2 Ji = glm::inverse(ring.J);
            const glm::dvec2 c = ring.wp0 + Ji * (glm::dvec2(rj) - ring.h0), w = Ji * glm::dvec2(rw);
            rj = glm::vec2(c); rw = glm::normalize(glm::vec2(w));
        }
        glm::vec4* o = jn + 4 * r;
        o[0] = glm::vec4(rj, rw);
        o[1] = glm::vec4(float(J.kind), J.k, J.kind == Junction::kLane ? J.s0 - ref_of(J.line) : (J.kind == Junction::kEnd ? J.flare : 0.0f), J.stop_side);      // ([1].z: a road end's bell mouth - road_field.glsl rm_hw_ad)
        o[2] = glm::vec4(J.hs[0], J.hs[1], J.hs[2], J.hs[3]);
        o[3] = glm::vec4(J.hs[4], J.hs[5], J.hs[6], J.hs[7]);
        if (J.kind == Junction::kDirtMouth || J.kind == Junction::kSideMouth) {
            // A dirt road's mouth (and a paved side road's, kSideMouth - which also gets [2].z: its own metres at J as the field counts them): the shader works the HIGHWAY out from the record too (the field's texels in
            // the mouth are the dirt road's). [1].w: the sign of the field's distance on the side road's side;
            // [2].x: the highway's metres at J as the field counts them, [2].y: +-1 - which way they grow along v.
            // (asked of the lines as the field's texels are: nearest_but + Line::flip, the side road left out)
            const glm::vec2 side(-J.w.y, J.w.x);
            float d = 0.0f, h = 0.0f, s = 0.0f, sj = 0.0f, sv = 0.0f; int li = 0;
            float sg = 1.0f, dir = 1.0f; int main_li = -1;
            if (nearest_but(J.j.x + J.w.x * 3.0f, J.j.y + J.w.y * 3.0f, kFieldMaxD, d, h, s, li, J.line)) sg = (d < 0.0f) != g_lines[size_t(li)].flip ? -1.0f : 1.0f;
            if (nearest_but(J.j.x, J.j.y, kFieldMaxD, d, h, sj, main_li, J.line) && nearest_but(J.j.x + side.x * 4.0f, J.j.y + side.y * 4.0f, kFieldMaxD, d, h, sv, li, J.line)) dir = sv < sj ? -1.0f : 1.0f;
            o[1].w = sg;
            // [2].w (2026-12-12, agent "exits"): THE BEND OF THE ROAD IT LEAVES, as u = [2].w v^2 / 2 - the shader lays that
            // road's lines in the mouth from the record, as a STRAIGHT line through J; on a bend it was a chord 30 m long that
            // went back to the field's own (curved) distance between 9 and 15 m either side: the centre and edge lines
            // stepped sideways there and back - 16 cm at the shopping centre's west mouth (a 706 m bend), 29 cm at the
            // crossroads (393 m): "wavy lane lines". Measured as the field has that road: its signed distance 10 m either
            // side of J on the tangent, less J's own.
            float bend = 0.0f;
            {
                float uu[3] = {}; bool ok = true; int q = 0;
                for (float v : { -10.0f, 0.0f, 10.0f }) {
                    float dd = 0.0f, hh = 0.0f, ss = 0.0f; int l2 = 0;
                    if (!nearest_but(J.j.x + side.x * v, J.j.y + side.y * v, kFieldMaxD, dd, hh, ss, l2, J.line)) { ok = false; break; }
                    const float fs = (dd < 0.0f) != g_lines[size_t(l2)].flip ? -1.0f : 1.0f;
                    uu[q++] = -sg * fs * std::abs(dd) * g_lines[size_t(l2)].k;      // (the centre line's u there: on the side road's side of this point when the signs differ)
                }
                if (ok) bend = std::clamp((uu[0] + uu[2] - 2.0f * uu[1]) / 100.0f, -0.02f, 0.02f);
            }
            o[2] = glm::vec4(sj - ref_of(main_li), dir, J.s0 - ref_of(J.line), bend);
            // Opposite arms at one station form a crossroads. Give both records the same
            // centre-line break and let each own its half of the paving (road_field.glsl).
            float crossing = 0.0f;
            if (J.kind == Junction::kSideMouth) {
                for (const Junction& other : g_jns) {
                    if (other.kind == J.kind && glm::distance(J.j, other.j) < 0.02f && glm::dot(J.w, other.w) < -0.9999f) {
                        crossing = kPaved * std::max(J.k, other.k);
                        break;
                    }
                    // (a T with several lanes each way, kTagLanes: a negative one - the whole box without paint, its lanes and arrows are laid by code)
                    if (other.kind == Junction::kBay && other.tag == Junction::kTagLanes && glm::distance(J.j, other.j) < 0.5f) { crossing = -kPaved * J.k; break; }
                }
            }
            // [3] main road width class, corner radius, omit give-way paint at lights, crossroads half width.
            o[3] = glm::vec4(J.km, J.flare, J.kind == Junction::kSideMouth && J.stop_side > 1.5f ? 1.0f : 0.0f, crossing);
        }
    }
    rows([&](int r0, int r1) {
    for (int j = r0; j < r1; ++j)
        for (int i = 0; i < N; ++i) {
            const size_t k = size_t(j) * N + size_t(i);
            float d = kFieldMaxD, h = 0.0f, s = 0.0f, sr = 0.0f, wk = 1.0f;
            // (a ramp has the texel where no road is within kMainFirst: Line::ramp. `main_sign`: the side of the
            //  nearest road this texel is on - the ramp's distance is written with that sign, so the shader's
            //  blend between this texel and the road's beside it does not pass through zero)
            float main_sign = 0.0f;
            const uint32_t main_w = any_ramp && Wr[k] ? W[k] : 0u;      // (a ramp's texel: the road beside it)
            const float main_d2 = D2[k];
            if (any_ramp && Wr[k]) {
                bool take = !W[k];
                if (W[k]) {
                    const uint32_t mli = (W[k] - 1u) >> 20, mi = (W[k] - 1u) & 0xFFFFFu;
                    const Line& M = lines[mli];
                    const glm::vec2 q = org + (glm::vec2(float(i), float(j)) + 0.5f) * kFieldCell;
                    const glm::vec2 a(M.p[mi].x, M.p[mi].z), ab = glm::vec2(M.p[mi + 1].x, M.p[mi + 1].z) - a, rel = q - a;
                    main_sign = (ab.x * rel.y - ab.y * rel.x) < 0.0f ? -1.0f : 1.0f;
                    if (M.flip) main_sign = -main_sign;
                    if (std::sqrt(D2[k]) * M.k > 24.0f) main_sign = 0.0f;      // (only a road close by: its texels are this one's neighbours)
                    take = D2r[k] < D2[k] && std::sqrt(D2[k]) * M.k > kMainFirst;
                }
                // (behind the first point of a road that begins square - square0: the south highway - the texels next to its own
                //  have ITS sign, by the side of its line they lie on: with the course's, the read between the two went
                //  through zero beside the road's corner - a scrap of asphalt with lines on it in the grass)
                if (take && main_sign == 0.0f)
                    for (const Line& S : lines) {
                        if (!S.square0 || S.p.size() < 2) continue;
                        const glm::vec2 q = org + (glm::vec2(float(i), float(j)) + 0.5f) * kFieldCell;
                        const glm::vec2 a(S.p[0].x, S.p[0].z), t = glm::normalize(glm::vec2(S.p[1].x, S.p[1].z) - a), rel = q - a;
                        const float back = glm::dot(rel, t);
                        if (back > 0.0f || back < -10.0f || std::abs(t.x * rel.y - t.y * rel.x) > 24.0f) continue;
                        main_sign = (t.x * rel.y - t.y * rel.x) < 0.0f ? -1.0f : 1.0f;
                        if (S.flip) main_sign = -main_sign;
                    }
                if (take) { W[k] = Wr[k]; D2[k] = D2r[k]; }
            }
            if (W[k]) {
                Hit hit; hit.d2 = D2[k]; hit.li = (W[k] - 1u) >> 20; hit.i = (W[k] - 1u) & 0xFFFFFu;
                const glm::vec2 q = org + (glm::vec2(float(i), float(j)) + 0.5f) * kFieldCell;
                const Line& L = lines[hit.li];
                const glm::vec2 a(L.p[hit.i].x, L.p[hit.i].z), ab = glm::vec2(L.p[hit.i + 1].x, L.p[hit.i + 1].z) - a;
                hit.t = std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                resolve(lines, q, hit, d, h, s);
                h = joined_height(lines, joints.data(), joints.size(), q, hit.li, d, h, true);
                d = std::clamp(d, -kFieldMaxD, kFieldMaxD);
                wk = L.k;
                sr = ref_of(int(hit.li));
                const float own_s = s;
                // A RAMP IN THE FIELD IS A SHELF ONLY (Line::ramp): its distance is written as the verge's
                // (5.7 .. 8 m for 0 .. 4.5 m from its line: level gravel, never asphalt or paint - the sheet over it is
                // the road), and WITHOUT A SIGN OF ITS OWN: a ramp's texel has the sign of the side of the course
                // (line 0) it lies on; and the road the ramps lead to is written with its sign turned if need be
                // (Line::flip), so that ALL THE LAND BETWEEN THE ROADS OF AN INTERCHANGE HAS ONE SIGN. Why: the shader's blend
                // between two texels of opposite signs passes through zero, which reads as a road's middle - two
                // ramps side by side, or a ramp beside a road, drew a zigzag band of asphalt along the seam.
                if (L.ramp) {
                    float sg = 1.0f;
                    // (beside a road - within 24 m - that road's sign as it is written on this side: its texels inside
                    //  5.6 are this one's neighbours, and there the shader reads signs; else the course's side)
                    if (main_sign != 0.0f) sg = main_sign;
                    else {
                        // (the side of the course - line 0 - this texel is on, however far off)
                        const Line& M = lines[0];
                        float best = 1e30f;
                        for (size_t u = 0; u + 1 < M.p.size(); ++u) {
                            const glm::vec2 a(M.p[u].x, M.p[u].z), ab = glm::vec2(M.p[u + 1].x, M.p[u + 1].z) - a, rel = q - a;
                            if (std::abs(rel.x) > 700.0f || std::abs(rel.y) > 700.0f) continue;
                            const glm::vec2 dv = rel - ab * std::clamp(glm::dot(rel, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                            const float d2 = glm::dot(dv, dv);
                            if (d2 < best) { best = d2; sg = (ab.x * rel.y - ab.y * rel.x) < 0.0f ? -1.0f : 1.0f; }
                        }
                    }
                    const float ad = std::abs(d), kHalf = 4.5f / std::max(L.k, 0.1f);
                    float as = std::min(ad < kHalf ? 5.7f + ad * ((kVerge - 5.7f) / kHalf) : kVerge + (ad - kHalf), kFieldMaxD);
                    // CLOSE BESIDE A ROAD IT CARRIES THAT ROAD'S METRES, WIDTH AND DISTANCE (2026-12-29; a shelf has no use for its own). The read
                    // between the road's texel and this one ran from the one road's metres to the other's, hundreds within 4 m: patches and seams
                    // drawn as threads along the asphalt's edge; and from its distance to 5.7, so that the asphalt reached a metre too far.
                    if (main_w) {
                        const Line& M = lines[(main_w - 1u) >> 20];
                        const uint32_t mi = (main_w - 1u) & 0xFFFFFu;
                        if (const float dm = std::sqrt(main_d2) * M.k; dm < 16.0f) {
                            const glm::vec2 a(M.p[mi].x, M.p[mi].z), ab = glm::vec2(M.p[mi + 1].x, M.p[mi + 1].z) - a;
                            s = glm::mix(M.s[mi], M.s[mi + 1], std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f));
                            sr = ref_of(int((main_w - 1u) >> 20));
                            wk = M.k;
                            as = std::max(as, std::min(dm, kVerge));
                        }
                    }
                    d = sg * as;
                }
                // A bridge: no road in the ground here - the distance is "far". It keeps its SIGN:
                // set to +far on both sides, the texels beside the span's end on the road's
                // negative side read (-20 ... +64), and the shader's bilinear read between them
                // went through zero - a strip of "road" a texel wide, shelf and asphalt, running
                // straight out from each end of every bridge on one side, as far as the field reaches.
                if (in_span_far(hit.li, own_s)) d = d < 0.0f ? -kFieldMaxD : kFieldMaxD;
                if (L.flip) d = -d;
            }
            const uint32_t dv = uint32_t(std::clamp((d + kFieldMaxD) / (2.0f * kFieldMaxD), 0.0f, 1.0f) * 65535.0f + 0.5f);
            const uint32_t hv = uint32_t(std::clamp((h - kFieldHLo) / kFieldHSpan, 0.0f, 1.0f) * 65535.0f + 0.5f);
            const uint32_t sv = uint32_t(std::clamp((s - sr) * 1000.0f + 8388608.0f, 0.0f, 16777215.0f));
            uint8_t* pa = &A[k * 4]; uint8_t* pb = &B[k * 4];
            pa[0] = uint8_t(dv >> 8); pa[1] = uint8_t(dv); pa[2] = uint8_t(hv >> 8); pa[3] = uint8_t(hv);
            pb[0] = uint8_t(sv >> 16); pb[1] = uint8_t(sv >> 8); pb[2] = uint8_t(sv); pb[3] = uint8_t(std::clamp(wk, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
    });
    // Where the shader reads the field: round the lines, inside the window (a margin keeps the
    // bilinear read off the window's edge).
    const float m = 3.0f * kFieldCell;
    lo = glm::max(lo - glm::vec2(kBlend + 2.0f), org + glm::vec2(m));
    hi = glm::min(hi + glm::vec2(kBlend + 2.0f), org + glm::vec2(kFieldSide - m));
    if (hi.x <= lo.x || hi.y <= lo.y) return false;
    bbox = glm::vec4(lo, hi);
    return true;
}

int bridge_count() { int n = 0; if (ready()) for (const Span& b : g_spans) n += b.li == 0 ? 1 : 0; return n; }
void bridge(int i, float& s0, float& s1) {
    const float j = g_lines[0].s[size_t(std::max(g_junction, 0))];
    for (const Span& b : g_spans) if (b.li == 0 && i-- == 0) { s0 = b.a - j; s1 = b.b - j; return; }
}
int span_count() { return ready() ? int(g_spans.size()) : 0; }
bool line_is_ramp(int line) { return line >= 0 && size_t(line) < g_lines.size() && g_lines[size_t(line)].ramp; }
int span_kind(int i) { return (i >= 0 && size_t(i) < g_spans.size()) ? g_spans[size_t(i)].kind : 0; }
bool slip_lane_at(float x, float z, float reach) {
    if (!ready()) return false;
    const glm::vec2 q(x, z);
    for (const Span& sp : g_spans) {
        if (sp.kind < 2 || sp.li >= g_lines.size()) continue;
        const Line& L = g_lines[sp.li];
        for (size_t i = 0; i + 1 < L.p.size(); ++i) {
            if (L.s[i + 1] < sp.a || L.s[i] > sp.b) continue;
            const glm::vec2 a(L.p[i].x, L.p[i].z), ab = glm::vec2(L.p[i + 1].x, L.p[i + 1].z) - a;
            const float tt = std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
            const glm::vec2 dv = q - (a + ab * tt);
            if (glm::dot(dv, dv) < reach * reach) return true;
        }
    }
    return false;
}
void span(int i, int& line, float& s0, float& s1) { const Span& b = g_spans[size_t(i)]; line = int(b.li); s0 = b.a; s1 = b.b; }
float line_width(int line) { return (line >= 0 && size_t(line) < g_lines.size()) ? g_lines[size_t(line)].k : 1.0f; }
bool point_on(int line, float s, glm::vec3& pos, glm::vec2& dir) {
    if (!ready() || line < 0 || size_t(line) >= g_lines.size()) return false;
    const Line& H = g_lines[size_t(line)];
    if (H.p.size() < 2) return false;
    s = std::clamp(s, H.s.front(), H.s.back());
    size_t i = size_t(std::upper_bound(H.s.begin(), H.s.end(), s) - H.s.begin());
    i = std::clamp<size_t>(i, 1, H.p.size() - 1) - 1;
    const float t = std::clamp((s - H.s[i]) / std::max(H.s[i + 1] - H.s[i], 1e-3f), 0.0f, 1.0f);
    pos = glm::mix(H.p[i], H.p[i + 1], t);
    dir = glm::normalize(glm::vec2(H.p[i + 1].x - H.p[i].x, H.p[i + 1].z - H.p[i].z));
    return true;
}
// The lane's end: where the car park begins, and the way the road arrives.
bool lane_end(glm::vec3& pos, glm::vec3& dir) { if (!ready() || g_lines.size() < 2) return false; pos = g_lane_end; dir = g_lane_end_dir; return true; }
bool deck(float x, float z, float& h) {
    if (g_spans.empty()) return false;
    float d, h0, s; int li = 0;
    if (!nearest(x, z, 8.0f, d, h0, s, li) || !in_deck(uint32_t(li), s)) return false;      // (with its overrun onto the land: in_deck)
    const float ad = std::abs(d), k = g_lines[size_t(li)].k;
    if (ad > (kPaved * k + (k < 0.75f ? 0.55f : 1.1f)) / k) return false;          // (the deck's half width: bridges.cpp)
    // (a cut track's deck - the hill track's bridge - falls with the track's own camber, as its bed does: cut_track::fall;
    //  with the highway's 2 % its edge lay 4 cm under the bed where the deck runs onto the land - bridges.cpp keeps in step)
    const bool cut = std::abs(k - kCutK) < 0.005f;
    h = h0 - (cut ? cut_track::fall(std::min(ad, kPaved) * k, k) : cross_fall(std::min(ad, kPaved))) + (ad > kPaved ? 0.15f : 0.0f);
    return true;
}

bool line_surface(int line, float x, float z, float& h) {
    if (!ready() || line < 0 || size_t(line) >= g_lines.size()) return false;
    const auto it = g_grid.find(cell_key(int(std::floor(x / kCell)), int(std::floor(z / kCell))));
    if (it == g_grid.end()) return false;
    Hit best;
    for (uint32_t key : it->second) if (int(key >> 20) == line) test_segment(glm::vec2(x, z), key >> 20, key & 0xFFFFFu, best);
    if (best.d2 > kVerge * kVerge) return false;
    float d = 0.0f, h0 = 0.0f, s = 0.0f;
    resolve(g_lines, glm::vec2(x, z), best, d, h0, s);
    const float k = g_lines[size_t(line)].k, ad = std::abs(d);
    h = h0 - (std::abs(k - kCutK) < 0.005f ? cut_track::fall(ad * k, k) : cross_fall(ad));
    return true;
}

// (the metres along and across as the field's texels have them: bake's reference and Line::flip)
bool pothole(int line, float x, float z, float& deep, glm::vec2& lean) {
    deep = 0.0f; lean = glm::vec2(0.0f);
    if (!ready() || line < 0 || size_t(line) >= g_lines.size()) return false;
    const Line& L = g_lines[size_t(line)];
    const auto is = [&](float k) { return std::abs(L.k - k) < 0.005f; };
    float ref = 0.0f;
    if (L.ramp || is(kDirtK) || is(kCutK) || is(kTrackK) || is(0.98f) || !own_reference(L, ref)) return false;
    const auto it = g_grid.find(cell_key(int(std::floor(x / kCell)), int(std::floor(z / kCell))));
    if (it == g_grid.end()) return false;
    Hit best;
    for (uint32_t key : it->second) if (int(key >> 20) == line) test_segment(glm::vec2(x, z), key >> 20, key & 0xFFFFFu, best);
    if (best.d2 > kPaved * kPaved) return false;
    float d = 0.0f, h = 0.0f, s = 0.0f;
    resolve(g_lines, glm::vec2(x, z), best, d, h, s);
    const float turn = L.flip ? -1.0f : 1.0f, across = turn * d * L.k, along = s - ref;
    road_wear::Dent hole;
    if (!road_wear::hole_in(int(std::floor(along / road_wear::kHoleCell)), across < 0.0f ? -1 : 1, one_lane(L.k), hole)) return false;
    const float u = (along - hole.s) / hole.rs, v = (across - hole.x) / hole.rx, q = 1.0f - u * u - v * v;
    if (q <= 0.0f || in_span_far(uint32_t(line), s)) return false;
    for (const Junction& J : g_jns) {      // (none where two roads meet: road_field.glsl rm_hw_jn_roads, rm_jn_surf_in)
        if (!J.on || J.kind == Junction::kBay || J.kind == Junction::kGap || J.kind == Junction::kEnd) continue;
        const bool square = J.kind == Junction::kDirtMouth || J.kind == Junction::kSideMouth;
        const glm::vec2 uv = jn_uv(x, z, J);
        if (uv.x > -8.0f && uv.x < (J.kind == Junction::kMouth ? 12.0f : square ? 22.0f : 43.5f) && std::abs(uv.y) < (square ? 16.0f : 24.0f)) return false;
    }
    const glm::vec3 a = L.p[best.i], b = L.p[best.i + 1];
    const glm::vec2 way = glm::normalize(glm::vec2(b.x - a.x, b.z - a.z)), side = glm::vec2(-way.y, way.x) * turn;
    deep = hole.deep * q * q;
    lean = 4.0f * hole.deep * q * (way * (u / hole.rs) + side * (v / hole.rx));
    return true;
}

std::vector<Pothole> potholes() {
    std::vector<Pothole> out;
    for (int li = 0; li < line_count(); ++li) {
        const Line& L = g_lines[size_t(li)];
        float ref = 0.0f;
        if (!own_reference(L, ref)) continue;
        for (int c = int(std::floor((L.s.front() - ref) / road_wear::kHoleCell)); float(c) * road_wear::kHoleCell < L.s.back() - ref; ++c)
            for (const int side : { -1, 1 }) {
                road_wear::Dent d; Pothole p; glm::vec2 lean;
                if (!road_wear::hole_in(c, side, one_lane(L.k), d) || !point_on(li, d.s + ref, p.at, p.way)) continue;
                const float off = d.x * (L.flip ? -1.0f : 1.0f);
                p.at.x -= p.way.y * off; p.at.z += p.way.x * off; p.line = li; p.s = d.s + ref;
                if (pothole(li, p.at.x, p.at.z, p.deep, lean) && p.deep > 0.8f * d.deep) out.push_back(p);
            }
    }
    return out;
}

bool other_paving(int line, float x, float z, float& h) {
    if (!ready()) return false;
    // (the castle lane's junction: ground() lays the lane over the highway's ground, all of it only 8 m past the asphalt -
    //  for the highway's own asphalt there too: in the mouth the lane is the nearest line, but the ground is the highway's)
    if (g_jn.on && (line == g_jn.line || line == 0)) {
        const glm::vec2 uv = jn_uv(x, z, g_jn);
        if (uv.x > kJnU0 && uv.x < 41.0f && std::abs(uv.y) < kJnV) { h = ground(world_ground_height_natural(x, z, g_wl, 9), x, z); return true; }
    }
    // (elsewhere the ground is made from the road nearest in its own measure: where that is another road, its surface)
    float d = 0.0f, h0 = 0.0f, s = 0.0f; int li = -1;
    if (!nearest(x, z, kVerge, d, h0, s, li) || li < 0 || li == line || g_lines[size_t(li)].ramp) return false;
    const float k = g_lines[size_t(li)].k, ad = std::abs(d);
    h = h0 - (std::abs(k - kCutK) < 0.005f ? cut_track::fall(ad * k, k) : cross_fall(ad));
    return true;
}

bool south_highway(float& length, float& lowest, float& highest, float& steepest, int& line) {
    if (!ready() || g_south_len <= 0.0f) return false;
    length = g_south_len; lowest = g_south_info.x; highest = g_south_info.y; steepest = g_south_info.z; line = int(g_south_info.w);
    return true;
}
int ramp_line(int r) { return (ready() && r >= 0 && r < 4) ? g_ix_line[r] : -1; }
int road_line(std::string_view id) {
    if (!ready()) return -1;
    for (const NamedRoad& n : g_named) if (n.id == id) return n.line;
    return -1;
}
std::string road_id(int line) {
    for (const NamedRoad& n : g_named) if (n.line == line) return n.id;
    return {};
}
uint64_t road_print(int line) { return (!ready() || line < 0 || size_t(line) >= g_lines.size()) ? 0 : print_of(g_lines[size_t(line)]); }
std::vector<std::string> road_ids() {
    std::vector<std::string> v;
    if (!ready()) return v;
    for (size_t li = 0; li < g_lines.size(); ++li) v.push_back(road_id(int(li)));
    return v;
}
bool road_nearest(float x, float z, float reach, RoadAt& at) {
    int li = -1;
    if (!nearest(x, z, reach, at.d, at.h, at.s, li) || li < 0) return false;
    at.id = road_id(li);
    return true;
}
bool road_point(std::string_view id, float s, glm::vec3& pos, glm::vec2& dir) { return point_on(road_line(id), s, pos, dir); }
bool road_range(std::string_view id, float& s0, float& s1) {
    const int li = road_line(id);
    if (li < 0 || g_lines[size_t(li)].s.empty()) return false;
    s0 = g_lines[size_t(li)].s.front(); s1 = g_lines[size_t(li)].s.back();
    return true;
}
float road_width(std::string_view id) { const int li = road_line(id); return li < 0 ? 0.0f : g_lines[size_t(li)].k; }
const std::vector<glm::vec3>* road_points(std::string_view id) { const int li = road_line(id); return li < 0 ? nullptr : &g_lines[size_t(li)].p; }
int tower_road_line() { return ready() ? g_tower_road : -1; }
int hospital_road_line() { return ready() ? g_hospital_road : -1; }
int shoreside_road_line() { return ready() ? g_shoreside_road : -1; }
int depot_road_line() { return ready() ? g_depot_road : -1; }
int power_road_line() { return ready() ? g_power_road : -1; }
int quarry_road_line() { return ready() ? g_quarry_road : -1; }
int hill_track_line() { return ready() ? g_hill_track : -1; }
bool hill_pullout(glm::vec2& centre, glm::vec2& along, glm::vec2& out) { centre = g_pull_c; along = g_pull_along; out = g_pull_out; return ready() && g_pull_on; }
bool in_track_works(float x, float z, float margin, bool* regrown) {
    if (regrown) *regrown = false;
    if (!ready() || g_hill_track < 0) return false;
    float d = 0.0f, h = 0.0f, s = 0.0f; int li = 0;
    if (!nearest_but(x, z, kFieldMaxD, d, h, s, li, -1) || std::abs(g_lines[size_t(li)].k - kCutK) > 0.005f) return false;
    const float ad = bay_ad(std::abs(d), bay_widen(x, z)), xm = ad * kCutK;      // (its pull-out: the bed reaches further - bay_ad)
    const bool bed = xm < kVerge * kCutK + cut_track::kDitchW + margin;
    if (bed && !regrown) return true;                                             // (the bed, its shoulders, the ditch)
    if (in_span(uint32_t(li), s)) return bed;                                     // (under its bridge the land is as it was)
    const float hn = world_ground_height_natural(x, z, g_wl, 9);
    if (regrown) *regrown = cut_track::regrown(hn, h, ad, kCutK);
    if (bed) return true;
    // (the earthwork: where the carved ground leaves the land - here, or `margin` nearer the line, the land taken as level)
    if (std::abs(cut_track::carve(hn, h, ad, kCutK) - hn) > 0.12f) return true;
    return margin > 0.0f && std::abs(cut_track::carve(hn, h, std::max(ad - margin / kCutK, 0.0f), kCutK) - hn) > 0.12f;
}
bool on_dirt(float x, float z) {
    float d = 0.0f, h = 0.0f, s = 0.0f; int li = 0;
    if (!nearest_but(x, z, kFieldMaxD, d, h, s, li, -1)) return false;
    // (a dirt track's BRIDGE is a deck, not earth: until 2026-12-26 a car threw up dust and stones on it)
    if (float dh = 0.0f; deck(x, z, dh)) return false;
    if (std::abs(g_lines[size_t(li)].k - kTrackK) < 0.005f) return std::abs(d) < kVerge + 0.5f;      // (the race track: loose to its shelf's edge)
    if (std::abs(g_lines[size_t(li)].k - kCutK) < 0.005f && std::abs(d) > kVerge + 0.5f) return false;      // (a cut track: loose to its shoulder's edge)
    const bool cut = std::abs(g_lines[size_t(li)].k - kCutK) < 0.005f;
    if (!cut && (std::abs(g_lines[size_t(li)].k - kDirtK) > 0.005f || std::abs(d) > kPaved + 0.4f)) return false;
    for (const Junction& J : g_jns)
        if (J.kind == Junction::kDirtMouth && J.line == li && jn_uv(x, z, J).x < kPaved * J.km + road_surface::kDirtApron * std::max(J.km, 0.5f)) return false;      // (its mouth's asphalt apron)
    return true;
}
bool interchange(float len[4]) {
    if (!ready() || g_ix_len[0] <= 0.0f) return false;
    for (int r = 0; r < 4; ++r) len[r] = g_ix_len[r];
    return true;
}
// (piece i of a ramp, tt along it, o metres to the side of its left normal; `half` its asphalt's half width)
static float lean_at(const Line& L, size_t i, float tt, float o) {
    if (L.lean.size() != L.p.size() || i + 1 >= L.p.size()) return 0.0f;
    const glm::vec3 a = L.lean[i], b = L.lean[i + 1];
    const float w = glm::mix(a.y, b.y, tt), side = a.y >= b.y ? a.x : b.x;
    if (w <= 0.0f) return 0.0f;
    const float half = kPaved * L.k, at = std::clamp(o * side, -half, half + 1.0f);       // (toward the road: +)
    const float own = 0.05f - 0.02f * std::abs(at) / L.k;
    const float road = 0.02f * at + glm::mix(0.012f, 0.05f, sstep(kPaved - kRimIn, kPaved - 0.2f, glm::mix(a.z, b.z, tt) - at));     // (a hair over the road at its rim)
    return w * (road - own);
}
float ramp_lean(int line, float x, float z, float* inner, float* side) {
    if (inner) *inner = 1e9f;
    if (side) *side = 0.0f;
    if (!line_is_ramp(line) || !ready()) return 0.0f;
    const Line& L = g_lines[size_t(line)];
    const glm::vec2 q(x, z);
    float best = 1e30f, tt = 0.0f, o = 0.0f; size_t at = 0;
    for (size_t i = 0; i + 1 < L.p.size(); ++i) {
        const glm::vec2 a(L.p[i].x, L.p[i].z), ab = glm::vec2(L.p[i + 1].x, L.p[i + 1].z) - a;
        const float l2 = std::max(glm::dot(ab, ab), 1e-6f), t = std::clamp(glm::dot(q - a, ab) / l2, 0.0f, 1.0f);
        const glm::vec2 dv = q - (a + ab * t);
        if (const float d2 = glm::dot(dv, dv); d2 < best) { best = d2; at = i; tt = t; o = glm::dot(dv, glm::vec2(-ab.y, ab.x)) / std::sqrt(l2); }
    }
    if (inner && at + 1 < L.lean.size() && std::max(L.lean[at].y, L.lean[at + 1].y) > 0.0f) {
        const float half = kPaved * L.k;
        *inner = glm::mix(L.lean[at].z, L.lean[at + 1].z, tt) - (kPaved - kRimIn);
        if (*inner > half + kRimIn) *inner = half;      // (clear of the road: the wedge between them has its own paving - bridges.cpp place_ramp_gores)
        if (side) *side = L.lean[at].x;
    }
    return lean_at(L, at, tt, o);
}
bool deck_of(int line, float x, float z, float& h) {
    if (!ready() || line < 0 || size_t(line) >= g_lines.size()) return false;
    const Line& L = g_lines[size_t(line)];
    if (L.fly.empty()) return false;
    const glm::vec2 q(x, z);
    float best = 1e30f, best_t = 0.0f, best_o = 0.0f; bool found = false; size_t best_i = 0;
    // (a ramp's stretches - sheet, flyover, sheet - each run from one of its points to another: the piece between the last
    //  point of one and the first of the next belonged to neither. The car's ground had a hole 4 m long there - the
    //  wheels dropped 0.5 m between a sheet and a flyover's deck, "invisible walls" (2026-12-05, [probe]). A piece
    //  between two pieces of deck is deck.)
    auto deck_seg = [&](size_t i) { return L.fly[i] || (!L.sheet.empty() && L.sheet[i]); };
    for (size_t i = 0; i + 1 < L.p.size(); ++i) {
        if (!deck_seg(i) && !(i > 0 && i + 2 < L.p.size() && deck_seg(i - 1) && deck_seg(i + 1))) continue;
        const glm::vec2 a(L.p[i].x, L.p[i].z), ab = glm::vec2(L.p[i + 1].x, L.p[i + 1].z) - a;
        // (the quick reject against the piece's whole box, not its first point: a flyover's straight pieces are longer than
        //  16 m, and past 16 m from one's start it was skipped - the next piece's end, clamped, stood a step of 0.3 m
        //  higher up the grade: R3's car was thrown into the parapet, 2026-12-05 [drive])
        const glm::vec2 lo = glm::min(a, a + ab), hi = glm::max(a, a + ab);
        if (q.x < lo.x - 16.0f || q.x > hi.x + 16.0f || q.y < lo.y - 16.0f || q.y > hi.y + 16.0f) continue;
        const float tt = std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
        const glm::vec2 dv = q - (a + ab * tt);
        const float d2 = glm::dot(dv, dv);
        if (d2 < best) { best = d2; best_i = i; best_t = tt; best_o = dv.y * ab.x - dv.x * ab.y; h = glm::mix(L.p[i].y, L.p[i + 1].y, tt); found = true; }
    }
    if (!found) return false;
    const float ad = std::sqrt(best);
    if (ad > kPaved * L.k + 0.55f) return false;         // (the deck's half width: bridges.cpp)
    // (a sheet lies on the land the formula makes, and where the main road is the nearest that land is the main road's:
    //  the sheet is no ground of its own over that road's asphalt. Its edge stood over B's lanes where the ramps leave
    //  and join it, and a car on B taken as on the ramp (on_line) struck it, 2026-12-05 [drive]. A flyover's deck stays.)
    // (the fall as bridges.cpp draws the deck and the ground makes the ramp's shelf: cross_fall of the offset in the
    //  ramp's own measure - [roads 2026-12-05] it was that times the width class, 6 cm over both at the edge: where the
    //  car's ground took the ramp's deck in or left it out (on_line changing at a gore) the wheels met a 10 cm edge)
    h -= cross_fall(std::min(ad / L.k, kPaved));
    if (!L.sheet.empty()) h += 0.05f + lean_at(L, best_i, best_t, best_o < 0.0f ? -ad : ad);      // (a sheet lies this far over its line: bridges.cpp)
    if (!L.fly[best_i]) {
        // (only where it lies ON that road's asphalt, within a wheel's step of its surface: beside the course, climbing,
        //  a sheet stands up to 0.9 m over the course's edge and its shelf, and there it IS the ground - without it the
        //  wheel dropped off it, [probe] line 5 at 122 m. Between the two, from 6 to 20 cm over, it goes over from one to
        //  the other: no edge anywhere.)
        float d = 0.0f, h0 = 0.0f, s = 0.0f; int li = -1;
        if (nearest(x, z, kVerge, d, h0, s, li) && li >= 0 && li != line && !g_lines[size_t(li)].ramp && std::abs(d) < kPaved) {
            const float road = h0 - cross_fall(std::abs(d));
            // (... but where it leans with the road it lies beside it is the ground as far as it is drawn - to kRimIn inside that road's asphalt:
            //  at the mall's west entrance the side road was taken for the ground under it, and the wheel met a step of 11 cm. 2026-12-29)
            float whole = 0.0f;
            if (L.lean.size() == L.p.size() && best_i + 1 < L.p.size()) {
                const glm::vec3 a = L.lean[best_i], b = L.lean[best_i + 1];
                const float at = (best_o < 0.0f ? -ad : ad) * (a.y >= b.y ? a.x : b.x);
                if (glm::mix(a.z, b.z, best_t) - at > kPaved - kRimIn) whole = glm::mix(a.y, b.y, best_t);
            }
            h = glm::mix(road, h, std::max(whole, sstep(0.06f, 0.20f, h - road)));
        }
    }
    return true;
}
int on_line(float x, float z, float y) {
    if (!ready()) return -1;
    // (on a flyover's deck: within its width and at its height)
    for (size_t li = 0; li < g_lines.size(); ++li) {
        float h = 0.0f;
        if (!g_lines[li].fly.empty() && deck_of(int(li), x, z, h) && std::abs(y - h) < 2.2f) return int(li);
    }
    float d, h, s; int li = -1;
    if (nearest(x, z, kPaved + 0.4f, d, h, s, li)) return li;
    return -1;
}
bool road_under(int line, float x, float z, float reach) {
    float d, h, s; int li = -1;
    return nearest(x, z, reach, d, h, s, li) && li != line;
}
float course_length() {
 return (ready() && !g_lines.empty()) ? g_lines[0].s.back() : 0.0f; }
int line_count() { return ready() ? (g_road_count >= 0 ? g_road_count : int(g_lines.size())) : 0; }
void track_lines(int& loop, int& access) { loop = ready() ? g_track_loop : -1; access = ready() ? g_track_access : -1; }
int track_pit_line() { return ready() ? g_track_pit : -1; }
const std::vector<glm::vec3>& line_points(int line) {
    static const std::vector<glm::vec3> none;      // (no such line: a world without roads asks for line 0 too)
    return size_t(line) < g_lines.size() ? g_lines[size_t(line)].p : none;
}

glm::vec4 tightest_bend() { return g_tightest; }

bool point_along(float metres, glm::vec3& pos, glm::vec2& dir) {
    if (!ready() || g_lines.empty() || g_junction < 0) return false;
    const Line& H = g_lines[0];
    const float total = H.s.back();
    float target = std::fmod(H.s[size_t(g_junction)] + metres, total);
    if (target < 0.0f) target += total;
    size_t i = 0;
    while (i + 2 < H.p.size() && H.s[i + 1] < target) ++i;
    const float t = std::clamp((target - H.s[i]) / std::max(H.s[i + 1] - H.s[i], 1e-3f), 0.0f, 1.0f);
    pos = glm::mix(H.p[i], H.p[i + 1], t);
    dir = glm::normalize(glm::vec2(H.p[i + 1].x - H.p[i].x, H.p[i + 1].z - H.p[i].z));
    return true;
}

}  // namespace vibe::highway
