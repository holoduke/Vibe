// THE INTERCHANGE'S PAINT - see road_paint.h.
#include "engine/road_paint.h"

#include "engine/highway.h"
#include "engine/ramp_taper.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace vibe::highway::roadnet {
namespace {

constexpr float kEdgeIn = ramp_taper::kEdgeIn;      // an edge line's middle this far inside the asphalt's edge (bridges.cpp: kPave - 0.31 .. - 0.21)
constexpr float kEdgeW = 0.14f;
constexpr float kBeside = 0.3f;         // a ramp lies on its road's paving while the ground between them is under this
constexpr float kGoreOpen = 3.0f;       // a gore ends where this much ground lies between the two asphalts ...
constexpr float kGoreStep = 0.35f;      // ... or where the two lie this far apart in height (its asphalt ends at 0.5 m: bridges.cpp place_ramp_gores)
constexpr float kGoreLong = 45.0f;      // ... or this far from where they part
constexpr float kHatchW = 0.30f, kChevron = 2.8f;      // a chevron's arm, and from one to the next along the wedge

// The nearest point of a polyline to (x, z): its distance, the point (with its height), the line's way there, and
// whether it is inside the line (not held at an end - beyond a road's end there is no gore to lay).
struct Near { float d = 1e30f; glm::vec3 q{0.0f}; glm::vec2 t{1.0f, 0.0f}; bool inner = false; };
Near near_on(const std::vector<glm::vec3>& P, glm::vec2 x) {
    Near n;
    for (size_t i = 0; i + 1 < P.size(); ++i) {
        const glm::vec2 a(P[i].x, P[i].z), b(P[i + 1].x, P[i + 1].z), ab = b - a;
        const float L2 = glm::dot(ab, ab);
        if (L2 < 1e-8f) continue;
        const float u = glm::dot(x - a, ab) / L2, uc = std::clamp(u, 0.0f, 1.0f);
        const glm::vec2 q = a + ab * uc;
        const float d = glm::length(x - q);
        if (d < n.d) {
            n.d = d; n.q = glm::vec3(q.x, P[i].y + (P[i + 1].y - P[i].y) * uc, q.y); n.t = ab / std::sqrt(L2);
            n.inner = !((i == 0 && u < 0.0f) || (i + 2 == P.size() && u > 1.0f));
        }
    }
    return n;
}

// The same, the line taken on past its ends (where a road ends, the road that goes on from it runs on along that line).
Near near_on_any(const std::vector<glm::vec3>& P, glm::vec2 x) {
    Near n = near_on(P, x);
    if (n.inner || P.size() < 2) return n;
    for (const size_t e : { size_t(0), P.size() - 1 }) {
        const size_t f = e == 0 ? 1 : P.size() - 2;
        const glm::vec2 a(P[e].x, P[e].z), d = glm::normalize(a - glm::vec2(P[f].x, P[f].z));
        const float u = glm::dot(x - a, d);
        if (u > 0.0f) { const float dd = glm::length(x - (a + d * u)); if (dd < n.d) n.d = dd; }
    }
    return n;
}

void put_pts(std::string& o, const std::vector<glm::vec3>& p) {
    char b[96];
    std::snprintf(b, sizeof b, " n %zu ", p.size()); o += b;
    for (const glm::vec3& q : p) { std::snprintf(b, sizeof b, " %.3f %.3f %.3f", double(q.x), double(q.y), double(q.z)); o += b; }
    o += '\n';
}

}  // namespace

