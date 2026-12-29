// THE ROAD NETWORK WHILE IT IS BEING MADE. highway.cpp keeps the network, answers questions about it (highway.h), reads it from its baked file
// (highway_roadnet.h) and builds the place packages' roads (place_roads.h). Where a level's MAIN roads run is the level's own affair: its code hands
// a planner over (`planned_by`; the city's: levels/city/code/city_roads.cpp), which lays the lines and the junctions into `of()`. It is asked only
// when the baked file does not fit the land any more, by `vibe_roadbake`, and by the tests.
//
// WHAT A PLANNER DOES: lines into `lines` (points, then finish_line), each with a name (name_road); read_road_defs() once, then build_data_roads(parent)
// after each line that packages' roads may leave; its junctions into `jns` (add_lanes for one with two lanes each way). The rest - the packages'
// mouths and bus stops, the bridges, the index - follows by itself.
#pragma once
#include "engine/highway.h"
#include "engine/place_roads.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace vibe::highway::net {

struct Line {
    std::vector<glm::vec3> p;      // centre line, y = surface height
    std::vector<float>     s;      // metres along, per point
    float                  k = 1.0f;   // its width against a highway's (highway.h add_line)
    // A FLYOVER (2026-11-30): piece i is carried OVER THE LAND on a bridge (an interchange's ramp over another
    // road). Such a piece is no road in the ground: the searches below (nearest, the baked field) do not see
    // it, so whatever road runs under it keeps its shelf, its asphalt and its markings. What drives on it asks
    // for its deck by name (deck_of).
    std::vector<uint8_t>   fly;
    // A RAMP (2026-11-30, the interchange's): its SURFACE IS A MESH from end to end - a sheet of asphalt with
    // its own lines where it is on the ground (`sheet`, Span::kind 3), a deck where it flies. In the ground it
    // is a SHELF ONLY - level gravel, never asphalt or paint - and has no sign of its own (bake_field). (Tried and
    // dropped: its own signed distance - bands of asphalt in every gore; texels at a change of sign written "far" -
    // the shelf went from under the sheets.) And it YIELDS: within kMainFirst metres of a road that is
    // not a ramp, that road has the texel (and `nearest`'s answer) - so the road's own shelf, asphalt and paint
    // are untouched where a ramp leaves or joins it. Why: the field holds one road per 4 m texel and is read
    // bilinearly; two roads that come near each other smeared into one another (paint in chevrons, asphalt in
    // stair steps, seen at every fork of the interchange).
    bool                   ramp = false;
    // The line BEGINS SQUARE (the south highway, which begins between two ramps): nothing before its first point
    // is its. Without this a line's end is round, and past it the two sides' signed distances meet along the
    // line's own extension - the shader read a road's middle there: a zigzag band of asphalt with centre dashes
    // ran on from the highway's end through the gore.
    bool                   square0 = false;
    // Written into the field with its sign turned (bake_field): the south highway, so that the side of it the
    // ramps lie on has the sign that side of the course has. (The shader's blend between two texels of opposite
    // signs passes through zero and reads as a road's middle: between the highway's east side and a ramp's shelf
    // beside it that drew a band of asphalt.)
    bool                   flip = false;
    std::vector<uint8_t>   sheet;
    // A ramp on the shoulder of a road (city_roads.cpp build_interchange): per point which side that road is on (x: +1 the
    // left normal's (-t.y, t.x), -1 the other), how far the sheet lies in that road's slope there (y: 1 all of it, 0 its own crown)
    // and the metres to that road's centre line (z).
    std::vector<glm::vec3> lean;
};

// kind: 0 a bridge over water; 1 a flyover; 2 a SLIP LANE - a ramp where it runs beside a road, on that road's
// own level shoulder: a sheet of asphalt laid there (bridges.cpp), not a road in the ground (the field holds one
// road per 4 m texel: two side by side came out as stair-stepped edges and tangled paint); 3 a COVER - the same
// sheet over a ramp that IS in the ground, for the metres where it parts from the road and the field is still
// unsure whose texels are whose. land: not a road in the ground (kinds 1, 2).
struct Span { uint32_t li; float a, b; bool land = false; int kind = 0; };      // (land: a flyover, not a bridge over water)
struct NamedRoad { std::string id; int line; };
struct PkgRoad { int line; float end_width; std::string id; bool own_mouth; float mouth = 0.0f; int lanes = 1; };
struct RoadDef { std::string pkg; place_roads::AccessRoad r; };
struct StopDef { std::string pkg; place_roads::BusStop b; };

