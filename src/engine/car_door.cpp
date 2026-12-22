// THE FRONT DOORS AS SOLID THINGS (car_door.h).
#include "engine/car_door.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace vibe::car_door {
namespace {

constexpr float kCell = 0.01f;            // the maps' cell
constexpr float kSkin = 0.055f;           // the door's thickness where the model has no lining
constexpr float kNone = -1.0f;

struct Tri { size_t group, at; glm::vec3 a, b, c; };
glm::vec3 mid(const Tri& t) { return (t.a + t.b + t.c) / 3.0f; }
glm::vec3 face(const Tri& t) { return 0.5f * glm::cross(t.b - t.a, t.c - t.a); }

// Triangles that share a corner's place, as one thing (a pane, a lining).
struct Pieces {
    std::vector<int> up;
    int root(int i) { while (up[size_t(i)] != i) { up[size_t(i)] = up[size_t(up[size_t(i)])]; i = up[size_t(i)]; } return i; }
    explicit Pieces(const std::vector<Tri>& t) : up(t.size()) {
        std::unordered_map<uint64_t, int> at;
        at.reserve(t.size() * 2);
        for (size_t i = 0; i < t.size(); ++i) {
            up[i] = int(i);
            for (const glm::vec3& p : { t[i].a, t[i].b, t[i].c }) {
                const auto q = [](float v) { return uint64_t(int64_t(std::lround(v * 2000.0f)) + (1 << 20)) & 0x1FFFFF; };
                const uint64_t k = q(p.x) | (q(p.y) << 21) | (q(p.z) << 42);
                const auto [it, fresh] = at.emplace(k, int(i));
                if (!fresh) up[size_t(root(int(i)))] = root(it->second);
            }
        }
    }
};

// The skin (furthest out) and the lining (furthest in) over the door's side, seen from the side.
struct Maps {
    int nz = 0, ny = 0; float z0 = 0.0f, y0 = 0.0f;
    std::vector<float> out, in;
    float& o(int i, int j) { return out[size_t(j) * size_t(nz) + size_t(i)]; }
    float& n(int i, int j) { return in[size_t(j) * size_t(nz) + size_t(i)]; }
    void draw(const Tri& t) {
        const glm::vec3 p[3] = { t.a, t.b, t.c };
        const bool inward = face(t).x * mid(t).x < 0.0f;      // (only a face toward the cabin is a lining)
        const float area = (p[1].z - p[0].z) * (p[2].y - p[0].y) - (p[2].z - p[0].z) * (p[1].y - p[0].y);
        if (std::abs(area) < 1e-9f) return;
        const auto lo = [&](float a, float b, float c, float base, int n) { return std::clamp(int(std::floor((std::min({ a, b, c }) - base) / kCell)), 0, n); };
        const auto hi = [&](float a, float b, float c, float base, int n) { return std::clamp(int(std::ceil((std::max({ a, b, c }) - base) / kCell)), 0, n); };
        for (int j = lo(p[0].y, p[1].y, p[2].y, y0, ny); j < hi(p[0].y, p[1].y, p[2].y, y0, ny); ++j)
            for (int i = lo(p[0].z, p[1].z, p[2].z, z0, nz); i < hi(p[0].z, p[1].z, p[2].z, z0, nz); ++i) {
                const float z = z0 + (float(i) + 0.5f) * kCell, y = y0 + (float(j) + 0.5f) * kCell;
                const float w1 = ((z - p[0].z) * (p[2].y - p[0].y) - (p[2].z - p[0].z) * (y - p[0].y)) / area;
                const float w2 = ((p[1].z - p[0].z) * (y - p[0].y) - (z - p[0].z) * (p[1].y - p[0].y)) / area;
                if (w1 < -1e-4f || w2 < -1e-4f || w1 + w2 > 1.0001f) continue;
                const float x = std::abs(p[0].x + (p[1].x - p[0].x) * w1 + (p[2].x - p[0].x) * w2);
                float& a = o(i, j); float& b = n(i, j);
                a = a == kNone ? x : std::max(a, x);
                if (inward) b = b == kNone ? x : std::min(b, x);
            }
    }
};

game::LevelMesh& mesh_of(std::vector<game::MeshGroup>& to, const std::vector<game::MeshGroup>& like, const std::string& name) {
    for (auto& g : to) if (g.name == name) return g.mesh;
    game::MeshGroup g;
    for (const auto& l : like) if (l.name == name) { g = l; break; }
    g.name = name; g.mesh.verts.clear(); g.mesh.idx.clear();
    to.push_back(std::move(g));
    return to.back().mesh;
}
// (a quad turned to face `n`; nothing when it has no area)
int quad(game::LevelMesh& m, std::array<glm::vec3, 4> q, glm::vec3 n) {
    const glm::vec3 f = glm::cross(q[2] - q[0], q[3] - q[1]);
    if (glm::length(f) < 1e-7f) return 0;
    if (glm::dot(f, n) < 0.0f) std::swap(q[1], q[3]);
    const glm::vec3 nn = glm::normalize(glm::dot(f, n) < 0.0f ? -f : f);
    const uint32_t o = uint32_t(m.verts.size());
    for (const glm::vec3& p : q) { game::LevelVertex v{}; v.p = p; v.n = nn; v.u = p.x + p.z; v.v = p.y; m.verts.push_back(v); }
    int made = 0;
    for (const auto& t : { std::array<uint32_t, 3>{ 0, 1, 2 }, std::array<uint32_t, 3>{ 0, 2, 3 } }) {
        if (glm::length(glm::cross(q[t[1]] - q[t[0]], q[t[2]] - q[t[0]])) < 1e-8f) continue;
        m.idx.insert(m.idx.end(), { o + t[0], o + t[1], o + t[2] }); ++made;
    }
    return made;
}

}  // namespace

