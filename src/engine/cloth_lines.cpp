// The edges of cloth run straight: cloth_lines.h.
#include "engine/cloth_lines.h"
#include "engine/drape.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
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

int stray_normals(std::vector<Vertex>& v, const std::vector<uint32_t>& indices) {
    const Pieces all = pieces(v, indices, true);
    const auto across = [&](uint32_t f) { const glm::vec3 a = v[indices[f]].position; return glm::cross(v[indices[f + 1]].position - a, v[indices[f + 2]].position - a); };
    std::vector<float> vote(all.count.size(), 0.0f);                 // (each piece's own way round: some lie there inside out as a whole)
    for (size_t i = 0; i < all.face.size(); ++i) {
        const uint32_t f = all.face[i];
        const glm::vec3 n = across(f);
        for (uint32_t k = 0; k < 3; ++k) vote[all.piece[i]] += glm::dot(n, v[indices[f + k]].normal) > 0.0f ? glm::length(n) : -glm::length(n);
    }
    std::vector<glm::vec4> round(v.size(), glm::vec4(0.0f));         // the triangles round a point, by size; .w how much there is of them
    for (size_t i = 0; i < all.face.size(); ++i) {
        const uint32_t f = all.face[i];
        const glm::vec3 n = across(f) * (vote[all.piece[i]] < 0.0f ? -1.0f : 1.0f);
        for (uint32_t k = 0; k < 3; ++k) round[indices[f + k]] += glm::vec4(n, glm::length(n));
    }
    int turned = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        const glm::vec3 n(round[i]);
        const float l = glm::length(n);
        if (l < 1e-9f || l < 0.7f * round[i].w || glm::dot(n, v[i].normal) >= 0.0f) continue;      // (a fold's own edge has no one direction)
        v[i].normal = n * (glm::length(v[i].normal) / l);
        ++turned;
    }
    return turned;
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

namespace {
// Three points' bones in those shares: the four that count most.
Vertex mixed(const std::vector<Vertex>& skin, const uint32_t (&c)[3], glm::vec3 share) {
    float bone[12], weight[12];
    int n = 0;
    for (int k = 0; k < 3; ++k) {
        const Vertex& s = skin[c[k]];
        const float b[4] = { s.position.x, s.position.y, s.position.z, s.normal.x }, w[4] = { s.normal.y, s.normal.z, s.uv.x, s.uv.y };
        for (int j = 0; j < 4; ++j) {
            if (w[j] <= 0.0f || share[k] <= 0.0f) continue;
            int at = 0;
            while (at < n && bone[at] != b[j]) ++at;
            if (at == n) { bone[n] = b[j]; weight[n++] = 0.0f; }
            weight[at] += w[j] * share[k];
        }
    }
    if (!n) return skin[c[0]];
    float b[4] = { bone[0], bone[0], bone[0], bone[0] }, w[4] = {}, sum = 0.0f;
    for (int k = 0; k < std::min(n, 4); ++k) {
        const int top = int(std::max_element(weight, weight + n) - weight);
        b[k] = bone[top]; w[k] = weight[top]; sum += w[k]; weight[top] = -1.0f;
    }
    for (float& x : w) x /= sum;
    return { glm::vec3(b[0], b[1], b[2]), glm::vec3(b[3], w[0], w[1]), glm::vec2(w[2], w[3]) };
}
}