constexpr float kLaneWidth = 2.0f / kPaved;         // 4 m of asphalt
constexpr float kQuarryS0 = 90000.0f;
constexpr const char* kCircuitFile="asset:world/northbank.track";

struct Net {      // (what each is: where highway.cpp declares its g_...)
    std::vector<Line>& lines;
    std::vector<Span>& fly_spans;
    int& junction;
    glm::vec4& tightest;
    int& depot_road;
    std::vector<NamedRoad>& named;
    glm::vec3& lane_end;
    glm::vec3& lane_end_dir;
    Junction& jn;
    float& south_len;
    glm::vec4& south_info;
    int& far_plain;
    std::vector<Junction>& jns;
    float (&ix_len)[4];
    int (&ix_line)[4];
    int &tower_road, &hospital_road, &shoreside_road;
    std::vector<glm::vec2>& south_pts;
    std::vector<float>& south_hs;
    int& quarry_road;
    glm::vec2& mine_stop;
    bool& mine_stop_on;
    bool& mine_stop_bay;
    glm::vec3& quarry_T;
    glm::vec2& quarry_out;
    int &power_road, &road_count, &track_loop, &track_access, &track_pit;
    glm::vec3& track_T;
    glm::vec2& track_out;
    int& hill_track;
    bool& pull_on;
    glm::vec2& pull_c;
    glm::vec2& pull_along;
    glm::vec2& pull_out;
    glm::vec3& hill_T;
    glm::vec2& hill_out;
    float& hill_km;
};

Net& of();
using Planner = void (*)(float water_level);
void planned_by(Planner p);

void name_road(const std::string& id, int line);
void read_road_defs();                                            // the place packages' roads files
void build_data_roads(const std::string& parent, float wl);       // ... those that leave `parent`
void add_lanes(const Junction& J, bool gates = true);

inline float sstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline void finish_line(Line& L, float s0) {
    L.s.resize(L.p.size());
    float s = s0;
    for (size_t i = 0; i < L.p.size(); ++i) {
        if (i) s += glm::distance(glm::vec2(L.p[i].x, L.p[i].z), glm::vec2(L.p[i - 1].x, L.p[i - 1].z));
        L.s[i] = s;
    }
}

// A running mean over +-r points, `passes` times (the ends keep their place).
template <typename T>
void smooth(std::vector<T>& v, int r, int passes) {
    const int n = int(v.size());
    if (n < 3) return;
    std::vector<T> tmp(v.size());
    for (int p = 0; p < passes; ++p) {
        for (int i = 0; i < n; ++i) {
            const int rr = std::min({ r, i, n - 1 - i });          // (the window shrinks toward the ends)
            T acc = v[size_t(i)];
            for (int k = 1; k <= rr; ++k) acc += v[size_t(i - k)] + v[size_t(i + k)];
            tmp[size_t(i)] = acc / float(2 * rr + 1);
        }
        v.swap(tmp);
    }
}

