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

// The garments' triangles by the places their points meet at, piece by piece (by_picture: and by where the picture goes on).
namespace {
struct Pieces {
    std::vector<uint32_t> face;      // (the index list's place of each garment triangle)
    std::vector<uint32_t> piece;     // its piece
    std::vector<uint32_t> count;     // a piece's triangles
};
Pieces pieces(const std::vector<Vertex>& v, const std::vector<uint32_t>& indices, bool by_picture = false) {
    std::vector<uint32_t> of(v.size(), ~0u), up;
    std::unordered_map<Key, uint32_t, Hash> at;
    Pieces out;
    const auto root = [&](uint32_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
    for (size_t f = 0; f + 2 < indices.size(); f += 3) {
        if (!garment(v[indices[f]].uv.x)) continue;
        out.face.push_back(uint32_t(f));
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t i = indices[f + k];
            if (of[i] != ~0u) continue;
            const glm::vec3 q = v[i].position * 2e4f;
            const auto [it, fresh] = at.try_emplace(Key{ int32_t(std::lround(q.x)), int32_t(std::lround(q.y)), int32_t(std::lround(q.z)), by_picture ? int32_t(uint32_t(std::lround(v[i].uv.x * 8192.0f)) * 16411u + uint32_t(std::lround(v[i].uv.y * 8192.0f))) : int32_t(std::floor(v[i].uv.x * 0.25f)) }, uint32_t(up.size()));
            if (fresh) up.push_back(it->second);
            of[i] = it->second;
        }
        for (size_t k = 1; k < 3; ++k) up[root(of[indices[f + k]])] = root(of[indices[f]]);
    }
    out.count.assign(up.size(), 0);
    for (uint32_t f : out.face) { out.piece.push_back(root(of[indices[f]])); ++out.count[out.piece.back()]; }
    return out;
}
}

