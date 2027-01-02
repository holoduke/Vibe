// The edges of cloth run straight: cloth_lines.h.
#include "engine/cloth_lines.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace vibe::cloth_lines {
namespace {
constexpr float kSharp = 0.82f;          // cosine: cloth that turns more than 35 degrees over an edge has a line there
constexpr float kStraightOn = 0.5f;      // a line that turns more than 60 degrees at a point has a corner there
constexpr float kFold = 0.004f, kHem = 0.003f;      // metres a point may go: on a line, on the cloth's own end
constexpr int   kRounds = 10;

bool garment(float u) { const int r = int(std::floor(u * 0.25f)); return r == 18 || r == 19 || r == 26 || r == 28; }

struct Key { int32_t x, y, z, r; bool operator==(const Key&) const = default; };
struct Hash { size_t operator()(const Key& k) const { return size_t(uint32_t(k.x) * 73856093u ^ uint32_t(k.y) * 19349663u ^ uint32_t(k.z) * 83492791u ^ uint32_t(k.r) * 2654435761u); } };
struct Side { uint64_t edge; uint32_t face; };
}

int straighten(std::vector<Vertex>& v, const std::vector<uint32_t>& indices) {
    // ---- the places where points meet, and the triangles between them
    std::vector<uint32_t> of(v.size(), ~0u);
    std::vector<glm::vec3> p;
    std::unordered_map<Key, uint32_t, Hash> at;
    std::vector<uint32_t> tri;
    for (size_t f = 0; f + 2 < indices.size(); f += 3) {
        if (!garment(v[indices[f]].uv.x)) continue;
        uint32_t c[3];
        for (int k = 0; k < 3; ++k) {
            const uint32_t i = indices[f + size_t(k)];
            if (of[i] == ~0u) {
                const glm::vec3 q = v[i].position * 2e4f;
                const auto [it, fresh] = at.try_emplace(Key{ int32_t(std::lround(q.x)), int32_t(std::lround(q.y)), int32_t(std::lround(q.z)), int32_t(std::floor(v[i].uv.x * 0.25f)) }, uint32_t(p.size()));
                if (fresh) p.push_back(v[i].position);
                of[i] = it->second;
            }
            c[k] = of[i];
        }
        if (c[0] != c[1] && c[1] != c[2] && c[2] != c[0]) tri.insert(tri.end(), c, c + 3);
    }
    if (tri.empty()) return 0;
    const auto normal = [&](const std::vector<glm::vec3>& q, size_t f) {
        const glm::vec3 n = glm::cross(q[tri[f + 1]] - q[tri[f]], q[tri[f + 2]] - q[tri[f]]);
        const float l = glm::length(n);
        return l > 1e-12f ? n / l : glm::vec3(0.0f);
    };
    std::vector<Side> sides;
    sides.reserve(tri.size());
    for (size_t f = 0; f < tri.size(); f += 3)
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t a = tri[f + k], b = tri[f + (k + 1) % 3];
            sides.push_back({ uint64_t(std::min(a, b)) << 32 | std::max(a, b), uint32_t(f) });
        }
    std::sort(sides.begin(), sides.end(), [](const Side& a, const Side& b) { return a.edge != b.edge ? a.edge < b.edge : a.face < b.face; });
    // ---- the lines: each place's neighbours along them
    struct Place { uint32_t to[2]{}; uint8_t lines = 0; bool end = false; };
    std::vector<Place> place(p.size());
    for (size_t s = 0; s < sides.size();) {
        size_t e = s;
        while (e < sides.size() && sides[e].edge == sides[s].edge) ++e;
        const size_t n = e - s;
        if (n != 2 || glm::dot(normal(p, sides[s].face), normal(p, sides[s + 1].face)) < kSharp) {
            const uint32_t a = uint32_t(sides[s].edge >> 32), b = uint32_t(sides[s].edge);
            for (const auto& [i, j] : { std::pair{ a, b }, std::pair{ b, a } }) {
                Place& q = place[i];
                if (q.lines < 2) q.to[q.lines] = j;
                q.lines = uint8_t(std::min(q.lines + 1, 3));
                q.end |= n == 1;
            }
        }
        s = e;
    }
    std::vector<uint32_t> go;
    for (uint32_t i = 0; i < p.size(); ++i) {
        const Place& q = place[i];
        if (q.lines != 2) continue;
        const glm::vec3 a = p[i] - p[q.to[0]], b = p[q.to[1]] - p[i];
        if (glm::dot(a, b) > kStraightOn * glm::length(a) * glm::length(b)) go.push_back(i);
    }
    if (go.empty()) return 0;
    // ---- evened out along themselves: in, and a little further out again, so that a round collar does not shrink
    std::vector<glm::vec3> now = p, next = p;
    for (int round = 0; round < 2 * kRounds; ++round) {
        const float k = (round & 1) ? -0.53f : 0.5f;
        for (uint32_t i : go) next[i] = now[i] + ((now[place[i].to[0]] + now[place[i].to[1]]) * 0.5f - now[i]) * k;
        for (uint32_t i : go) now[i] = next[i];
    }
    for (uint32_t i : go) {
        const glm::vec3 d = now[i] - p[i];
        const float l = glm::length(d), most = place[i].end ? kHem : kFold;
        if (l > most) now[i] = p[i] + d * (most / l);
    }
    for (int again = 0; again < 3; ++again) {
        bool any = false;
        for (size_t f = 0; f < tri.size(); f += 3) {
            if (now[tri[f]] == p[tri[f]] && now[tri[f + 1]] == p[tri[f + 1]] && now[tri[f + 2]] == p[tri[f + 2]]) continue;
            if (glm::dot(normal(now, f), normal(p, f)) > 0.3f) continue;
            for (size_t k = 0; k < 3; ++k) now[tri[f + k]] = p[tri[f + k]];
            any = true;
        }
        if (!any) break;
    }
    int moved = 0;
    for (uint32_t i : go) moved += now[i] != p[i];
    for (size_t i = 0; i < v.size(); ++i)
        if (of[i] != ~0u && now[of[i]] != p[of[i]]) v[i].position = now[of[i]];
    return moved;
}
}