int lay_over(std::vector<Vertex>& v, std::vector<Vertex>& skin, std::vector<uint32_t>& indices) {
    constexpr float kUnder = 0.006f, kSunk = 0.0015f, kCell = 0.02f, kLeast = 0.0008f, kMost = 0.045f;      // (metres, square metres)
    constexpr float kDown = 0.0005f, kUp = 0.0010f, kFar = 0.012f;      // (how high over the cloth: its free edge; at least, the rest of it. How far an edge's point may go)
    struct Face { uint32_t at, piece; glm::vec3 a, e1, e2, n, mid; float area; };
    const Pieces all = pieces(v, indices, true);
    std::vector<float> total(all.count.size(), 0.0f), over(all.count.size(), 0.0f), wrong(all.count.size(), 0.0f);
    std::vector<Face> faces;
    faces.reserve(all.face.size());
    int same = 0, other = 0;
    for (size_t i = 0; i < all.face.size(); ++i) {
        const uint32_t f = all.face[i];
        const Vertex &p = v[indices[f]], &q = v[indices[f + 1]], &r = v[indices[f + 2]];
        Face t{ f, all.piece[i], p.position, q.position - p.position, r.position - p.position, {}, (p.position + q.position + r.position) / 3.0f, 0.0f };
        t.n = glm::cross(t.e1, t.e2);
        const float l = glm::length(t.n);
        if (l < 1e-10f) continue;
        t.n /= l; t.area = l * 0.5f;
        total[t.piece] += t.area;
        (glm::dot(t.n, p.normal + q.normal + r.normal) >= 0.0f ? same : other)++;
        faces.push_back(t);
    }
    const float way = other > same ? -1.0f : 1.0f;
    const auto sewn_on = [&](uint32_t p) { return total[p] > kLeast && total[p] < kMost; };
    if (std::none_of(faces.begin(), faces.end(), [&](const Face& t) { return sewn_on(t.piece); })) return 0;
    std::unordered_map<Key, std::vector<uint32_t>, Hash> grid;
    const auto cell = [&](float x) { return int32_t(std::floor(x / kCell)); };
    for (uint32_t i = 0; i < faces.size(); ++i) {
        Face& t = faces[i];
        t.n *= way;
        const glm::vec3 b = t.a + t.e1, c = t.a + t.e2, lo = glm::min(t.a, glm::min(b, c)) - kUnder, hi = glm::max(t.a, glm::max(b, c)) + kUnder;
        for (int32_t z = cell(lo.z); z <= cell(hi.z); ++z) for (int32_t y = cell(lo.y); y <= cell(hi.y); ++y) for (int32_t x = cell(lo.x); x <= cell(hi.x); ++x) grid[Key{ x, y, z, 0 }].push_back(i);
    }
    for (const Face& t : faces) {
        if (!sewn_on(t.piece)) continue;
        bool on = false, back = false;
        const auto it = grid.find(Key{ cell(t.mid.x), cell(t.mid.y), cell(t.mid.z), 0 });
        if (it == grid.end()) continue;
        for (uint32_t j : it->second) {
            const Face& o = faces[j];
            const float same_way = glm::dot(o.n, t.n);
            if (o.piece == t.piece || std::abs(same_way) < 0.3f) continue;
            const glm::vec3 h = glm::cross(t.n, o.e2);
            const float det = glm::dot(o.e1, h);
            if (std::abs(det) < 1e-12f) continue;
            const glm::vec3 s = t.mid - o.a, w = glm::cross(s, o.e1);
            const float x = glm::dot(s, h) / det, y = glm::dot(t.n, w) / det, d = glm::dot(o.e2, w) / det * (same_way > 0.0f ? -1.0f : 1.0f);      // (d: how far it is over that cloth's outside)
            if (x < 0.0f || y < 0.0f || x + y > 1.0f || d > kUnder || d < -kSunk) continue;
            (same_way > 0.0f ? on : back) = true;
        }
        if (on) over[t.piece] += t.area;
        else if (back) wrong[t.piece] += t.area;
    }
    // ---- a rolled sleeve's band may lie on it inside out: turned
    for (Face& t : faces) {
        if (!sewn_on(t.piece) || wrong[t.piece] < 0.6f * total[t.piece]) continue;
        over[t.piece] = total[t.piece];
        t.n = -t.n;
        std::swap(indices[t.at + 1], indices[t.at + 2]); std::swap(t.e1, t.e2);
        for (size_t k = 0; k < 3; ++k) if (glm::vec3& n = v[indices[t.at + k]].normal; glm::dot(n, t.n) < 0.0f) n = -n;
    }
    const auto lies = [&](const Face& t) { return sewn_on(t.piece) && over[t.piece] >= 0.6f * total[t.piece]; };
    if (std::none_of(faces.begin(), faces.end(), lies)) return 0;
    // ---- the nearest place of the cloth they lie on: of what looks the way `n` does (none asked: any), straight under or over the point
    struct Foot { const Face* on = nullptr; glm::vec3 share{ 0.0f }, at{ 0.0f }; float high = 0.0f; };
    const auto foot = [&](const glm::vec3& p, const glm::vec3* n) {
        Foot out;
        const auto it = grid.find(Key{ cell(p.x), cell(p.y), cell(p.z), 0 });
        if (it == grid.end()) return out;
        float best = kUnder * kUnder;
        for (uint32_t j : it->second) {
            const Face& o = faces[j];
            if (lies(o) || (n && glm::dot(o.n, *n) < 0.3f)) continue;
            const glm::vec3 s = drape::nearest_of(p, o.a, o.a + o.e1, o.a + o.e2), q = o.a + o.e1 * s.y + o.e2 * s.z, d = p - q;
            const float h = glm::dot(d, o.n), l2 = glm::dot(d, d);
            if (l2 < best && l2 - h * h < 2e-6f) { best = l2; out = { &o, s, q, h }; }
        }
        return out;
    };
    // ---- what of them is folded back under, or a wall down to the cloth, goes: nobody sees it, and it was half missing
    std::vector<uint8_t> gone(faces.size(), 0);
    std::vector<float> less(all.count.size(), 0.0f);
    for (size_t i = 0; i < faces.size(); ++i) {
        const Face& t = faces[i];
        if (!lies(t) || foot(t.mid, &t.n).on || !foot(t.mid, nullptr).on) continue;
        gone[i] = 1; less[t.piece] += t.area;
    }
    for (size_t i = 0; i < faces.size(); ++i) gone[i] = gone[i] && less[faces[i].piece] < 0.6f * total[faces[i].piece];
    // ---- by places: which are on a free edge, which belong to the cloth under it as well (sewn to it there: those stay)
    std::unordered_map<Key, uint32_t, Hash> at;
    std::vector<uint32_t> place(v.size(), ~0u);
    std::vector<glm::vec3> was, looks;
    for (size_t i = 0; i < faces.size(); ++i) if (lies(faces[i]) && !gone[i]) for (size_t k = 0; k < 3; ++k) {
        const uint32_t c = indices[faces[i].at + k];
        const glm::vec3 q = v[c].position * 2e4f;
        const auto [it, fresh] = at.try_emplace(Key{ int32_t(std::lround(q.x)), int32_t(std::lround(q.y)), int32_t(std::lround(q.z)), 0 }, uint32_t(was.size()));
        if (fresh) { was.push_back(v[c].position); looks.push_back(glm::vec3(0.0f)); }
        place[c] = it->second;
        looks[it->second] += faces[i].n * faces[i].area;
    }
    struct Rim { uint32_t to[2]{}; uint8_t n = 0; bool stays = false; };
    std::vector<Rim> rim(was.size());
    for (const Face& t : faces) if (!lies(t)) for (size_t k = 0; k < 3; ++k) {
        const glm::vec3 q = v[indices[t.at + k]].position * 2e4f;
        if (const auto it = at.find(Key{ int32_t(std::lround(q.x)), int32_t(std::lround(q.y)), int32_t(std::lround(q.z)), 0 }); it != at.end()) rim[it->second].stays = true;
    }
    std::unordered_map<uint64_t, int> used;
    for (size_t i = 0; i < faces.size(); ++i) if (lies(faces[i]) && !gone[i]) for (size_t k = 0; k < 3; ++k) {
        const uint32_t x = place[indices[faces[i].at + k]], y = place[indices[faces[i].at + (k + 1) % 3]];
        if (x != y) ++used[uint64_t(std::min(x, y)) << 32 | std::max(x, y)];
    }
    for (const auto& [e, times] : used) if (times == 1) for (const auto& [x, y] : { std::pair{ uint32_t(e >> 32), uint32_t(e) }, std::pair{ uint32_t(e), uint32_t(e >> 32) } }) {
        Rim& r = rim[x];
        if (r.n < 2) r.to[r.n] = y;
        r.n = uint8_t(std::min(r.n + 1, 3));
    }
    // ---- its edge runs in a line: a notch is filled, a pocket's corner (still one 3 cm further on) stays
    std::vector<glm::vec3> now = was;
    std::vector<uint32_t> go;
    const auto along = [&](uint32_t i, int way) {
        uint32_t from = i, here = rim[i].to[way];
        float l = glm::distance(was[i], was[here]);
        while (l < 0.03f && rim[here].n == 2 && here != i) { const uint32_t to = rim[here].to[0] == from ? rim[here].to[1] : rim[here].to[0]; l += glm::distance(was[here], was[to]); from = here; here = to; }
        return was[here];
    };
    for (uint32_t i = 0; i < rim.size(); ++i) {
        if (rim[i].n != 2 || rim[i].stays) continue;
        const glm::vec3 a = was[i] - along(i, 0), b = along(i, 1) - was[i];
        if (glm::dot(a, b) > 0.64f * glm::length(a) * glm::length(b)) go.push_back(i);
    }
    std::vector<glm::vec3> next = now;
    for (int round = 0; round < kRounds; ++round) {
        for (uint32_t i : go) next[i] = now[i] * 0.5f + (now[rim[i].to[0]] + now[rim[i].to[1]]) * 0.25f;
        for (uint32_t i : go) now[i] = next[i];
    }
    for (uint32_t i : go) if (const float l = glm::distance(now[i], was[i]); l > kFar) now[i] = was[i] + (now[i] - was[i]) * (kFar / l);
    for (int again = 0; again < 3; ++again) for (size_t i = 0; i < faces.size(); ++i) {
        if (!lies(faces[i]) || gone[i]) continue;
        uint32_t c[3];
        for (size_t k = 0; k < 3; ++k) c[k] = place[indices[faces[i].at + k]];
        if (glm::dot(glm::cross(now[c[1]] - now[c[0]], now[c[2]] - now[c[0]]) * way, faces[i].n) < 0.2f * faces[i].area) for (uint32_t x : c) now[x] = was[x];
    }
    // ---- and every place down on the cloth, with its bones
    std::vector<Vertex> bones(was.size());
    std::vector<uint8_t> laid(was.size(), 0);
    for (uint32_t i = 0; i < was.size(); ++i) {
        const float l = glm::length(looks[i]);
        if (rim[i].stays || l < 1e-12f) continue;
        const glm::vec3 n = looks[i] / l;
        const Foot f = foot(now[i], &n);
        if (!f.on) continue;
        now[i] = f.at + f.on->n * (rim[i].n ? kDown : std::max(f.high, kUp));
        bones[i] = mixed(skin, { indices[f.on->at], indices[f.on->at + 1], indices[f.on->at + 2] }, f.share);
        laid[i] = 1;
    }
    int n = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        const float l = glm::length(v[i].normal);
        if (place[i] == ~0u || l < 1e-6f) continue;
        ++n;
        if (const float m = glm::length(looks[place[i]]); rim[place[i]].n && m > 1e-12f) v[i].normal = looks[place[i]] * (std::max(l, kSewn) / m);      // (it leaned over to the wall that went)
        else if (l < 0.9f * kSewn) v[i].normal *= kSewn / l;
        v[i].position = now[place[i]];
        if (laid[place[i]]) skin[i] = bones[place[i]];
    }
    for (size_t i = 0; i < faces.size(); ++i) if (gone[i]) indices[faces[i].at + 1] = indices[faces[i].at + 2] = indices[faces[i].at];
    return n;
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

