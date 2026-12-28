#pragma once
// The text of a road's model as it is made (sector_roads.cpp its surface, sector_roads_beside.cpp what stands beside it, sector_tunnel.cpp
// its tunnels), and where along and beside the road a thing stands.
#include "engine/road_wear.h"
#include "engine/sector_roads.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace vibe::sector_roads {

struct Text {
    struct G { std::string name, text; int n = 0; };
    std::vector<G> g;
    struct V { glm::vec3 p, n; glm::vec2 uv; };
    void tri(const char* name, V a, V b, V c) {      // (each corner with its own normal)
        const glm::vec3 m = glm::cross(b.p - a.p, c.p - a.p);
        if (glm::length(m) < 1e-6f) return;
        if (m.y < 0.0f) std::swap(b, c);
        auto it = std::find_if(g.begin(), g.end(), [&](const G& q) { return q.name == name; });
        if (it == g.end()) { g.push_back({ name, {}, 0 }); it = g.end() - 1; }
        char t[200];
        for (const V& v : { a, b, c }) { std::snprintf(t, sizeof(t), "%.3f %.3f %.3f %.4f %.4f %.4f %.2f %.2f\n", double(v.p.x), double(v.p.y), double(v.p.z), double(v.n.x), double(v.n.y), double(v.n.z), double(v.uv.x), double(v.uv.y)); it->text += t; }
        ++it->n;
    }
    void tri(const char* name, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec2 ua, glm::vec2 ub, glm::vec2 uc) {
        glm::vec3 m = glm::cross(b - a, c - a); const float l = glm::length(m);
        if (l < 1e-6f) return;
        m /= l;
        if (m.y < 0.0f) { std::swap(b, c); std::swap(ub, uc); m = -m; }
        auto it = std::find_if(g.begin(), g.end(), [&](const G& q) { return q.name == name; });
        if (it == g.end()) { g.push_back({ name, {}, 0 }); it = g.end() - 1; }
        char t[200];
        const auto one = [&](glm::vec3 p, glm::vec2 u) { std::snprintf(t, sizeof(t), "%.3f %.3f %.3f %.3f %.3f %.3f %.2f %.2f\n", double(p.x), double(p.y), double(p.z), double(m.x), double(m.y), double(m.z), double(u.x), double(u.y)); it->text += t; };
        one(a, ua); one(b, ub); one(c, uc); ++it->n;
    }
    // (a0 a1: across at the first cut, b0 b1: at the second; s0 s1 along, x0 x1 across)
    void quad(const char* name, glm::vec3 a0, glm::vec3 a1, glm::vec3 b0, glm::vec3 b1, float s0, float s1, glm::vec2 xa, glm::vec2 xb) {
        tri(name, a0, a1, b1, { s0, xa.x }, { s0, xa.y }, { s1, xb.y }); tri(name, a0, b1, b0, { s0, xa.x }, { s1, xb.y }, { s1, xb.x });
    }
    // a face of something that stands: its normal given (the reader turns the triangles to it)
    void face(const char* name, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 nrm) {
        auto it = std::find_if(g.begin(), g.end(), [&](const G& q) { return q.name == name; });
        if (it == g.end()) { g.push_back({ name, {}, 0 }); it = g.end() - 1; }
        char t[200];
        const auto one = [&](glm::vec3 p) { std::snprintf(t, sizeof(t), "%.3f %.3f %.3f %.3f %.3f %.3f 0 0\n", double(p.x), double(p.y), double(p.z), double(nrm.x), double(nrm.y), double(nrm.z)); it->text += t; };
        for (const glm::vec3& p : { a, b, c, a, c, d }) one(p);
        it->n += 2;
    }
    // a face of a curved thing: each corner with its own normal, and where on it the picture lies (m)
    void curved(const char* name, const V& a, const V& b, const V& c, const V& d) {
        auto it = std::find_if(g.begin(), g.end(), [&](const G& q) { return q.name == name; });
        if (it == g.end()) { g.push_back({ name, {}, 0 }); it = g.end() - 1; }
        char t[200];
        for (const V* v : { &a, &b, &c, &a, &c, &d }) { std::snprintf(t, sizeof(t), "%.3f %.3f %.3f %.3f %.3f %.3f %.2f %.2f\n", double(v->p.x), double(v->p.y), double(v->p.z), double(v->n.x), double(v->n.y), double(v->n.z), double(v->uv.x), double(v->uv.y)); it->text += t; }
        it->n += 2;
    }
};

// A place on the road: `edge` the road's edge there, `out` the way out from it, `on` the way along.
struct At { glm::vec3 edge; glm::vec2 out, on; float w = 0.0f, rise = 0.0f; };      // (rise: metres up a metre along, where what is put beside it follows the slope)
inline glm::vec3 put(const At& q, float out, float up, float on = 0.0f) { return glm::vec3(q.edge.x + q.out.x * out + q.on.x * on, q.edge.y + up + q.rise * on, q.edge.z + q.out.y * out + q.on.y * on); }
struct Where {
    const Line& l; std::vector<glm::vec2> m; std::vector<float> s; road_wear::Wear W;
    explicit Where(const Line& line);
    float length() const { return s.back() - l.s0; }
    At spot(float u, float e) const {      // (u: metres from the line's first point; e: 1 its right edge, -1 its left)
        u = std::clamp(u, 0.0f, length()) + l.s0;
        const size_t i = size_t(std::clamp<ptrdiff_t>(std::upper_bound(s.begin(), s.end(), u) - s.begin() - 1, 0, ptrdiff_t(l.p.size()) - 2));
        const float t = std::clamp((u - s[i]) / std::max(s[i + 1] - s[i], 1e-5f), 0.0f, 1.0f), w = glm::mix(l.w[i], l.w[i + 1], t);
        const glm::vec2 r = glm::normalize(glm::mix(m[i], m[i + 1], t)); const glm::vec3 p = glm::mix(l.p[i], l.p[i + 1], t);
        return At{ glm::vec3(p.x + r.x * e * w, p.y + W.sag(u, e * w), p.z + r.y * e * w), r * e, glm::vec2(r.y, -r.x), w };
    }
};
inline void box(Text& T, const char* name, const At& q, float out, float on, float half_out, float half_on, float y0, float y1, bool top, bool under = false) {
    const glm::vec3 a0 = put(q, out - half_out, y0, on - half_on), b0 = put(q, out + half_out, y0, on - half_on), c0 = put(q, out + half_out, y0, on + half_on), d0 = put(q, out - half_out, y0, on + half_on), up(0, y1 - y0, 0);
    const glm::vec3 o(q.out.x, 0, q.out.y), t(q.on.x, 0, q.on.y);
    T.face(name, a0, b0, b0 + up, a0 + up, -t); T.face(name, c0, d0, d0 + up, c0 + up, t); T.face(name, d0, a0, a0 + up, d0 + up, -o); T.face(name, b0, c0, c0 + up, b0 + up, o);
    if (top) T.face(name, a0 + up, b0 + up, c0 + up, d0 + up, glm::vec3(0, 1, 0));
    if (under) T.face(name, a0, b0, c0, d0, glm::vec3(0, -1, 0));
}
void beside(Text& T, const Where& at);            // sector_roads_beside.cpp
void draw_tunnels(Text& T, const Where& at);      // sector_tunnel.cpp

}  // namespace vibe::sector_roads
