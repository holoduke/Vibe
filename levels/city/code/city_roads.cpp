// WHERE THE CITY'S MAIN ROADS RUN (engine/highway_net.h): the coast road all round, the castle lane, the south highway and its interchange, the hill
// track, the race track's lines, Northbank's circuit, and the junctions between them. The result is data - levels/city/world/home.roadnet, written by
// `vibe_roadbake` -, and that is what the game reads: this code runs when the land under the roads has changed. (Until 2026-12-28 in engine/highway.cpp.)
#include "city_roads.h"
#include "engine/highway_net.h"
#include "engine/northbank.h"
#include "engine/terrain.h"
#include "engine/race_track.h"    // (the dirt race track's loop and access road - build_tracks)
#include "engine/cut_track.h"     // (the hill track: its plan, heights and cross-section - build_hill_track)
#include "engine/gate_junction.h" // (the tower's junction and its gate plaza: how wide, where the road ends)
#include "engine/ramp_gore.h"        // (how wide a wedge between a ramp and its road is paved: a ramp leans with the road as far)
#include "engine/road_profile.h"
#include "engine/resource.h"
#include "engine/log.h"

#include <cstdlib>

#undef min
#undef max

namespace vibe::highway {
using namespace net;

namespace {
auto& g_lines = of().lines; auto& g_fly_spans = of().fly_spans; auto& g_junction = of().junction; auto& g_tightest = of().tightest;
auto& g_depot_road = of().depot_road; auto& g_named = of().named; auto& g_lane_end = of().lane_end; auto& g_lane_end_dir = of().lane_end_dir;
auto& g_jn = of().jn; auto& g_south_len = of().south_len; auto& g_south_info = of().south_info; auto& g_far_plain = of().far_plain;
auto& g_jns = of().jns; auto& g_ix_len = of().ix_len; auto& g_ix_line = of().ix_line; auto& g_tower_road = of().tower_road;
auto& g_hospital_road = of().hospital_road; auto& g_shoreside_road = of().shoreside_road; auto& g_south_pts = of().south_pts; auto& g_south_hs = of().south_hs;
auto& g_quarry_road = of().quarry_road; auto& g_mine_stop = of().mine_stop; auto& g_mine_stop_on = of().mine_stop_on; auto& g_mine_stop_bay = of().mine_stop_bay;
auto& g_quarry_T = of().quarry_T; auto& g_quarry_out = of().quarry_out; auto& g_power_road = of().power_road; auto& g_road_count = of().road_count;
auto& g_track_loop = of().track_loop; auto& g_track_access = of().track_access; auto& g_track_pit = of().track_pit; auto& g_track_T = of().track_T;
auto& g_track_out = of().track_out; auto& g_hill_track = of().hill_track; auto& g_pull_on = of().pull_on; auto& g_pull_c = of().pull_c;
auto& g_pull_along = of().pull_along; auto& g_pull_out = of().pull_out; auto& g_hill_T = of().hill_T; auto& g_hill_out = of().hill_out;
auto& g_hill_km = of().hill_km;

// THE CASTLE LANE: one lane of asphalt from the coast road to the castle, along the river.
// It leaves the highway south of the river's mouth (the far side of the bridge from the
// service station), turns inland and follows the south bank upstream; after some 1.4 km it
// crosses to the north bank and follows that to the valley below the castle's stone bridge,
// where it climbs the knoll east of the bridge's end to a car park (rocket.cpp
// place_castle_parking). Its line is FOUND from the river's own course (terrain.h
// world_river_course): at every 8 m of the river, the place on the chosen bank where the
// natural ground first stands 5 m over the water, and a few metres back from there - so it
// runs on the bank's shoulder with the least earthwork, the river side filled (rocks are
// stacked against that fill where the bank is steep: bridges.cpp place_lane_rocks).
// Inside the home tile the shelf is cut into the baked heights as well (world.cpp).
constexpr float kLaneS0 = 20000.0f;                 // its metres start here (apart from the course's)
const glm::vec2 kLaneEnd(127.0f, 334.0f);           // where it ends: the gate in the car park's east side (terrain.h kCastlePark*)
void build_castle_lane(float wl) {
    const glm::vec2* R = nullptr;
    const int nr = world_river_course(R);
    if (nr < 8 || g_lines.empty() || std::getenv("VIBE_NO_LANE")) return;
    auto Hn = [&](glm::vec2 p) { return world_ground_height_natural(p.x, p.y, wl, 9); };
    // ---- the river from near its mouth upstream: a station every 8 m - the channel's middle,
    //      and the way upstream there
    struct RS { glm::vec2 c, t; };
    std::vector<RS> rs;
    {
        int i0 = nr - 1;
        while (i0 > 0 && R[i0].x > 1610.0f) --i0;
        std::vector<glm::vec2> up;
        for (int i = i0; i >= 0; --i) up.push_back(R[i]);
        std::vector<glm::vec2> p = resample(up, 8.0f);
        std::vector<glm::vec2> q = p;
        smooth(q, 5, 2);                                    // (the course has corners; a bank does not)
        for (size_t i = 0; i < p.size(); ++i) {
            const glm::vec2 a = q[i ? i - 1 : 0], b = q[std::min(i + 1, q.size() - 1)];
            glm::vec2 c = q[i];
            for (int k = 0; k < 3; ++k) c = q[i] - world_river_wander(c);
            rs.push_back({ c, glm::normalize(b - a) });
        }
    }
    // Where on a bank the road goes: `side` +1 = left of the way upstream (the south bank of
    // the lower river), -1 = right. Metres from the channel's middle.
    auto bank = [&](const RS& s, float side) {
        const glm::vec2 n(s.t.y * side, -s.t.x * side);
        float r = 22.0f;                                    // (low flat land: not far from the water)
        for (float q = 13.0f; q <= 56.0f; q += 1.0f) if (Hn(s.c + n * q) >= wl + 5.0f) { r = q; break; }
        return std::clamp(r + 3.5f, 17.0f, 52.0f);
    };
    auto section = [&](size_t i0, size_t i1, float side, std::vector<glm::vec2>& out) {
        std::vector<float> off;
        for (size_t i = i0; i <= i1 && i < rs.size(); ++i) off.push_back(bank(rs[i], side));
        smooth(off, 6, 3);
        for (size_t k = 0; k < off.size(); ++k) {
            const RS& s = rs[i0 + k];
            const glm::vec2 n(s.t.y * side, -s.t.x * side);
            glm::vec2 p = s.c + n * off[k];
            // (the smoothing may have carried it out over the water where the channel widens
            //  or the bank steps back: away from the river until it stands on dry ground with
            //  dry ground beside it)
            for (int it = 0; it < 24 && (Hn(p) < wl + 4.5f || Hn(p - n * 4.0f) < wl + 1.2f); ++it) p += n * 2.0f;
            out.push_back(p);
        }
        smooth(out, 2, 2);
    };
    const size_t kB0 = 7, kCross0 = 154, kCross1 = 161;     // stations: 8 m each from x = 1600
    if (rs.size() < kCross1 + 30) return;
    size_t kEnd = kCross1;                                  // the last station on the bank: where the valley to the knoll opens
    while (kEnd + 1 < rs.size() && rs[kEnd].c.x > 258.0f) ++kEnd;
    // ---- the plan ----
    // From the highway: straight off it, to the west.
    const Line& H = g_lines[0];
    size_t jn = 0; { float best = 1e30f; const glm::vec2 jt(1671.0f, 692.0f);
        for (size_t i = 0; i < H.p.size(); ++i) { const glm::vec2 d = glm::vec2(H.p[i].x, H.p[i].z) - jt; if (glm::dot(d, d) < best) { best = glm::dot(d, d); jn = i; } } }
    const glm::vec2 j0(H.p[jn].x, H.p[jn].z);
    glm::vec2 hd = glm::normalize(glm::vec2(H.p[std::min(jn + 1, H.p.size() - 1)].x, H.p[std::min(jn + 1, H.p.size() - 1)].z) - glm::vec2(H.p[jn ? jn - 1 : 0].x, H.p[jn ? jn - 1 : 0].z));
    glm::vec2 west(hd.y, -hd.x); if (west.x > 0.0f) west = -west;
    std::vector<glm::vec2> plan;
    std::vector<uint8_t> fixed;
    auto put = [&](glm::vec2 p, bool fx) { plan.push_back(p); fixed.push_back(fx ? 1 : 0); };
    // (straight for 56 m: the junction is worked out from a record that takes the lane as a
    //  straight line for its first 48 m - highway.h Junction)
    for (float d : { 0.0f, 8.0f, 16.0f, 24.0f, 32.0f, 40.0f, 48.0f, 56.0f }) put(j0 + west * d, true);
    std::vector<glm::vec2> sec;
    section(kB0, kCross0, 1.0f, sec);
    {   // (from the junction round to the bank: a quarter bend)
        const glm::vec2 a = plan.back(), b = sec.front();
        const glm::vec2 mid = 0.5f * (a + b) + west * (0.18f * glm::distance(a, b));
        for (float t : { 0.25f, 0.5f, 0.75f }) put((1.0f - t) * (1.0f - t) * a + 2.0f * t * (1.0f - t) * mid + t * t * b, false);
    }
    for (const glm::vec2& p : sec) put(p, false);
    // The crossing: straight over, from the south bank to the north.
    sec.clear();
    section(kCross1, kEnd, -1.0f, sec);
    const size_t span_a = plan.size() - 1;
    {
        const glm::vec2 a = plan.back(), b = sec.front();
        const int nseg = std::max(2, int(glm::distance(a, b) / 8.0f));
        fixed.back() = 1;
        for (int k = 1; k < nseg; ++k) put(glm::mix(a, b, float(k) / float(nseg)), true);
    }
    const size_t span_b = plan.size();
    for (size_t k = 0; k < sec.size(); ++k) put(sec[k], k == 0);
    // Up the little valley east of the knoll, round its head, and on to the knoll's shoulder.
    for (const glm::vec2& p : { glm::vec2(200.0f, 405.0f), glm::vec2(183.0f, 381.0f), glm::vec2(172.0f, 358.0f), glm::vec2(163.0f, 343.0f), glm::vec2(152.0f, 336.0f) }) put(p, false);
    // (straight for its last 14 m: it meets the gate square)
    put(kLaneEnd + glm::vec2(14.0f, 0.0f), true);
    put(kLaneEnd + glm::vec2(7.0f, 0.0f), true);
    put(kLaneEnd, true);
    (void)span_a; (void)span_b;
    // ---- a road's curves: the free points eased, set out 8 m apart, and relaxed where the
    //      plan turns tighter than a car can follow comfortably
    for (int pass = 0; pass < 4; ++pass) {
        std::vector<glm::vec2> nx = plan;
        for (size_t i = 1; i + 1 < plan.size(); ++i) if (!fixed[i]) nx[i] = 0.25f * plan[i - 1] + 0.5f * plan[i] + 0.25f * plan[i + 1];
        plan.swap(nx);
    }
    std::vector<glm::vec2> pts = resample(plan, 8.0f);
    if (glm::distance(pts.back(), plan.back()) > 1.0f) pts.push_back(plan.back());
    const float kMinRadius = 20.0f;
    const size_t n = pts.size();
    auto radius_at = [&](size_t i) {
        const glm::vec2 a = pts[i - 1], b = pts[i], c = pts[i + 1];
        const float area2 = std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
        return area2 < 1e-6f ? 1e9f : glm::distance(a, b) * glm::distance(b, c) * glm::distance(c, a) / (2.0f * area2);
    };
    for (int it = 0; it < 400; ++it) {
        bool tight = false;
        std::vector<glm::vec2> nx = pts;
        for (size_t i = 4; i + 4 < n; ++i) {
            if (radius_at(i) >= kMinRadius) continue;
            tight = true;
            for (size_t k = std::max<size_t>(i, 11) - 3; k <= std::min(i + 3, n - 4); ++k) nx[k] = glm::mix(pts[k], 0.5f * (pts[k - 1] + pts[k + 1]), 0.5f);      // (the first eight stay: the junction's straight)
        }
        if (!tight) break;
        pts.swap(nx);
    }
    // ---- the surface: the natural ground under the line (never lower than 3.5 m over the
    //      water), with what a road cannot follow smoothed off, no steeper than 13 %. Over
    //      the river it runs straight from bank to bank.
    const size_t m = pts.size();
    std::vector<float> hs(m);
    std::vector<uint8_t> wet(m);
    for (size_t i = 0; i < m; ++i) { const float h = Hn(pts[i]); wet[i] = h < wl + 0.6f; hs[i] = std::max(h, wl + 3.5f); }
    for (size_t i = 0; i < m;) {
        if (!wet[i]) { ++i; continue; }
        size_t j = i; while (j < m && wet[j]) ++j;
        const size_t a = i >= 3 ? i - 3 : 0, b = std::min(j + 2, m - 1);
        for (size_t k = a; k <= b; ++k) hs[k] = glm::mix(hs[a], hs[b], float(k - a) / float(std::max<size_t>(b - a, 1)));
        i = j;
    }
    const float y0 = H.p[jn].y;
    hs[0] = y0;
    smooth(hs, 3, 3);
    {
        const float g = 0.14f * 8.0f;
        std::vector<float> up = hs, dn = hs;
        for (size_t i = 1; i < m; ++i) { up[i] = std::max(up[i], up[i - 1] - g); dn[i] = std::min(dn[i], dn[i - 1] + g); }
        for (size_t i = m - 1; i-- > 0;) { up[i] = std::max(up[i], up[i + 1] - g); dn[i] = std::min(dn[i], dn[i + 1] + g); }
        for (size_t i = 0; i < m; ++i) hs[i] = std::max(0.5f * (up[i] + dn[i]), wl + 3.5f);
    }
    smooth(hs, 2, 2);
    // (it leaves the highway at the highway's own height, and falls away from its crown as the highway's surface does)
    for (size_t i = 0; i < m && i < 8; ++i) {
        const float d = glm::distance(pts[i], j0);
        hs[i] = glm::mix(y0 - cross_fall(std::min(d, kVerge)), hs[i], sstep(6.0f, 40.0f, d));
    }
    // (a landing: the last 8 m before the gate are level - a car does not come into a car park off a ramp. [roads
    //  2026-12-05] And the way up to it no steeper than 12 %: it was mixed to the gate's level over the 14 m before
    //  the landing, and where the lane came up from lower down that was a pitch of 26 % - a step under a wheel 17 m
    //  from the gate, [probe]. Now limits run back from the landing, 12 cm a metre, and the lane keeps within them.)
    {
        std::vector<float> run(m, 0.0f);
        std::vector<bool> fixed(m, false);
        for (size_t i = 0; i < m; ++i) { if (glm::distance(pts[i], pts[m - 1]) < 8.0f) { fixed[i] = true; hs[i] = hs[m - 1]; } if (i + 1 < m) run[i] = glm::distance(pts[i], pts[i + 1]); }
        road_profile::limit_to_fixed(hs, run, fixed, 0.12f);      // (12 %: under the 14 % the lane keeps everywhere, so it changes nothing but the approach)
    }
    Line L;
    L.k = kLaneWidth;
    auto P3 = [&](long i) { const size_t k = size_t(std::clamp(i, 0L, long(m) - 1)); return glm::vec3(pts[k].x, hs[k], pts[k].y); };
    for (long i = 0; i + 1 < long(m); ++i) {
        const glm::vec3 p0 = P3(i - 1), p1 = P3(i), p2 = P3(i + 1), p3 = P3(i + 2);
        for (int k = 0; k < 4; ++k) {
            const float t = float(k) / 4.0f, t2 = t * t, t3 = t2 * t;
            L.p.push_back(0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3));
        }
    }
    L.p.push_back(P3(long(m) - 1));
    finish_line(L, kLaneS0);
    g_lane_end = L.p.back();
    { const glm::vec3 d = L.p.back() - L.p[L.p.size() - 4]; g_lane_end_dir = glm::normalize(glm::vec3(d.x, 0.0f, d.z)); }
    // The junction's record (highway.h): only when the lane's first points are where the plan put them.
    if (m >= 10 && glm::distance(pts[7], j0 + west * 56.0f) < 0.05f && !std::getenv("VIBE_NO_JUNCTION")) {
        g_jn.on = true;
        g_jn.line = int(g_lines.size());
        g_jn.j = j0; g_jn.w = west;
        g_jn.k = kLaneWidth; g_jn.s0 = kLaneS0;
        for (int i = 0; i < 8; ++i) g_jn.hs[i] = hs[size_t(i)];
    }
    name_road("castle_lane", int(g_lines.size()));
    g_lines.push_back(std::move(L));
}

// THE SOUTH HIGHWAY (2026-11-30): a second highway. It leaves the course 730 m after the launch pad,
// where the course turns inland, and runs south along the coast's hills: past the tower's plot
// (terrain.h kTowerRect) 2.7 km on, and 1.5 km further. A side road - two narrow lanes - goes from it
// to the car park's gate.
//
// THE PLAN is found, not drawn: between its fixed points (the course, the plot's gate, the end) the road
// is laid out station by station, 110 m apart, each station free to lie up to 150 m to either side of
// the straight line; of all the ways through, the one that costs least - a way is dear where it climbs
// (by the square of the grade), where it swings from side to side, and very dear in the water or across
// the tower's plot. So it winds round a hill instead of cutting through it. Then as every road here:
// rounded to bends no tighter than the course's, the surface the land's own height smoothed, no steeper
// than 8 %, 3.5 m clear of the water (a bridge is made where it crosses any: build's spans).
// VIBE_NO_SOUTH_HIGHWAY=1: none. The log tells its length, heights and steepest grade.
// ---- THE INTERCHANGE (2026-11-30): where the south highway meets the course. A three-leg directional
// interchange for two two-lane roads - nobody crosses anybody's path on the level:
//
//   R1  course eastbound -> south      a right turn on the ground: leaves the course's south edge 330 m
//                                      before the middle, bends south, becomes the south highway's
//                                      southbound lane;
//   R2  south (northbound) -> course eastbound   a right turn on the ground: leaves the highway's east
//                                      edge, bends east, runs into the course's south edge;
//   R4  south (northbound) -> course westbound   the northbound lane goes straight on, climbs 6.8 m, crosses
//                                      the course on a viaduct, bends west and comes down into the course's
//                                      north edge;
//   R3  course westbound -> south      leaves the course's north edge, climbs, swings south over the course,
//                                      over R2 and over the highway's first metres on one long viaduct, and
//                                      comes down into the highway's west (southbound) edge.
//
// Every ramp is a ROAD OF THIS SYSTEM (half a highway wide: one lane, 5.5 m of asphalt), so its ground, its
// surface and its markings are made as the course's are and fit it: where a ramp leaves or joins a road it
// runs beside that road's own edge at that road's own height, built from the road's own points - the two
// asphalts are one sheet, and the ramp's edge line is the line between the through lane and the lane that
// leaves. Its height elsewhere is the height of the two roads round it, weighed by how near each is.
// What is carried over another road is a flyover (Line::fly, g_fly_spans): a bridge stands there
// (vk_engine/bridges.cpp, no pier in a road), and the road beneath is not disturbed.
// VIBE_NO_INTERCHANGE=1: the ramps are not made (the highway then begins 130 m short of the course).
struct LineNear { float d = 1e9f, h = 0.0f, s = 0.0f; };
LineNear line_near(const Line& L, glm::vec2 q) {
    LineNear r; float best = 1e30f;
    for (size_t i = 0; i + 1 < L.p.size(); ++i) {
        const glm::vec2 a(L.p[i].x, L.p[i].z), ab = glm::vec2(L.p[i + 1].x, L.p[i + 1].z) - a;
        const float tt = std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
        const glm::vec2 dv = q - (a + ab * tt);
        const float d2 = glm::dot(dv, dv);
        if (d2 < best) { best = d2; r.h = glm::mix(L.p[i].y, L.p[i + 1].y, tt); r.s = glm::mix(L.s[i], L.s[i + 1], tt); }
    }
    r.d = std::sqrt(best);
    return r;
}
void build_interchange(size_t ji, glm::vec2 w, float wl);

constexpr glm::vec2 kSouthJ{ 1394.9f, 1480.7f };       // where it leaves the course (the nearest point of the course is taken)
constexpr float kSouthS0 = 40000.0f;                    // its metres start here; the side road's at 60000
void build_south_highway(float wl) {
    if (std::getenv("VIBE_NO_SOUTH_HIGHWAY") || g_lines.empty() || g_lines[0].p.size() < 8) return;
    auto Hn = [&](glm::vec2 p) { return world_ground_height_natural(p.x, p.y, wl, 9); };
    const Line& H = g_lines[0];
    size_t ji = 1; float best = 1e18f;
    for (size_t i = 1; i + 1 < H.p.size(); ++i) {
        const glm::vec2 q(H.p[i].x, H.p[i].z);
        const float d = glm::dot(q - kSouthJ, q - kSouthJ);
        if (d < best) { best = d; ji = i; }
    }
    if (best > 250.0f * 250.0f) return;                 // (the course does not pass there: another world)
    const glm::vec3 J = H.p[ji];
    const glm::vec2 j0(J.x, J.z);
    const glm::vec2 t = glm::normalize(glm::vec2(H.p[ji + 1].x - H.p[ji - 1].x, H.p[ji + 1].z - H.p[ji - 1].z));
    glm::vec2 w(t.y, -t.x);
    if (w.y < 0.0f) w = -w;                             // the side that looks south
    const glm::vec2 gate(kTowerRect[2] + 70.0f, kTowerZ);                 // abreast of the car park's gate, 70 m east of the plot
    const glm::vec2 end(gate.x - 80.0f, gate.y + 1500.0f);
    auto in_plot = [&](glm::vec2 p) { return p.x > std::min(kTowerRect[0], kHospitalRect[0]) - 55.0f && p.x < kTowerRect[2] + 40.0f && p.y > kHospitalRect[1] - 55.0f && p.y < kTowerRect[3] + 55.0f; };      // (the tower's plot and the hospital's north of it)
    // one leg of the plan: from a to b (both fixed)
    auto leg = [&](glm::vec2 a, glm::vec2 b, std::vector<glm::vec2>& out) {
        const float len = glm::distance(a, b);
        const int n = std::max(2, int(len / 110.0f));
        const glm::vec2 u = (b - a) / len, sd(-u.y, u.x);
        constexpr int K = 17;                            // offsets: (j - 8) x 18.75 m
        std::vector<float> cost(size_t(n + 1) * K, 1e18f), hh(size_t(n + 1) * K);
        std::vector<int> from(size_t(n + 1) * K, -1);
        auto at = [&](int i, int j) { return a + u * (len * float(i) / float(n)) + sd * (float(j - 8) * 18.75f); };
        for (int i = 0; i <= n; ++i) for (int j = 0; j < K; ++j) hh[size_t(i * K + j)] = Hn(at(i, j));
        cost[8] = 0.0f;
        for (int i = 1; i <= n; ++i)
            for (int j = 0; j < K; ++j) {
                if ((i == n) && j != 8) continue;
                const glm::vec2 p = at(i, j);
                const float h = hh[size_t(i * K + j)];
                float own = 0.0f;
                if (h < wl + 1.0f) own += 900.0f;
                if (in_plot(p)) own += 1.0e5f;
                for (int k = std::max(0, j - 4); k <= std::min(K - 1, j + 4); ++k) {
                    const float c0 = cost[size_t((i - 1) * K + k)];
                    if (c0 > 1e17f) continue;
                    const float d = glm::distance(p, at(i - 1, k));
                    const float g = std::abs(h - hh[size_t((i - 1) * K + k)]) / d;
                    const float c = c0 + own + d * (1.0f + 1.5f * (g / 0.05f) * (g / 0.05f)) + 0.9f * float((j - k) * (j - k)) * 18.75f;
                    if (c < cost[size_t(i * K + j)]) { cost[size_t(i * K + j)] = c; from[size_t(i * K + j)] = k; }
                }
            }
        std::vector<glm::vec2> rev;
        for (int i = n, j = 8; i >= 1; --i) { rev.push_back(at(i, j)); j = from[size_t(i * K + j)]; if (j < 0) j = 8; }
        for (size_t i = rev.size(); i-- > 0;) out.push_back(rev[i]);
    };
    std::vector<glm::vec2> way;
    // (it does not touch the course: its two lanes begin 130 m to the south, where the interchange's ramps
    //  have come together - build_interchange)
    way.push_back(j0 + w * 130.0f);
    way.push_back(j0 + w * 215.0f);                     // (square to the course for its first metres)
    leg(way.back(), gate, way);
    const size_t at_gate = way.size() - 1;
    leg(gate, end, way);
    (void)at_gate;
    std::vector<glm::vec2> pts = resample(way, 8.0f);
    if (pts.size() < 24) return;
    // (bends: a running mean over 160 m either way, the first 70 m kept straight)
    {
        std::vector<glm::vec2> sm = pts;
        smooth(sm, 14, 4);
        for (size_t i = 0; i < pts.size(); ++i) pts[i] = glm::mix(pts[i], sm[i], sstep(70.0f, 170.0f, glm::distance(pts[i], pts[0])));
    }
    // THE CORNER WHERE THE SQUARE START ENDS (2026-12-12, agent "exits"; found by `vibe_roadbake --junctions`: R2's lane
    // beside it "bends at 24 m"). The first 85 m are laid square to the course, then the searched way begins - and the
    // running mean above leaves that corner alone (its weight at 85 m is 0.06): the highway turns 42 degrees in 16 m,
    // a 22 m bend on a 100 km/h road just past the merge, and R2's lane beside it turns with it.
    // The rule: a round bend between the two straights - an arc from kSouthBendFrom metres after the start (the ramps'
    // lips and R3's crossing lie before it and do not move) to as far past the corner, some 105 m of radius.
    // On since 2026-12-26: in the rush hour a car that stood in the corner on R2's lane was clipped by the one behind it
    // turning in, and the two held each other (8 of the 19 stood there). The bend is ~3 m shorter than the corner; the
    // points after it stay WHERE THEY ARE (only the first stretch is spaced anew), so every junction further on keeps
    // its place on the line.
    {
        constexpr float kSouthBendFrom = 45.0f;
        const glm::vec2 a0 = pts[0], d0 = glm::normalize(pts[4] - pts[0]);
        size_t i1 = 0, i2 = 0;
        for (size_t i = 0; i < pts.size(); ++i) { const float d = glm::distance(pts[i], a0); if (!i1 && d >= 105.0f) i1 = i; if (!i2 && d >= 150.0f) { i2 = i; break; } }
        if (i1 > 4 && i2 > i1) {
            const glm::vec2 b0 = pts[i1], d1 = glm::normalize(pts[i2] - pts[i1]);
            const float cr = d0.x * d1.y - d0.y * d1.x, th = std::acos(std::clamp(glm::dot(d0, d1), -1.0f, 1.0f));
            if (std::abs(cr) > 0.14f) {                         // (a corner of 8 degrees or more)
                const float ta = ((b0.x - a0.x) * d1.y - (b0.y - a0.y) * d1.x) / cr;      // (metres along the first straight to where the two meet)
                const glm::vec2 V = a0 + d0 * ta;
                const float T = std::min(ta - kSouthBendFrom, glm::dot(pts[i2] - V, d1) - 8.0f);
                if (T > 10.0f) {
                    const float R = T / std::tan(0.5f * th), sg = cr > 0.0f ? 1.0f : -1.0f;
                    const glm::vec2 A = V - d0 * T, C = A + glm::vec2(-d0.y, d0.x) * (sg * R);
                    std::vector<glm::vec2> out;
                    for (const glm::vec2& p : pts) if (glm::dot(p - a0, d0) < ta - T - 2.0f && glm::distance(p, a0) < ta) out.push_back(p);
                    const int na = std::max(2, int(R * th / 8.0f));
                    for (int k = 0; k <= na; ++k) {
                        const float an = sg * th * float(k) / float(na), cs = std::cos(an), sn = std::sin(an);
                        const glm::vec2 r0 = A - C;
                        out.push_back(C + glm::vec2(r0.x * cs - r0.y * sn, r0.x * sn + r0.y * cs));
                    }
                    size_t it = 0;
                    while (it < pts.size() && !(glm::distance(pts[it], a0) > ta && glm::dot(pts[it] - V, d1) > T + 2.0f)) ++it;
                    if (it < pts.size()) {
                        out.push_back(pts[it]);
                        float len = 0.0f;
                        for (size_t i = 1; i < out.size(); ++i) len += glm::distance(out[i], out[i - 1]);
                        std::vector<glm::vec2> front = resample(out, len / std::max(1.0f, std::round(len / 8.0f)));
                        if (glm::distance(front.back(), pts[it]) < 4.0f) front.pop_back();      // (its last point is the first of those that stay)
                        front.insert(front.end(), pts.begin() + long(it), pts.end());
                        pts = std::move(front);
                    }
                    log::infof("[highway] the south highway's first corner (%.0f deg, %.0f m from its start) is a bend of %.0f m radius", double(th * 57.29578f), double(ta), double(R));
                }
            }
        }
    }
    const size_t m = pts.size();
    std::vector<float> hs(m);
    for (size_t i = 0; i < m; ++i) hs[i] = Hn(pts[i]);
    smooth(hs, 6, 3);
    {
        const float g = 0.08f * 8.0f;
        std::vector<float> up = hs, dn = hs;
        for (size_t i = 1; i < m; ++i) { up[i] = std::max(up[i], up[i - 1] - g); dn[i] = std::min(dn[i], dn[i - 1] + g); }
        for (size_t i = m - 1; i-- > 0;) { up[i] = std::max(up[i], up[i + 1] - g); dn[i] = std::min(dn[i], dn[i + 1] + g); }
        for (size_t i = 0; i < m; ++i) hs[i] = std::max(0.5f * (up[i] + dn[i]), wl + 3.5f);
    }
    smooth(hs, 3, 2);
    size_t gi = 0; float gd = 1e18f;
    for (size_t i = 0; i < m; ++i) { const float dg = glm::distance(pts[i], gate); if (dg < gd) { gd = dg; gi = i; } }
    // TWO FIXED HEIGHTS: where it begins, the interchange's (the course's height), and abreast of the plot the car
    // park's level (for the side road to run in level). They are held as HARD LIMITS: every point lies within
    // the 7.5 % cones that stand on the fixed points (lo / hi below), the land's own profile (itself under 7 %)
    // clamped between them. (Until 2026-12-01 the fixed heights were blended in over 180 - 220 m and the grade
    // brought down again by a mean of up / down envelopes mixed with the fixed weights: the mix was not under
    // the limit where the land fell away from a fixed point - the log said 19 % against the 8 % aimed at.)
    {
        const float g = 0.07f * 8.0f;          // (the land's profile, under 7 % between 8 m points)
        std::vector<float> up = hs, dn = hs;
        for (size_t i = 1; i < m; ++i) { up[i] = std::max(up[i], up[i - 1] - g); dn[i] = std::min(dn[i], dn[i - 1] + g); }
        for (size_t i = m - 1; i-- > 0;) { up[i] = std::max(up[i], up[i + 1] - g); dn[i] = std::min(dn[i], dn[i + 1] + g); }
        for (size_t i = 0; i < m; ++i) hs[i] = std::max(0.5f * (up[i] + dn[i]), wl + 3.5f);
    }
    {
        std::vector<float> sa(m, 0.0f), lo(m, -1e9f), hi(m, 1e9f);
        for (size_t i = 1; i < m; ++i) sa[i] = sa[i - 1] + glm::distance(pts[i], pts[i - 1]);
        for (size_t i = 0; i < m; ++i) {
            if (glm::distance(pts[i], pts[0]) < 20.0f) lo[i] = hi[i] = J.y - 0.25f;
            else if (glm::distance(pts[i], gate) < 40.0f) lo[i] = hi[i] = kTowerH + 0.06f;
        }
        // (where the hospital's road leaves, it lies no lower than that road can climb at 10 % to the plot: the land falls away there, the
        //  highway followed it 8 m down and the ambulances' road rose 30 %, 2026-12-29)
        if (const glm::vec2 hg(kHospitalRect[2], kHospitalZ); !std::getenv("VIBE_NO_HOSPITAL")) {
            float hd = 1e18f; size_t at = 0;
            for (size_t i = 0; i < m; ++i) if (const float d = glm::distance(pts[i], hg); d < hd) { hd = d; at = i; }
            const float climb = std::max(hd - 7.0f - 12.0f, 0.0f);      // (from the highway's edge to the level stretch before the gate: side_road below)
            const float low = kTowerH + 0.06f + cross_fall(7.0f) - 0.10f * 0.7f * climb;
            size_t up = at;
            while (up < m && lo[up] < kTowerH) ++up;                    // (where the level stretch at the tower's gate begins: up to there at one even grade, no hump)
            if (up < m) for (size_t i = at; i < up; ++i) lo[i] = glm::mix(low, kTowerH + 0.06f, (sa[i] - sa[at]) / (sa[up] - sa[at]));
        }
        const float g = 0.075f;
        for (size_t i = 1; i < m; ++i) { lo[i] = std::max(lo[i], lo[i - 1] - g * (sa[i] - sa[i - 1])); hi[i] = std::min(hi[i], hi[i - 1] + g * (sa[i] - sa[i - 1])); }
        for (size_t i = m - 1; i-- > 0;) { lo[i] = std::max(lo[i], lo[i + 1] - g * (sa[i + 1] - sa[i])); hi[i] = std::min(hi[i], hi[i + 1] + g * (sa[i + 1] - sa[i])); }
        for (size_t i = 0; i < m; ++i) hs[i] = lo[i] <= hi[i] ? std::clamp(hs[i], lo[i], hi[i]) : 0.5f * (lo[i] + hi[i]);
        smooth(hs, 2, 1);                       // (a mean of points under the limit is under it; the fixed stretches are level, so they stay)
    }
    Line L;
    L.k = 1.0f;
    auto P3 = [&](long i) { const size_t k = size_t(std::clamp(i, 0L, long(m) - 1)); return glm::vec3(pts[k].x, hs[k], pts[k].y); };
    for (long i = 0; i + 1 < long(m); ++i) {
        const glm::vec3 p0 = P3(i - 1), p1 = P3(i), p2 = P3(i + 1), p3 = P3(i + 2);
        for (int k = 0; k < 2; ++k) {
            const float tt = float(k) / 2.0f, t2 = tt * tt, t3 = t2 * tt;
            L.p.push_back(0.5f * ((2.0f * p1) + (-p0 + p2) * tt + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3));
        }
    }
    L.p.push_back(P3(long(m) - 1));
    finish_line(L, kSouthS0);
    float lo = 1e9f, hi = -1e9f, steep = 0.0f;
    for (size_t i = 0; i < L.p.size(); ++i) {
        lo = std::min(lo, L.p[i].y); hi = std::max(hi, L.p[i].y);
        if (i) steep = std::max(steep, std::abs(L.p[i].y - L.p[i - 1].y) / std::max(L.s[i] - L.s[i - 1], 0.5f));
    }
    g_south_len = L.s.back() - kSouthS0;
    g_south_info = glm::vec4(lo, hi, steep, float(g_lines.size()));
    name_road("south", int(g_lines.size()));
    L.square0 = !std::getenv("VIBE_NO_INTERCHANGE");
    if (L.square0 && L.p.size() > 60) {
        // (a point 30 m to the east of it, 200 m on - where a ramp leaves it: its side of this road, and of the course)
        const glm::vec2 a(L.p[50].x, L.p[50].z), ab = glm::vec2(L.p[51].x, L.p[51].z) - a;
        const glm::vec2 q = a - t * 30.0f, rel = q - a;
        const float mine = (ab.x * rel.y - ab.y * rel.x) < 0.0f ? -1.0f : 1.0f;
        const glm::vec2 ha(H.p[ji].x, H.p[ji].z), hab = glm::vec2(H.p[ji + 1].x, H.p[ji + 1].z) - ha, hrel = q - ha;
        const float theirs = (hab.x * hrel.y - hab.y * hrel.x) < 0.0f ? -1.0f : 1.0f;
        L.flip = mine != theirs;
    }
    g_lines.push_back(std::move(L));
    build_interchange(ji, w, wl);
    // THE TOWER'S AND THE HOSPITAL'S SIDE ROADS (2026-12-11, the junctions round - the owner: "no weird bendings and
    // morphing roads. Saw it near the skyscraper"). Each leaves the highway at the FOOT of its gate on the highway's
    // line, so it runs square off the highway and straight to the gate (from the nearest 8 m station it was 5 deg off
    // square; squared there it had to jog onto the gate - an S at the mouth: both tried, junctions_tower_*.png). Its mouth is a kSideMouth record (below, in
    // search_network), as Shoreside's: the paving, the corners and the paint at the T are the record's, not the
    // field's raw union of two lines, whose bilinear mix of two roads' distances made the paving's edge wander.
    // The climb: level for the first 14 m (a level T: the owner, "make it flatter at the intersection"), an even
    // grade eased in and out over up to 12 m, level the last 12 m before the gate (the barrier and the queue). Before 2026-12-11: a straight line from the station to the gate,
    // a smoothstep climb (the tower) and no junction record.
    auto side_road = [&](glm::vec2 g, float y1, float s0, float k = 3.0f / kPaved) -> int {      // (k: its width class; 6 m of asphalt, two narrow lanes, when not said)
        // (the foot of the gate on the highway: the road from there to the gate is square to the highway AND straight - from
        //  the nearest 8 m station it had to jog sideways onto the gate's axis, an S-bend at the mouth)
        float bd = 1e30f; glm::vec2 q(0.0f), tg(1.0f, 0.0f); float h0 = 0.0f;
        for (size_t i = 0; i + 1 < m; ++i) {
            const glm::vec2 ab = pts[i + 1] - pts[i];
            const float l2 = glm::dot(ab, ab);
            if (l2 < 1e-8f) continue;
            const float t = std::clamp(glm::dot(g - pts[i], ab) / l2, 0.0f, 1.0f);
            const float d = glm::distance(g, pts[i] + ab * t);
            if (d < bd) { bd = d; q = pts[i] + ab * t; tg = ab / std::sqrt(l2); h0 = glm::mix(hs[i], hs[i + 1], t); }
        }
        if (bd < 20.0f || bd > 250.0f) return -1;
        glm::vec2 out(-tg.y, tg.x);
        if (glm::dot(out, g - q) < 0.0f) out = -out;
        std::vector<glm::vec2> c{ q + out * 7.0f, q + out * 22.0f };
        if (glm::dot(g - c.back(), out) < 4.0f) return -1;
        c.push_back(g);
        const std::vector<glm::vec2> pl = curve_through(c, 2, out, 2.0f)      /* (points 2 m apart: its climb is a curve, not 4 m chords - a kink of the grade at every point) */;
        std::vector<float> run(pl.size(), 0.0f);
        for (size_t i = 1; i < pl.size(); ++i) run[i] = run[i - 1] + glm::distance(pl[i], pl[i - 1]);
        const float total = run.back(), y0 = h0 - cross_fall(7.0f);
        // (level for its first 14 m - the T is a level plateau: the side road's cars wait there - and its last 12 m; the climb
        //  between at an even grade eased over 6 m. When that is too short for the climb at 6 %, the level stretches give way.)
        const float dh = std::abs(y1 - y0), hold = std::clamp(total - 12.0f - dh / 0.06f - 12.0f, 0.0f, 14.0f);
        const float L = std::max(total - 12.0f - hold, 8.0f), e = std::min(12.0f, 0.3f * L);      // (eased over up to 12 m: over 6 m, between 4 m points, the hospital road's 12 % climb began and ended in a kink of 7 cm - [junctions] edge step)
        Line S;
        for (size_t i = 0; i < pl.size(); ++i) S.p.push_back(glm::vec3(pl[i].x, glm::mix(y0, y1, road_profile::eased_even(run[i] - hold, L, e)), pl[i].y));
        S.k = k;
        finish_line(S, s0);
        const int line = int(g_lines.size());
        g_lines.push_back(std::move(S));
        return line;
    };
    {
        // (2026-12-27: to the GATE PLAZA's east edge, two lanes each way - engine/gate_junction.h. The plaza is a model; until
        //  then it was a 6 m road through one gate, run on under it to the car park's slab.)
        const glm::vec2 g2(kTowerX + gate_junction::kPlazaE, kTowerZ);
        if (glm::distance(pts[gi], g2) > 20.0f) {
            g_tower_road = side_road(g2, kTowerH + 0.06f, kSouthS0 + 20000.0f, gate_junction::kRoadK);
            if (g_tower_road >= 0) name_road("tower", g_tower_road);
        }
    }
    // the hospital's road (2026-12-01; terrain.h kHospitalRect, npc/medic.h): the same, from the highway's station
    // nearest the gate in the middle of the hospital plot's east edge. VIBE_NO_HOSPITAL=1: none.
    if (!std::getenv("VIBE_NO_HOSPITAL")) {
        const glm::vec2 g3(kHospitalRect[2], kHospitalZ);
        size_t hi = 0; float hd = 1e18f;
        for (size_t i = 0; i < m; ++i) { const float d = glm::distance(pts[i], g3); if (d < hd) { hd = d; hi = i; } }
        if (hd > 20.0f && hd < 250.0f) {
            g_hospital_road = side_road(g3, kTowerH + 0.06f, kSouthS0 + 25000.0f);
            if (g_hospital_road >= 0) name_road("hospital", g_hospital_road);
        }
    }
    // THE ROADS THAT LEAVE IT are data since 2026-12-09 (step E): Shoreside's and the works depot's are their packages'
    // roads files (`from south`), built here, right after their parent, in the order of their chainage.
    g_south_pts = pts; g_south_hs = hs;
    build_data_roads("south", wl);
}

// THE DIRT RACE TRACK (2026-12-04; engine/race_track.h, levels/city/world/home.track; docs/ARCHITECTURE.md "The dirt race
// track"). Its loop and its access road are lines of this system of the width class kTrackK - a shelf at the file's
// heights, drawn as dirt -, put AFTER every road: line_count() stops before them (g_road_count), so nothing that is
// built along the roads (traffic, signs, rails, walls, rocks) is built along them. The access road leaves the road
// nearest its first point square, straight for 30 m (a kDirtMouth junction, as the quarry's), then runs through
// the file's points to the track. VIBE_NO_TRACK=1: none (race_track::home).
constexpr float kTrackS0 = 120000.0f, kTrackAccessS0 = 130000.0f;
void build_tracks() {
    g_road_count = int(g_lines.size()); g_track_loop = g_track_access = -1;
    const race_track::Track* T = race_track::home();
    if (!T || T->line.size() < 16) return;
    {
        Line L;
        L.k = kTrackK;
        for (size_t i = 0; i + 1 < T->line.size(); i += 2) L.p.push_back(T->line[i]);      // (every 2 m)
        L.p.push_back(T->line.back());                                                     // (closed: the last point is the first)
        finish_line(L, kTrackS0);
        g_track_loop = int(g_lines.size());
        g_lines.push_back(std::move(L));
    }
    if (T->access.size() < 2) return;
    // the road it leaves: the nearest point of any road (not a ramp) to the file's first access point
    const glm::vec2 q0(T->access[0].x, T->access[0].z), q1(T->access[1].x, T->access[1].z);
    int bl = -1; float bd = 1e30f, bs = 0.0f;
    for (int li = 0; li < g_road_count; ++li) {
        const Line& R = g_lines[size_t(li)];
        if (R.ramp || R.p.size() < 2) continue;
        const LineNear n = line_near(R, q0);
        if (n.d < bd) { bd = n.d; bl = li; bs = n.s; }
    }
    if (bl < 0 || bd > 60.0f) { log::warnf("[track] the access road's first point (%.0f, %.0f) is %.0f m from any road: no access road", double(q0.x), double(q0.y), double(bd)); return; }
    const LineAt la = line_at(g_lines[size_t(bl)], bs);
    glm::vec2 out(-la.t.y, la.t.x);
    if (glm::dot(out, q1 - la.p) < 0.0f) out = -out;
    const float kj = g_lines[size_t(bl)].k;
    const glm::vec2 a0 = la.p + out * (7.0f * kj / 1.0f), a1 = la.p + out * (7.0f * kj + 24.0f);
    const float y0 = la.h - cross_fall(7.0f);
    // the way: square out of the road, then the file's points; heights: the road's at the start, the file's after
    std::vector<glm::vec2> way{ a0, a1 };
    std::vector<float> wh{ y0, y0 };
    for (size_t i = 1; i < T->access.size(); ++i) { way.push_back(glm::vec2(T->access[i].x, T->access[i].z)); wh.push_back(T->access[i].y); }
    std::vector<float> wa(way.size(), 0.0f);
    for (size_t i = 1; i < way.size(); ++i) wa[i] = wa[i - 1] + glm::distance(way[i], way[i - 1]);
    if (way.size() > 2) wh[1] = glm::mix(wh[0], wh[2], (wa[1] - wa[0]) / std::max(wa[2] - wa[0], 1.0f));      // (the straight out of the mouth already climbs: no step behind it)
    // (2026-12-11, the junctions round: a curve through the points, leaving the square stretch on its own line - as a
    //  polyline the stretch met the first file point in a corner 26 m from the T, smoothed only from 30 m on: a kink with
    //  steps of 40 cm in the shelf at the corner, [junctions])
    std::vector<glm::vec2> pts = resample(curve_through(way, 2, out, 1.0f), 2.0f);      // (2 m points: at the inside of its bends the shelf on 4 m chords had 7 cm steps at every point)
    if (glm::distance(pts.back(), way.back()) > 0.5f) pts.push_back(way.back());
    {   // (bends: a running mean, the first 30 m kept straight and the end where the file has it)
        std::vector<glm::vec2> sm = pts;
        smooth(sm, 6, 3);
        for (size_t i = 0; i < pts.size(); ++i) pts[i] = glm::mix(pts[i], sm[i], sstep(30.0f, 45.0f, glm::distance(pts[i], a0)) * sstep(4.0f, 16.0f, glm::distance(pts[i], way.back())));
    }
    Line S;
    S.k = kTrackK;
    {
        // (height: along the curve's own metres, between the points that have one - each way point is where the curve
        //  passes nearest it, in order. By the nearest straight piece of the way, as until 2026-12-11, the height jumped
        //  where the curve cut a corner of the way: 7 cm steps in the shelf, [junctions])
        std::vector<float> run(pts.size(), 0.0f);
        for (size_t i = 1; i < pts.size(); ++i) run[i] = run[i - 1] + glm::distance(pts[i], pts[i - 1]);
        std::vector<size_t> at(way.size(), 0);
        for (size_t j = 0, from = 0; j < way.size(); ++j) {
            float bd = 1e30f;
            for (size_t i = from; i < pts.size(); ++i) { const float d = glm::distance(pts[i], way[j]); if (d < bd) { bd = d; at[j] = i; } }
            from = at[j];
        }
        at.back() = pts.size() - 1;
        for (size_t i = 0; i < pts.size(); ++i) {
            size_t j = 0;
            while (j + 2 < way.size() && i > at[j + 1]) ++j;
            const float span = run[at[j + 1]] - run[at[j]];
            const float t = span > 1e-3f ? std::clamp((run[i] - run[at[j]]) / span, 0.0f, 1.0f) : 0.0f;
            S.p.push_back(glm::vec3(pts[i].x, glm::mix(wh[j], wh[j + 1], t), pts[i].y));
        }
    }
    {   // (the heights eased: a running mean, the two ends kept)
        std::vector<float> hs(S.p.size());
        for (size_t i = 0; i < hs.size(); ++i) hs[i] = S.p[i].y;
        smooth(hs, 6, 2);
        for (size_t i = 0; i < hs.size(); ++i) if (i > 7 && i + 4 < hs.size()) S.p[i].y = hs[i];
    }
    finish_line(S, kTrackAccessS0);
    float steep = 0.0f;
    for (size_t i = 1; i < S.p.size(); ++i) steep = std::max(steep, std::abs(S.p[i].y - S.p[i - 1].y) / std::max(S.s[i] - S.s[i - 1], 0.5f));
    log::infof("[track] the access road (dirt): from line %d at (%.1f, %.1f, %.1f) to the track at (%.1f, %.1f, %.1f), %.0f m, steepest %.1f %%",
               bl, double(la.p.x), double(la.h), double(la.p.y), double(S.p.back().x), double(S.p.back().y), double(S.p.back().z), double(S.s.back() - kTrackAccessS0), double(steep * 100.0f));
    g_track_access = int(g_lines.size());
    g_lines.push_back(std::move(S));
    g_track_T = glm::vec3(la.p.x, la.h, la.p.y); g_track_out = out;
}

// THE RACE TRACK'S PIT LANE (2026-12-07, the owner: "make the road inside also dirt. and a bit closer to the track,
// with also an entrance and exit to the track from the pit"): race_track::pit_lane's line (home.track `pit`) - off the
// start straight, beside it past the pit's garages and back onto it - as a line of the road system
// (drawn as the track is, a car on it is on loose ground: on_dirt). After the track's lines: no traffic, signs or walls along it. Its heights are the track's beside it.
void build_pit_lane() {
    g_track_pit = -1;
    const race_track::Track* T = race_track::home();
    if (!T || T->pit_line.size() < 4 || g_track_loop < 0 || std::getenv("VIBE_NO_PIT_LANE")) return;      // VIBE_NO_PIT_LANE=1: the race track's pit lane is not laid as dirt (the pit stands as before 2026-12-07's ground)
    Line P;
    // (DRAWN AS THE TRACK IS: its width class kTrackK, its sign turned (Line::flip) so that the land between it and the
    //  track has one sign. The road field holds one road per 4 m texel, read bilinearly: with the dirt road's class 0.47
    //  12.7 m beside the track's 0.92, the texels between blended the two into a class the shader paves - a strip of
    //  asphalt with paint, and the two signs met in a "middle". With one class and one sign the track, the strip
    //  between and the lane are one dirt surface; the lane's DRIVING width is race_track::pit_half_width's.)
    P.k = kTrackK;
    P.flip = true;
    P.p = T->pit_line;
    // (its metres are THE TRACK'S beside it: the field's texels between the two lines are read bilinearly, the metres
    //  too - the ruts' hollows and the washboard go by them; metres of another range there were a jumble)
    P.s.resize(P.p.size());
    for (size_t i = 0; i < P.p.size(); ++i) {
        float s = T->pit_s[i];
        if (s > 0.5f * T->length) s -= T->length;           // (the entry lies before the loop's 0: just under it)
        P.s[i] = kTrackS0 + s;
        if (i && P.s[i] <= P.s[i - 1]) P.s[i] = P.s[i - 1] + 0.01f;
    }
    log::infof("[track] the pit lane (dirt): from (%.1f, %.1f) to (%.1f, %.1f), %.0f m, %.1f m beside the line",
               double(P.p.front().x), double(P.p.front().z), double(P.p.back().x), double(P.p.back().z), double(P.s.back() - P.s.front()), double(T->pit_off));
    g_track_pit = int(g_lines.size());
    g_lines.push_back(std::move(P));
}

// THE HILL TRACK (2026-12-04; the owner, on the steep wooded slope north of the river opposite the castle lane, about
// (975, 265): "I think the place where I am now is a good place to make the dirt road. Carve it in the existing terrain,
// like in real life"). A narrow dirt track (width class kCutK: a bed of 3.6 m) from a T on the CASTLE LANE - the
// nearest road, on the river's south bank - straight over the river on a bridge of its own, up the side valley past
// the owner's spot, by switchbacks up the valley's steep head, and along the upper valley to the SADDLE above the
// airfield (about 100 m up, its runway 35 m below): a viewpoint over the runway one way and down the valley to the
// river and the castle the other. Its ground is not a highway's shelf but a real cut and fill (engine/cut_track.h
// carve: a level crowned bed, a ditch and a 1 : 1.5 cut bank uphill, a 1 : 1.5 fill downhill).
// THE ROUTE IS FOUND: engine/cut_track.h Planner over the land north of the river (a grade the cost of which rises
// fast above 8.5 % and that is not taken above 16 %, the side slope's earthwork, one heading's turn a step: bends no
// tighter than ~10 m); the heights then held to 12 % (cut_track::grade_profile). VIBE_NO_HILL_TRACK=1: none.
constexpr float kHillS0 = 96000.0f;
constexpr glm::vec2 kHillSpot{ 975.0f, 265.0f };       // where the owner stood
constexpr glm::vec2 kHillEnd{ 1068.0f, -168.0f };      // the saddle: the viewpoint over the airfield
constexpr float kHillMouth = 3.4f;                     // its first point this far from the lane's centre line (beside the lane's asphalt)
void build_hill_track(float wl) {
    g_hill_track = -1;
    if (std::getenv("VIBE_NO_HILL_TRACK") || g_lines.size() < 2) return;      // (VIBE_NO_HILL_TRACK=1: no hill track - its ground, bridge, pull-out and cars - as before 2026-12-04)
    const int lane_li = g_jn.on ? g_jn.line : 1;
    if (lane_li < 0 || size_t(lane_li) >= g_lines.size() || std::abs(g_lines[size_t(lane_li)].k - kLaneWidth) > 1e-3f) return;
    const Line& lane = g_lines[size_t(lane_li)];
    auto Hn = [&](glm::vec2 p) { return world_ground_height_natural(p.x, p.y, wl, 9); };
    // THE T: the lane's point from which a straight crossing northward is shortest over the water, in reach of the
    // side valley that leads up to the owner's spot (x 900 .. 1060); and where the crossing lands on dry ground.
    size_t bi = 0; float bscore = 1e30f, bland = 0.0f;
    glm::vec2 bout(0.0f);
    for (size_t i = 0; i < lane.p.size(); i += 2) {
        const glm::vec2 p(lane.p[i].x, lane.p[i].z);
        if (p.x < 900.0f || p.x > 1060.0f) continue;
        const LineAt la = line_at(lane, lane.s[i]);
        glm::vec2 out(-la.t.y, la.t.x);
        if (glm::dot(out, kHillSpot - la.p) < 0.0f) out = -out;
        if (glm::dot(out, glm::normalize(kHillSpot - la.p)) < 0.75f) continue;         // (toward the spot, not along the bank)
        float wet = 0.0f, land = -1.0f;
        for (float u = kHillMouth; u < 160.0f; u += 2.0f) {
            const float h = Hn(la.p + out * u);
            if (h < wl + 1.2f) { wet = u; land = -1.0f; }
            else if (wet > 0.0f && land < 0.0f && u > wet + 6.0f) land = u;
        }
        if (wet <= 0.0f || land < 0.0f) continue;
        const float score = (wet + 0.25f * std::abs(p.x - 960.0f));
        if (score < bscore) { bscore = score; bi = i; bland = land; bout = out; }
    }
    if (bscore > 1e29f) { log::warnf("[hilltrack] no crossing of the river found for the hill track"); return; }
    const LineAt la = line_at(lane, lane.s[bi]);
    const glm::vec2 a0 = la.p + bout * kHillMouth;
    const glm::vec2 a1 = la.p + bout * (bland + 6.0f);          // (on the far bank: from here the track is planned)
    // THE PLAN north of the river.
    const glm::vec2 lo(std::min({ a1.x, kHillSpot.x, kHillEnd.x }) - 110.0f, kHillEnd.y - 50.0f), hi(std::max({ a1.x, kHillSpot.x, kHillEnd.x }) + 110.0f, a1.y + 4.0f);
    cut_track::PlanParams PP;
    // (the land's height a cell, the mean of five points 3 m apart: the planner follows the land, not its stones)
    auto Hs = [&](float x, float z) { return 0.2f * (Hn({ x, z }) + Hn({ x + 3.0f, z }) + Hn({ x - 3.0f, z }) + Hn({ x, z + 3.0f }) + Hn({ x, z - 3.0f })); };
    // (not in the water, not on the lane or the river's bank under it, not down the airfield terrace's scarp)
    auto extra = [&](float x, float z) {
        const glm::vec2 q(x, z);
        if (Hn(q) < wl + 1.0f) return 1e9f;
        if (z < kHillEnd.y - 30.0f) return 1e9f;
        if (line_near(lane, q).d < 20.0f) return 1e9f;
        return 0.0f;
    };
    const cut_track::Planner PL(lo, hi, PP, Hs, extra);
    std::vector<glm::vec2> legA, legB;
    int hA = 0, hB = 0;
    float cA = 0.0f, cB = 0.0f;
    if (!PL.leg(a1, cut_track::Planner::heading(bout), kHillSpot, legA, hA, &cA) || !PL.leg(legA.back(), hA, kHillEnd, legB, hB, &cB)) {
        log::warnf("[hilltrack] the hill track: no way found from (%.0f, %.0f) by (%.0f, %.0f) to (%.0f, %.0f)", double(a1.x), double(a1.y), double(kHillSpot.x), double(kHillSpot.y), double(kHillEnd.x), double(kHillEnd.y));
        return;
    }
    std::vector<glm::vec2> way{ a0 };
    for (const glm::vec2& p : legA) way.push_back(p);
    for (size_t i = 1; i < legB.size(); ++i) way.push_back(legB[i]);
    way[1] = a1;                                                  // (the grid's cell of a1 is a1 within half a cell: the crossing stays straight)
    std::vector<glm::vec2> pts = resample(way, 2.0f);
    if (pts.size() < 20) return;
    {   // (the grid's steps rounded: a running mean, the straight crossing kept)
        const float straight = glm::distance(a0, a1);
        std::vector<glm::vec2> sm = pts;
        smooth(sm, 3, 4);
        float s = 0.0f;
        for (size_t i = 0; i < pts.size(); ++i) {
            if (i) s += glm::distance(pts[i], pts[i - 1]);
            const float keep_end = sstep(2.0f, 10.0f, glm::distance(pts[i], pts.back()));
            pts[i] = glm::mix(pts[i], sm[i], sstep(straight, straight + 14.0f, s) * keep_end);
        }
        pts = resample(pts, 3.0f);
    }
    const size_t m = pts.size();
    std::vector<float> hn(m);
    // (at the lane's crown - [roads 2026-12-05] not its shelf's outer edge, 23 cm lower: within 14 m of the bridge the
    //  ground is read from the field's 4 m texels as the shader reads it, and the texels of the lane - its crown, its
    //  asphalt - lifted the track's first metres 0.1 - 0.2 m over its own line and over the bridge's deck that starts
    //  there: the deck lay buried in the mouth. The track's line starts where the texels put the land - measured
    //  ([probe] line 12 at 0 m): from the shelf's edge the deck's first metre was 0.19 m under the land, from the
    //  asphalt's edge 0.11, 3 cm under the crown 0.07.)
    const float y0 = la.h;
    const float straight = glm::distance(a0, a1);
    const float y1 = Hn(a1);
    float s = 0.0f;
    for (size_t i = 0; i < m; ++i) {
        if (i) s += glm::distance(pts[i], pts[i - 1]);
        // (over the crossing: level from the lane to the far bank - a bridge is made where it stands over the water)
        hn[i] = s <= straight ? glm::mix(y0, std::max(y1, y0), sstep(0.0f, 1.0f, s / std::max(straight, 1.0f))) : Hn(pts[i]);
    }
    const std::vector<float> hs = cut_track::grade_profile(pts, hn, 0.12f, y0);
    Line S;
    S.k = kCutK;
    for (size_t i = 0; i < m; ++i) S.p.push_back(glm::vec3(pts[i].x, hs[i], pts[i].y));
    finish_line(S, kHillS0);
    float cut = 0.0f, fill = 0.0f;
    for (size_t i = 0; i < m; ++i) { const float d = Hn(pts[i]) - hs[i]; cut = std::max(cut, d); fill = std::max(fill, -d); }
    log::infof("[hilltrack] the hill track: from the castle lane at (%.1f, %.1f, %.1f) over the river (%.0f m of water) by the owner's spot (%.0f, %.0f) to the saddle (%.1f, %.1f, %.1f): "
               "%.0f m, steepest %.1f %%, tightest bend %.0f m, deepest cut %.1f m, highest fill %.1f m (plan costs %.0f + %.0f)",
               double(la.p.x), double(la.h), double(la.p.y), double(bland), double(kHillSpot.x), double(kHillSpot.y), double(S.p.back().x), double(S.p.back().y), double(S.p.back().z),
               double(S.s.back() - kHillS0), double(cut_track::steepest(pts, hs) * 100.0f), double(cut_track::tightest_radius(pts, 3)), double(cut), double(fill), double(cA), double(cB));
    {   // (its points every 60 m: where to look at it)
        std::string at;
        char b[64];
        for (size_t i = 0; i < m; i += 20) { std::snprintf(b, sizeof(b), " (%.0f, %.1f, %.0f)", double(S.p[i].x), double(S.p[i].y), double(S.p[i].z)); at += b; }
        log::infof("[hilltrack] every 60 m:%s", at.c_str());
    }
    g_hill_track = int(g_lines.size());
    g_lines.push_back(std::move(S));
    g_hill_T = glm::vec3(la.p.x, la.h, la.p.y); g_hill_out = bout; g_hill_km = lane.k;
}

// (ji: the course's point J; w: the unit vector to the south of it; `handed`: unused, kept for the caller)
void build_interchange(size_t ji, glm::vec2 w, float wl) {
    if (std::getenv("VIBE_NO_INTERCHANGE") || g_lines.size() < 3) return;
    const Line H = g_lines[0];                           // (copies: g_lines grows below)
    const Line B = g_lines[size_t(g_south_info.w)];
    if (ji + 1 >= H.p.size() || B.p.size() < 100) return;
    const float sJ = H.s[ji];
    constexpr float kR3Lane = 400.0f;                    // R3 leaves the course this far before J (R4 joins it 350 past it, the other two: 330)
    if (sJ - (kR3Lane + 10.0f) < H.s.front() || sJ + 360.0f > H.s.back()) return;
    const glm::vec2 j0(H.p[ji].x, H.p[ji].z);
    glm::vec2 t = glm::normalize(glm::vec2(H.p[ji + 1].x - H.p[ji - 1].x, H.p[ji + 1].z - H.p[ji - 1].z));      // the way the course's metres run (west here)
    const float S0 = B.s.front();
    const glm::vec2 tB = line_at(B, S0 + 6.0f).t;        // the highway's own way (south)
    // points beside a line: from s0 to s1 (either way), o0 .. o1 metres to the side `side` points to
    auto beside = [](const Line& L, float s0, float s1, float o0, float o1, glm::vec2 side, std::vector<glm::vec2>& out) {
        const int n = std::max(1, int(std::abs(s1 - s0) / 4.0f));
        for (int i = (out.empty() ? 0 : 1); i <= n; ++i) {
            const float f = float(i) / float(n);
            const LineAt a = line_at(L, glm::mix(s0, s1, f));
            glm::vec2 nrm(-a.t.y, a.t.x);
            if (glm::dot(nrm, side) < 0.0f) nrm = -nrm;
            out.push_back(a.p + nrm * glm::mix(o0, o1, f));
        }
    };
    // a bend: from the last point, the way it was going, to b arriving the way tb points (a cubic)
    auto bend = [](glm::vec2 b, glm::vec2 tb, std::vector<glm::vec2>& out) {
        const glm::vec2 a = out.back(), ta = glm::normalize(out.back() - out[out.size() - 2]);
        const float len = glm::distance(a, b);
        const glm::vec2 m0 = ta * len, m1 = glm::normalize(tb) * len;
        const int n = std::max(4, int(len / 4.0f));
        for (int i = 1; i <= n; ++i) {
            const float x = float(i) / float(n), x2 = x * x, x3 = x2 * x;
            out.push_back((2.0f * x3 - 3.0f * x2 + 1.0f) * a + (x3 - 2.0f * x2 + x) * m0 + (-2.0f * x3 + 3.0f * x2) * b + (x3 - x2) * m1);
        }
    };
    auto side_pt = [](const Line& L, float s, float off, glm::vec2 side) {
        const LineAt a = line_at(L, s);
        glm::vec2 nrm(-a.t.y, a.t.x);
        if (glm::dot(nrm, side) < 0.0f) nrm = -nrm;
        return a.p + nrm * off;
    };
    // A SLIP LANE lies on the road's own shelf, which is level to 8 m from the centre line (kVerge): 4.4 m of
    // asphalt from 3.6 m to 8 m - over the road's edge line, which so ends where the lane begins.
    constexpr float kRampK = 0.42f;                      // a ramp's width: 4.6 m of asphalt (and over 0.39: terrain_rm_noise_road.glsl rm_hw_dh knows a ramp's shelf by it)
    constexpr float kEdge = 5.8f;                        // its centre line beside a highway
    constexpr float kIn = 5.8f;
    constexpr float kOut = 10.5f;                        // ... where it is clear of the highway (a flyover's parapet beside it)
    // (where the two ramps that make the highway's two lanes end on it: their outer edge lines on the highway's
    //  own - 5.1 m out - and a nose of gravel 1.9 m wide between them, which the highway's centre line takes over)
    constexpr float kLaneC = 3.15f;
    constexpr float kUp = 6.8f;                          // a flyover's surface over the road it crosses
    std::vector<glm::vec2> way[4];
    size_t mark[4] = {};                                 // (R3: the point where it crosses the highway)
    // R1: course eastbound -> south
    beside(H, sJ + 330.0f, sJ + 270.0f, kIn, kEdge, w, way[0]);
    beside(H, sJ + 270.0f, sJ + 150.0f, kEdge, kEdge, w, way[0]);
    bend(side_pt(B, S0 + 0.5f, kLaneC, t), tB, way[0]);
    beside(B, S0 + 0.5f, S0 + 14.0f, kLaneC, kLaneC, t, way[0]);      // (14 m onto the highway: a lip, not a gap)
    // R2: south (northbound) -> course eastbound
    beside(B, S0 + 140.0f, S0 + 80.0f, kIn, kEdge, -t, way[1]);
    beside(B, S0 + 80.0f, S0 + 20.0f, kEdge, kEdge, -t, way[1]);
    bend(side_pt(H, sJ - 150.0f, kEdge, w), -line_at(H, sJ - 150.0f).t, way[1]);
    beside(H, sJ - 150.0f, sJ - 270.0f, kEdge, kEdge, w, way[1]);
    beside(H, sJ - 270.0f, sJ - 330.0f, kEdge, kIn, w, way[1]);
    // R4: south (northbound) -> course westbound, over the course
    beside(B, S0 + 14.0f, S0 + 0.5f, kLaneC, kLaneC, -t, way[2]);
    { const glm::vec2 a = way[2].back(); for (float d = 4.0f; d <= 56.0f; d += 4.0f) way[2].push_back(a - w * d); }
    // (clear of the course's asphalt while it comes down, and only then over onto its edge: 2026-12-29)
    constexpr float kClear = 8.4f;
    bend(side_pt(H, sJ + 235.0f, kClear, -w), line_at(H, sJ + 235.0f).t, way[2]);
    for (float s = sJ + 239.0f; s <= sJ + 290.0f; s += 4.0f) way[2].push_back(side_pt(H, s, glm::mix(kClear, kEdge, sstep(sJ + 235.0f, sJ + 287.0f, s)), -w));
    beside(H, sJ + 287.0f, sJ + 350.0f, kEdge, kIn, -w, way[2]);
    // R3: course westbound -> south, over the course, R2 and the highway
    // (2026-12-12, agent "exits": its lane on the course's shoulder began 24 m before it turns out to climb - 56 m of lane,
    //  taper included, to leave an 80 km/h road by. It begins 70 m earlier: 126 m. vibe_roadbake --junctions: >= 100.)
    beside(H, sJ - kR3Lane, sJ - 306.0f, kIn, kEdge, -w, way[3]);
    beside(H, sJ - 306.0f, sJ - 240.0f, kEdge, kOut, -w, way[3]);
    bend(line_at(H, sJ - 110.0f).p, t * 0.55f + w * 0.83f, way[3]);
    bend(j0 - t * 38.0f + w * 105.0f, t * 0.35f + w * 0.94f, way[3]);
    bend(line_at(B, S0 + 45.0f).p + t * 2.0f, t * 0.30f + w * 0.95f, way[3]);
    mark[3] = way[3].size() - 1;
    // (Over the highway it swings out beside it, comes down THERE - its height is the highway's again 180 m after the
    //  crossing, `up` below - and only then moves over onto the edge. Until 2026-12-26 it was one bend from the crossing
    //  to the edge that arrived the way the highway runs at its START, 41 degrees off: the last metres swung round on a
    //  radius of 6 m. The same bend with the right end would come down across the highway's lanes.)
    //  (15 m out while it is up: one deck, then the ground behind ONE retaining wall. At 10.5 and 12 m the deck came down,
    //   went up and came down again over the cutting's edge, and its foot stood by the highway's edge line.)
    constexpr float kFar = 15.0f;
    bend(side_pt(B, S0 + 125.0f, kFar, t), line_at(B, S0 + 125.0f).t, way[3]);
    for (float s = S0 + 129.0f; s <= S0 + 285.0f; s += 4.0f) way[3].push_back(side_pt(B, s, glm::mix(kFar, kEdge, sstep(S0 + 160.0f, S0 + 262.0f, s)), t));
    beside(B, S0 + 285.0f, S0 + 345.0f, kEdge, kIn, t, way[3]);

    for (int r = 0; r < 4; ++r) {
        std::vector<glm::vec2>& P = way[r];
        const size_t n = P.size();
        if (n < 12) continue;
        std::vector<float> u(n, 0.0f);
        for (size_t i = 1; i < n; ++i) u[i] = u[i - 1] + glm::distance(P[i], P[i - 1]);
        // where it is up: R4 round its crossing of the course; R3 from its crossing of the course to past the highway
        float u0 = 1e9f, u1 = -1e9f;
        if (r >= 2) {
            float best = 1e9f; size_t ic = 0;
            const size_t lim = r == 3 ? mark[3] : n;
            for (size_t i = 0; i < lim; ++i) { const float d = line_near(H, P[i]).d; if (d < best && u[i] > 60.0f && u[i] < u[n - 1] - 100.0f) { best = d; ic = i; } }
            u0 = u[ic] - (r == 2 ? 22.0f : 30.0f);
            u1 = r == 3 ? u[mark[3]] + 28.0f : u[ic] + 22.0f;
        }
        // THE POINTS' ORDER (not the traffic's way): where a ramp runs beside a road its points must run AGAINST
        // that road's. The field holds a signed distance per texel, of whichever road is nearest; between a
        // texel of the road and one of the ramp the shader reads a blend, and with both running the same way the
        // two distances have opposite signs - the blend passes through zero and a centre line's dashes are drawn
        // along the seam (seen: chevrons of paint where a ramp left the course). Run against each other they
        // have the same sign. The two flyovers were laid out the wrong way round for this: turned here.
        if (r >= 2) {
            std::reverse(P.begin(), P.end());
            const float U = u[n - 1], a0 = U - u1, a1 = U - u0;
            u0 = a0; u1 = a1;
            for (size_t i = 1; i < n; ++i) u[i] = u[i - 1] + glm::distance(P[i], P[i - 1]);
        }
        // [roads 2026-12-05] Where a ramp lies on the south highway's asphalt (its lip, the 14 m where it becomes or leaves a
        // lane of it) it climbs nothing: R4's climb to the course began 120 m before its crossing less 30, and that is
        // ON the lip - 0.27 m over the highway where the two lanes meet, a hump under R1's wheels beside it and a step of
        // 0.16 m where the ramp's shelf gave way to the highway's ([probe] line 2 at its start; "the R1 jolt").
        // (R4's only: R3 flies OVER the highway's first metres - with this its deck sagged where it crossed them, a step of
        //  0.29 m in its points: [probe] line 6 at 325 m, the car thrown at 20 m/s)
        auto on_B = [&](const LineNear& b) { return r != 2 ? 0.0f : (1.0f - sstep(kLaneC + 1.0f, 12.0f, b.d)) * (1.0f - sstep(S0 + 20.0f, S0 + 40.0f, b.s)); };      // (by the highway's first metres only: R3 comes down into it 285 m on)
        // ON A ROAD'S SHOULDER A RAMP LIES IN THAT ROAD'S SLOPE (Line::lean), AND IT CLIMBS WHEN IT IS CLEAR OF IT (2026-12-29). A level
        // lane 4 cm over the road's crown, 5.8 m out, stood 5 to 9 cm over the road's asphalt along its whole inner edge - a dark
        // lip beside the edge line -, hung as far over the ground on its outer side, and where the ground beside it went over to
        // the ramp's shelf there was a ledge of 0.3 m; R4 climbed 0.3 m while it still lay on the coast road.
        // (Beside a road, not end to end with it: the highway's first metres lie between R1 and R4. R2 lies beside them, and beside R4 before them.)
        const float half = kPaved * kRampK;
        auto beside_of = [&](size_t i, float& side) {
            const LineNear a = line_near(H, P[i]), b = line_near(B, P[i]);
            const bool on_b = (r == 1 || b.s > S0 + 40.0f) && b.d < a.d;
            const LineAt R = on_b ? line_at(B, b.s) : line_at(H, a.s);
            const glm::vec2 way = P[std::min(i + 1, n - 1)] - P[i > 0 ? i - 1 : 0];
            side = glm::dot(R.p - P[i], glm::vec2(-way.y, way.x)) >= 0.0f ? 1.0f : -1.0f;
            return on_b ? b.d : a.d;
        };
        float run0 = 150.0f, run1 = 150.0f;                 // (metres it climbs and comes down in: less where it lies on a road until nearer)
        if (r >= 2) for (int e = 0; e < 2; ++e)
            for (size_t j = 0; j < n; ++j) {
                const size_t i = e ? j : n - 1 - j;
                const float run = e ? u[i] - u1 : u0 - u[i];
                if (float side = 0.0f; run < 60.0f || beside_of(i, side) > kPaved + half + 0.2f) continue;
                (e ? run1 : run0) = std::min(150.0f, run);
                break;
            }
        // (one grade, with a fifth of the run bent at either end: a smooth step is steepest in its middle, half as much again as its mean)
        auto grade = [](float a, float b, float x) {
            const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f), m = std::min(t, 1.0f - t), h = m < 0.2f ? 3.125f * m * m : 1.25f * (m - 0.1f);
            return t < 0.5f ? h : 1.0f - h;
        };
        auto climb = [&](size_t i, const LineNear& b) { return r < 2 ? 0.0f : grade(u0 - run0, u0, u[i]) * (1.0f - grade(u1, u1 + run1, u[i])) * (1.0f - on_B(b)); };
        Line L;
        L.k = kRampK;
        L.ramp = true;
        for (size_t i = 0; i < n; ++i) {
            const LineNear a = line_near(H, P[i]), b = line_near(B, P[i]);
            float wa = 1.0f / ((a.d + 12.0f) * (a.d + 12.0f)), wb = 1.0f / ((b.d + 12.0f) * (b.d + 12.0f));
            wa *= wa; wb *= wb;                          // (beside one road the other counts for nothing: a slip lane is to the centimetre)
            const float dmin = std::min(a.d, b.d);
            float side = 1.0f;
            const float d_road = beside_of(i, side), up = climb(i, b), low = 1.0f - sstep(0.02f, 0.15f, up);
            const bool before_B = r == 1 && b.s < S0 + 1.0f && b.d < a.d;      // (R2 past the highway's first point: beside R4)
            float y = (a.h * wa + b.h * wb) / (wa + wb) - 0.02f * std::min(d_road, 10.0f) * (1.0f - sstep(before_B ? 6.0f : 10.0f, before_B ? 16.0f : 25.0f, d_road)) * low;
            // ([roads 2026-12-05] ON THE LIP - R1's and R4's 14 m that are a lane of the highway - the ground is the ramp's
            //  where it is the nearest road, from 2.2 m to the asphalt's edge: there its crown falls 4.8 % either way (its
            //  width class) over a highway that falls 2 % outwards, and behind the highway's first point (the nose between
            //  R1 and R4) its inner edge meets the highway's crown. 4 cm over the crown it stood 0.09 m over the highway's
            //  surface at its middle ([probe] line 2 at its start); 3 cm under it, its inner edge was a step of 0.13 m.
            //  At the crown's own height: 6 cm at most either way.)
            const float lip = (1.0f - sstep(kLaneC + 0.5f, kLaneC + 2.5f, b.d)) * (1.0f - sstep(S0 + 14.0f, S0 + 24.0f, b.s));
            y = glm::mix(y, b.h, lip);
            y += kUp * up;
            L.p.push_back(glm::vec3(P[i].x, y, P[i].y));
            // (R2 goes on so for 20 m beside R4, which climbs: falling away from it, its edge lay under the land between the two)
            // (all of it as far as the wedge between the two is paved, ramp_gore.h kGoreW: let go from the first metre, the ramp's inner edge went under the
            //  road's verge, and grass lay over the chevrons and the edge line where R1 leaves and R2 joins the coast road)
            const float beside = before_B ? 1.0f - sstep(20.0f, 32.0f, b.d) : 1.0f - sstep(ramp_gore::kGoreW, ramp_gore::kGoreW + 7.0f, d_road - half - kPaved);
            L.lean.push_back({ side, beside * low * (1.0f - lip), d_road });
        }
        finish_line(L, kSouthS0 + 30000.0f + 3000.0f * float(r));
        // What each stretch is (Span::kind): a flyover over what it crosses, beside a road while it is climbing, and
        // wherever else its surface is well up and the land lies under it (where the land is HIGHER than the surface
        // - a hillside - it is a road in the ground and cuts its shelf: a deck there had the hill standing through
        // it); a slip lane on a road's shoulder; a cover where it parts from the road; else a road in the ground.
        {
            std::vector<uint8_t> f(n, 0);
            for (size_t i = 0; i < n; ++i) {
                const LineNear a = line_near(H, P[i]), b = line_near(B, P[i]);
                const float up = kUp * climb(i, b);
                const float dmin = std::min(a.d, b.s < S0 + 1.0f ? 1e9f : b.d);          // (beside a road: not end to end with it)
                // (the land under it: a road's shelf within 9 m of that road, else the land as it lay. Beside the south
                //  highway the rule was "a deck wherever it is up and a road is within 20 m": the deck ran into the
                //  hillside the highway is cut through)
                const float land = std::min(a.d, b.d) < 9.0f ? (a.d < b.d ? a.h : b.h) : world_ground_height_natural(P[i].x, P[i].y, wl, 9);
                if (up > 0.5f && ((u[i] > u0 - 8.0f && u[i] < u1 + 8.0f) || land < L.p[i].y - 0.35f)) f[i] = 1;
                else f[i] = 3;                           // (on the ground: a sheet, all of it - Line::ramp)
            }
            for (size_t i = 0; i < n;) {                 // (a short stretch of ground between two decks: deck too)
                if (f[i]) { ++i; continue; }
                size_t j = i; while (j < n && !f[j]) ++j;
                if (i > 0 && j < n && u[j] - u[i] < 24.0f) for (size_t k = i; k < j; ++k) f[k] = f[i - 1];
                i = j;
            }
            // (a deck too short to be one is a sheet: dropped, it left a hole in the ramp)
            for (size_t i = 0; i < n;) {
                size_t j = i; while (j < n && f[j] == f[i]) ++j;
                if (f[i] == 1 && u[j - 1] - u[i] <= 30.0f) for (size_t k = i; k < j; ++k) f[k] = 3;
                i = j;
            }
            for (size_t i = 0; i < n;) {
                if (!f[i]) { ++i; continue; }
                size_t j = i; while (j < n && f[j] == f[i]) ++j;
                if (j - i >= 2) g_fly_spans.push_back({ uint32_t(g_lines.size()), L.s[i], L.s[j - 1], f[i] != 3, int(f[i]) });
                i = j;
            }
        }
        g_ix_len[r] = L.s.back() - L.s.front();
        g_ix_line[r] = int(g_lines.size());
        g_lines.push_back(std::move(L));
    }
}