int edging(std::vector<Vertex>& v, const std::vector<uint32_t>& indices) {
    constexpr float kPx = 8192.0f, kTop = 4.0f * 18.0f;      // (both of a garment's picture numbers count in 8192ths; tops are region 18)
    constexpr float kLeft = 8022.5f, kRight = 8192.0f, kFirst = 1170.0f, kLast = 1845.0f;      // where the strips are
    constexpr float kToLeft = 7318.0f, kToFirst = 1470.0f, kShare = 0.7f;                      // the front of the top; it is shorter than they are
    const auto in = [&](const Vertex& q) { const float x = (q.uv.x - kTop) * kPx, y = q.uv.y * kPx; return x > kLeft && x < kRight && y > kFirst && y < kLast; };
    if (std::none_of(v.begin(), v.end(), in)) return 0;
    // (without the triangles that lie across two parts of the picture: thinning left some at every seam, and all would be one piece)
    std::vector<uint32_t> whole;
    whole.reserve(indices.size());
    for (size_t f = 0; f + 2 < indices.size(); f += 3) {
        const glm::vec2 a = v[indices[f]].uv, b = v[indices[f + 1]].uv, c = v[indices[f + 2]].uv;
        if (std::max({ glm::distance(a, b), glm::distance(b, c), glm::distance(c, a) }) * kPx < 90.0f) whole.insert(whole.end(), { indices[f], indices[f + 1], indices[f + 2] });
    }
    const Pieces all = pieces(v, whole, true);
    std::vector<uint8_t> strip(all.count.size(), 1), done(v.size(), 0);      // (a whole piece or none of it: the back's hem reaches over there too)
    for (size_t i = 0; i < all.face.size(); ++i) for (size_t k = 0; k < 3; ++k) if (!in(v[whole[all.face[i] + k]])) strip[all.piece[i]] = 0;
    int n = 0;
    for (size_t i = 0; i < all.face.size(); ++i) for (size_t k = 0; k < 3; ++k) {
        const uint32_t c = whole[all.face[i] + k];
        if (!strip[all.piece[i]] || done[c]) continue;
        done[c] = 1; ++n;
        v[c].uv.x += (kToLeft - kLeft) / kPx;
        v[c].uv.y = (kToFirst + (v[c].uv.y * kPx - kFirst) * kShare) / kPx;
    }
    return n;
}