std::string paint_text(PaintStats* stats) {
    PaintStats st;
    std::vector<glm::vec2> gore_points;      // (where the gores written so far begin)
    const int roads[2] = { road_line("course"), road_line("south") };
    std::string o = "vibe-paint 1\nwear_seed 4471\n"
                     "# the interchange's ramps: edge lines and the hatched gores where they leave and join the course and the south\n"
                     "# highway, in home coordinates. Written by vibe_roadbake from the road records (engine/road_paint.h) - do not edit.\n";
    // (the tapers at the slip lanes' ends - engine/ramp_taper.h: there the outer edge line runs out from the road's own)
    std::vector<glm::vec2> taper_pts[2];
    std::vector<ramp_taper::Road> taper_roads;
    for (int q = 0; q < 2; ++q) {
        if (roads[q] < 0) continue;
        for (const glm::vec3& p : line_points(roads[q])) taper_pts[q].push_back(glm::vec2(p.x, p.z));
        taper_roads.push_back({ &taper_pts[q], kPaved * line_width(roads[q]), line_width(roads[q]) });
    }
    for (int r = 0; r < 4; ++r) {
        const int li = ramp_line(r);
        if (li < 0) continue;
        const std::vector<glm::vec3>& P = line_points(li);
        const size_t n = P.size();
        if (n < 3) continue;
        ++st.ramps;
        const float hw = kPaved * line_width(li);
        std::vector<glm::vec2> P2;
        for (const glm::vec3& p : P) P2.push_back(glm::vec2(p.x, p.z));
        const ramp_taper::Ramp taper = ramp_taper::make(P2, hw, taper_roads);
        for (int e = 0; e < 2; ++e) {
            if (taper.end[e].on) ++st.tapers;
            o += "# " + road_id(li) + (e == 0 ? ", its start: " : ", its end: ") + (taper.end[e].on ? "a slip lane - its outer line tapers out from the road's edge line\n" : "no taper (not a lane beside a road)\n");
        }
        // per point: its way, its left hand, and the road it runs beside - the nearest of the course, the south highway and
        // the other ramps (where the south highway begins, a ramp that leaves it runs on beside the ramps that are its lanes)
        std::vector<int> others(roads, roads + 2);
        for (int r2 = 0; r2 < 4; ++r2) if (r2 != r && ramp_line(r2) >= 0) others.push_back(ramp_line(r2));
        struct At { glm::vec2 t, nrm; int road = -1; float gap = 1e9f; Near nr; float side = 0.0f; };
        std::vector<At> A(n);
        for (size_t i = 0; i < n; ++i) {
            const glm::vec3& a = P[i > 0 ? i - 1 : 0];
            const glm::vec3& b = P[i + 1 < n ? i + 1 : n - 1];
            A[i].t = glm::normalize(glm::vec2(b.x - a.x, b.z - a.z));
            A[i].nrm = glm::vec2(-A[i].t.y, A[i].t.x);
            const glm::vec2 x(P[i].x, P[i].z);
            for (const int rd : others) {
                if (rd < 0) continue;
                const Near nr = near_on(line_points(rd), x);
                if (!nr.inner || nr.d > 40.0f || std::abs(nr.q.y - P[i].y) > 1.5f) continue;     // (not one it runs beside: a flyover passes over it)
                const float gap = nr.d - hw - kPaved * line_width(rd);
                if (gap < A[i].gap) { A[i].gap = gap; A[i].road = rd; A[i].nr = nr; A[i].side = glm::dot(glm::vec2(nr.q.x, nr.q.z) - x, A[i].nrm) > 0.0f ? 1.0f : -1.0f; }
            }
        }
        // ---- the edge lines: each side in runs, broken where the ramp lies on its road's paving on the road's side
        // ACROSS A SIDE ROAD'S MOUTH (2026-12-12): a road that leaves the course THROUGH a slip lane (the shopping centre's west
        // road leaves it where R1 runs on its shoulder) is driven into over the lane's outer line - which ran on solid
        // across the mouth. There - the side road's width and its two corners, as the ground's shader breaks the highway's
        // own edge line (road_field.glsl) - it is 1 m of every 2. Stations a metre apart near a mouth, so the break is where the mouth is.
        const std::vector<Junction>& jns = junctions();
        auto in_mouth = [&](glm::vec2 q) {
            for (const Junction& J : jns) {
                if (!J.on || J.line == li || !(J.kind == Junction::kSideMouth || J.kind == Junction::kDirtMouth || J.kind == Junction::kLane)) continue;
                const glm::vec2 d = q - J.j;
                const float u = glm::dot(d, J.w), v = glm::dot(d, glm::vec2(-J.w.y, J.w.x));
                if (u > 0.0f && u < 14.0f && std::abs(v) < kPaved * J.k + (J.flare > 0.0f ? J.flare : kJnFlare)) return true;
            }
            return false;
        };
        auto near_mouth = [&](glm::vec2 q) {
            for (const Junction& J : jns) if (J.on && J.line != li && (J.kind == Junction::kSideMouth || J.kind == Junction::kDirtMouth || J.kind == Junction::kLane) && glm::distance(q, J.j) < 40.0f) return true;
            return false;
        };
        for (float sd : { -1.0f, 1.0f }) {
            std::vector<glm::vec3> run;
            int style = 0;                   // 0 solid, 1 a lane's line (4 m on, 2 off), 2 across a mouth (1 m of every 2)
            auto flush = [&]() {
                if (run.size() >= 2) {
                    o += style == 1 ? "polyline 0.140 white dash 4.0 2.0" : style == 2 ? "polyline 0.140 white dash 1.0 1.0" : "polyline 0.140 white";
                    put_pts(o, run);
                    ++st.edge_lines;
                    if (style == 2) ++st.mouths;
                }
                run.clear();
            };
            for (size_t i = 0; i < n; ++i) {
                const int sub = i + 1 < n && (near_mouth(P2[i]) || near_mouth(P2[i + 1])) ? std::max(1, int(std::ceil(glm::distance(P2[i], P2[i + 1])))) : 1;
                for (int k = 0; k < sub; ++k) {
                    const float f = float(k) / float(sub);
                    const glm::vec3 p = k == 0 ? P[i] : glm::mix(P[i], P[i + 1], f);
                    const glm::vec2 c(p.x, p.z);
                    const glm::vec2 normal = k == 0 ? A[i].nrm : glm::normalize(glm::mix(A[i].nrm, A[i+1].nrm, f));
                    const glm::vec2 q = c + normal * (sd * taper.line_at(c, sd));
                    // (a ramp that becomes a lane of the road: its two lines run in to the road's own, solid - ramp_taper.h Merge)
                    ramp_taper::Merge mg; float mu = 0.0f;
                    const bool merged = taper.merged(c, mg, mu) > 0.0f;
                    const bool lane = !merged && A[i].road >= 0 && A[i].gap < kBeside && A[i].side == sd;
                    const int s = lane ? 1 : in_mouth(q) ? 2 : 0;
                    if (!run.empty() && s != style) { const glm::vec3 last = run.back(); flush(); run.push_back(last); }
                    style = s;
                    run.push_back(glm::vec3(q.x, p.y, q.y));
                }
            }
            flush();
        }
        (void)kEdgeW;
        // ---- the gores: from each end inward, where the ramp parts from the road it lay on
        for (int end = 0; end < 2; ++end) {
            const int step = end == 0 ? 1 : -1;
            int i = end == 0 ? 0 : int(n) - 1;
            auto in = [&](int k) { return k >= 0 && k < int(n); };
            // (the end must lie on a road's paving: a ramp that ends on its own - in the air, at a deck - has no gore)
            if (!(A[size_t(i)].road >= 0 && A[size_t(i)].gap < kBeside)) { o += "# " + road_id(li) + (end == 0 ? ", its start" : ", its end") + ": on no road - no gore\n"; continue; }
            const int road = A[size_t(i)].road;
            while (in(i + step) && A[size_t(i + step)].road == road && A[size_t(i + step)].gap < 0.0f) i += step;
            const int i0 = i;                                   // (the last point still on the paving)
            std::vector<glm::vec3> ramp_edge, road_edge;
            float along = 0.0f;
            // (on along whatever road lies beside it - where the south highway begins, its lanes go on as ramps - while the
            //  road's edge runs on without a jump)
            for (int k = i0; in(k) && A[size_t(k)].road >= 0; k += step) {
                const At& a = A[size_t(k)];
                const glm::vec2 x(P[size_t(k)].x, P[size_t(k)].z), q(a.nr.q.x, a.nr.q.z);
                const glm::vec2 to_road = glm::normalize(q - x);
                const glm::vec2 re = x + to_road * hw, ro = q - to_road * (kPaved * line_width(a.road));
                if (k != i0 && a.road != A[size_t(k - step)].road) {      // (another road: its edge must go on where the last one's was)
                    const int prev = A[size_t(k - step)].road;
                    const Near pn = near_on_any(line_points(prev), ro);
                    if (std::abs(pn.d - kPaved * line_width(prev)) > 1.0f) break;
                }
                if (std::abs(P[size_t(k)].y - a.nr.q.y) > kGoreStep) break;      // (one climbs away from the other: no paving between them from here)
                ramp_edge.push_back(glm::vec3(re.x, P[size_t(k)].y, re.y));
                road_edge.push_back(glm::vec3(ro.x, a.nr.q.y, ro.y));
                if (k != i0) along += glm::length(x - glm::vec2(P[size_t(k - step)].x, P[size_t(k - step)].z));
                if (a.gap >= kGoreOpen) {      // (as far as the paving, not to the line's next point: up to 4 m on, the last chevron lay in the grass behind the nose)
                    if (const float g0 = k != i0 ? A[size_t(k - step)].gap : a.gap; g0 < kGoreOpen) {
                        const float f = (kGoreOpen - g0) / (a.gap - g0);
                        ramp_edge.back() = glm::mix(ramp_edge[ramp_edge.size() - 2], ramp_edge.back(), f);
                        road_edge.back() = glm::mix(road_edge[road_edge.size() - 2], road_edge.back(), f);
                    }
                    break;
                }
                if (along >= kGoreLong) break;
            }
            {
                char c[160];
                std::snprintf(c, sizeof c, "# %s, its %s: on %s to point %d, %zu points%s\n", road_id(li).c_str(), end == 0 ? "start" : "end", road_id(road).c_str(), i0,
                              ramp_edge.size(), ramp_edge.size() < 3 ? " - no gore" : "");
                o += c;
            }
            if (ramp_edge.size() < 3) continue;
            // (ONE gore a wedge: where the south highway begins, the wedge between R2 leaving and the lane that goes on as R4 is
            //  found from both ramps - two hatches lay on each other, and as chevrons they made crosses)
            {
                const glm::vec2 g0(ramp_edge[0].x, ramp_edge[0].z);
                bool twice = false;
                for (const glm::vec2& g : gore_points) twice = twice || glm::distance(g, g0) < 12.0f;
                if (twice) { o += "#   (the same wedge as a gore above: not laid twice)\n"; continue; }
                gore_points.push_back(g0);
            }
            // THE CHEVRONS (2026-12-12; one by one since 2026-12-29): a V every kChevron metres along the wedge's middle line, its point ON
            // that line and toward the traffic that comes at the gore (where a ramp LEAVES: toward where the edges part; where it
            // JOINS: toward the nose), its arms 45 degrees off the line's own way there, out to the two edges. (They were two hatched
            // halves with their stripes counted along one straight direction from the wedge's point: where the ramp bends away the
            // middle line bends too, and the halves' stripes met half a metre beside each other.)
            std::vector<glm::vec3> mid(ramp_edge.size());
            for (size_t k = 0; k < ramp_edge.size(); ++k) mid[k] = k == 0 ? ramp_edge[0] : 0.5f * (ramp_edge[k] + road_edge[k]);
            const bool leaves = (end == 0) == (r < 2);                          // (ramp_line: 0 and 1 are driven along their points, 2 and 3 against)
            const auto xz = [](const glm::vec3& p) { return glm::vec2(p.x, p.z); };
            // (from `m` along `d` to the edge `E`: the point on it; false where the arm runs out of the wedge's end first)
            const auto reach = [&](const std::vector<glm::vec3>& E, glm::vec2 m, glm::vec2 d, glm::vec3& at) {
                float best = 1e9f;
                for (size_t k = 0; k + 1 < E.size(); ++k) {
                    const glm::vec2 a = xz(E[k]), e = xz(E[k + 1]) - a, w = a - m;
                    const float det = e.x * d.y - e.y * d.x;
                    if (std::abs(det) < 1e-6f) continue;
                    const float u = (e.x * w.y - e.y * w.x) / det, v = (d.x * w.y - d.y * w.x) / det;
                    if (u > 0.0f && u < best && v >= 0.0f && v <= 1.0f) { best = u; at = glm::vec3(m.x + d.x * u, E[k].y + (E[k + 1].y - E[k].y) * v, m.y + d.y * u); }
                }
                return best < 1e8f;
            };
            float s = 0.0f, next = 0.0f;
            for (size_t k = 0; k + 1 < mid.size(); ++k) {
                const glm::vec2 a = xz(mid[k]), ab = xz(mid[k + 1]) - a;
                const float len = glm::length(ab);
                if (len < 1e-3f) continue;
                const glm::vec2 way = ab / len, flow = leaves ? way : -way;      // (from where the edges part toward the nose; the arms' way)
                glm::vec2 side(-way.y, way.x);
                if (glm::dot(xz(ramp_edge[k + 1]) - xz(road_edge[k + 1]), side) < 0.0f) side = -side;
                for (; next < s + len; next += kChevron) {
                    const float u = (next - s) / len;
                    const glm::vec2 m = a + ab * u;
                    glm::vec3 p0, p1;
                    if (!reach(ramp_edge, m, (flow + side) * 0.70710678f, p0) || !reach(road_edge, m, (flow - side) * 0.70710678f, p1)) continue;
                    if (glm::length(xz(p0) - m) < 2.0f * kHatchW || glm::length(xz(p1) - m) < 2.0f * kHatchW) continue;      // (the wedge's point: a blot)
                    char b[80];
                    std::snprintf(b, sizeof b, "polyline %.2f white wear 0.25", double(kHatchW));
                    o += b;
                    put_pts(o, { p0, glm::vec3(m.x, mid[k].y + (mid[k + 1].y - mid[k].y) * u, m.y), p1 });
                    ++st.chevrons;
                }
                s += len;
            }
            ++st.gores;
        }
    }
    if (stats) *stats = st;
    return st.ramps ? o : std::string();
}

}  // namespace vibe::highway::roadnet