// A DRAWN ROAD'S PLAN (2026-12-11, the junctions round): a smooth curve through its points, about `step` metres a
// point. A Catmull-Rom curve - except that the first `n_square` points are the road's SQUARE stretch off the road it
// leaves: there the curve's way is `out` (the square's own way), so the stretch between them is a straight line and
// the bend after the last of them begins ON that line, tangent to it. (As a plain Catmull-Rom the way at the last
// square point was the chord to the first `via`: the "square" stretch was a bend already, a kink at the mouth and an
// S where the via lay to the side - the mall's and Shoreside's mouths.) Every point keeps its tangent's length, so
// the curve is as round as before beyond the square stretch.
inline std::vector<glm::vec2> curve_through(const std::vector<glm::vec2>& c, size_t n_square, glm::vec2 out, float step) {
    std::vector<glm::vec2> pl;
    if (c.size() < 2) return c;
    auto C = [&](long i) { return c[size_t(std::clamp(i, 0L, long(c.size()) - 1))]; };
    auto tan_at = [&](long i) {
        const glm::vec2 m = 0.5f * (C(i + 1) - C(i - 1));
        return size_t(i) < n_square ? out * glm::length(m) : m;
    };
    for (long i = 0; i + 1 < long(c.size()); ++i) {
        const glm::vec2 p1 = C(i), p2 = C(i + 1), m1 = tan_at(i), m2 = tan_at(i + 1);
        const int n = std::max(1, int(std::ceil(glm::distance(p1, p2) / step)));
        for (int k = 0; k < n; ++k) {
            const float t = float(k) / float(n), t2 = t * t, t3 = t2 * t;
            pl.push_back((2.0f * t3 - 3.0f * t2 + 1.0f) * p1 + (t3 - 2.0f * t2 + t) * m1 + (-2.0f * t3 + 3.0f * t2) * p2 + (t3 - t2) * m2);
        }
    }
    pl.push_back(c.back());
    return pl;
}

// Points `step` apart along a polyline.
inline std::vector<glm::vec2> resample(const std::vector<glm::vec2>& in, float step) {
    std::vector<glm::vec2> out;
    if (in.size() < 2) return out;
    out.push_back(in[0]);
    float carry = 0.0f;
    for (size_t i = 0; i + 1 < in.size(); ++i) {
        const glm::vec2 a = in[i], b = in[i + 1];
        const float len = glm::distance(a, b);
        float t = step - carry;
        while (t <= len) { out.push_back(glm::mix(a, b, t / std::max(len, 1e-6f))); t += step; }
        carry = len - (t - step);
    }
    return out;
}

// A closed curve's values smoothed (running mean over +-r, `passes` times), cyclically.
template <typename T>
void smooth_loop(std::vector<T>& v, int r, int passes) {
    const int n = int(v.size());
    if (n < 2 * r + 2) return;
    std::vector<T> tmp(v.size());
    for (int p = 0; p < passes; ++p) {
        for (int i = 0; i < n; ++i) {
            T acc = v[size_t(i)];
            for (int k = 1; k <= r; ++k) acc += v[size_t((i - k + n) % n)] + v[size_t((i + k) % n)];
            tmp[size_t(i)] = acc / float(2 * r + 1);
        }
        v.swap(tmp);
    }
}
// Points `step` apart round a closed polyline (the last joins the first).
inline std::vector<glm::vec2> resample_loop(const std::vector<glm::vec2>& in, float step) {
    std::vector<glm::vec2> closed = in;
    closed.push_back(in.front());
    float len = 0.0f;
    for (size_t i = 0; i + 1 < closed.size(); ++i) len += glm::distance(closed[i], closed[i + 1]);
    const int n = std::max(8, int(std::round(len / step)));
    std::vector<glm::vec2> out = resample(closed, len / float(n));
    while (int(out.size()) > n) out.pop_back();                    // (the closing point is the first again)
    return out;
}
struct LineAt { glm::vec2 p{0.0f}, t{1.0f, 0.0f}; float h = 0.0f; };
inline LineAt line_at(const Line& L, float s) {
    LineAt r;
    const size_t n = L.p.size();
    if (n < 2) return r;
    size_t i = size_t(std::upper_bound(L.s.begin(), L.s.end(), s) - L.s.begin());
    i = std::clamp<size_t>(i, 1, n - 1);
    const float f = std::clamp((s - L.s[i - 1]) / std::max(L.s[i] - L.s[i - 1], 1e-4f), 0.0f, 1.0f);
    const glm::vec3 q = glm::mix(L.p[i - 1], L.p[i], f);
    r.p = glm::vec2(q.x, q.z); r.h = q.y;
    r.t = glm::normalize(glm::vec2(L.p[i].x - L.p[i - 1].x, L.p[i].z - L.p[i - 1].z));
    return r;
}

}  // namespace vibe::highway::net