int iron(std::vector<Vertex>& v, const std::vector<uint32_t>& indices) {
    constexpr float kLook = 0.03f, kWide = 0.017f, kMost = 0.0040f, kGo = 0.02f;      // (how far round it cloth is looked at, a pleat's width and size, how far a point may go: metres, square metres)
    const Pieces all = pieces(v, indices);
    // ---- the places where points meet, the triangles between them, and the edges these share
    struct Face { uint32_t c[3], piece; glm::vec3 n, mid; float area; };
    std::unordered_map<Key, uint32_t, Hash> at;
    std::vector<uint32_t> of(v.size(), ~0u);
    std::vector<glm::vec3> p;
    std::vector<Face> faces;
    faces.reserve(all.face.size());
    float sense = 0.0f;
    for (size_t i = 0; i < all.face.size(); ++i) {
        Face t{};
        t.piece = all.piece[i];
        glm::vec3 looks(0.0f);
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t c = indices[all.face[i] + k];
            if (of[c] == ~0u) {
                const glm::vec3 q = v[c].position * 2e4f;
                const auto [it, fresh] = at.try_emplace(Key{ int32_t(std::lround(q.x)), int32_t(std::lround(q.y)), int32_t(std::lround(q.z)), 0 }, uint32_t(p.size()));
                if (fresh) p.push_back(v[c].position);
                of[c] = it->second;
            }
            t.c[k] = of[c]; looks += v[c].normal;
        }
        t.n = glm::cross(p[t.c[1]] - p[t.c[0]], p[t.c[2]] - p[t.c[0]]);
        const float l = glm::length(t.n);
        if (l < 1e-11f) continue;
        t.n /= l; t.area = l * 0.5f; t.mid = (p[t.c[0]] + p[t.c[1]] + p[t.c[2]]) / 3.0f;
        sense += glm::dot(t.n, looks) * t.area;
        faces.push_back(t);
    }
    if (faces.empty()) return 0;
    const float way = sense < 0.0f ? -1.0f : 1.0f;
    for (Face& t : faces) t.n *= way;
    std::vector<Side> sides;
    sides.reserve(faces.size() * 3);
    for (uint32_t i = 0; i < faces.size(); ++i) for (size_t k = 0; k < 3; ++k) {
        const uint32_t a = faces[i].c[k], b = faces[i].c[(k + 1) % 3];
        sides.push_back({ uint64_t(std::min(a, b)) << 32 | std::max(a, b), i });
    }
    std::sort(sides.begin(), sides.end(), [](const Side& a, const Side& b) { return a.edge != b.edge ? a.edge < b.edge : a.face < b.face; });
    std::vector<std::array<uint32_t, 3>> next_to(faces.size(), { ~0u, ~0u, ~0u });
    for (size_t k = 0; k + 1 < sides.size(); ++k) {
        if (sides[k].edge != sides[k + 1].edge || (k && sides[k - 1].edge == sides[k].edge) || (k + 2 < sides.size() && sides[k + 2].edge == sides[k].edge)) continue;
        for (const auto& [f, g] : { std::pair{ sides[k].face, sides[k + 1].face }, std::pair{ sides[k + 1].face, sides[k].face } })
            for (uint32_t& q : next_to[f]) if (q == ~0u) { q = g; break; }
    }
    // ---- cloth of two walls, an outer and a lining joined at the hems, is left alone: what lies round a place there looks both ways
    {
        std::unordered_map<Key, std::pair<glm::vec3, float>, Hash> box;
        for (const Face& t : faces) { auto& q = box[Key{ int32_t(std::floor(t.mid.x / 0.02f)), int32_t(std::floor(t.mid.y / 0.02f)), int32_t(std::floor(t.mid.z / 0.02f)), int32_t(t.piece) }]; q.first += t.n * t.area; q.second += t.area; }
        std::vector<float> one(all.count.size(), 0.0f), sum(all.count.size(), 0.0f);
        for (const auto& [k, q] : box) { one[size_t(k.r)] += glm::length(q.first); sum[size_t(k.r)] += q.second; }
        for (Face& t : faces) if (one[t.piece] < 0.7f * sum[t.piece]) t.piece = ~0u;
    }
    // ---- which way the cloth round each of them looks, as far as one comes along it, and who looks the other way
    std::vector<glm::vec3> round(faces.size(), glm::vec3(0.0f));
    std::vector<uint8_t> under(faces.size(), 0);
    std::vector<uint32_t> seen(faces.size(), ~0u);
    std::vector<std::pair<uint32_t, float>> todo;
    for (uint32_t i = 0; i < faces.size(); ++i) {
        if (faces[i].piece == ~0u) continue;
        todo.assign(1, { i, 0.0f }); seen[i] = i;
        for (size_t k = 0; k < todo.size(); ++k) {
            const auto [f, l] = todo[k];
            round[i] += faces[f].n * faces[f].area;
            for (uint32_t g : next_to[f]) {
                if (g == ~0u || seen[g] == i) continue;
                if (const float m = l + glm::distance(faces[f].mid, faces[g].mid); m < kLook) { seen[g] = i; todo.push_back({ g, m }); }
            }
        }
        under[i] = glm::dot(round[i], faces[i].n) < 0.0f;
    }
    // ---- joined into places; one with cloth all round it, narrow and not at a collar, is a pleat
    std::vector<uint32_t> up(faces.size());
    for (uint32_t i = 0; i < up.size(); ++i) up[i] = i;
    const auto root = [&](uint32_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
    std::vector<float> rim(faces.size(), 0.0f), open(faces.size(), 0.0f), size(faces.size(), 0.0f);
    std::vector<uint8_t> held(p.size(), 0);      // (on an edge of the cloth: stays)
    for (int pass = 0; pass < 2; ++pass)
        for (size_t s = 0; s < sides.size();) {
            size_t e = s;
            while (e < sides.size() && sides[e].edge == sides[s].edge) ++e;
            const uint32_t a = uint32_t(sides[s].edge >> 32), b = uint32_t(sides[s].edge);
            if (e - s == 2) {
                const uint32_t f = sides[s].face, g = sides[s + 1].face;
                if (!pass && under[f] && under[g]) up[root(f)] = root(g);
                if (pass && under[f] != under[g]) {
                    const uint32_t in = under[f] ? f : g, out = under[f] ? g : f;
                    rim[root(in)] += glm::distance(p[a], p[b]);
                    if (glm::dot(faces[out].n, round[in]) < 0.0f) open[root(in)] += glm::distance(p[a], p[b]);      // (it goes on the same way: a hem turned under, seen from its fold)
                }
            } else if (pass) {
                held[a] = held[b] = 1;
                for (size_t k = s; k < e; ++k) if (under[sides[k].face]) open[root(sides[k].face)] += glm::distance(p[a], p[b]);
            }
            s = e;
        }
    for (uint32_t i = 0; i < faces.size(); ++i) if (under[i]) size[root(i)] += faces[i].area;
    std::vector<uint8_t> go(p.size(), 0), pleat(faces.size(), 0);
    bool any = false;
    for (uint32_t i = 0; i < faces.size(); ++i) {
        if (!under[i]) continue;
        const uint32_t r = root(i);
        const bool collar = faces[i].mid.y > 1.42f && std::abs(faces[i].mid.x) < 0.13f;
        if (collar || open[r] > 0.1f * rim[r] || size[r] > kMost || 2.0f * size[r] > kWide * rim[r]) { for (uint32_t c : faces[i].c) held[c] = 1; continue; }
        pleat[i] = 1; any = true;
        for (uint32_t c : faces[i].c) go[c] = 1;
    }
    if (!any) return 0;
    // ---- and the cloth a triangle further round it, evened out until nothing looks the other way
    for (int ring = 0; ring < 2; ++ring) {
        std::vector<uint8_t> more = go;
        for (const Face& t : faces) if (go[t.c[0]] || go[t.c[1]] || go[t.c[2]]) for (uint32_t c : t.c) more[c] = 1;
        go.swap(more);
    }
    std::vector<uint32_t> points, work;
    for (uint32_t i = 0; i < p.size(); ++i) if (go[i] && !held[i]) points.push_back(i);
    for (uint32_t i = 0; i < faces.size(); ++i) if (const auto& c = faces[i].c; go[c[0]] || go[c[1]] || go[c[2]]) work.push_back(i);
    std::vector<glm::vec3> now = p, sum(p.size());
    std::vector<float> weight(p.size());
    for (int again = 0; again < 60; ++again) {
        for (uint32_t i : points) { sum[i] = glm::vec3(0.0f); weight[i] = 0.0f; }
        for (uint32_t f : work) for (size_t k = 0; k < 3; ++k) { const uint32_t a = faces[f].c[k]; sum[a] += now[faces[f].c[(k + 1) % 3]] + now[faces[f].c[(k + 2) % 3]]; weight[a] += 2.0f; }
        for (uint32_t i : points) if (weight[i] > 0.0f) {
            now[i] += (sum[i] / weight[i] - now[i]) * 0.5f;
            if (const float l = glm::distance(now[i], p[i]); l > kGo) now[i] = p[i] + (now[i] - p[i]) * (kGo / l);
        }
        if (again < 24 || again % 5 != 4) continue;
        if (std::none_of(work.begin(), work.end(), [&](uint32_t f) { const auto& c = faces[f].c; return glm::dot(glm::cross(now[c[1]] - now[c[0]], now[c[2]] - now[c[0]]) * way, round[f]) < 0.0f && pleat[f]; })) break;
    }
    // ---- their normals anew
    std::vector<glm::vec3> looks(p.size(), glm::vec3(0.0f));
    for (const Face& t : faces) { const glm::vec3 n = glm::cross(now[t.c[1]] - now[t.c[0]], now[t.c[2]] - now[t.c[0]]) * way; for (uint32_t c : t.c) looks[c] += n; }
    std::vector<uint8_t> moved(p.size(), 0);
    for (uint32_t i : points) moved[i] = now[i] != p[i];
    for (size_t i = 0; i < v.size(); ++i) {
        if (of[i] == ~0u || !moved[of[i]]) continue;
        v[i].position = now[of[i]];
        if (const float l = glm::length(looks[of[i]]); l > 1e-12f) v[i].normal = looks[of[i]] * (glm::length(v[i].normal) / l);
    }
    return int(std::count(moved.begin(), moved.end(), uint8_t(1)));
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
