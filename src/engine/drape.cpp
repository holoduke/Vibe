#include "engine/drape.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <unordered_map>

#include <glm/gtc/packing.hpp>

namespace vibe::drape {
namespace {
struct FileVert { glm::vec3 p, n; glm::vec2 uv; uint8_t b[4], w[4]; };
static_assert(sizeof(FileVert) == 40);
bool cloth_region(int r) { return r == 18 || r == 19 || r == 26 || r == 28; }      // (make_mh_people.py PART + 16: tops, bottoms, a garment in its own colours, a third one)

struct Key {
    int32_t x, y, z, r;
    bool operator==(const Key&) const = default;
};
struct KeyHash {
    size_t operator()(const Key& k) const { return size_t(uint32_t(k.x) * 73856093u ^ uint32_t(k.y) * 19349663u ^ uint32_t(k.z) * 83492791u ^ uint32_t(k.r) * 2654435761u); }
};
} // namespace

std::span<const uint8_t> room_of(std::span<const uint8_t> file, std::string_view name, uint32_t vertices) {
    uint32_t n = 0;
    if (file.size() < 8 || std::memcmp(file.data(), "CRM1", 4) != 0) return {};
    std::memcpy(&n, file.data() + 4, 4);
    if (n > 4096 || file.size() < 8 + size_t(n) * 48) return {};
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t* e = file.data() + 8 + size_t(i) * 48;
        char is[41]{};
        uint32_t nv = 0, at = 0;
        std::memcpy(is, e, 40); std::memcpy(&nv, e + 40, 4); std::memcpy(&at, e + 44, 4);
        if (name != is) continue;
        if (nv != vertices || size_t(at) + size_t(nv) * 2 > file.size()) return {};
        return file.subspan(at, size_t(nv) * 2);
    }
    return {};
}

// The place of triangle a b c nearest to p, as shares of its corners.
static glm::vec3 nearest_of(glm::vec3 p, glm::vec3 a, glm::vec3 b, glm::vec3 c) {
    const glm::vec3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return { 1, 0, 0 };
    const glm::vec3 bp = p - b;
    const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return { 0, 1, 0 };
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) { const float t = d1 / (d1 - d3); return { 1 - t, t, 0 }; }
    const glm::vec3 cp = p - c;
    const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return { 0, 0, 1 };
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) { const float t = d2 / (d2 - d6); return { 1 - t, 0, t }; }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f) { const float t = (d4 - d3) / (d4 - d3 + d5 - d6); return { 0, 1 - t, t }; }
    const float k = 1.0f / (va + vb + vc);
    return { 1 - (vb + vc) * k, vb * k, vc * k };
}

// Of a cooked body's bones by their names: which arm each is of.
static std::vector<uint8_t> parts_of(std::span<const uint8_t> q, uint32_t nb) {
    std::vector<uint8_t> out(nb, Body);
    for (uint32_t i = 0; i < nb; ++i) {
        char name[33]{};
        std::memcpy(name, q.data() + 16 + size_t(i) * 60, 32);
        const std::string_view s(name);
        const auto has = [&](std::string_view w) { return s.find(w) != s.npos; };
        if (has("LeftArm") || has("LeftForeArm") || has("LeftHand")) out[i] = ArmL;
        else if (has("RightArm") || has("RightForeArm") || has("RightHand")) out[i] = ArmR;
        else if (has("upperarm_") || has("lowerarm_") || has("metacarpal_")) out[i] = s.ends_with("_l") ? ArmL : ArmR;
    }
    return out;
}