float along_noise(float s) {
    const float i = std::floor(s), f = s - i;
    auto h = [](float x) { const float v = std::sin(x * 127.1f + 311.7f) * 43758.5453f; return v - std::floor(v); };
    const float u = f * f * (3.0f - 2.0f * f);
    return glm::mix(h(i), h(i + 1.0f), u);
}

// The asphalt circuit and its pit lane use the road field for pavement, grip
// and the cut into the hillside. Only the public approach carries through traffic.
void build_northbank() {
    const auto file=res::read(kCircuitFile);
    if (!file.ok) return;
    race_track::Track t;
    std::string err;
    if (!race_track::parse(file.text(),t,&err)) {
        log::warnf("[northbank] %s",err.c_str());
        return;
    }
    auto lay=[](const char* id,Line& line,float s) {
        finish_line(line,s);
        name_road(id,int(g_lines.size()));
        g_lines.push_back(std::move(line));
    };
    Line circuit;
    circuit.k=t.width;
    for (size_t i=0;i+1<t.line.size();i+=2) circuit.p.push_back(t.line[i]);
    circuit.p.push_back(t.line.back());
    lay("northbank/loop",circuit,northbank::start);
    if (!t.pit_line.empty()) {
        Line pit;
        pit.flip=true;
        pit.k=t.width;
        pit.p=std::move(t.pit_line);
        lay("northbank/pit",pit,northbank::start+t.pit_from-t.pit_in);
    }
}

}  // namespace