int turn_patches(std::vector<Vertex>& v, std::vector<uint32_t>& indices) {
    constexpr float kClose = 0.008f, kCell = 0.02f, kLooks = 0.3f;
    struct Face { uint32_t at; glm::vec3 a, e1, e2, n, mid; float area; };
    const Pieces all = pieces(v, indices, true);                      // (half of the strips are sewn to the shirt point for point: one piece with it but for the picture)
    std::vector<uint32_t> piece(indices.size() / 3, 0);
    std::vector<float> total(all.count.size(), 0.0f), whole(all.count.size(), 0.0f), inward(all.count.size(), 0.0f), bad(all.count.size(), 0.0f);      // a piece's cloth, what of it lies on the trunk, what of that looks at the body, what of that is wrong
    for (size_t i = 0; i < all.face.size(); ++i) piece[all.face[i] / 3] = all.piece[i];
    std::vector<Face> in, out;                                        // what looks at the body, what looks away from it
    int same = 0, other = 0;
    const auto trunk = [](const glm::vec3& p) { return std::abs(p.x) < (p.y < 1.28f ? 0.19f : 0.14f) && p.y > 0.80f && p.y < 1.50f; };      // (not an arm beside it)
    for (size_t f = 0; f + 2 < indices.size(); f += 3) {
        const Vertex &p = v[indices[f]], &q = v[indices[f + 1]], &r = v[indices[f + 2]];
        if (!garment(p.uv.x)) continue;
        Face t{ uint32_t(f), p.position, q.position - p.position, r.position - p.position, {}, (p.position + q.position + r.position) / 3.0f, 0.0f };
        t.n = glm::cross(t.e1, t.e2);
        const float l = glm::length(t.n);
        if (l < 1e-12f) continue;
        t.n /= l; t.area = l * 0.5f;
        total[piece[f / 3]] += t.area;
        (glm::dot(t.n, p.normal + q.normal + r.normal) >= 0.0f ? same : other)++;
        if (trunk(t.mid)) whole[piece[f / 3]] += t.area, in.push_back(t);                            // (sorted out below, when it is known which way round the triangles go)
    }
    const float way = other > same ? -1.0f : 1.0f;
    for (Face& t : in) t.n *= way;
    const auto away = [](const Face& t) { const glm::vec3 d(t.mid.x, 0.0f, t.mid.z + 0.02f); return glm::dot(t.n, d) / std::max(glm::length(d), 1e-4f); };
    for (const Face& t : in) if (away(t) > kLooks) out.push_back(t);
    std::erase_if(in, [&](const Face& t) { return away(t) > -kLooks; });
    if (in.empty() || out.empty()) return 0;
    std::unordered_map<Key, std::vector<uint32_t>, Hash> grid;
    const auto cell = [&](float x) { return int32_t(std::floor(x / kCell)); };
    for (uint32_t i = 0; i < out.size(); ++i) {
        const glm::vec3 b = out[i].a + out[i].e1, c = out[i].a + out[i].e2, lo = glm::min(out[i].a, glm::min(b, c)), hi = glm::max(out[i].a, glm::max(b, c));
        for (int32_t y = cell(lo.y); y <= cell(hi.y); ++y) for (int32_t x = cell(lo.x); x <= cell(hi.x); ++x) grid[Key{ x, y, 0, 0 }].push_back(i);
    }
    // ---- each of them: cloth close under it, and nothing over it?
    for (const Face& t : in) {
        bool under = false, over = false;
        if (const auto it = grid.find(Key{ cell(t.mid.x), cell(t.mid.y), 0, 0 }); it != grid.end())
            for (uint32_t j : it->second) {
                const Face& o = out[j];
                if (glm::dot(o.n, t.n) > -0.5f) continue;
                const glm::vec3 h = glm::cross(t.n, o.e2);
                const float det = glm::dot(o.e1, h);
                if (std::abs(det) < 1e-12f) continue;
                const glm::vec3 s = t.mid - o.a, w = glm::cross(s, o.e1);
                const float x = glm::dot(s, h) / det, y = glm::dot(t.n, w) / det, d = glm::dot(o.e2, w) / det;
                if (x < 0.0f || y < 0.0f || x + y > 1.0f) continue;
                under |= d > 0.0f && d < kClose;
                over |= d <= 0.0f && d > -kClose;
            }
        inward[piece[t.at / 3]] += t.area;
        if (under && !over) bad[piece[t.at / 3]] += t.area;
    }
    // ---- turned; a point that other triangles use too looks the way most of the cloth at it does
    std::vector<glm::vec3> looks(v.size(), glm::vec3(0.0f));
    std::vector<uint8_t> touched(v.size(), 0);
    int turned = 0;
    for (const uint32_t f : all.face) {
        const uint32_t p = piece[f / 3];
        if (total[p] > 0.08f || whole[p] < 0.5f * total[p] || inward[p] < 0.4f * whole[p] || bad[p] < 0.5f * inward[p]) continue;      // (square metres: a strip, a pocket - not a sleeve, a collar)
        std::swap(indices[f + 1], indices[f + 2]);
        for (size_t k = 0; k < 3; ++k) touched[indices[f + k]] = 1;
        ++turned;
    }
    if (!turned) return 0;
    for (size_t f = 0; f + 2 < indices.size(); f += 3) {
        if (!touched[indices[f]] && !touched[indices[f + 1]] && !touched[indices[f + 2]]) continue;
        const glm::vec3 p = v[indices[f]].position, n = glm::cross(v[indices[f + 1]].position - p, v[indices[f + 2]].position - p) * way;
        for (size_t k = 0; k < 3; ++k) looks[indices[f + k]] += n;
    }
    for (size_t i = 0; i < v.size(); ++i) {
        const float l = glm::length(v[i].normal);
        if (touched[i] && l > 1e-6f) v[i].normal *= (glm::dot(looks[i], v[i].normal) < 0.0f ? -kSewn : kSewn) / l;
    }
    return turned;
}

