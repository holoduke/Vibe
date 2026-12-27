#pragma once
// WHAT IS PAINTED ON A JUNCTION WITH TWO LANES EACH WAY (the hotel's, the airbase's, Shoreside's: engine/gate_sites.h) (2026-12-27): the ground's shader leaves the box between the stop lines
// clear (highway.h kTagLanes) and draws dashes between the lanes beyond it; the rest - stop lines, solid lines before them,
// arrows, the ways through the box, the lanes fanning out to the gates - is laid here from the lanes themselves
// (engine/gate_lanes.h), as paint projected on what lies there (engine/paint.h). Handed to paint_code_set by signals.cpp.
#include "engine/gate_lanes.h"
#include "engine/paint.h"
#include "engine/signal_plan.h"

#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace vibe::gate_junction {

// H, T, S: as lanes(). `ground`: what a foot stands on there.
inline std::vector<paint::Item> markings(const Way& H, const Way& T, const Lanes& L, const signal_plan::T6& P, const Site& S,
                                         const std::function<float(float, float)>& ground) {
    const glm::vec3 tower = S.at;
    std::vector<paint::Item> out;
    if (!L.ok || H.size() < 8) return out;
    const glm::vec3 white = [] { glm::vec3 c(1.0f); paint::colour_named("white", c); return c; }();
    const glm::vec2 j = P.t.jc;
    const bool line_near = runs_near(H, T, j);
    float sj = cm_u_near(H, j);
    { glm::vec2 t; const glm::vec3 c = cm_at(H, sj, t); sj += glm::dot(j - glm::vec2(c.x, c.z), t); }
    auto strip = [&](Way pts, float width, float on = 0.0f, float off = 0.0f, bool any = false) {
        for (glm::vec3& p : pts) p.y = ground(p.x, p.z);
        paint::Item it;
        it.kind = paint::Kind::kPolyline; it.colour = white; it.pts = std::move(pts); it.width = width; it.dash_on = on; it.dash_off = off; it.any = any;
        out.push_back(std::move(it));
    };
    // along the highway, `o` metres right of its middle as one drives the far way (< 0: the near way's side)
    auto on_h = [&](float o, float v0, float v1) { return along(H, sj, line_near, std::max(v0, v1), std::min(v0, v1), [o](float) { return o; }); };
    const float u_first = glm::dot(glm::vec2(T.front().x, T.front().z) - j, P.t.out), u_road = u_first + cm_len(T);
    auto on_t = [&](float o, float u0, float u1) {      // along the side road, `o` metres right of the way in, u metres along it from J
        Way w;
        u1 = std::min(u1, u_road);
        const int n = std::max(4, int(std::ceil(std::abs(u1 - u0) / 2.5f)));
        for (int i = 0; i <= n && u1 > u0; ++i) {
            const float u = u0 + (u1 - u0) * float(i) / float(n);
            glm::vec2 t = P.t.out, q = j + P.t.out * u;
            if (u > u_first) { const glm::vec3 c = cm_at(T, u - u_first, t); q = glm::vec2(c.x, c.z); }
            const glm::vec2 e = q + signal_plan::right_of(t) * o;
            w.push_back(glm::vec3(e.x, 0.0f, e.y));
        }
        return w;
    };
    auto arrow = [&](glm::vec2 at, glm::vec2 f, paint::Arrow a, float len = 4.0f) {
        paint::Item it;
        it.kind = paint::Kind::kArrow; it.colour = white; it.sub = int(a); it.length = len; it.any = false;
        it.yaw = std::atan2(f.x, -f.y);
        it.pts = { glm::vec3(at.x, ground(at.x, at.y), at.y) };
        out.push_back(std::move(it));
    };
    auto text = [&](glm::vec2 at, glm::vec2 f, const char* s, float h) {
        paint::Item it;
        it.kind = paint::Kind::kText; it.colour = white; it.text = s; it.height = h;
        it.yaw = std::atan2(f.x, -f.y);
        it.pts = { glm::vec3(at.x, ground(at.x, at.y), at.y) };
        out.push_back(std::move(it));
    };
    const float mid = 0.5f * (kInner + kOuter), edge = highway::kPaved - 0.22f + kWiden;
    const float solid = 30.0f;                          // the lines before a stop line that nobody changes lanes over
    // ---- the stop lines and the lanes' arrows
    for (size_t i = 0; i < P.lane.size(); ++i) {
        const signal_plan::Lane6& l = P.lane[i];
        const float hw = S.gates || l.mast < 2 ? 1.65f : 1.35f, side = i < 2 ? -1.0f : 1.0f;      // (the near way comes from v < 0)
        const glm::vec2 r = signal_plan::right_of(l.a.f), a = l.a.stop + l.a.f * 0.225f;
        strip({ glm::vec3(a.x - r.x * hw, 0, a.y - r.y * hw), glm::vec3(a.x + r.x * hw, 0, a.y + r.y * hw) }, 0.45f);
        const paint::Arrow k = l.arrow == signal_plan::Arrow::Left ? paint::Arrow::kLeft : l.arrow == signal_plan::Arrow::Right ? paint::Arrow::kRight : paint::Arrow::kAhead;
        if (l.mast < 2) {
            for (float back : { 5.5f, 24.0f, 40.0f }) {
                const float v = side * (kMainBack + back);
                const Way w = along(H, sj, line_near, v, v - side * 2.0f, [&](float) { return l.a.lane; });
                if (w.size() > 1) arrow(glm::vec2(w[0].x, w[0].z), glm::normalize(glm::vec2(w[1].x - w[0].x, w[1].z - w[0].z)), k);
            }
        } else arrow(l.a.stop - l.a.f * 5.0f, l.a.f, k, 3.4f);
    }
    // ---- on the highway: the middle and the lanes' lines solid before the stop lines, the far edge past the mouth
    for (float s : { -1.0f, 1.0f }) {
        strip(on_h(0.0f, s * kMainBack, s * (kMainBack + solid)), 0.15f);
        strip(on_h(s * mid, s * (kMainBack + 0.5f), s * (kMainBack + solid)), 0.15f);
    }
    strip(on_h(edge, -16.5f, 16.5f), 0.12f);
    // the box: the straight lanes' lines go through in dashes, and so do the two left turns
    // (from each way's stop line to past the mouth, where the road's own dashes go on)
    strip(on_h(mid, -16.5f, kMainBack), 0.12f, 1.0f, 1.0f);
    strip(on_h(-mid, -kMainBack, 16.5f), 0.12f, 1.0f, 1.0f);
    auto guide = [&](const Way& w, float side) {      // (a turn's edge: from line to line, a lane's half beside its middle)
        Way g;
        for (size_t i = 1; i + 1 < w.size(); ++i) {
            const glm::vec2 q(w[i].x, w[i].z), d = q - j;
            const float u = glm::dot(d, P.t.out), v = glm::dot(d, P.t.d_sb);
            if (u > 15.0f || std::abs(v) > 15.0f || u < -8.0f) continue;
            const glm::vec2 t = glm::normalize(glm::vec2(w[i + 1].x - w[i - 1].x, w[i + 1].z - w[i - 1].z));
            const glm::vec2 e = q + signal_plan::right_of(t) * side;
            g.push_back(glm::vec3(e.x, 0.0f, e.y));
        }
        if (g.size() > 2) strip(g, 0.10f, 0.6f, 1.2f);
    };
    guide(L.in[1], -1.75f); guide(L.out[0], -1.75f);
    // ---- the side road: its middle and the lanes' lines, from the stop lines to the plaza
    const float u_stop = glm::dot(P.lane[4].a.stop - j, P.t.out);
    if (!S.gates) {      // (Shoreside's: one lane in, two out; the line between in and out runs over to the road's middle where the three become two)
        const float m = 0.5f * (kSideIn + kSideLeft);
        auto fan_line = [&](float o, float a, float b) { Way w; for (float u = a; u < b + 0.1f; u += 3.0f) { const Way q = on_t(o * (1.0f - fan(u)), u, u + 0.2f); if (!q.empty()) w.push_back(q.front()); } return w; };
        for (float o : { 0.09f, -0.09f }) strip(fan_line(m + o, u_stop, kFanEnd), 0.12f);
        strip(on_t(-0.5f * (kSideLeft + kSideRight), u_stop + 0.5f, u_stop + 22.0f), 0.15f);
        strip(on_t(-0.5f * (kSideLeft + kSideRight), u_stop + 23.0f, kFanFull + 3.0f), 0.12f, 1.0f, 1.0f);
        for (int k = 0; k < 2; ++k) {      // (which lane goes where, once more where one has to choose)
            const Way q = on_t(k ? -kSideRight : -kSideLeft, u_stop + 24.0f, u_stop + 26.0f);
            arrow(glm::vec2(q.back().x, q.back().z), glm::normalize(glm::vec2(q.front().x - q.back().x, q.front().z - q.back().z)), k ? paint::Arrow::kRight : paint::Arrow::kLeft, 3.4f);
        }
        return out;
    }
    float g0 = u_road, g1 = u_road;                                        // (where a yard's way out crosses the middle: a line of dashes there)
    if (S.yard_x > 0.0f) { const float u = u_first + cm_u_near(T, glm::vec2(tower.x + S.yard_x, T.back().z)); g0 = u - 11.0f; g1 = u + 5.0f; }
    for (float o : { 0.09f, -0.09f }) { strip(on_t(o, u_stop, g0), 0.12f); if (g1 + 3.0f < u_road) strip(on_t(o, g1, u_road), 0.12f); }
    if (g1 > g0) strip(on_t(0.0f, g0 + 1.0f, g1), 0.15f, 1.0f, 1.0f);
    strip(on_t(-mid, u_stop + 0.5f, u_stop + solid), 0.15f);               // (between the two lanes out: nobody changes any more)
    strip(on_t(mid, u_stop - 1.0f, 22.0f), 0.12f, 1.0f, 1.0f);             // (beyond, the ground draws the lanes' dashes itself: road_field.glsl rm_jn_uv, the mouth's box)
    // ---- the plaza: each road lane's line opens to both sides of its two gates
    auto G = [&](float X, float Y) { return glm::vec2(tower.x + X, tower.z - Y); };
    for (float s : { 1.0f, -1.0f }) {                                      // (in: north of the axis; out: south)
        const float x1 = s > 0.0f ? kFanW : kFanOutW, y1 = 0.5f * (lane_y(1) + lane_y(2));
        Way w = on_t(s * mid, u_road - 0.01f, u_road);
        const glm::vec3 a = w.back();
        w = { a, glm::vec3(a.x - 0.5f, 0.0f, a.z) };
        cm_curve(w, G(x1 + 1.5f, s * y1), glm::vec2(-1.0f, 0.0f), 0.0f);
        strip(w, 0.15f, 0.0f, 0.0f);
    }
    for (int g = 0; g < kGates; ++g) {
        arrow(G(kGateIn + 9.0f, lane_y(g)), glm::vec2(-1.0f, 0.0f), paint::Arrow::kAhead, 3.0f);
        // (the way out: which gates go where, read by who comes from the car park)
        text(G(kSlabE + 5.2f, -lane_y(g)), glm::vec2(1.0f, 0.0f), road_lane_of(g) == 0 ? "NORTH" : "SOUTH", 0.75f);
        arrow(G(kSlabE + 9.0f, -lane_y(g)), glm::vec2(1.0f, 0.0f), road_lane_of(g) == 0 ? paint::Arrow::kLeft : paint::Arrow::kRight, 3.0f);
        // (a line before each boom)
        const glm::vec2 li = G(kGateIn + 2.2f, lane_y(g)), lo = G(kGateOut - 2.2f, -lane_y(g));
        for (const glm::vec2& c : { li, lo }) strip({ glm::vec3(c.x, 0, c.y - 1.35f), glm::vec3(c.x, 0, c.y + 1.35f) }, 0.25f);
    }
    return out;
}

}  // namespace vibe::gate_junction
