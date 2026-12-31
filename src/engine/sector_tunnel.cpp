// A road's tunnel: where its mouths are, the mountain over it, its lamps and its walls (sector_tunnel.h). What it looks like: sector_tunnel_tube.cpp,
// sector_tunnel_portal.cpp.
#include "engine/sector_tunnel.h"
#include "engine/sector_tunnel_kit.h"
#include "engine/sector_roads_land.h"

namespace vibe::sector_roads {
using namespace kit;
namespace {
// The points of a stretch between two metres, ends included.
std::vector<float> rows(float a, float b, float step) {
    std::vector<float> v; const int k = std::max(1, int(std::ceil((b - a) / step)));
    for (int i = 0; i <= k; ++i) v.push_back(a + (b - a) * float(i) / float(k));
    return v;
}
// (its walls for the physics: x from the road's middle, y over its edge, z out of the mountain)
struct Portal {
    Frame F; float w;
    glm::vec3 p(float x, float y, float d) const { return F.p(x, y, d); }
    glm::vec3 n(float x, float y, float d) const { return F.d(x, y, d); }
};
Portal portal(const Where& place, float u, float f) {
    const At a = place.spot(u, 1.0f), b = place.spot(u, -1.0f);
    return { facing(0.5f * (a.edge + b.edge), f * glm::vec3(a.on.x, 0.0f, a.on.y)), a.w };
}
}  // namespace

NearTubes& near_tubes() { static NearTubes t; return t; }

bool tunnel_material(std::string_view name) { return !name.empty() && std::string_view(kTunnelLines).find("material " + std::string(name) + " ") != std::string_view::npos; }

bool bored(const Line& l, float u) { return std::any_of(l.bores.begin(), l.bores.end(), [&](const Bore& b) { return u > b.a && u < b.b; }); }

std::vector<Mouth> mouths(const Line& l) {
    std::vector<Mouth> v;
    if (l.bores.empty()) return v;
    const Where at(l);
    for (const Bore& b : l.bores) for (const bool e : { false, true }) if (e ? b.mouth_b : b.mouth_a) {
        const At p = at.spot(e ? b.b : b.a, 1.0f), q = at.spot(e ? b.b : b.a, -1.0f);
        v.push_back({ 0.5f * (p.edge + q.edge), e ? -p.on : p.on, p.w });
    }
    return v;
}

namespace {
Line cut(const Line& l, float a, float b) {      // (the piece between two metres: its own numbers go on)
    Line o = l; o.p.clear(); o.w.clear(); o.bores.clear(); o.bridges.clear(); o.rails.clear(); o.boards.clear(); o.before.reset(); o.after.reset();
    float s = 0.0f;
    const auto at = [&](size_t i, float t) { o.p.push_back(glm::mix(l.p[i - 1], l.p[i], t)); o.w.push_back(glm::mix(l.w[i - 1], l.w[i], t)); };
    for (size_t i = 1; i < l.p.size(); ++i) {
        const float d = std::max(glm::distance(l.p[i], l.p[i - 1]), 1e-5f), s1 = s + d;
        if (s1 > a + 0.05f && s < b - 0.05f) {
            if (o.p.empty()) { at(i, std::clamp((a - s) / d, 0.0f, 1.0f)); o.s0 = l.s0 + std::max(a, 0.0f); if (a > 0.0f) o.before = l.p[i - 1]; else o.before = l.before; }
            if (s1 >= b) { at(i, std::clamp((b - s) / d, 0.0f, 1.0f)); o.after = l.p[i]; } else at(i, 1.0f);
        }
        s = s1;
    }
    if (b >= s - 0.01f) o.after = l.after;
    return o;
}
}  // namespace
std::vector<Line> open_parts(const Line& l, float more) {
    if (l.bores.empty()) return { l };
    std::vector<Line> v; float from = 0.0f; const float len = l.length();
    for (const Bore& b : l.bores) { const float to = b.a <= 0.0f && !b.mouth_a ? 0.0f : b.a + more; if (to - from > 1.0f) v.push_back(cut(l, from, to)); from = b.mouth_b ? b.b - more : len; }
    if (len - from > 1.0f) v.push_back(cut(l, from, len));
    return v;
}
std::vector<Line> bored_parts(const Line& l) {
    std::vector<Line> v; const float len = l.length();
    for (const Bore& b : l.bores) if (std::min(b.b, len) - std::max(b.a, 0.0f) > 0.2f) v.push_back(cut(l, std::max(b.a, 0.0f), std::min(b.b, len)));
    return v;
}

bool portal_ground(const Mouth& m, float x, float z, float& most, float& a) {
    const glm::vec2 q(x - m.at.x, z - m.at.z); const float v = glm::dot(q, m.in); a = std::abs(q.x * m.in.y - q.y * m.in.x);
    if (v < kPortalBack || v > 60.0f || a > 40.0f) return false;
    most = kPortalTop - 0.25f - std::max(a - kPortalHalf, 0.0f) + 0.9f * std::max(v - 2.6f, 0.0f) + 0.02f * v * v;
    return true;
}

std::string tunnel_col(const Line& l) {
    std::string o; char b[200];
    if (l.bores.empty()) return o;
    const Where at(l); const float len = at.length();
    for (const Bore& q : l.bores) {
        const float from = std::max(q.a, 0.0f), to = std::min(q.b, len);
        // a lamp of the rows every 6 m, one side and the other in turn; behind a portal twice as many (sector_tunnel_tube.cpp lamps)
        for (int k = int(std::ceil((l.s0 + from) / kBay - 0.5f)); (float(k) + 0.5f) * kBay < l.s0 + to; ++k) {
            const float u = (float(k) + 0.5f) * kBay - l.s0, mouth = std::min(q.mouth_a ? u - q.a : 1e6f, q.mouth_b ? q.b - u : 1e6f); const bool bright = mouth < kBright;
            if (!bright && k % 2) continue;
            const At p = at.spot(u, (bright ? k : k / 2) % 2 ? 1.0f : -1.0f); const Frame F = lamp_at(p, 0.0f, 0.30f);
            std::snprintf(b, sizeof(b), "lightin %.2f %.2f %.2f %.2f spot %.3f %.3f %.3f 10 89\n", double(F.o.x), double(F.o.y), double(F.o.z), bright ? 0.82 : 1.25, double(F.z.x), double(F.z.y), double(F.z.z)); o += b;
        }
        const std::vector<float> u = rows(from, to, 8.0f);
        for (size_t i = 1; i < u.size(); ++i) {      // (no rain in it: boxes along the axes)
            glm::vec2 lo(1e9f), hi(-1e9f); float top = 1e9f;
            for (const float m : { u[i - 1], u[i] }) for (const float e : { -1.0f, 1.0f }) { const At p = at.spot(m, e); const glm::vec3 c = put(p, kWallOut, 0.0f); lo = glm::min(lo, glm::vec2(c.x, c.z)); hi = glm::max(hi, glm::vec2(c.x, c.z)); top = std::min(top, c.y + kTubeTop); }
            std::snprintf(b, sizeof(b), "shelter %.2f %.2f %.2f %.2f %.2f\n", double(lo.x), double(lo.y), double(hi.x), double(hi.y), double(top)); o += b;
        }
    }
    return o;
}

void tunnel_triangles(const Line& l, const std::function<glm::vec3(glm::vec3)>& to, std::vector<glm::vec3>& out) {
    if (l.bores.empty()) return;
    const Where at(l); const float len = at.length();
    const auto put_out = [&](glm::vec3 p) { out.push_back(to ? to(p) : p); };
    const auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 side) {      // (it looks to `side`)
        if (glm::dot(glm::cross(b - a, d - a), side) < 0.0f) std::swap(b, d);
        for (const glm::vec3& p : { a, b, c, a, c, d }) put_out(p);
    };
    for (const Bore& b : l.bores) {
        const std::vector<float> u = rows(std::max(b.a, 0.0f), std::min(b.b, len), 8.0f);
        for (size_t i = 1; i < u.size(); ++i) for (const float e : { -1.0f, 1.0f }) {
            const At p = at.spot(u[i - 1], e), q = at.spot(u[i], e);
            const std::vector<Rim> r = outline(p.w, 3), r2 = outline(q.w, 3);
            quad(put(p, 0.04f, -0.2f), put(q, 0.04f, -0.2f), put(q, 0.10f, kKerb), put(p, 0.10f, kKerb), dir(p, { -1, 0.3f }));
            quad(put(p, 0.10f, kKerb), put(q, 0.10f, kKerb), put(q, kWalk, kKerb), put(p, kWalk, kKerb), glm::vec3(0, 1, 0));
            for (size_t k = 1; k < r.size(); ++k) quad(put(p, r[k - 1].out, r[k - 1].up), put(q, r2[k - 1].out, r2[k - 1].up), put(q, r2[k].out, r2[k].up), put(p, r[k].out, r[k].up), dir(p, 0.5f * (r[k - 1].n + r[k].n)));
        }
        for (const bool e : { false, true }) if (e ? b.mouth_b : b.mouth_a) {      // the portal's face, and the reveal of its opening
            const Portal P = portal(at, e ? b.b : b.a, e ? 1.0f : -1.0f); const float X = P.w + kWalk, end = kPortalHalf + kPortalWing, d = 0.6f; const glm::vec3 f = P.n(0, 0, 1);
            for (const float s : { -1.0f, 1.0f }) {
                quad(P.p(s * X, -1.2f, d), P.p(s * kPortalHalf, -1.2f, d), P.p(s * kPortalHalf, kPortalTop, d), P.p(s * X, kPortalTop, d), f);
                quad(P.p(s * kPortalHalf, -1.2f, d), P.p(s * end, -1.2f, d), P.p(s * end, wall_top(end), d), P.p(s * kPortalHalf, kPortalTop, d), f);
                quad(P.p(s * X, -0.4f, d), P.p(s * X, -0.4f, 0), P.p(s * X, 3.6f, 0), P.p(s * X, 3.6f, d), P.n(-s, 0, 0));
            }
            quad(P.p(-X, 4.4f, d), P.p(X, 4.4f, d), P.p(X, kPortalTop, d), P.p(-X, kPortalTop, d), f);
        }
    }
}

}  // namespace vibe::sector_roads