Box box_of(const car_damage::Shape& s) { return { std::abs(s.seat.x) + 0.30f, 0.30f, 2.4f, s.seat.z - 1.05f, s.seat.z + 0.50f }; }

Report take(std::vector<game::MeshGroup>& body, const car_damage::Shape& s, const std::function<bool(const std::string&)>& is_glass,
            std::vector<game::MeshGroup> door[2]) {
    Report r;
    const Box B = box_of(s);
    std::vector<std::vector<uint8_t>> to(body.size());      // (each triangle: 0 the car's, 1 the left door's, 2 the right's)
    std::vector<uint8_t> glass(body.size());
    for (size_t g = 0; g < body.size(); ++g) { to[g].assign(body[g].mesh.idx.size() / 3, 0); glass[g] = is_glass(body[g].name) ? 1 : 0; }

    struct Edge { std::vector<glm::vec3> out, in; glm::vec3 n; };
    std::vector<Edge> edges[2];
    std::string skin_name[2], lining_name[2];

    for (int sd = 0; sd < 2; ++sd) {
        const float sg = sd == 0 ? -1.0f : 1.0f;
        std::vector<Tri> pane, solid;      // (this side's glass and the rest, near the door)
        const auto collect = [&](bool panes) {
          solid.clear();
          for (size_t g = 0; g < body.size(); ++g) {
            if (glass[g] && !panes) continue;
            const auto& m = body[g].mesh;
            for (size_t t = 0; t < to[g].size(); ++t) {
                const Tri q{ g, t, m.verts[m.idx[3 * t]].p, m.verts[m.idx[3 * t + 1]].p, m.verts[m.idx[3 * t + 2]].p };
                const glm::vec3 c = mid(q);
                if (c.x * sg < 0.25f) { if (!glass[g] || c.x * sg < 0.0f) continue; }
                if (glass[g]) pane.push_back(q);
                else if (c.x * sg > B.x - 0.10f && c.y > B.y0 && c.y < B.y1 && c.z > B.z0 && c.z < B.z1) {
                    if (c.x * sg > B.x && car_damage::piece_of(s, c) != sd + 1) continue;      // (a mirror)
                    solid.push_back(q);
                }
            }
          }
        };
        collect(true);
        // THE WINDOW: whole panes that lie in the door's length, never cut lengthwise.
        std::vector<uint8_t> mine(pane.size(), 0);
        if (!pane.empty()) {
            Pieces ps(pane);
            struct Sum { float all = 0.0f, in = 0.0f, side = 0.0f, xmin = 1e9f; };
            std::unordered_map<int, Sum> sum;
            for (size_t i = 0; i < pane.size(); ++i) {
                const glm::vec3 c = mid(pane[i]), f = face(pane[i]);
                Sum& u = sum[ps.root(int(i))];
                const float a = glm::length(f);
                u.all += a; if (c.z > B.z0 - 0.02f && c.z < B.z1 + 0.02f) u.in += a;
                u.side += std::abs(f.x);
                for (const glm::vec3& p : { pane[i].a, pane[i].b, pane[i].c }) u.xmin = std::min(u.xmin, p.x * sg);
            }
            for (size_t i = 0; i < pane.size(); ++i) {
                const Sum& u = sum[ps.root(int(i))];
                const glm::vec3 c = mid(pane[i]);
                const bool whole = u.in > 0.85f * u.all && u.side > 0.45f * u.all && u.xmin > 0.25f;
                mine[i] = whole || car_damage::piece_of(s, c) == sd + 1;
            }
        }
        // THE WAIST: the window's lower edge along the door.
        constexpr int kW = 16;
        std::array<float, kW> waist; waist.fill(1e9f);
        const auto bin = [&](float z) { return std::clamp(int((z - B.z0) / (B.z1 - B.z0) * float(kW)), 0, kW - 1); };
        for (size_t i = 0; i < pane.size(); ++i) if (mine[i]) {
            for (const auto& [p, q] : { std::pair{ pane[i].a, pane[i].b }, std::pair{ pane[i].b, pane[i].c }, std::pair{ pane[i].c, pane[i].a } })
                for (int k = 0; k <= 8; ++k) { const glm::vec3 e = p + (q - p) * (float(k) / 8.0f); float& w = waist[size_t(bin(e.z))]; w = std::min(w, e.y); }
        }
        bool any = std::any_of(waist.begin(), waist.end(), [](float w) { return w < 1e8f; });
        Maps M;
        M.z0 = B.z0; M.y0 = B.y0; M.nz = int(std::lround((B.z1 - B.z0) / kCell)); M.ny = int(std::lround((B.y1 - B.y0) / kCell));
        const auto wipe = [&] { M.out.assign(size_t(M.nz) * size_t(M.ny), kNone); M.in = M.out; };
        if (!any) {
            // (no glass in the door: the open window is the first gap in the skin over the seat's height; none - an open car - no waist)
            wipe();
            for (const Tri& t : solid) if (mid(t).x * sg > B.x) M.draw(t);
            for (int k = 0; k < kW; ++k) {
                const int i = std::clamp(int((float(k) + 0.5f) / float(kW) * float(M.nz)), 0, M.nz - 1);
                int top = -1;
                for (int j = 0; j + 8 < M.ny; ++j) {
                    if (M.o(i, j) != kNone) { top = j; continue; }
                    if (top < 20 || j != top + 1) continue;
                    bool gap = true, over = false;
                    for (int q = j; q < j + 8; ++q) gap &= M.o(i, q) == kNone;
                    for (int q = j + 8; q < M.ny; ++q) over |= M.o(i, q) != kNone;
                    if (gap && over) { waist[size_t(k)] = B.y0 + float(j) * kCell; break; }
                }
            }
            any = std::any_of(waist.begin(), waist.end(), [](float w) { return w < 1e8f; });
        }
        if (any) {      // (past the window's ends: as at its nearest end)
            for (int k = 1; k < kW; ++k) if (waist[size_t(k)] > 1e8f) waist[size_t(k)] = waist[size_t(k - 1)];
            for (int k = kW - 2; k >= 0; --k) if (waist[size_t(k)] > 1e8f) waist[size_t(k)] = waist[size_t(k + 1)];
            // (a pane's end that is cut off slanting has its lowest point higher up: no steps over 6 cm from its neighbour toward the middle)
            for (int k = kW / 2 + 1; k < kW; ++k) waist[size_t(k)] = std::min(waist[size_t(k)], waist[size_t(k - 1)] + 0.02f);
            for (int k = kW / 2 - 1; k >= 0; --k) waist[size_t(k)] = std::min(waist[size_t(k)], waist[size_t(k + 1)] + 0.02f);
        }
        const auto waist_at = [&](float z) {
            if (!any) return B.y1;
            const float f = std::clamp((z - B.z0) / (B.z1 - B.z0) * float(kW) - 0.5f, 0.0f, float(kW - 1));
            const int k = std::min(int(f), kW - 2);
            return waist[size_t(k)] + (waist[size_t(k + 1)] - waist[size_t(k)]) * (f - float(k));
        };
        if (any) {      // (what crosses the waist is cut there, or a long piece of a frame would go with the door)
            const auto over = [&](const glm::vec3& p) { return p.y - (waist_at(p.z) + 0.012f); };
            std::vector<std::vector<size_t>> cut(body.size());
            for (const Tri& t : solid) {
                const float a = over(t.a), b = over(t.b), c = over(t.c);
                if (std::max({ a, b, c }) > 0.004f && std::min({ a, b, c }) < -0.004f) cut[t.group].push_back(t.at);
            }
            for (size_t g = 0; g < body.size(); ++g) for (size_t t : cut[g]) {
                auto& m = body[g].mesh;
                const uint32_t ix[3] = { m.idx[3 * t], m.idx[3 * t + 1], m.idx[3 * t + 2] };
                std::vector<uint32_t> hi, lo;
                for (int k = 0; k < 3; ++k) {
                    const game::LevelVertex p = m.verts[ix[k]], q = m.verts[ix[(k + 1) % 3]];
                    const float a = over(p.p), b = over(q.p);
                    (a >= 0.0f ? hi : lo).push_back(ix[k]);
                    if ((a >= 0.0f) == (b >= 0.0f)) continue;
                    const float f = a / (a - b);
                    game::LevelVertex v; v.p = p.p + (q.p - p.p) * f; v.u = p.u + (q.u - p.u) * f; v.v = p.v + (q.v - p.v) * f;
                    const glm::vec3 n = p.n + (q.n - p.n) * f; v.n = glm::length(n) > 1e-4f ? glm::normalize(n) : p.n;
                    hi.push_back(uint32_t(m.verts.size())); lo.push_back(uint32_t(m.verts.size())); m.verts.push_back(v);
                }
                bool first = true;
                for (const auto* poly : { &hi, &lo }) for (size_t k = 1; k + 1 < poly->size(); ++k) {
                    const uint32_t n[3] = { (*poly)[0], (*poly)[k], (*poly)[k + 1] };
                    if (first) { for (int q = 0; q < 3; ++q) m.idx[3 * t + size_t(q)] = n[q]; first = false; }
                    else { m.idx.insert(m.idx.end(), n, n + 3); to[g].push_back(to[g][t]); ++r.cut[sd]; }
                }
            }
            collect(false);
        }
        // THE LINING: in the box, or a sheet just inside its inner side.
        wipe();
        std::vector<Tri> own;
        for (const Tri& t : solid) {
            const glm::vec3 c = mid(t);
            if (c.x * sg <= B.x) continue;
            if (c.y > waist_at(c.z) + 0.012f) { ++r.kept[sd]; r.top[sd] = std::max({ r.top[sd], t.a.y, t.b.y, t.c.y }); continue; }
            r.top[sd] = std::max({ r.top[sd], t.a.y, t.b.y, t.c.y });
            own.push_back(t);
        }
        if (own.empty()) continue;
        const auto lined = [&] {      // (the share of the door's side with something at least 2 cm behind the skin)
            for (const Tri& t : own) if (std::abs(face(t).x) > 0.3f * glm::length(face(t))) M.draw(t);
            int n = 0, k = 0;
            for (size_t i = 0; i < M.out.size(); ++i) if (M.out[i] != kNone) { ++n; k += M.in[i] != kNone && M.in[i] < M.out[i] - 0.02f; }
            return n ? float(k) / float(n) : 0.0f;
        };
        if (lined() < 0.6f) {
            std::vector<Tri> near;
            for (const Tri& t : solid) { const glm::vec3 c = mid(t); if (c.y <= waist_at(c.z) + 0.012f) near.push_back(t); }
            Pieces ps(near);
            std::unordered_map<int, glm::vec3> span;      // (its side-facing area inside the box's inner side; the lowest and highest z of that)
            for (size_t i = 0; i < near.size(); ++i) {
                const glm::vec3 c = mid(near[i]), f = face(near[i]);
                if (c.x * sg > B.x || std::abs(f.x) < 0.8f * glm::length(f)) continue;
                auto [it, fresh] = span.emplace(ps.root(int(i)), glm::vec3(0.0f, 1e9f, -1e9f));
                it->second.x += std::abs(f.x);
                it->second.y = std::min({ it->second.y, near[i].a.z, near[i].b.z, near[i].c.z });
                it->second.z = std::max({ it->second.z, near[i].a.z, near[i].b.z, near[i].c.z });
            }
            for (size_t i = 0; i < near.size(); ++i) {
                const glm::vec3 c = mid(near[i]);
                if (c.x * sg > B.x) continue;
                const auto it = span.find(ps.root(int(i)));
                if (it == span.end() || it->second.z - it->second.y < 0.75f * (B.z1 - B.z0) || it->second.x < 0.20f) continue;      // (a seat's side is shorter)
                own.push_back(near[i]); ++r.moved[sd];
            }
            wipe(); lined();
        }
        // THE DASHBOARD'S END (and its vent) reaches into the box of many kinds: with a thin lining, whatever stands further than an
        // arm rest inside the skin is the car's.
        {
            std::vector<float> d;
            for (size_t i = 0; i < M.out.size(); ++i) if (M.out[i] != kNone && M.in[i] != kNone && M.in[i] < M.out[i] - 0.02f) d.push_back(M.out[i] - M.in[i]);
            if (d.size() > 200) {
                std::nth_element(d.begin(), d.begin() + ptrdiff_t(d.size() / 2), d.end());
                if (d[d.size() / 2] < 0.10f) {
                    const auto inside = [&](const Tri& t) {
                        const glm::vec3 c = mid(t);
                        const int i = std::clamp(int((c.z - M.z0) / kCell), 0, M.nz - 1), j = std::clamp(int((c.y - M.y0) / kCell), 0, M.ny - 1);
                        float skin = kNone;
                        for (int k = -4; k <= 4; ++k) if (i + k >= 0 && i + k < M.nz) skin = std::max(skin, M.o(i + k, j));
                        return skin != kNone && c.x * sg < skin - 0.13f;
                    };
                    const size_t was = own.size();
                    own.erase(std::remove_if(own.begin(), own.end(), inside), own.end());
                    r.kept[sd] += int(was - own.size());
                    if (was != own.size()) { wipe(); lined(); }
                }
            }
        }
        // (where there is no lining: as deep as the nearest one, so that the made one meets it)
        std::vector<float> deep(M.out.size(), kNone);
        {
            std::vector<size_t> next;
            for (size_t i = 0; i < deep.size(); ++i) if (M.out[i] != kNone && M.in[i] != kNone && M.in[i] < M.out[i] - 0.02f) { deep[i] = std::max(M.in[i], M.out[i] - 0.30f); next.push_back(i); }
            for (size_t q = 0; q < next.size(); ++q) {
                const size_t c = next[q]; const int i = int(c % size_t(M.nz)), j = int(c / size_t(M.nz));
                for (const auto& [a, b] : { std::pair{ i - 1, j }, std::pair{ i + 1, j }, std::pair{ i, j - 1 }, std::pair{ i, j + 1 } }) {
                    if (a < 0 || b < 0 || a >= M.nz || b >= M.ny) continue;
                    const size_t n = size_t(b) * size_t(M.nz) + size_t(a);
                    if (deep[n] != kNone) continue;
                    deep[n] = deep[c]; next.push_back(n);
                }
            }
        }
        for (const Tri& t : own) to[t.group][t.at] = uint8_t(sd + 1);
        for (size_t i = 0; i < pane.size(); ++i) if (mine[i]) to[pane[i].group][pane[i].at] = uint8_t(sd + 1);
        // whose colours the made faces take: the largest part of the skin's, the largest of the lining's
        {
            std::unordered_map<std::string, float> os, is;
            for (const Tri& t : own) {
                const glm::vec3 c = mid(t);
                const int i = std::clamp(int((c.z - M.z0) / kCell), 0, M.nz - 1), j = std::clamp(int((c.y - M.y0) / kCell), 0, M.ny - 1);
                const float o = M.o(i, j), n = M.n(i, j), x = c.x * sg, a = std::abs(face(t).x);
                if (o == kNone) continue;
                if (x > o - 0.01f) os[body[t.group].name] += a; else if (n != kNone && x < n + 0.01f) is[body[t.group].name] += a;
            }
            const auto most = [](const std::unordered_map<std::string, float>& m) { std::string b; float v = 0.0f; for (const auto& [k, a] : m) if (a > v || (a == v && k < b)) { v = a; b = k; } return b; };
            skin_name[sd] = most(os); lining_name[sd] = most(is);
            if (skin_name[sd].empty()) skin_name[sd] = body[own[0].group].name;
            if (lining_name[sd].empty() || lining_name[sd] == skin_name[sd])
                for (const char* n : { "s_dash", "j_dash", "s_carbon", "s_seat" }) if (std::any_of(body.begin(), body.end(), [&](const auto& g) { return g.name == n; })) { lining_name[sd] = n; break; }
            if (lining_name[sd].empty()) lining_name[sd] = skin_name[sd];
        }
        // Skin and lining at a place of the door's side, looked for `di`, `dj` cells on from it (the drawn gap at an edge has
        // no skin); the skin a hair in, so that no face stands out of the paint.
        const auto at = [&](int i, int j, int di, int dj, float& o, float& n) {
            for (int k = 0; k < 6; ++k) {
                const int a = i + di * k, b = j + dj * k;
                if (a < 0 || b < 0 || a >= M.nz || b >= M.ny || M.o(a, b) == kNone) continue;
                float skin = M.o(a, b), in = M.n(a, b);
                // (only the lining found: the groove. Go on until there is skin over it)
                float further = skin;
                for (int q = 1; q < 5; ++q) { const int a2 = a + di * q, b2 = b + dj * q; if (a2 >= 0 && b2 >= 0 && a2 < M.nz && b2 < M.ny) further = std::max(further, M.o(a2, b2)); }
                if (further > skin + 0.02f) { in = in == kNone ? skin : std::min(in, skin); skin = further; }
                o = skin - 0.003f;
                const float near = deep[size_t(b) * size_t(M.nz) + size_t(a)];
                n = in != kNone && in < skin - 0.02f ? std::max(in, skin - 0.30f) : near == kNone ? skin - kSkin : std::clamp(near, skin - 0.30f, skin - 0.03f);
                return true;
            }
            return false;
        };
        const int ji = M.ny;
        std::vector<int> low(size_t(M.nz), ji), high(size_t(M.nz), -1);
        for (int i = 0; i < M.nz; ++i) for (int j = 0; j < M.ny; ++j) if (M.o(i, j) != kNone) { low[size_t(i)] = std::min(low[size_t(i)], j); high[size_t(i)] = std::max(high[size_t(i)], j); }
        const auto P = [&](float x, float y, float z) { return glm::vec3(sg * x, y, z); };
        const auto top_y = [&](float z, int i) { return std::min(any ? waist_at(z) - 0.004f : 1e9f, B.y0 + float(high[size_t(std::clamp(i, 0, M.nz - 1))] + 1) * kCell); };
        // front and rear: from the sill to the waist
        float thick = 0.0f; int tn = 0;
        for (int e = 0; e < 2; ++e) {
            const int i = e == 0 ? 0 : M.nz - 1, di = e == 0 ? 1 : -1;
            const float z = e == 0 ? B.z0 : B.z1;
            Edge E; E.n = glm::vec3(0.0f, 0.0f, e == 0 ? -1.0f : 1.0f);
            int lo = M.ny, hi = -1;      // (the edge's own reach: within 6 cells of it)
            for (int k = 0; k < 6; ++k) { lo = std::min(lo, low[size_t(i + di * k)]); hi = std::max(hi, high[size_t(i + di * k)]); }
            if (hi <= lo) continue;
            const float yt = std::min(any ? waist_at(z) - 0.004f : 1e9f, B.y0 + float(hi + 1) * kCell);
            float lo_o = 0.0f, lo_n = 0.0f; bool have = false;
            for (int j = lo; j <= hi + 1; j += 2) {
                const float y = std::min(B.y0 + float(j) * kCell, yt);
                float o, n;
                if (!at(i, std::min(j, M.ny - 1), di, 0, o, n)) { if (!have) continue; o = lo_o; n = lo_n; }
                E.out.push_back(P(o, y, z)); E.in.push_back(P(n, y, z));
                lo_o = o; lo_n = n; have = true; thick += o - n; ++tn;
                if (y >= yt) break;
            }
            if (!E.out.empty() && std::abs(E.out.back().y - yt) > 1e-4f) { E.out.push_back(P(lo_o, yt, z)); E.in.push_back(P(lo_n, yt, z)); }
            if (E.out.size() > 1) edges[sd].push_back(std::move(E));
        }
        // bottom and top: along the door
        for (int e = 0; e < 2; ++e) {
            Edge E; E.n = glm::vec3(0.0f, e == 0 ? -1.0f : 1.0f, 0.0f);
            float o = 0.0f, n = 0.0f, y = 0.0f; bool have = false;
            for (int i = 0; i <= M.nz; i += 4) {
                const int c = std::min(i, M.nz - 1);
                const float z = std::min(B.z0 + float(i) * kCell, B.z1);
                int cc = c;      // (a column without anything - the drawn gap at the end: its neighbour's)
                for (int k = 1; k < 6 && high[size_t(cc)] < 0; ++k) { if (c - k >= 0 && high[size_t(c - k)] >= 0) cc = c - k; else if (c + k < M.nz && high[size_t(c + k)] >= 0) cc = c + k; }
                if (high[size_t(cc)] >= 0) {
                    const float yy = e == 0 ? B.y0 + float(low[size_t(cc)]) * kCell : top_y(z, cc);
                    const int j = std::clamp(int((yy - B.y0) / kCell) - (e == 0 ? 0 : 1), 0, M.ny - 1);
                    float o2, n2;
                    if (at(cc, j, 0, e == 0 ? 1 : -1, o2, n2)) { o = o2; n = n2; y = yy; have = true; }
                }
                if (have) { E.out.push_back(P(o, y, z)); E.in.push_back(P(n, y, z)); }
            }
            if (E.out.size() > 1) edges[sd].push_back(std::move(E));
        }
        // a lining where there is none, in 4 cm squares
        {
            game::LevelMesh& m = mesh_of(door[sd], body, lining_name[sd]);
            constexpr int kS = 4;
            const auto skin = [&](int i, int j, float& x) {
                float o, n;
                i = std::clamp(i, 0, M.nz - 1); j = std::clamp(j, 0, M.ny - 1);
                for (const auto& d : { std::pair{ 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) if (at(i, j, d.first, d.second, o, n)) { x = n; return true; }
                return false;
            };
            for (int j = 0; j < M.ny; j += kS) for (int i = 0; i < M.nz; i += kS) {
                int have = 0, bare = 0;
                for (int b = j; b < std::min(j + kS, M.ny); ++b) for (int a = i; a < std::min(i + kS, M.nz); ++a)
                    if (M.o(a, b) != kNone) { ++have; bare += M.n(a, b) == kNone || M.n(a, b) >= M.o(a, b) - 0.02f; }
                if (have < kS * kS / 2 || bare < have / 2) continue;
                const int i1 = std::min(i + kS, M.nz), j1 = std::min(j + kS, M.ny);
                float x[4];
                if (!skin(i, j, x[0]) || !skin(i1, j, x[1]) || !skin(i1, j1, x[2]) || !skin(i, j1, x[3])) continue;
                const auto Z = [&](int a) { return B.z0 + float(a) * kCell; };
                const auto Y = [&](int b, int a) { return std::min(B.y0 + float(b) * kCell, any ? waist_at(Z(a)) - 0.004f : 1e9f); };
                r.lining[sd] += quad(m, { P(x[0], Y(j, i), Z(i)), P(x[1], Y(j, i1), Z(i1)), P(x[2], Y(j1, i1), Z(i1)), P(x[3], Y(j1, i), Z(i)) }, glm::vec3(-sg, 0.0f, 0.0f));
            }
            if (m.idx.empty()) door[sd].pop_back();
        }
        // THE CORE: one unbroken sheet just inside the skin, closed toward both sides, from edge to edge. The drawn grooves go through skin
        // and lining, and between two pieces of lining at different depths one looked into the door and out through its skin (a face shows
        // from one side only): whatever gap there is, this is behind it.
        {
            constexpr int kS = 4;
            std::vector<float> skin(M.out.size(), kNone);      // (the skin; in a groove, where only lining is found, that beside it)
            std::vector<size_t> next;
            for (int j = 0; j < M.ny; ++j) for (int i = 0; i < M.nz; ++i) {
                if (M.o(i, j) == kNone) continue;
                float most = kNone;
                for (int b = std::max(j - 3, 0); b <= std::min(j + 3, M.ny - 1); ++b) for (int a = std::max(i - 3, 0); a <= std::min(i + 3, M.nz - 1); ++a) most = std::max(most, M.o(a, b));
                if (M.o(i, j) < most - 0.025f) continue;
                const size_t c = size_t(j) * size_t(M.nz) + size_t(i);
                skin[c] = M.o(i, j); next.push_back(c);
            }
            for (size_t q = 0; q < next.size(); ++q) {
                const size_t c = next[q]; const int i = int(c % size_t(M.nz)), j = int(c / size_t(M.nz));
                for (const auto& [a, b] : { std::pair{ i - 1, j }, std::pair{ i + 1, j }, std::pair{ i, j - 1 }, std::pair{ i, j + 1 } }) {
                    if (a < 0 || b < 0 || a >= M.nz || b >= M.ny) continue;
                    const size_t n = size_t(b) * size_t(M.nz) + size_t(a);
                    if (skin[n] == kNone) { skin[n] = skin[c]; next.push_back(n); }
                }
            }
            const auto column = [&](int i) {      // (the nearest one with anything in it)
                i = std::clamp(i, 0, M.nz - 1);
                for (int k = 0; k < M.nz; ++k) { if (i - k >= 0 && high[size_t(i - k)] >= 0) return i - k; if (i + k < M.nz && high[size_t(i + k)] >= 0) return i + k; }
                return i;
            };
            const auto corner = [&](int i, int j) {
                const float z = std::min(B.z0 + float(i) * kCell, B.z1);
                const int c = column(i);
                // (a groove or a joint between two panels is no end of the door: as low and as high as what stands within 4 cm on both sides of it)
                int lo_s[2] = { low[size_t(c)], low[size_t(c)] }, hi_s[2] = { high[size_t(c)], high[size_t(c)] };
                for (int k = 1; k <= 4; ++k) for (int s2 = 0; s2 < 2; ++s2) {
                    const int a = std::clamp(s2 == 0 ? c - k : c + k, 0, M.nz - 1);
                    lo_s[s2] = std::min(lo_s[s2], low[size_t(a)]); hi_s[s2] = std::max(hi_s[s2], high[size_t(a)]);
                }
                const int lo = std::max(lo_s[0], lo_s[1]), hi = std::min(hi_s[0], hi_s[1]);
                const float y = std::max(std::min({ B.y0 + float(j) * kCell, B.y0 + float(hi + 1) * kCell, any ? waist_at(z) - 0.004f : 1e9f }), B.y0 + float(lo) * kCell);
                const int cj = std::clamp(int((y - B.y0) / kCell), 0, M.ny - 1), ci = std::clamp(i, 0, M.nz - 1);
                float x = 1e9f;
                for (int b = std::max(cj - 2, 0); b <= std::min(cj + 2, M.ny - 1); ++b) for (int a = std::max(ci - 2, 0); a <= std::min(ci + 2, M.nz - 1); ++a)
                    if (const float s0 = skin[size_t(b) * size_t(M.nz) + size_t(a)]; s0 != kNone) x = std::min(x, s0);
                return P(x - 0.006f, y, z);
            };
            game::LevelMesh& m = mesh_of(door[sd], body, lining_name[sd]);
            for (int j = 0; j < M.ny; j += kS) for (int i = 0; i < M.nz; i += kS) {
                const int i1 = std::min(i + kS, M.nz), j1 = std::min(j + kS, M.ny);
                const std::array<glm::vec3, 4> q{ corner(i, j), corner(i1, j), corner(i1, j1), corner(i, j1) };
                for (float to_side : { -sg, sg }) r.core[sd] += quad(m, q, glm::vec3(to_side, 0.0f, 0.0f));
            }
            if (m.idx.empty()) door[sd].pop_back();
        }
        r.made[sd] = true;
        r.waist[sd] = any ? waist_at(0.5f * (B.z0 + B.z1)) : 0.0f;
        r.thick[sd] = tn ? thick / float(tn) : 0.0f;
    }

    // the triangles to their owners, in the groups' order
    for (size_t g = 0; g < body.size(); ++g) {
        auto& m = body[g].mesh;
        bool any = false;
        for (int sd = 0; sd < 2; ++sd) {
            if (std::find(to[g].begin(), to[g].end(), uint8_t(sd + 1)) == to[g].end()) continue;
            any = true;
            game::LevelMesh& d = mesh_of(door[sd], body, body[g].name);
            std::vector<uint32_t> now(m.verts.size(), UINT32_MAX);
            for (size_t t = 0; t < to[g].size(); ++t) if (to[g][t] == sd + 1)
                for (int k = 0; k < 3; ++k) {
                    const uint32_t v = m.idx[3 * t + size_t(k)];
                    if (now[v] == UINT32_MAX) { now[v] = uint32_t(d.verts.size()); d.verts.push_back(m.verts[v]); }
                    d.idx.push_back(now[v]);
                }
        }
        if (!any) continue;
        std::vector<uint32_t> left; left.reserve(m.idx.size());
        for (size_t t = 0; t < to[g].size(); ++t) if (!to[g][t]) left.insert(left.end(), m.idx.begin() + ptrdiff_t(3 * t), m.idx.begin() + ptrdiff_t(3 * t + 3));
        m.idx.swap(left);
    }
    // the edges: the door's outward, the opening's (4 mm off it) toward the door, and a rubber seal round the opening
    const bool rubber = std::any_of(body.begin(), body.end(), [](const auto& g) { return g.name == "s_rubber"; });
    for (int sd = 0; sd < 2; ++sd) for (const Edge& E : edges[sd]) {
        for (size_t k = 0; k + 1 < E.out.size(); ++k)
            r.edge[sd] += quad(mesh_of(door[sd], body, skin_name[sd]), { E.out[k], E.out[k + 1], E.in[k + 1], E.in[k] }, E.n);
        if (E.n.y > 0.5f) continue;      // (over the door's top there is only the window)
        const glm::vec3 off = E.n * 0.004f;
        for (size_t k = 0; k + 1 < E.out.size(); ++k) {
            r.edge[sd] += quad(mesh_of(body, body, skin_name[sd]), { E.out[k] + off, E.out[k + 1] + off, E.in[k + 1] + off, E.in[k] + off }, -E.n);
            if (!rubber) continue;
            const auto w = [&](size_t q, float f) { return E.out[q] + (E.in[q] - E.out[q]) * f + E.n * 0.002f; };
            r.edge[sd] += quad(mesh_of(body, body, "s_rubber"), { w(k, 0.55f), w(k + 1, 0.55f), w(k + 1, 0.80f), w(k, 0.80f) }, -E.n);
        }
    }
    return r;
}

}  // namespace vibe::car_door
