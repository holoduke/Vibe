// skin_lod.cpp - see skin_lod.h.
#include "engine/skin_lod.h"

#include "engine/startup_cache.h"

#include <glm/geometric.hpp>
#include <meshoptimizer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace vibe::skinlod {

namespace {
constexpr uint32_t kVersion = 3;            // bump when the levels are made another way
constexpr size_t   kMinTris = 64, kFloorTris = 40;
constexpr float    kStepMax[kLevels] = { 0.002f, 0.004f, 0.008f, 0.015f, 0.03f, 0.05f };      // the error a step may make, as a share of the mesh's size

double area(const Vertex* v, const std::vector<uint32_t>& idx) {
    double a = 0.0;
    for (size_t t = 0; t + 2 < idx.size(); t += 3)
        a += 0.5 * double(glm::length(glm::cross(v[idx[t + 1]].position - v[idx[t]].position, v[idx[t + 2]].position - v[idx[t]].position)));
    return a;
}

// One part's chain: each level from the one before, half of its triangles.
struct Step { std::vector<uint32_t> idx; float error = 0.0f; };
std::vector<Step> chain(const Vertex* verts, size_t nv, const uint32_t* indices, size_t ni) {
    std::vector<Step> out;
    std::vector<uint32_t> src(indices, indices + ni);
    if (ni < 3 * kMinTris) return out;
    const float scale = meshopt_simplifyScale(&verts[0].position.x, nv, sizeof(Vertex));
    const double whole = area(verts, src);
    const float w[5] = { 0.06f, 0.06f, 0.06f, 0.25f, 0.25f };      // (the normal and the picture's place, lightly: every vertex keeps its own)
    float sum = 0.0f;
    std::vector<uint32_t> got(ni);
    for (int k = 0; k < kLevels; ++k) {
        const size_t target = std::max<size_t>(3 * kFloorTris, src.size() / 6 * 3);
        if (target >= src.size()) break;
        float e = 0.0f;
        size_t n = 0;
        for (int lk = k; lk < k + 5; lk += 2) {      // (a coarse mesh gives nothing at the first steps' small errors: those of the steps further on)
            got.resize(src.size());
            n = meshopt_simplifyWithAttributes(got.data(), src.data(), src.size(), &verts[0].position.x, nv, sizeof(Vertex), &verts[0].normal.x, sizeof(Vertex),
                                               w, 5, nullptr, target, kStepMax[std::min(lk, kLevels - 1)], 0u, &e);
            got.resize(n);
            if (n <= src.size() - src.size() / 6) break;
        }
        if (n < 3 || n > src.size() - src.size() / 6 || area(verts, got) < whole * double(kKeepArea)) break;
        sum += e;
        out.push_back({ got, sum * scale });
        src = got;
    }
    return out;
}
// Loose cards: which triangles hang together, in the order of a curve through them all. Empty: not a mesh of small cards.
struct Card { uint32_t key = 0; glm::vec3 mid{ 0.0f }; double area = 0.0; std::vector<uint32_t> tris; };
std::vector<Card> cards_of(const Vertex* v, size_t nv, const uint32_t* idx, size_t ni) {
    std::vector<uint32_t> up(nv);
    for (size_t i = 0; i < nv; ++i) up[i] = uint32_t(i);
    const auto root = [&up](uint32_t a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
    for (size_t t = 0; t + 2 < ni; t += 3) { const uint32_t a = root(idx[t]); up[root(idx[t + 1])] = a; up[root(idx[t + 2])] = a; }
    std::vector<int> at(nv, -1);
    std::vector<Card> c;
    for (size_t t = 0; t + 2 < ni; t += 3) { int& k = at[root(idx[t])]; if (k < 0) { k = int(c.size()); c.emplace_back(); } c[size_t(k)].tris.push_back(uint32_t(t)); }
    if (c.size() < 200 || ni / 3 > c.size() * 8) return {};
    // (a coarse head has more hairs in its brows than triangles in its skin: whatever holds one large piece is no head of hair - its skin was left out, or drawn 1.4 times as large)
    for (const Card& k : c) if (k.tris.size() > 64) return {};
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (Card& k : c) {
        for (uint32_t t : k.tris) {
            const glm::vec3 &p = v[idx[t]].position, &q = v[idx[t + 1]].position, &r = v[idx[t + 2]].position;
            const double s = 0.5 * double(glm::length(glm::cross(q - p, r - p)));
            k.area += s; k.mid += (p + q + r) * float(s / 3.0);
        }
        k.mid = k.area > 1e-12 ? k.mid / float(k.area) : v[idx[k.tris[0]]].position;
        lo = glm::min(lo, k.mid); hi = glm::max(hi, k.mid);
    }
    for (Card& k : c) {
        const glm::vec3 u = (k.mid - lo) / glm::max(hi - lo, glm::vec3(1e-6f)) * 1023.0f;
        for (int b = 9; b >= 0; --b) for (int a = 0; a < 3; ++a) k.key = (k.key << 1) | ((uint32_t(u[a]) >> b) & 1u);
    }
    std::sort(c.begin(), c.end(), [](const Card& a, const Card& b) { return a.key != b.key ? a.key < b.key : a.tris[0] < b.tris[0]; });
    return c;
}
}  // namespace

Lods build(const Vertex* verts, size_t vertex_count, const uint32_t* indices, size_t index_count, size_t split) {
    Lods L;
    if (!verts || !indices || index_count < 3 * kMinTris || vertex_count < 16) return L;
    split = std::min(split, index_count);
    if (const std::vector<Card> first = cards_of(verts, vertex_count, indices, split); !first.empty()) {
        const std::vector<Card> second = cards_of(verts, vertex_count, indices + split, index_count - split);      // (a beard; one that is no cards is drawn as it is)
        double sum = 0.0;
        for (const Card& c : first) sum += c.area;
        const float size = float(std::sqrt(sum / double(first.size())));      // (a card's own measure, m)
        std::vector<uint32_t> copy(vertex_count);
        for (int k = 0; k < 3; ++k) {
            const size_t every = size_t(2) << k;
            const int at = L.levels++;
            L.first[at] = uint32_t(L.indices.size());
            L.error[at] = size * 0.25f * float(every / 2);      // (as far as a card's edge is off: a quarter of it for one in two, half for one in four, all of it for one in eight)
            const auto put = [&](const std::vector<Card>& cards, const uint32_t* idx, size_t count) {
                if (cards.empty()) { L.indices.insert(L.indices.end(), idx, idx + count); return; }
                const float grow = std::sqrt(float(every));
                for (size_t c = every / 2; c < cards.size(); c += every) {
                    for (uint32_t t : cards[c].tris) for (int j = 0; j < 3; ++j) copy[idx[t + uint32_t(j)]] = ~0u;
                    for (uint32_t t : cards[c].tris) for (int j = 0; j < 3; ++j) {
                        const uint32_t i = idx[t + uint32_t(j)];
                        if (copy[i] == ~0u) {
                            copy[i] = uint32_t(vertex_count + L.copy_of.size());
                            L.copy_of.push_back(i); L.copy_at.push_back(cards[c].mid + (verts[i].position - cards[c].mid) * grow);
                        }
                        L.indices.push_back(copy[i]);
                    }
                }
            };
            put(first, indices, split);
            L.before[at] = uint32_t(L.indices.size()) - L.first[at];
            put(second, indices + split, index_count - split);
            L.count[at] = uint32_t(L.indices.size()) - L.first[at];
        }
        return L;
    }
    const std::vector<Step> a = chain(verts, vertex_count, indices, split), b = chain(verts, vertex_count, indices + split, index_count - split);
    const size_t n = std::max(a.size(), b.size());
    std::vector<uint32_t> part;
    for (size_t k = 0; k < n; ++k) {
        const int at = L.levels++;
        L.first[at] = uint32_t(L.indices.size());
        const auto put = [&](const std::vector<Step>& c, const uint32_t* from, size_t count) {
            const uint32_t* src = c.empty() ? from : c[std::min(k, c.size() - 1)].idx.data();
            const size_t m = c.empty() ? count : c[std::min(k, c.size() - 1)].idx.size();
            if (!c.empty()) L.error[at] = std::max(L.error[at], c[std::min(k, c.size() - 1)].error);
            if (!m) return;
            part.assign(src, src + m);
            meshopt_optimizeVertexCache(part.data(), part.data(), m, vertex_count);
            L.indices.insert(L.indices.end(), part.begin(), part.end());
        };
        put(a, indices, split);
        L.before[at] = uint32_t(L.indices.size()) - L.first[at];
        put(b, indices + split, index_count - split);
        L.count[at] = uint32_t(L.indices.size()) - L.first[at];
    }
    return L;
}

Lods cached(const Vertex* verts, size_t vertex_count, const uint32_t* indices, size_t index_count, size_t split) {
    uint64_t h = 1469598103934665603ull ^ kVersion ^ (uint64_t(split) << 20);
    const auto mix = [&h](const void* data, size_t n) {      // (eight bytes at a time)
        const auto* p = static_cast<const unsigned char*>(data);
        for (; n >= 8; p += 8, n -= 8) { uint64_t x; std::memcpy(&x, p, 8); h = (h ^ x) * 1099511628211ull; h ^= h >> 29; }
        for (; n; ++p, --n) h = (h ^ *p) * 1099511628211ull;
    };
    mix(verts, vertex_count * sizeof(Vertex));
    mix(indices, index_count * sizeof(uint32_t));
    char name[512];
    std::snprintf(name, sizeof(name), "%s/skl_%016llx.bin", cache_root().c_str(), static_cast<unsigned long long>(h));
    struct Header { uint32_t version, levels, n, copies; uint32_t first[kLevels], count[kLevels], before[kLevels]; float error[kLevels]; } hd{};
    Lods L;
    if (FILE* fp = std::fopen(name, "rb")) {
        bool ok = std::fread(&hd, sizeof(hd), 1, fp) == 1 && hd.version == kVersion && hd.levels <= uint32_t(kLevels) && hd.n < (1u << 26) && hd.copies < (1u << 22);
        if (ok) { L.indices.resize(hd.n); ok = !hd.n || std::fread(L.indices.data(), 4, hd.n, fp) == hd.n; }
        if (ok && hd.copies) {
            L.copy_of.resize(hd.copies); L.copy_at.resize(hd.copies);
            ok = std::fread(L.copy_of.data(), 4, hd.copies, fp) == hd.copies && std::fread(L.copy_at.data(), sizeof(glm::vec3), hd.copies, fp) == hd.copies;
        }
        std::fclose(fp);
        for (uint32_t i : L.indices) if (i >= vertex_count + L.copy_of.size()) { ok = false; break; }
        for (uint32_t i : L.copy_of) if (i >= vertex_count) { ok = false; break; }
        for (uint32_t k = 0; ok && k < hd.levels; ++k) ok = uint64_t(hd.first[k]) + hd.count[k] <= hd.n && hd.before[k] <= hd.count[k];
        if (ok) {
            L.levels = int(hd.levels);
            for (int k = 0; k < kLevels; ++k) { L.first[k] = hd.first[k]; L.count[k] = hd.count[k]; L.before[k] = hd.before[k]; L.error[k] = hd.error[k]; }
            return L;
        }
    }
    L = Lods{};
    L = build(verts, vertex_count, indices, index_count, split);
    if (FILE* fp = std::fopen(name, "wb")) {
        hd = {}; hd.version = kVersion; hd.levels = uint32_t(L.levels); hd.n = uint32_t(L.indices.size()); hd.copies = uint32_t(L.copy_of.size());
        for (int k = 0; k < kLevels; ++k) { hd.first[k] = L.first[k]; hd.count[k] = L.count[k]; hd.before[k] = L.before[k]; hd.error[k] = L.error[k]; }
        std::fwrite(&hd, sizeof(hd), 1, fp);
        if (!L.indices.empty()) std::fwrite(L.indices.data(), 4, L.indices.size(), fp);
        if (!L.copy_of.empty()) { std::fwrite(L.copy_of.data(), 4, L.copy_of.size(), fp); std::fwrite(L.copy_at.data(), sizeof(glm::vec3), L.copy_at.size(), fp); }
        std::fclose(fp);
    }
    return L;
}

}  // namespace vibe::skinlod