bool build(std::span<const uint8_t> qchar, float scale, std::span<const uint8_t> room, Net& out) {
    out = Net{};
    uint32_t h[3]{};
    if (qchar.size() < 16 || std::memcmp(qchar.data(), "QCH1", 4) != 0) return false;
    std::memcpy(h, qchar.data() + 4, 12);
    const uint32_t nb = h[0], nv = h[1], ni = h[2];
    if (!nb || nb > 255 || !nv || nv > kMostVertices || ni > 12000000 || room.size() != size_t(nv) * 2 || scale <= 0.0f ||
        qchar.size() < 16 + size_t(nb) * 60 + size_t(nv) * sizeof(FileVert) + size_t(ni) * 4) return false;
    std::vector<FileVert> verts(nv);
    std::vector<uint32_t> indices(ni);
    std::memcpy(verts.data(), qchar.data() + 16 + size_t(nb) * 60, size_t(nv) * sizeof(FileVert));
    std::memcpy(indices.data(), qchar.data() + 16 + size_t(nb) * 60 + size_t(nv) * sizeof(FileVert), size_t(ni) * 4);
    if (std::any_of(indices.begin(), indices.end(), [nv](uint32_t i) { return i >= nv; })) return false;
    const std::vector<uint8_t> parts = parts_of(qchar, nb);
    // ---- where the cloth's vertices meet is one particle
    out.of.assign(nv, 0);
    std::unordered_map<Key, uint32_t, KeyHash> at;
    at.reserve(nv / 2);
    std::vector<glm::vec3> pos, nrm;
    std::vector<int> region, kind;
    std::vector<uint32_t> first;
    auto cloth = [&](uint32_t v) { return cloth_region(int(std::floor(verts[v].uv.x * 0.25f))); };
    for (uint32_t v : indices) {
        if (out.of[v] || !cloth(v)) continue;
        const FileVert& r = verts[v];
        const glm::vec3 q = r.p * 2e4f;
        const int reg = int(std::floor(r.uv.x * 0.25f));
        const auto [it, fresh] = at.try_emplace(Key{ int32_t(std::lround(q.x)), int32_t(std::lround(q.y)), int32_t(std::lround(q.z)), reg }, uint32_t(pos.size()));
        const uint32_t i = it->second;
        const uint8_t in = room[size_t(v) * 2], o = room[size_t(v) * 2 + 1];
        const int k = in == 255 ? Fixed : in == 254 ? Along : Free;
        if (fresh) {
            if (pos.size() >= kMostParticles) return false;
            pos.push_back(r.p * scale); nrm.push_back(glm::vec3(0.0f)); region.push_back(reg); kind.push_back(k); first.push_back(v);
        } else if (kind[i] != Free && k == Free) { kind[i] = Free; first[i] = v; }      // (one side says it lies on something, the other knows its room)
        const float l = glm::length(r.n);
        if (l > 1e-6f) nrm[i] += r.n * ((o != 255 && (o & 128)) ? -1.0f / l : 1.0f / l);
        out.of[v] = uint16_t(i + 1);
    }
    const uint32_t n = uint32_t(pos.size());
    if (!n) return false;
    for (uint32_t i = 0; i < n; ++i) {
        const float l = glm::length(nrm[i]);
        if (l > 1e-4f) nrm[i] /= l;
        else { const glm::vec3 m = verts[first[i]].n; nrm[i] = m / std::max(glm::length(m), 1e-6f); }
    }
    // ---- its neighbours, in order round it: each triangle gives one pair (the next, the one after), seen from outside
    struct Pair { uint32_t i; uint16_t a, b; };
    std::vector<Pair> pairs;
    pairs.reserve(indices.size());
    std::vector<std::array<uint32_t, 3>> tris;
    std::vector<uint32_t> piece(n);
    for (uint32_t i = 0; i < n; ++i) piece[i] = i;
    auto piece_of = [&](uint32_t i) { while (piece[i] != i) i = piece[i] = piece[piece[i]]; return i; };
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        uint32_t c[3];
        bool ok = true;
        for (int k = 0; k < 3; ++k) { const uint16_t p = out.of[indices[t + size_t(k)]]; ok = ok && p; c[k] = uint32_t(p) - 1u; }
        if (!ok || c[0] == c[1] || c[1] == c[2] || c[2] == c[0]) continue;
        const glm::vec3 f = glm::cross(pos[c[1]] - pos[c[0]], pos[c[2]] - pos[c[0]]);
        if (glm::dot(f, nrm[c[0]] + nrm[c[1]] + nrm[c[2]]) < 0.0f) std::swap(c[1], c[2]);
        for (int k = 0; k < 3; ++k) pairs.push_back({ c[k], uint16_t(c[(k + 1) % 3]), uint16_t(c[(k + 2) % 3]) });
        tris.push_back({ c[0], c[1], c[2] });
        for (int k = 1; k < 3; ++k) if (const uint32_t a = piece_of(c[0]), b = piece_of(c[k]); a != b) piece[std::max(a, b)] = std::min(a, b);
    }
    std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& x, const Pair& y) { return x.i < y.i; });
    out.particles.resize(n);
    out.ring.assign(size_t(n) * kRing, 0);
    std::vector<uint8_t> count(n, 0), edge(n, 0);
    size_t p0 = 0;
    for (uint32_t i = 0; i < n; ++i) {
        size_t p1 = p0;
        while (p1 < pairs.size() && pairs[p1].i == i) ++p1;
        uint16_t* r = out.ring.data() + size_t(i) * kRing;
        uint32_t m = 0;
        std::array<bool, 128> done{};
        const size_t np = std::min<size_t>(p1 - p0, done.size());
        auto seen = [&](uint16_t q) { for (uint32_t k = 0; k < m; ++k) if ((r[k] & 0x7FFF) == q) return true; return false; };
        bool closed = false;
        for (bool open : { true, false })      // (first what starts at an edge of the cloth, then what closes)
            for (size_t s = 0; s < np && m < kRing && !closed; ++s) {
                if (done[s]) continue;
                const uint16_t a = pairs[p0 + s].a;
                if (open && std::any_of(pairs.begin() + ptrdiff_t(p0), pairs.begin() + ptrdiff_t(p0 + np), [a](const Pair& q) { return q.b == a; })) continue;
                if (seen(a)) { done[s] = true; continue; }
                const uint32_t start = m;
                r[m++] = a;
                size_t at_pair = s;
                while (at_pair < np) {
                    done[at_pair] = true;
                    const uint16_t b = pairs[p0 + at_pair].b;
                    // (round: the flag on the last one means it and the first - so nothing may come after it)
                    if (b == (r[start] & 0x7FFF)) { if (start == 0 && m > 2) { r[m - 1] |= 0x8000; closed = true; } break; }
                    if (m == kRing || seen(b)) break;
                    r[m - 1] |= 0x8000;
                    r[m++] = b;
                    size_t next = np;
                    for (size_t q = 0; q < np; ++q) if (!done[q] && pairs[p0 + q].a == b) { next = q; break; }
                    at_pair = next;
                }
            }
        count[i] = uint8_t(m);
        edge[i] = m > 0 && !closed;
        p0 = p1;
    }
    // ---- SEAMS (2027-01-02): a sleeve and the body of a jumper are pieces of their own, the one's edge a few millimetres under the other. Left to
    // themselves they parted - a slit at the shoulder that one saw through. Such an edge goes along with the very place of the other it lies on. (One piece
    // it may be, joined somewhere else: what counts is that it is 3 cm and more away along the cloth.)
    std::vector<uint8_t> sewn(n, 0);
    {
        constexpr float kSeam = 0.010f, kSide = 0.03f, kAlong = 0.03f;
        std::vector<uint32_t> size(n, 0), edges;
        for (uint32_t i = 0; i < n; ++i) if (count[i]) ++size[piece_of(i)];
        for (uint32_t i = 0; i < n; ++i) if (edge[i] && kind[i] == Free) edges.push_back(i);
        std::stable_sort(edges.begin(), edges.end(), [&](uint32_t a, uint32_t b) { return size[piece_of(a)] < size[piece_of(b)]; });      // (the small piece onto the large one)
        auto box = [&](glm::vec3 p, int r) { return Key{ int32_t(std::floor(p.x / kSide)), int32_t(std::floor(p.y / kSide)), int32_t(std::floor(p.z / kSide)), r }; };
        std::unordered_map<Key, std::vector<uint32_t>, KeyHash> near_;
        for (uint32_t i : edges) near_[box(pos[i], region[i])];
        for (uint32_t t = 0; t < tris.size(); ++t) {
            const auto& c = tris[t];
            const Key lo = box(glm::min(pos[c[0]], glm::min(pos[c[1]], pos[c[2]])) - kSeam, region[c[0]]), hi = box(glm::max(pos[c[0]], glm::max(pos[c[1]], pos[c[2]])) + kSeam, region[c[0]]);
            for (int z = lo.z; z <= hi.z; ++z) for (int y = lo.y; y <= hi.y; ++y) for (int x = lo.x; x <= hi.x; ++x)
                if (const auto it = near_.find(Key{ x, y, z, lo.r }); it != near_.end()) it->second.push_back(t);
        }
        std::vector<uint8_t> host(n, 0);
        std::vector<uint32_t> seen(n, 0), todo;
        std::vector<float> way(n, 0.0f);
        uint32_t turn = 0;
        for (uint32_t i : edges) {
            if (host[i]) continue;
            // (what is near along the cloth: marked with this edge's number)
            ++turn; todo.assign(1, i); seen[i] = turn; way[i] = 0.0f;
            for (size_t at_ = 0; at_ < todo.size(); ++at_) {
                const uint32_t a = todo[at_];
                if (sewn[a]) continue;      // (its ring is its hosts now)
                for (uint32_t k = 0; k < count[a]; ++k) {
                    const uint32_t b = out.ring[size_t(a) * kRing + k] & 0x7FFFu;
                    const float w = way[a] + glm::distance(pos[a], pos[b]);
                    if (w > kAlong || (seen[b] == turn && way[b] <= w)) continue;
                    way[b] = w; seen[b] = turn; todo.push_back(b);
                }
            }
            float best = kSeam;
            glm::vec3 share(0.0f);
            const std::array<uint32_t, 3>* on = nullptr;
            for (uint32_t t : near_[box(pos[i], region[i])]) {
                const auto& c = tris[t];
                if (seen[c[0]] == turn || seen[c[1]] == turn || seen[c[2]] == turn || kind[c[0]] != Free || kind[c[1]] != Free || kind[c[2]] != Free || sewn[c[0]] || sewn[c[1]] || sewn[c[2]]) continue;
                const glm::vec3 s = nearest_of(pos[i], pos[c[0]], pos[c[1]], pos[c[2]]);
                const float d = glm::distance(pos[i], pos[c[0]] * s.x + pos[c[1]] * s.y + pos[c[2]] * s.z);
                if (d < best) { best = d; share = s; on = &c; }
            }
            if (!on) continue;
            uint16_t* r = out.ring.data() + size_t(i) * kRing;
            for (int k = 0; k < 3; ++k) { host[(*on)[size_t(k)]] = 1; r[k] = uint16_t((*on)[size_t(k)]); r[3 + k] = uint16_t(std::lround(std::clamp(share[k], 0.0f, 1.0f) * 65535.0f)); }
            count[i] = 3; sewn[i] = 1; kind[i] = Along;
        }
        out.sewn = uint32_t(std::count(sewn.begin(), sewn.end(), uint8_t(1)));
    }
    // ---- what goes along with the cloth it lies on: the three nearest places of that
    std::unordered_map<Key, std::vector<uint32_t>, KeyHash> grid;
    constexpr float kCell = 0.03f;
    auto cell = [&](glm::vec3 p, int r) { return Key{ int32_t(std::floor(p.x / kCell)), int32_t(std::floor(p.y / kCell)), int32_t(std::floor(p.z / kCell)), r }; };
    for (uint32_t i = 0; i < n; ++i) if (kind[i] == Free) grid[cell(pos[i], region[i])].push_back(i);
    for (uint32_t i = 0; i < n; ++i) {
        Particle& P = out.particles[i];
        const glm::vec3 p = pos[i];
        if (kind[i] == Along && !sewn[i]) {
            std::array<std::pair<float, uint32_t>, 3> best;
            best.fill({ 1e9f, 0u });
            const Key c = cell(p, region[i]);
            for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
                if (const auto it = grid.find(Key{ c.x + x, c.y + y, c.z + z, c.r }); it != grid.end())
                    for (uint32_t j : it->second)
                        if (const float d = glm::distance(pos[j], p); d < best[2].first) { best[2] = { d, j }; std::sort(best.begin(), best.end()); }
            uint16_t* r = out.ring.data() + size_t(i) * kRing;
            if (best[0].first > kCell) kind[i] = Fixed;
            else {
                float w[3], sum = 0.0f;
                for (int k = 0; k < 3; ++k) { w[k] = best[size_t(k)].first < 1e8f ? 1.0f / (best[size_t(k)].first + 0.002f) : 0.0f; sum += w[k]; }
                for (int k = 0; k < 3; ++k) { r[k] = uint16_t(best[size_t(k)].second); r[3 + k] = uint16_t(std::lround(w[k] / sum * 65535.0f)); }
                count[i] = 3;
            }
        }
        const uint32_t v = first[i];
        const uint8_t in = room[size_t(v) * 2], o = room[size_t(v) * 2 + 1];
        const bool is = kind[i] == Free;
        P.room = glm::packHalf2x16(glm::vec2(is ? float(in) : 0.0f, is ? float(o & 127) : 0.0f) * (kRoomUnit * scale));
        const FileVert& s = verts[v];
        std::memcpy(&P.bones, s.b, 4);
        std::memcpy(&P.weights, s.w, 4);
        for (int k = 0; k < 3; ++k) { P.rest[k] = p[k]; P.normal[k] = nrm[i][k]; }
        float arm[3] = {};
        for (int k = 0; k < 4; ++k) if (s.b[k] < parts.size()) arm[parts[s.b[k]]] += float(s.w[k]) / 255.0f;
        P.how = uint32_t(count[i]) | uint32_t(kind[i]) << 8 | uint32_t(arm[ArmL] > 0.5f ? ArmL : arm[ArmR] > 0.5f ? ArmR : Body) << 12;
        P.spare[0] = P.spare[1] = 0;
        (kind[i] == Free ? out.free : kind[i] == Along ? out.along : out.fixed)++;
    }
    return out.free > 0;
}

} // namespace vibe::drape