int buttons(std::vector<Vertex>& v, std::vector<Vertex>& skin, std::vector<uint32_t>& indices) {
    constexpr uint32_t kFaces = 22;                    // (8 sides of two triangles and a face of six)
    constexpr float kTexel = 1.0f / 8192.0f;           // (the wardrobe's picture)
    constexpr float kMetre = 0.00145f;                 // a texel's size on a laid button
    const Pieces all = pieces(v, indices);
    std::unordered_map<uint32_t, std::vector<uint32_t>> found;
    for (size_t i = 0; i < all.face.size(); ++i) if (all.count[all.piece[i]] == kFaces) found[all.piece[i]].push_back(all.face[i]);
    int laid = 0;
    for (auto& [id, faces] : found) {
        std::vector<uint32_t> points;
        for (uint32_t f : faces) for (size_t k = 0; k < 3; ++k) points.push_back(indices[f + k]);
        std::sort(points.begin(), points.end());
        points.erase(std::unique(points.begin(), points.end()), points.end());
        glm::vec2 lo(1e9f), hi(-1e9f); glm::vec3 a(1e9f), b(-1e9f);
        for (uint32_t i : points) { lo = glm::min(lo, v[i].uv); hi = glm::max(hi, v[i].uv); a = glm::min(a, v[i].position); b = glm::max(b, v[i].position); }
        const glm::vec2 wide = (hi - lo) / kTexel, mid = (lo + hi) * 0.5f;
        if (std::min(wide.x, wide.y) < 7.0f || std::max(wide.x, wide.y) > 10.0f || glm::length(b - a) > 0.030f) continue;
        // how the picture lies on it: metres a texel, by least squares over its points
        glm::vec3 c(0.0f), pu(0.0f), pv(0.0f); float uu = 0.0f, vv = 0.0f;
        for (uint32_t i : points) c += v[i].position / float(points.size());
        for (uint32_t i : points) { const glm::vec2 t = (v[i].uv - mid) / kTexel; const glm::vec3 d = v[i].position - c; pu += d * t.x; pv += d * t.y; uu += t.x * t.x; vv += t.y * t.y; }
        pu /= uu; pv /= vv;
        glm::vec3 axis = glm::cross(pu, pv);
        if (glm::length(axis) < 1e-9f) continue;
        axis = glm::normalize(axis);
        // the cloth it is sewn to: the nearest that looks outward, straight through the button
        const glm::vec3 from_body(c.x, 0.0f, c.z + 0.02f);
        float best = 0.012f; uint32_t on = ~0u; glm::vec3 foot(0.0f), n(0.0f); glm::vec2 drawn(0.0f);
        for (size_t i = 0; i < all.face.size(); ++i) {
            const uint32_t f = all.face[i];
            if (all.count[all.piece[i]] <= 80) continue;
            const Vertex &p = v[indices[f]], &q = v[indices[f + 1]], &r = v[indices[f + 2]];
            const glm::vec3 dp = p.position - c;
            if (glm::dot(dp, dp) > 0.01f) continue;
            const glm::vec3 e1 = q.position - p.position, e2 = r.position - p.position, h = glm::cross(axis, e2);
            const float det = glm::dot(e1, h);
            if (std::abs(det) < 1e-12f) continue;
            const glm::vec3 s = -dp, w = glm::cross(s, e1);
            const float x = glm::dot(s, h) / det, y = glm::dot(axis, w) / det, t = glm::dot(e2, w) / det;
            if (x < -0.001f || y < -0.001f || x + y > 1.001f || std::abs(t) >= best) continue;
            const glm::vec3 m = glm::normalize(p.normal) * (1.0f - x - y) + glm::normalize(q.normal) * x + glm::normalize(r.normal) * y;
            if (glm::length(m) < 1e-4f || (std::abs(c.x) < 0.2f && glm::dot(m, from_body) <= 0.0f)) continue;
            best = std::abs(t); on = f; foot = c + axis * t; n = glm::normalize(m);
            drawn = p.uv * (1.0f - x - y) + q.uv * x + r.uv * y;
        }
        if (on == ~0u) continue;
        // (the strip's picture has the button drawn on it: right over that one)
        if (const glm::vec2 off = mid - drawn; glm::length(off) < 12.0f * kTexel) {
            const Vertex &p = v[indices[on]], &q = v[indices[on + 1]], &r = v[indices[on + 2]];
            const glm::vec2 a1 = q.uv - p.uv, a2 = r.uv - p.uv;
            const float det = a1.x * a2.y - a1.y * a2.x;
            if (std::abs(det) > 1e-10f) {
                const glm::vec3 go = (q.position - p.position) * ((off.x * a2.y - off.y * a2.x) / det) + (r.position - p.position) * ((a1.x * off.y - a1.y * off.x) / det);
                if (glm::length(go) < 0.012f) foot += go;
            }
        }
        glm::vec3 right = pu - n * glm::dot(pu, n);
        if (glm::length(right) < 1e-7f) continue;
        right = glm::normalize(right);
        glm::vec3 down = glm::cross(n, right);
        if (glm::dot(down, pv) < 0.0f) down = -down;
        // the way round the cloth's triangles go
        const glm::vec3 turn = glm::cross(v[indices[on + 1]].position - v[indices[on]].position, v[indices[on + 2]].position - v[indices[on]].position);
        const float way = glm::dot(turn, n) < 0.0f ? -1.0f : 1.0f;
        const Vertex weights = skin[indices[on]];
        // made anew: eight sides from a foot to a face, and the face (what thinning left of the old one is a few crooked triangles)
        if (points.size() < 16 || faces.size() != kFaces) continue;
        const auto round = [&](uint32_t k) { const float w = (float(k) + 0.5f) * 0.78539816f; return glm::vec2(std::cos(w), std::sin(w)); };
        for (uint32_t k = 0; k < 16; ++k) {
            const bool face = k >= 8;
            const glm::vec2 t = round(k & 7u) * (face ? 3.5f : 4.3f);      // (texels)
            const glm::vec3 out = right * t.x + down * t.y, side = glm::normalize(out);
            Vertex& p = v[points[k]];
            p.position = foot + out * kMetre + n * (face ? 0.0019f : -0.0004f);
            p.normal = kButton * glm::normalize(face ? n + side * 0.16f : side * 0.9f + n * 0.45f);
            p.uv = mid + t * kTexel;
            skin[points[k]] = weights;
        }
        size_t nth = 0;
        const auto put = [&](uint32_t i, uint32_t j, uint32_t k, const glm::vec3& looks) {
            const glm::vec3 g = glm::cross(v[points[j]].position - v[points[i]].position, v[points[k]].position - v[points[i]].position);
            if (glm::dot(g, looks) * way < 0.0f) std::swap(j, k);
            const size_t f = faces[nth++];
            indices[f] = points[i]; indices[f + 1] = points[j]; indices[f + 2] = points[k];
        };
        for (uint32_t k = 0; k < 8; ++k) {
            const uint32_t l = (k + 1) & 7u;
            const glm::vec2 t = round(k) + round(l);
            const glm::vec3 looks = right * t.x + down * t.y;
            put(k, l, l + 8, looks);
            put(k, l + 8, k + 8, looks);
        }
        for (uint32_t k = 1; k < 7; ++k) put(8, 8 + k, 9 + k, n);
        ++laid;
    }
    return laid;
}

int straighten(std::vector<Vertex>& v, const std::vector<uint32_t>& indices) {
    const Pieces all = pieces(v, indices);      // (not the small things sewn on it: a button is round)
    size_t nth = 0;
    // ---- the places where points meet, and the triangles between them
    std::vector<uint32_t> of(v.size(), ~0u);
    std::vector<glm::vec3> p;
    std::unordered_map<Key, uint32_t, Hash> at;
    std::vector<uint32_t> tri;
    for (size_t f = 0; f + 2 < indices.size(); f += 3) {
        if (!garment(v[indices[f]].uv.x)) continue;
        if (all.count[all.piece[nth++]] <= 30) continue;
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