void plan_city_roads(float water_level) {
    // ---- the course ----
    // One closed road round home: along the coast past the launch pad, round the castle's
    // country on the far side, through the mountains and back - some 12 km. Its line is FOUND,
    // not drawn: of all the ways round, the cheapest by a cost that a road engineer would
    // recognise (below), by dynamic programming over a polar grid about home - 720 bearings, a
    // radius every 40 m between the edge of the home tile (whose ground is a bake: the road
    // keeps out) and 2.7 km. The same search gives the same road every run.
    //   a place costs:  water (a river is crossed where it must be; the sea is not), ground
    //                   that falls away sideways, great height; and it earns for running by
    //                   the shore
    //   a step costs:   its length, the height it gains or loses, the swerve
    const glm::vec2 pad(kLaunchRoadX, kLaunchSiteZ);       // (terrain.h: where the pad stood when the road was planned - the road stays)
    const glm::vec2 gate(kLaunchRoadX + 96.0f, kLaunchSiteZ - 13.0f);      // it passes the pad's seaward edge
    constexpr int   kA = 720;
    constexpr float kR0 = 1220.0f, kR1 = 2700.0f, kDr = 40.0f;
    constexpr int   kNr = int((kR1 - 1150.0f) / kDr) + 1;
    constexpr float kTau = 6.2831853f;
    auto dir_of = [&](int a) { const float th = kTau * float(a) / float(kA); return glm::vec2(std::cos(th), std::sin(th)); };
    auto rmin_of = [&](int a) { const glm::vec2 d = dir_of(a); return kR0 / std::max(std::abs(d.x), std::abs(d.y)); };     // (a square: the home tile)
    auto pos_of = [&](int a, int j) { return dir_of(a) * (rmin_of(a) + kDr * float(j)); };
    auto Hn = [&](glm::vec2 p) { return world_ground_height_natural(p.x, p.y, water_level, 6); };
    const float kInf = 1e9f;
    std::vector<float> node(size_t(kA) * kNr, kInf), hgt(size_t(kA) * kNr, 0.0f);
    for (int a = 0; a < kA; ++a)
        for (int j = 0; j < kNr; ++j) {
            const glm::vec2 p = pos_of(a, j);
            if (glm::length(p) > kR1) continue;
            const float h = Hn(p);
            hgt[size_t(a) * kNr + j] = h;
            float c = 0.0f;
            if (h < water_level + 1.5f) c += 600.0f;                                   // water
            const glm::vec2 d = dir_of(a);
            c += 60.0f * std::abs(Hn(p + d * 30.0f) - Hn(p - d * 30.0f)) / 60.0f;      // side slope (the road runs round)
            c += 2.0f * std::max(h - water_level - 85.0f, 0.0f);                       // not over the tops
            const float v = world_continent_home(p.x, p.y);
            if (v > 0.003f && v < 0.05f) c -= 14.0f * (1.0f - (v - 0.003f) / 0.047f);  // the shore
            if (glm::distance(p, pad) < 90.0f) c = kInf;                               // (not across the apron)
            node[size_t(a) * kNr + j] = c;
        }
    // The bearing of the gate, and the ring radius nearest it: the search starts and ends there.
    int a0 = int(std::round(std::atan2(gate.y, gate.x) / kTau * float(kA)));
    a0 = (a0 % kA + kA) % kA;
    const int j0 = std::clamp(int(std::round((glm::length(gate) - rmin_of(a0)) / kDr)), 0, kNr - 1);
    std::vector<float> cost(size_t(kA + 1) * kNr, kInf);
    std::vector<int8_t> from(size_t(kA + 1) * kNr, 0);
    cost[size_t(j0)] = 0.0f;
    for (int s = 1; s <= kA; ++s) {
        const int a = (a0 + s) % kA, ap = (a0 + s - 1) % kA;
        for (int j = 0; j < kNr; ++j) {
            if (s == kA && j != j0) continue;                                          // (back at the gate)
            const float nc = node[size_t(a) * kNr + j];
            if (nc >= kInf) continue;
            const glm::vec2 p = pos_of(a, j);
            for (int dj = -1; dj <= 1; ++dj) {
                const int k = j + dj;
                if (k < 0 || k >= kNr) continue;
                const float pc = cost[size_t(s - 1) * kNr + k];
                if (pc >= kInf) continue;
                const float len = glm::distance(p, pos_of(ap, k));
                const float c = pc + nc + len * 0.5f + 3.0f * std::abs(hgt[size_t(a) * kNr + j] - hgt[size_t(ap) * kNr + k]) + (dj ? 6.0f : 0.0f);
                if (c < cost[size_t(s) * kNr + j]) { cost[size_t(s) * kNr + j] = c; from[size_t(s) * kNr + j] = int8_t(dj); }
            }
        }
    }
    std::vector<glm::vec2> raw;
    if (cost[size_t(kA) * kNr + j0] < kInf) {
        int j = j0;
        for (int s = kA; s >= 1; --s) {
            raw.push_back(pos_of((a0 + s) % kA, j));
            j += from[size_t(s) * kNr + j];
        }
        std::reverse(raw.begin(), raw.end());
    }
    if (raw.size() > 100) {
        // A road's curves, not a grid's: the line is smoothed (bends shorter than a few hundred
        // metres go), set out in 20 m steps, and relaxed wherever it turns tighter than
        // kMinRadius.
        // (and it keeps clear of the launch pad's apron: smoothing pulled it across)
        auto clear_pad = [&](std::vector<glm::vec2>& v) {
            for (int it = 0; it < 6; ++it) {
                for (glm::vec2& p : v) {
                    const glm::vec2 d = p - pad;
                    const float l = glm::length(d);
                    if (l < 96.0f && l > 1e-3f) p = pad + d * (96.0f / l);
                }
                smooth_loop(v, 2, 1);
            }
        };
        smooth_loop(raw, 10, 4);
        clear_pad(raw);
        std::vector<glm::vec2> pts = resample_loop(raw, 20.0f);
        smooth_loop(pts, 3, 2);
        clear_pad(pts);
        const float kMinRadius = 120.0f;
        const size_t n = pts.size();
        auto at = [&](size_t i) -> glm::vec2& { return pts[i % n]; };
        auto radius_at = [&](size_t i) {
            const glm::vec2 a = at(i + n - 1), b = at(i), c = at(i + 1);
            const float area2 = std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
            return area2 < 1e-6f ? 1e9f : glm::distance(a, b) * glm::distance(b, c) * glm::distance(c, a) / (2.0f * area2);
        };
        for (int it = 0; it < 600; ++it) {
            bool tight = false;
            std::vector<glm::vec2> nx = pts;
            for (size_t i = 0; i < n; ++i) {
                if (radius_at(i) >= kMinRadius) continue;
                tight = true;
                for (size_t k = i + n - 6; k <= i + n + 6; ++k)
                    nx[k % n] = glm::mix(pts[k % n], 0.5f * (pts[(k + n - 1) % n] + pts[(k + 1) % n]), 0.5f);
            }
            if (!tight) break;
            pts.swap(nx);
        }
        pts = resample_loop(pts, 20.0f);
        const size_t m = pts.size();
        // The surface follows the land: the natural ground under the line, with only the bumps
        // shorter than a car smoothed off, never lower than 3 m over the water (a river or a
        // cove is crossed on fill) - and no steeper than a road can be (kGrade). Where the land
        // is steeper than that along the line, the road climbs at its limit: the top of the
        // rise is cut into and the foot filled, by equal measure.
        const float kGrade = 0.10f;                               // 10 %
        std::vector<float> hs(m);
        for (size_t i = 0; i < m; ++i)
            hs[i] = std::max(world_ground_height_natural(pts[i].x, pts[i].y, water_level, 9), water_level + 3.0f);
        smooth_loop(hs, 2, 2);
        {
            const float g = kGrade * 20.0f;                       // (points are 20 m apart)
            std::vector<float> up = hs, dn = hs;
            // `up`: the lowest profile at or above the land that keeps the grade; `dn`: the
            // highest one at or below it. Their mean keeps the grade too. (Twice round: a loop.)
            for (size_t q = 1; q < 2 * m + 1; ++q) { const size_t i = q % m, p = (q - 1) % m; up[i] = std::max(up[i], up[p] - g); dn[i] = std::min(dn[i], dn[p] + g); }
            for (size_t q = 2 * m; q-- > 0;) { const size_t i = q % m, p = (q + 1) % m; up[i] = std::max(up[i], up[p] - g); dn[i] = std::min(dn[i], dn[p] + g); }
            for (size_t i = 0; i < m; ++i) hs[i] = std::max(0.5f * (up[i] + dn[i]), water_level + 3.0f);
        }
        smooth_loop(hs, 3, 2);                                    // (crests and dips rounded: a vertical curve, not a kink)
        // Past the launch pad it runs at the pad's own level.
        for (size_t i = 0; i < m; ++i)
            hs[i] = glm::mix(kLaunchSiteH, hs[i], sstep(130.0f, 420.0f, glm::distance(pts[i], pad)));
        // The line: a smooth closed curve through these points (Catmull-Rom), in 4 m pieces.
        Line L;
        auto P3 = [&](size_t i) { return glm::vec3(pts[i % m].x, hs[i % m], pts[i % m].y); };
        for (size_t i = 0; i < m; ++i) {
            const glm::vec3 p0 = P3(i + m - 1), p1 = P3(i), p2 = P3(i + 1), p3 = P3(i + 2);
            for (int k = 0; k < 5; ++k) {
                const float t = float(k) / 5.0f, t2 = t * t, t3 = t2 * t;
                L.p.push_back(0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3));
            }
        }
        L.p.push_back(L.p.front());                               // (closed)
        finish_line(L, 0.0f);
        // No road is laid dead level: the surface rises and falls a hand's width over tens of
        // metres (how the base settled), and a finger's over a car's length. A function of the
        // metres along the road - the same every run - fading out where the road meets the pad
        // and where the loop closes.
        {
            const float total = L.s.back();
            for (size_t i = 0; i < L.p.size(); ++i) {
                const float s = L.s[i];
                float k = sstep(110.0f, 260.0f, glm::distance(glm::vec2(L.p[i].x, L.p[i].z), pad));
                k *= sstep(0.0f, 60.0f, std::min(s, total - s));
                L.p[i].y += k * (0.11f * (along_noise(s / 47.0f) - 0.5f) * 2.0f + 0.035f * (along_noise(s / 13.0f + 91.0f) - 0.5f) * 2.0f);
            }
        }
        {   // (for the log: how tight the tightest bend is, and where)
            float rmin = 1e9f; size_t where = 0;
            for (size_t i = 5; i + 5 < L.p.size(); i += 5) {
                const glm::vec2 a(L.p[i - 5].x, L.p[i - 5].z), b(L.p[i].x, L.p[i].z), c(L.p[i + 5].x, L.p[i + 5].z);
                const float area2 = std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
                const float r = area2 < 1e-6f ? 1e9f : glm::distance(a, b) * glm::distance(b, c) * glm::distance(c, a) / (2.0f * area2);
                if (r < rmin) { rmin = r; where = i; }
            }
            g_tightest = glm::vec4(L.p[where], rmin);
        }
        g_named.clear();
        name_road("course", int(g_lines.size()));
        g_lines.push_back(std::move(L));
        // (where the road passes the pad: the zero of point_along)
        const Line& H = g_lines[0];
        size_t jn = 0; float best = 1e30f;
        for (size_t i = 0; i < H.p.size(); ++i) {
            const float d2 = glm::dot(glm::vec2(H.p[i].x, H.p[i].z) - pad, glm::vec2(H.p[i].x, H.p[i].z) - pad);
            if (d2 < best) { best = d2; jn = i; }
        }
        g_junction = int(jn);
    }
    g_fly_spans.clear();
    read_road_defs();                   // (the place packages' roads files: every road that is not a highway of the level's)
    build_castle_lane(water_level);
    build_south_highway(water_level);   // (and the roads that leave it: build_data_roads("south"))
    build_data_roads("course", water_level);      // (the roads off the course - the haul road, the power station's, the shopping centre's: before the tracks, as every road)
    build_data_roads("power_station/access", water_level);
    build_data_roads("pass", water_level);
    build_hill_track(water_level);       // (the dirt track up from the castle lane: a road like the others - before the race track's lines)
    build_tracks();                     // (the race track's lines: after every road - line_count)
    build_pit_lane();                   // (and its pit lane's)
    build_northbank();
    // The junctions (highway.h Junction): the castle lane's first.
    g_jns.clear();
    g_far_plain = -1;
    if (g_jn.on) g_jns.push_back(g_jn);
    // ... and the launch site's access road (2026-12-04; vk_engine/rocket.cpp place_parking: a slab of asphalt 7.2 m
    // wide along z = kLaunchSiteZ - 96, from the car park east to the coast road). It had no record: its mesh lapped
    // 0.9 m onto the coast road instead - a lighter patch with a lip, the coast road's edge line running on behind
    // it. A mouth as the airfield's: the ground draws the junction's paving and corners and breaks the edge line.
    // VIBE_NO_LAUNCH_MOUTH=1: none (as before).
    if (!g_lines.empty() && !std::getenv("VIBE_NO_JUNCTION") && !std::getenv("VIBE_NO_LAUNCH_MOUTH") && int(g_jns.size()) < kJnMax) {
        const Line& H = g_lines[0];
        const float zc = kLaunchSiteZ - 96.0f;
        for (size_t i = 0; i + 1 < H.p.size(); ++i) {
            const glm::vec3 a = H.p[i], b = H.p[i + 1];
            if ((a.z - zc) * (b.z - zc) > 0.0f || std::abs(b.z - a.z) < 1e-4f) continue;
            const glm::vec3 p = glm::mix(a, b, (zc - a.z) / (b.z - a.z));
            if (p.x < kLaunchSiteX + 70.0f || p.x > kLaunchSiteX + 290.0f) continue;
            Junction J;
            J.on = true; J.kind = Junction::kMouth; J.tag = Junction::kTagLaunch; J.line = -1;
            J.j = glm::vec2(p.x, p.z); J.w = glm::vec2(-1.0f, 0.0f);      // (the access road runs straight west)
            J.k = 3.6f / kPaved;                                           // (7.2 m of asphalt)
            J.stop_side = -1.0f;                                           // (the half that drives east, up to the coast road)
            for (float& h : J.hs) h = p.y;
            g_jns.push_back(J);
            break;
        }
    }
    // ... and the service station's way in and out (highway.h Junction kGap; tools/gasstation/make_gasstation.py: a
    // flared mouth 28 m wide at the road, about the station's z): the coast road's edge line in dashes across it.
    if (!g_lines.empty() && !std::getenv("VIBE_NO_JUNCTION") && !std::getenv("VIBE_NO_STATION_GAP") && int(g_jns.size()) < kJnMax) {
        const Line& H = g_lines[0];
        for (size_t i = 0; i + 1 < H.p.size(); ++i) {
            const glm::vec3 a = H.p[i], b = H.p[i + 1];
            if ((a.z - kStationZ) * (b.z - kStationZ) > 0.0f || std::abs(b.z - a.z) < 1e-4f) continue;
            const glm::vec3 p = glm::mix(a, b, (kStationZ - a.z) / (b.z - a.z));
            if (p.x < kStationEdge || p.x > kStationEdge + 60.0f) continue;
            Junction J;
            J.on = true; J.kind = Junction::kGap; J.line = -1;
            J.j = glm::vec2(p.x, p.z); J.w = glm::vec2(-1.0f, 0.0f);      // (the station lies west of the road)
            J.k = 14.0f / kPaved;                                          // (the mouth's half width at the road: the script's HALF1)
            for (float& h : J.hs) h = p.y;
            g_jns.push_back(J);
            break;
        }
    }
    // ... and the mouth of the quarry's dirt road (highway.h Junction kDirtMouth; VIBE_NO_DIRT_MOUTH=1: none -
    // the mouth as the field alone gives it).
    // ... and where the tower road ends at the car park's slab (highway.h Junction kEnd): open paving beyond.
    if (g_tower_road >= 0 && !std::getenv("VIBE_NO_JUNCTION") && !std::getenv("VIBE_NO_ROAD_END") && int(g_jns.size()) < kJnMax) {
        Junction J;
        J.on = true; J.kind = Junction::kEnd; J.line = -1;
        J.j = glm::vec2(kTowerX + gate_junction::kPlazaE, kTowerZ); J.w = glm::vec2(-1.0f, 0.0f);      // (the gate plaza's east edge - make_gate_plaza.py -, it and the car park lie west of it)
        J.k = 250.0f / kPaved;
        for (float& h : J.hs) h = kTowerH;
        g_jns.push_back(J);
    }
    // ... and where the castle lane ends at its car park's slab (2026-12-10; terrain.h kCastlePark, rocket.cpp
    // place_castle_parking): a kEnd with a BELL MOUTH (highway.h end_mouth_out). Before, the lane's round end lay
    // under a 3 m box of mesh asphalt as wide as the gate - a lip, the field's fan of wheel tracks on it, a narrow
    // slot between two kerbs. Now the ground draws the road through, widening with 3 m corners to the slab's edge,
    // and the slab dives under it there (road_joins fit_mesh). VIBE_NO_ROAD_END=1: none.
    if (g_lane_end != glm::vec3(0.0f) && !std::getenv("VIBE_NO_JUNCTION") && !std::getenv("VIBE_NO_ROAD_END") && int(g_jns.size()) < kJnMax) {
        Junction J;
        J.on = true; J.kind = Junction::kEnd; J.line = -1;
        J.j = glm::vec2(kCastlePark[2], g_lane_end.z); J.w = glm::vec2(-1.0f, 0.0f);      // (the slab's east edge; the lane arrives along -x)
        J.flare = kLaneMouthR;
        J.k = (kPaved * kLaneWidth + kLaneMouthR + 0.5f) / kPaved;                      // (the open paving beyond: the mouth's width at the slab)
        for (float& h : J.hs) h = g_lane_end.y;
        g_jns.push_back(J);
    }
    if (g_quarry_road >= 0 && !std::getenv("VIBE_NO_JUNCTION") && !std::getenv("VIBE_NO_DIRT_MOUTH") && int(g_jns.size()) < kJnMax) {
        Junction J;
        J.on = true; J.kind = Junction::kDirtMouth; J.line = g_quarry_road;
        J.j = glm::vec2(g_quarry_T.x, g_quarry_T.z); J.w = g_quarry_out;
        J.k = kDirtK; J.s0 = kQuarryS0 - 7.0f;                           // (its line starts 7 m from J)
        for (float& h : J.hs) h = g_quarry_T.y;
        g_jns.push_back(J);
    }
    // ... and Shoreside's road on the south highway (highway.h Junction kSideMouth; VIBE_NO_SIDE_MOUTH=1: the field's raw union).
    if (g_shoreside_road >= 0 && !std::getenv("VIBE_NO_JUNCTION") && !std::getenv("VIBE_NO_SIDE_MOUTH") && int(g_jns.size()) < kJnMax) {
        const Line& S = g_lines[size_t(g_shoreside_road)];
        if (S.p.size() > 3) {
            const glm::vec2 p0(S.p[0].x, S.p[0].z), p1(S.p[1].x, S.p[1].z);
            Junction J;
            J.on = true; J.kind = Junction::kSideMouth; J.line = g_shoreside_road;
            J.stop_side = 2.0f;                                         // (traffic lights since 2026-12-26 - signals.cpp paints their stop line: no give-way dashes)
            J.w = glm::normalize(p1 - p0); J.j = p0 - J.w * 7.0f;       // (its line starts 7 m from the highway's centre line, square to it)
            J.k = S.k; J.s0 = S.s[0] - 7.0f;
            for (float& h : J.hs) h = S.p[0].y;
            J.flare = gate_junction::kSideCorner;
            g_jns.push_back(J);
            add_lanes(J, false);
            log::infof("[highway] Shoreside's road meets the south highway at (%.0f, %.1f, %.0f), leaving it toward (%.2f, %.2f)", double(J.j.x), double(S.p[0].y), double(J.j.y), double(J.w.x), double(J.w.y));
        }
    }
    // ... and the works depot's road, the tower's and the hospital's on the south highway (the same kind; VIBE_NO_SIDE_MOUTH=1:
    // none. The tower's and the hospital's since 2026-12-11: their mouths were the field's raw union of two lines).
    for (int li : { g_depot_road, g_tower_road, g_hospital_road }) {
        if (li < 0 || std::getenv("VIBE_NO_JUNCTION") || std::getenv("VIBE_NO_SIDE_MOUTH") || int(g_jns.size()) >= kJnMax) continue;
        const Line& S = g_lines[size_t(li)];
        if (S.p.size() > 3) {
            const glm::vec2 p0(S.p[0].x, S.p[0].z), p1(S.p[1].x, S.p[1].z);
            Junction J;
            J.on = true; J.kind = Junction::kSideMouth; J.line = li;
            if (li == g_tower_road) J.stop_side = 2.0f;                  // (the tower's T has traffic lights - signals.cpp paints their stop line: no give-way dashes)
            J.w = glm::normalize(p1 - p0); J.j = p0 - J.w * 7.0f;
            J.k = S.k; J.s0 = S.s[0] - 7.0f;
            for (float& h : J.hs) h = S.p[0].y;
            if (li == g_tower_road) J.flare = gate_junction::kCorner;
            g_jns.push_back(J);
            if (li == g_tower_road) add_lanes(J);
        }
    }
    // THE BUS'S PLACE BY THE MINE ROAD, and its bay (highway.h Junction kBay). 75 m along the coast road from where
    // the haul road leaves it - the bay's taper ends 39 m short of that T -, on the side of the T where the ground
    // beside the road lies flatter (a stop either side of the road needs both verges).
    g_mine_stop_on = false; g_mine_stop_bay = false;
    if (g_quarry_road >= 0 && !g_lines.empty() && g_lines[0].p.size() > 8 && !std::getenv("VIBE_NO_MINE_STOP")) {
        const std::vector<glm::vec3>& C = g_lines[0].p;
        auto xz = [](glm::vec3 p) { return glm::vec2(p.x, p.z); };
        const glm::vec2 T(g_quarry_T.x, g_quarry_T.z);
        size_t t0 = 0; float bd = 1e30f;
        for (size_t i = 0; i < C.size(); ++i) { const float d = glm::distance(xz(C[i]), T); if (d < bd) { bd = d; t0 = i; } }
        float best = 1e30f; size_t at = 0;
        for (int dir : { 1, -1 }) {
            long i = long(t0); float gone = 0.0f;
            while (gone < 75.0f && i + dir > 0 && i + dir < long(C.size()) - 1) { gone += glm::distance(xz(C[size_t(i)]), xz(C[size_t(i + dir)])); i += dir; }
            if (gone < 75.0f) continue;
            float rough = 0.0f;
            for (long k = -6; k <= 6; ++k) {
                const size_t j = size_t(std::clamp(i + k, 1L, long(C.size()) - 2));
                const glm::vec2 d = glm::normalize(xz(C[j + 1]) - xz(C[j - 1])), n(-d.y, d.x);
                for (float sd : { -1.0f, 1.0f }) { const glm::vec2 p = xz(C[j]) + n * (sd * 12.0f); rough += std::abs(world_ground_height_natural(p.x, p.y, water_level, 9) - C[j].y); }
            }
            if (rough < best) { best = rough; at = size_t(i); }
        }
        if (best < 1e29f && bd < 40.0f) {
            g_mine_stop_on = true; g_mine_stop = xz(C[at]);
            if (!std::getenv("VIBE_NO_BUS_BAY") && int(g_jns.size()) < kJnMax) {
                const glm::vec2 f = glm::normalize(xz(C[at + 1]) - xz(C[at - 1]));
                Junction J;
                J.on = true; J.kind = Junction::kBay; J.line = -1;
                J.j = g_mine_stop; J.w = glm::vec2(-f.y, f.x);           // (the right of the way the points run; v then runs AGAINST the points)
                J.k = kBayDepth;
                for (float& h : J.hs) h = 0.0f;
                J.hs[0] = kBayStopOff; J.hs[1] = -kBayStopOff; J.hs[2] = kBayHalf; J.hs[3] = kBayTaper;
                g_jns.push_back(J);
                g_mine_stop_bay = true;
            }
            log::infof("[bus] the mine's stop: on the coast road at (%.0f, %.0f), %.0f m from where the haul road leaves it%s", double(g_mine_stop.x), double(g_mine_stop.y), double(glm::distance(g_mine_stop, T)),
                       g_mine_stop_bay ? "; a bay either side (3 m deep, 20 m and two 14 m tapers)" : "; no bay");
        }
    }
    // ... and the other drawn roads that end at a plot paved with a mesh (kEnd): the hospital's, Shoreside's.
    if (!std::getenv("VIBE_NO_JUNCTION") && !std::getenv("VIBE_NO_ROAD_END")) {
        for (int li : { g_hospital_road, g_shoreside_road, g_depot_road }) {
            if (li < 0 || int(g_jns.size()) >= kJnMax || g_lines[size_t(li)].p.size() < 2) continue;
            const std::vector<glm::vec3>& p = g_lines[size_t(li)].p;
            const glm::vec3 a = p[p.size() - 2], b = p.back();
            Junction J;
            J.on = true; J.kind = Junction::kEnd; J.line = -1;
            J.j = glm::vec2(b.x, b.z); J.w = glm::normalize(glm::vec2(b.x - a.x, b.z - a.z));
            J.k = 160.0f / kPaved;
            for (float& h : J.hs) h = b.y;
            g_jns.push_back(J);
        }
    }
    // ... and the hill track's mouth on the castle lane (kDirtMouth on a LANE: Junction::km is the lane's width class).
    if (g_hill_track >= 0 && !std::getenv("VIBE_NO_JUNCTION") && !std::getenv("VIBE_NO_DIRT_MOUTH")) {
        if (int(g_jns.size()) < kJnMax) {
            const Line& S = g_lines[size_t(g_hill_track)];
            Junction J;
            J.on = true; J.kind = Junction::kDirtMouth; J.line = g_hill_track;
            J.j = glm::vec2(g_hill_T.x, g_hill_T.z); J.w = g_hill_out;
            J.k = kCutK; J.km = g_hill_km; J.s0 = S.s[0] - kHillMouth;
            for (float& h : J.hs) h = g_hill_T.y;
            g_jns.push_back(J);
        } else log::warnf("[hilltrack] no junction record left (kJnMax %d): the hill track's mouth is the field's alone", kJnMax);
    }
    // ... and the hill track's PULL-OUT by the owner's spot (2026-12-04, the owner: "also park some of those new dirt cars
    // and jeep there"): its bed widened 3.6 m to one side over 26 m (9 m tapers) - a Junction::kBay on the track, so the
    // carving, the dirt and what keeps off it all move out with it (bay_ad; terrain_rm_noise_road.glsl rm_highway). On
    // the straightest stretch within 70 m of the spot, to the side where the land lies nearer the bed (less to cut or
    // fill). Its cars: jeep.cpp "THE HILL TRACK'S CARS". VIBE_NO_HILL_PULLOUT=1: none.
    g_pull_on = false;
    if (g_hill_track >= 0 && !std::getenv("VIBE_NO_HILL_PULLOUT") && int(g_jns.size()) < kJnMax) {      // (VIBE_NO_HILL_PULLOUT=1: the hill track without its pull-out; its cars then stand nowhere special)
        const Line& S = g_lines[size_t(g_hill_track)];
        auto xz = [](glm::vec3 p) { return glm::vec2(p.x, p.z); };
        size_t at = 0; float bs = 1e30f;
        for (size_t i = 8; i + 8 < S.p.size(); ++i) {
            const float d = glm::distance(xz(S.p[i]), kHillSpot);
            if (d > 70.0f) continue;
            const glm::vec2 a = glm::normalize(xz(S.p[i]) - xz(S.p[i - 8])), b = glm::normalize(xz(S.p[i + 8]) - xz(S.p[i]));
            const float score = d + 400.0f * (1.0f - glm::dot(a, b));
            if (score < bs) { bs = score; at = i; }
        }
        if (bs < 1e29f) {
            const glm::vec2 f = glm::normalize(xz(S.p[at + 3]) - xz(S.p[at - 3])), w(-f.y, f.x);
            const glm::vec2 c = xz(S.p[at]);
            const float y = S.p[at].y;
            const float e_r = std::abs(world_ground_height_natural(c.x + w.x * 6.0f, c.y + w.y * 6.0f, water_level, 9) - y);
            const float e_l = std::abs(world_ground_height_natural(c.x - w.x * 6.0f, c.y - w.y * 6.0f, water_level, 9) - y);
            Junction J;
            J.on = true; J.kind = Junction::kBay; J.line = -1;
            J.j = c; J.w = e_r <= e_l ? w : -w;
            J.k = 3.6f / kCutK;                                            // (its depth, in the track's measure)
            for (float& hh : J.hs) hh = 0.0f;
            J.hs[0] = 0.0f; J.hs[1] = 1e4f; J.hs[2] = 13.0f; J.hs[3] = 9.0f;
            g_jns.push_back(J);
            g_pull_on = true; g_pull_c = c; g_pull_along = f; g_pull_out = J.w;
            log::infof("[hilltrack] the pull-out at (%.1f, %.1f, %.1f), %.0f m from the owner's spot, on its %s (cut or fill there %.1f m against %.1f m)",
                       double(c.x), double(y), double(c.y), double(glm::distance(c, kHillSpot)), e_r <= e_l ? "right" : "left", double(std::min(e_r, e_l)), double(std::max(e_r, e_l)));
        }
    }
    // ... and the race track's access road where it leaves its road (kDirtMouth, as the quarry's; VIBE_NO_DIRT_MOUTH=1: none).
    if (g_track_access >= 0 && !std::getenv("VIBE_NO_JUNCTION") && !std::getenv("VIBE_NO_DIRT_MOUTH")) {
        if (int(g_jns.size()) < kJnMax) {
            const Line& S = g_lines[size_t(g_track_access)];
            Junction J;
            J.on = true; J.kind = Junction::kDirtMouth; J.line = g_track_access;
            J.j = glm::vec2(g_track_T.x, g_track_T.z); J.w = g_track_out;
            J.k = kTrackK; J.s0 = S.s[0] - glm::distance(J.j, glm::vec2(S.p[0].x, S.p[0].z));
            for (float& h : J.hs) h = g_track_T.y;
            g_jns.push_back(J);
        } else log::warnf("[track] no junction record left (kJnMax %d): the access road's mouth is the field's alone", kJnMax);
    }
    // ... and the power station's road: a kSideMouth where it leaves the course. LAST:
    // if the records have run out, nobody else's junction is the one that goes without.
    if (g_power_road >= 0 && !std::getenv("VIBE_NO_JUNCTION")) {
        const Line& S = g_lines[size_t(g_power_road)];
        if (S.p.size() > 3 && int(g_jns.size()) < kJnMax && !std::getenv("VIBE_NO_SIDE_MOUTH")) {
            const glm::vec2 p0(S.p[0].x, S.p[0].z), p1(S.p[1].x, S.p[1].z);
            Junction J;
            J.on = true; J.kind = Junction::kSideMouth; J.line = g_power_road;
            J.w = glm::normalize(p1 - p0); J.j = p0 - J.w * 7.0f;
            J.k = S.k; J.s0 = S.s[0] - 7.0f;
            for (float& h : J.hs) h = S.p[0].y;
            g_jns.push_back(J);
        } else log::warnf("[power] no junction record left (kJnMax %d): the station road's mouth is the field's alone", kJnMax);
        // (no kEnd record at the plot: its paving is the model's own material, not asphalt of the road system - the
        //  rule a kEnd record switches off does not reach it; and this mouth takes the sixteenth and last record)
    }
    {   // (their names: what highway::road_line answers)
        const char* rn[4] = { "interchange/r1", "interchange/r2", "interchange/r4", "interchange/r3" };      // (ramp_line's order: highway.h)
        for (int r = 0; r < 4; ++r) if (g_ix_line[r] >= 0) name_road(rn[r], g_ix_line[r]);
        if (g_hill_track >= 0) name_road("hill_track", g_hill_track);
        if (g_track_loop >= 0) name_road("track/loop", g_track_loop);
        if (g_track_access >= 0) name_road("track/access", g_track_access);
        if (g_track_pit >= 0) name_road("track/pit", g_track_pit);
    }
}

}  // namespace vibe::highway
