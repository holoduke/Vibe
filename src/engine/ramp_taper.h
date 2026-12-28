#pragma once
// THE TAPER AT A SLIP LANE'S END (2026-12-12, agent "exits"; docs/ARCHITECTURE.md "Exits and junctions: the standard").
// The owner: "a driver must be able to see where an exit starts". A ramp of the interchange begins and ends as a lane
// on the shoulder of the road it leaves or joins (city_roads.cpp build_interchange: its centre line 5.8 m out, 4.6 m of
// asphalt), and its sheet began SQUARE: a lane 2.6 m wider than the road, there at once at full width. A slip lane opens
// and closes over a taper: over the first kLen metres from such an end the lane's OUTER edge runs from the road's own
// edge line out to the lane's full width, so the road's edge line goes over into the lane's without a jump.
// This is the plan only - no engine types (tests/test_road_decks.cpp [taper]). Three users keep in step through it:
// the sheet's mesh (vk_engine/places/bridges.cpp), its outer edge line (engine/road_paint.cpp -> home.paint) and the
// junction check (engine/junction_check.cpp: a slip lane without its taper breaks a limit).
// The ramp's LINE does not move (the cars' lanes, the shelf and the bake are as they were): only what is paved and painted.
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace vibe::ramp_taper {

constexpr float kLen     = 50.0f;       // the taper's length (m): 2.2 m of width, 1 in 23
constexpr float kEdgeIn  = 0.26f;       // an edge line's middle this far inside the asphalt's edge (road_paint.cpp)
constexpr float kRoadLine = 3.75f;      // a highway's own edge line from its centre line, in the road's measure (x its width class): as the ground's shader paints it (road_field.glsl rm_hw_asphalt - keep in step)
constexpr float kBeside  = 0.3f;        // the ramp's end lies ON a road's paving while less ground than this lies between the two
constexpr float kMinHalf = 0.15f;       // the sheet's outer half is never narrower (its tip: the inner half and this)

// A road the ramp may run beside: its centre line on the plan, its asphalt's half width (m) and its width class.
struct Road { const std::vector<glm::vec2>* p; float half; float k; };

// One end of a ramp that is a slip lane on a road: which road, and on which hand of the ramp it lies (+1: on the side
// its left normal (-t.y, t.x) points to; the lane's outer edge is the other side). `on` false: no taper at this end
// (it ends on no road's paving, or end to end with it - the two lanes that become the south highway).
struct End { bool on = false; int road = -1; float side = 0.0f; };

// A MERGE (2026-12-25): the end of a ramp that becomes one of a road's two LANES (R1 and R4 where the south highway
// begins: 14 m of each lie on the highway, 3.15 m from its centre line). There the ramp's outer line runs in to the
// highway's own edge line and its inner one to the highway's centre line - they ended 1.4 m beside the one and 1.1 m
// beside the other, a step in every line - and the sheet lies as the highway does (its fall counted from the highway's
// crown, not the lane's own: the inner edge lay under the ground). `side`: as End, `d`: the ramp's line from the road's.
struct Merge { bool on = false; int road = -1; float side = 0.0f, d = 0.0f; };
constexpr float kMergeOn   = 14.0f;     // the metres that lie on the road (city_roads.cpp build_interchange)
constexpr float kMergeLine = 34.0f;     // the lines run in over this much before them
constexpr float kMergeFall = 12.0f;     // ... and the sheet's fall goes over in this

namespace detail {
struct Foot { float d = 1e30f; glm::vec2 p{0.0f}; bool inside = false; };
inline Foot foot(const std::vector<glm::vec2>& L, glm::vec2 q) {
    Foot f;
    for (size_t i = 0; i + 1 < L.size(); ++i) {
        const glm::vec2 a = L[i], ab = L[i + 1] - a;
        const float l2 = glm::dot(ab, ab);
        if (l2 < 1e-8f) continue;
        const float t = glm::dot(q - a, ab) / l2, tc = std::clamp(t, 0.0f, 1.0f);
        const glm::vec2 c = a + ab * tc;
        const float d = glm::distance(q, c);
        if (d < f.d) { f.d = d; f.p = c; f.inside = !((i == 0 && t < 0.0f) || (i + 2 == L.size() && t > 1.0f)); }
    }
    return f;
}
}  // namespace detail

// The end of `ramp` (its first point, or with at_end its last; `half` its asphalt's half width): a slip lane's when
// it lies on a road's paving beside it AND still does kLen / 2 further along (a lane, not a crossing).
inline End find_end(const std::vector<glm::vec2>& ramp, bool at_end, float half, const std::vector<Road>& roads) {
    End e;
    if (ramp.size() < 4) return e;
    const size_t i0 = at_end ? ramp.size() - 1 : 0, i1 = at_end ? ramp.size() - 2 : 1;
    const glm::vec2 q = ramp[i0], t = glm::normalize(ramp[i1] - ramp[i0]) * (at_end ? -1.0f : 1.0f);      // (t: the way the points run)
    float best = kBeside;
    for (size_t r = 0; r < roads.size(); ++r) {
        if (!roads[r].p || roads[r].p->size() < 2) continue;
        const detail::Foot f = detail::foot(*roads[r].p, q);
        if (!f.inside) continue;
        const float gap = f.d - half - roads[r].half;
        if (gap >= best) continue;
        if (f.d + half < roads[r].half + 1.0f) continue;          // (a lane OF that road, not one beside it: the two that become the south highway)
        // (still beside it half a taper on)
        float run = 0.0f; size_t k = i0;
        while (run < 0.5f * kLen && (at_end ? k > 0 : k + 1 < ramp.size())) { const size_t n = at_end ? k - 1 : k + 1; run += glm::distance(ramp[k], ramp[n]); k = n; }
        const detail::Foot g = detail::foot(*roads[r].p, ramp[k]);
        if (!g.inside || g.d - half - roads[r].half >= kBeside) continue;
        best = gap; e.on = true; e.road = int(r);
        e.side = glm::dot(f.p - q, glm::vec2(-t.y, t.x)) > 0.0f ? 1.0f : -1.0f;
    }
    return e;
}

inline Merge find_merge(const std::vector<glm::vec2>& ramp, bool at_end, float half, const std::vector<Road>& roads) {
    Merge m;
    if (ramp.size() < 4) return m;
    const glm::vec2 q = at_end ? ramp.back() : ramp.front();
    const glm::vec2 t = glm::normalize(at_end ? ramp.back() - ramp[ramp.size() - 2] : ramp[1] - ramp[0]);
    for (size_t r = 0; r < roads.size(); ++r) {
        if (!roads[r].p || roads[r].p->size() < 2) continue;
        const detail::Foot f = detail::foot(*roads[r].p, q);
        if (!f.inside || f.d + half >= roads[r].half + 1.0f || f.d < 0.5f || (m.on && f.d >= m.d)) continue;
        m.on = true; m.road = int(r); m.d = f.d;
        m.side = glm::dot(f.p - q, glm::vec2(-t.y, t.x)) > 0.0f ? 1.0f : -1.0f;
    }
    return m;
}

// The outer EDGE LINE's middle, measured from the ramp's centre line toward its outer side, `u` metres from the end
// (along the ramp), where the ramp's centre line lies `d` metres from the road's: from the road's own edge line at the
// end to kEdgeIn inside the lane's full width at kLen.
inline float line_off(float u, float d, float half, const Road& road) {
    const float full = half - kEdgeIn;
    if (u >= kLen) return full;
    const float tip = (std::min)(kRoadLine * road.k - d, full);
    return tip + (full - tip) * std::clamp(u / kLen, 0.0f, 1.0f);
}
// The sheet's outer half width there: the asphalt runs kEdgeIn beyond the line, as everywhere.
inline float outer_half(float u, float d, float half, const Road& road) {
    return std::clamp(line_off(u, d, half, road) + kEdgeIn, kMinHalf, half);
}

// Metres along a polyline of the point of it nearest q, and the polyline's length.
inline float along(const std::vector<glm::vec2>& L, glm::vec2 q, float* length = nullptr) {
    float best = 1e30f, at = 0.0f, run = 0.0f;
    for (size_t i = 0; i + 1 < L.size(); ++i) {
        const glm::vec2 a = L[i], ab = L[i + 1] - a;
        const float l2 = glm::dot(ab, ab), l = std::sqrt(l2);
        if (l2 > 1e-8f) {
            const float tc = std::clamp(glm::dot(q - a, ab) / l2, 0.0f, 1.0f);
            const float d = glm::distance(q, a + ab * tc);
            if (d < best) { best = d; at = run + l * tc; }
        }
        run += l;
    }
    if (length) *length = run;
    return at;
}

// A ramp's two ends at once, and the outer half width of its sheet / the outer line's offset at any point of it.
struct Ramp {
    std::vector<glm::vec2> p;
    float half = 0.0f, len = 0.0f;
    std::vector<Road> roads;
    End end[2];
    Merge merge[2];
    // `side`: -1 / +1 as the sheet's two halves are named (toward the left normal: +1). The half width there.
    float half_at(glm::vec2 q, float side) const { float l = 0.0f; return edge(q, side, false, l); }
    // ... and the edge line's offset on that side (from the centre line, toward that side); `tapered`: within a taper
    float line_at(glm::vec2 q, float side, bool* tapered = nullptr) const {
        float l = half - kEdgeIn;
        const float h = edge(q, side, true, l);
        for (int e = 0; e < 2; ++e) {
            if (!merge[e].on) continue;
            const float s = along(p, q), u = (e == 0 ? s : len - s) - kMergeOn;
            if (u >= kMergeLine) continue;
            const Road& R = roads[size_t(merge[e].road)];
            const float at = merge[e].side == side ? merge[e].d - 0.10f : kRoadLine * R.k - merge[e].d;      // (10 cm off the centre: the two ramps' lines there are a double one)
            const float f = std::clamp(u / kMergeLine, 0.0f, 1.0f);
            if (tapered) *tapered = true;
            return glm::mix(at, l, f * f * (3.0f - 2.0f * f));
        }
        if (tapered) *tapered = h < half || l < half - kEdgeIn;
        return l;
    }
    // How far the sheet lies as the road it merges into (0 its own fall .. 1 the road's); m: that merge, u: metres from its end.
    float merged(glm::vec2 q, Merge& m, float& u) const {
        for (int e = 0; e < 2; ++e) {
            if (!merge[e].on) continue;
            const float s = along(p, q);
            u = e == 0 ? s : len - s;
            if (u >= kMergeOn + kMergeFall) continue;
            m = merge[e];
            return 1.0f - std::clamp((u - kMergeOn) / kMergeFall, 0.0f, 1.0f);
        }
        return 0.0f;
    }
private:
    float edge(glm::vec2 q, float side, bool want_line, float& line) const {
        const float s = along(p, q);
        for (int e = 0; e < 2; ++e) {
            if (!end[e].on || end[e].side != -side) continue;
            const float u = e == 0 ? s : len - s;
            if (u >= kLen) continue;
            const Road& R = roads[size_t(end[e].road)];
            const float d = detail::foot(*R.p, q).d;
            if (want_line) line = line_off(u, d, half, R);
            return outer_half(u, d, half, R);
        }
        return half;
    }
};
inline Ramp make(const std::vector<glm::vec2>& ramp, float half, const std::vector<Road>& roads) {
    Ramp R; R.p = ramp; R.half = half; R.roads = roads;
    along(ramp, ramp.empty() ? glm::vec2(0.0f) : ramp[0], &R.len);
    R.end[0] = find_end(ramp, false, half, roads);
    R.end[1] = find_end(ramp, true, half, roads);
    for (int e = 0; e < 2; ++e) if (!R.end[e].on) R.merge[e] = find_merge(ramp, e == 1, half, roads);
    return R;
}

}  // namespace vibe::ramp_taper
