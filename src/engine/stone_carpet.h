#pragma once
// THE STONE CARPET (2026-12-13, agent "stones2"; docs/ARCHITECTURE.md "The stone carpet"). The owner: "rocky places
// where there is no grass much more high detailed ... so we see relief" - like the cobbles. Six rounds of relief in the
// ground's own surface (marching, displacement, a fine mesh) did not read as stones; the cobbles do because they are a
// continuous carpet of distinct rounded shapes with clean outlines. So rocky ground gets a carpet of real stones, placed
// on the GPU round the eye the way the grass is (shaders/tuft_place.comp "THE STONE CARPET", kind 13 of
// vk_engine/nature/plant_gpu.cpp): world-fixed candidates, every choice a hash of the candidate, a power-law size
// (many pebbles, few big stones), kept by the ground's own material rule (rock by the slope, the scree's patches, the
// stony high ground, the sandstone country, the outcrops' rings). Each size has its own reach. Small chips
// stay nearby while larger stones remain visible across the quarry.
//
// This header is the C++ twin of shaders/stone_carpet.glsl (KEEP IN STEP: constants, hashes, order of operations) and
// makes the stones' meshes (scatter.cpp, species kSpecies0 .. + kShapes - 1). No engine types: tests/test_stone_carpet.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <glm/glm.hpp>

namespace vibe::scarpet {

constexpr int   kShapes   = 8;          // stone meshes (species kSpecies0 .. kSpecies0 + 7)
constexpr int   kSpecies0 = 37;         // = ScatterSet::kStoneSpecies0
constexpr float kRange = 132.0f;
constexpr float kCandidates = 300.0f;
constexpr float kCell = 6.0f;
// BLOCKS (2026-12-28; until then the cliffs' loose rocks were a second system, on the CPU, and the home tile's a third): the first
// kBlocks ranks of a cell are 30 cm .. 1.15 m, by a law of their own. They lie where rock breaks off - at the foot of faces, on
// steep stony slopes, in the rich stony country - and one here and there anywhere.
constexpr uint32_t kBlocks = 12u;
constexpr float kBlockMax = 1.15f, kBlockAlpha = 2.6f, kBlockRange = 230.0f;
constexpr uint32_t kPerCell = uint32_t(kCandidates * kCell * kCell) + kBlocks;
constexpr float kSizeMin = 0.02f, kSizeMax = 0.30f, kSizeAlpha = 2.2f;     // across (m); p(s) ~ s^-alpha
constexpr float kMinPx = 1.15f;
constexpr float kLod0Px = 64.0f, kLod1Px = 20.0f, kLod2Px = 5.8f;
constexpr uint32_t kRoom = 9000u;
constexpr uint32_t kDistantRoom = 22000u;    // separate from the three close lists
constexpr uint32_t kDistantTriangles = 18u;

inline bool hook_off() { static const bool b = std::getenv("VIBE_NO_STONE_CARPET") != nullptr; return b; }      // VIBE_NO_STONE_CARPET=1: no GPU stone carpet on rocky ground (2026-12-13; the "before" pictures)

// ---- hashes and noise: tuft_place.comp cl_pcg / cl_hash01, tile_noise2 (scene_ubo.glsl) ----
inline uint32_t pcg(uint32_t v) { const uint32_t s = v * 747796405u + 2891336453u; const uint32_t w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u; return (w >> 22u) ^ w; }
inline float hash01(int cx, int cz, uint32_t n, uint32_t kind) {
    return float(pcg(uint32_t(cx) ^ pcg(uint32_t(cz) ^ pcg(n ^ pcg(kind)))) >> 8u) * (1.0f / 16777216.0f);
}
constexpr float kTile = 6400.0f;
inline float fr(float v) { return v - std::floor(v); }
inline float wrap(float id, float n) { return id - n * std::floor(id / n + 0.5f); }
inline float h21(float x, float y) {
    float a = fr(x * 0.1031f), b = fr(y * 0.1031f), c = fr(x * 0.1031f);
    const float d = a * (b + 19.19f) + b * (c + 19.19f) + c * (a + 19.19f);
    a += d; b += d; c += d;
    return fr((a + b) * c);
}
inline float sstep(float e0, float e1, float x) { float t = std::fmin(std::fmax((x - e0) / (e1 - e0), 0.0f), 1.0f); return t * t * (3.0f - 2.0f * t); }
inline float noise(float x, float z, float k, float ox, float oz) {
    const float n = std::fmax(std::round(kTile * k), 1.0f);
    const float px = x * (n / kTile) + ox, pz = z * (n / kTile) + oz;
    const float ix = std::floor(px), iz = std::floor(pz), fx = px - ix, fz = pz - iz;
    const float ux = fx * fx * (3.0f - 2.0f * fx), uz = fz * fz * (3.0f - 2.0f * fz);
    const float x0 = wrap(ix, n), z0 = wrap(iz, n), x1 = wrap(ix + 1.0f, n), z1 = wrap(iz + 1.0f, n);
    const float a = h21(x0, z0), b = h21(x1, z0), c = h21(x0, z1), d = h21(x1, z1);
    return a + (b - a) * ux + (c - a) * uz + (a - b - c + d) * ux * uz;
}

// A stone's size (m across) from its hash: the power law's inverse.
inline float power_size(float u, float lo, float hi, float alpha) {
    const float e = 1.0f - alpha, a = std::pow(lo, e), b = std::pow(hi, e);
    return std::pow(a + u * (b - a), 1.0f / e);
}
inline float size_of(float u) { return power_size(u, kSizeMin, kSizeMax, kSizeAlpha); }
// The size of rank `rank` + `u` (0..1 within it): the blocks first, then the stones, each from large to small.
inline float rank_size(uint32_t rank, float u) {
    return rank < kBlocks ? power_size(1.0f - (float(rank) + u) / float(kBlocks), kSizeMax, kBlockMax, kBlockAlpha)
                          : size_of(1.0f - (float(rank - kBlocks) + u) / float(kPerCell - kBlocks));
}

// Rank sizes within a fixed world cell. A rank keeps its position, shape and size
// when the camera moves. One jittered sample per quantile preserves the size law.
inline float ranked_size(int cx, int cz, uint32_t rank, uint32_t kind) {
    return rank_size(rank, hash01(cx, cz, 0x31000000u + rank, kind));
}
inline float reach(float size) {
    return std::fmin(kRange * (size / kSizeMax) * (0.46f + 0.54f * sstep(0.03f, 0.20f, size)), kBlockRange);
}

// Each row describes one square of cells. Only the largest ranks visit the
// outer squares. The shader receives the exact same bounds in rows 6..11.
struct Band { uint32_t start, first, count, side; };
struct Schedule {
    std::array<Band, 6> bands{};
    uint32_t threads = 0;
    Schedule() {
        // The blocks, then sizes roughly 30, 19, 13, 7, 4 and 2 cm at the boundaries.
        constexpr uint32_t ends[] = {kBlocks, 330, 860, 2100, 4900, kPerCell};
        uint32_t first = 0;
        for (size_t i = 0; i < bands.size(); ++i) {
            const float max_size = rank_size(first, 0.0f);
            const uint32_t radius = uint32_t(std::ceil(reach(max_size) / kCell));
            const Band b{threads, first, ends[i] - first, 2u * radius + 1u};
            bands[i] = b;
            threads += b.side * b.side * b.count;
            first = ends[i];
        }
    }
};

// HOW STONY THE GROUND IS, 0..1 - the ground's own material rule (terrain_rm_main_ground.glsl "GROUND LAYERS": rock by the
// slope, scree in the band between turf and rock in patches) plus the stony high ground and the sandstone country.
// ny = the landscape's normal's y (from heights 1 m apart), h its height, wl the water's level there, sand = sand_ground.
namespace land_rule {
#include "../../shaders/stony_land.glsl"
}
inline float stony(float x, float z, float above, float lie = 0.0f, float loose = 0.0f) {      // stone_carpet.glsl scp_stony
    return land_rule::stonyPlace(noise(x, z, 1.0f / 520.0f, 91.0f, 17.0f), noise(x, z, 1.0f / 170.0f, 7.0f, 53.0f),
                                noise(x, z, 1.0f / 47.0f, 29.0f, 3.0f), above, x, z, lie, loose);
}
// lie, loose: how the place lies and what gathers there (engine/land_lie.h)
inline float weight(float x, float z, float h, float ny, float wl, float sand, float lie = 0.0f, float loose = 0.0f) {
    if (h < wl + 0.25f) return 0.0f;                                    // (not in or at the water)
    const float rockw = 1.0f - sstep(0.5f, 0.8f, ny);
    const float hold  = sstep(0.28f, 0.45f, ny);                        // (faces over ~70 degrees hold none; 55 - 70: knobs let into the face - carpet_place)
    float scr = sstep(0.06f, 0.32f, rockw) * (1.0f - sstep(0.62f, 0.95f, rockw));
    scr *= sstep(0.34f, 0.60f, noise(x, z, 0.19f, 57.0f, 57.0f) * 0.7f + noise(x, z, 0.71f, 11.0f, 11.0f) * 0.3f);
    const float rock   = sstep(0.15f, 0.6f, rockw);
    const float patchy = sstep(0.35f, 0.75f, noise(x, z, 0.11f, 23.0f, 71.0f));
    const float high   = sstep(75.0f, 95.0f, h) * (0.25f + 0.75f * patchy);      // (round 2: over the grass's line - 62 m put stones on the meadows by the mall)
    float w = std::fmax(scr, 0.65f * rock * (0.45f + 0.55f * patchy));
    w = std::fmax(w, std::fmax(0.45f * high, 0.75f * sand * (0.45f + 0.55f * patchy)));
    w = std::fmax(w, 0.92f * stony(x, z, h - wl, lie, loose) * (0.45f + 0.55f * patchy));
    return std::fmin(std::fmax(w * hold, 0.0f), 1.0f);
}
// The clumps: stones gather in drifts a metre or two across with sparser soil between.
inline float clump(float x, float z) { return sstep(0.25f, 0.70f, noise(x, z, 0.55f, 5.0f, 9.0f) * 0.65f + noise(x, z, 1.7f, 2.0f, 3.0f) * 0.35f); }
// The share of candidates kept where the ground's weight is w and the clump c.
inline float keep_share(float w, float c) { return std::fmin(w * (0.45f + 0.85f * c), 1.0f); }      // (round 3: denser in the clumps - round 6's kit stones, which filled them out, are off)
// (round 2: bare stretches between the stony ones - a 7 m patch noise; the placement multiplies the weight by it. Round 3:
//  only occasional gaps - the lowest ~15 % of the noise; round 2's 0.35 .. 1 over two thirds of the area emptied the scree)
inline float bare(float x, float z) { return 0.15f + 0.85f * sstep(0.16f, 0.30f, noise(x, z, 0.14f, 41.0f, 13.0f)); }
// THE GROUND UNDER A STONE (round 2; tuft_place.comp carpet_kink / carpet_ground): the lower of the line between two
// height samples and the two slopes carried in from either side - in a hollow's kink the kink, never over the line.
inline float kink(float a, float b, float c, float d, float t) {
    const float lin = b + (c - b) * t, l1 = b + (b - a) * t, l2 = c - (d - c) * (1.0f - t);
    return std::fmin(lin, std::fmax(l1, l2));
}

// HARD GROUND (round 3; tuft_place.comp on_hard, plant_gpu.cpp kHardRows): a piece of radius r at (x, z) touches a paved
// or built rectangle (x0, z0, x1, z1) or a road's capsule (a, b, half width) - then it is not placed.
inline bool touches_rect(const glm::vec4& R, float x, float z, float r) { return x > R.x - r && x < R.z + r && z > R.y - r && z < R.w + r; }
inline bool touches_road(glm::vec2 a, glm::vec2 b, float half, float x, float z, float r) {
    const glm::vec2 ab = b - a, q(x, z);
    const float t = std::fmin(std::fmax(glm::dot(q - a, ab) / std::fmax(glm::dot(ab, ab), 1e-6f), 0.0f), 1.0f);
    return glm::distance(a + ab * t, q) < half + r;
}

// One candidate as tuft_place.comp carpet_place decides it, for the tests: given the ground the GPU reads there.
struct Ground { float h = 0.0f, ny = 1.0f, wl = -100.0f, sand = 0.0f; bool hard = false; };      // hard: a road, paving, a building (the near-field bake's alpha 0, the rules picture's hard byte)
struct Stone { bool there = false; float size = 0.0f; int shape = 0; float yaw = 0.0f, bury = 0.0f; };
inline Stone decide(int cx, int cz, uint32_t cand, uint32_t kind, float x, float z, const Ground& g) {
    Stone s;
    s.size = ranked_size(cx, cz, cand, kind);
    if (g.hard) return s;
    const float w = weight(x, z, g.h, g.ny, g.wl, g.sand) * bare(x, z);
    if (w <= 0.01f) return s;
    if (hash01(cx, cz, 0x32000000u + cand, kind) >= keep_share(w, clump(x, z))) return s;
    s.there = true;
    s.shape = std::min(int(hash01(cx, cz, 0x33000000u + cand, kind) * float(kShapes)), kShapes - 1);
    s.yaw   = 6.2831853f * hash01(cx, cz, 0x34000000u + cand, kind);
    s.bury  = 0.22f + 0.30f * hash01(cx, cz, 0x35000000u + cand, kind);
    return s;
}

// ---- THE MESHES: real stones (2026-12-28; before that made by rule: ellipsoids cut by planes). Eight photo-scanned stones, hand-
// sized ones (tools/rocks/make_stones.py), told as the distance of the surface from the middle in the directions of a cube-sphere's
// points: 1 m across, the box's middle on the origin. half_h: half its height (the shader sinks it by its `bury` share of the
// height). 3072 / 768 / 192 triangles, each level every second point of the one before, and a distant shell of eleven points. Shapes 3
// and 7 are worn round (river stones). Their colour and fine normal are one picture for all levels: shaders/stone_scan.glsl.
struct StoneMesh { std::vector<glm::vec3> p, n; std::vector<uint32_t> idx; float half_h = 0.0f; };
constexpr int kGrid = 16;               // a face's grid (make_stones.py N)
#include "stone_shapes.inl"
inline float volume(const StoneMesh& m) {
    float v = 0.0f;
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) v += glm::dot(m.p[m.idx[t]], glm::cross(m.p[m.idx[t + 1]], m.p[m.idx[t + 2]])) / 6.0f;
    return v;
}
inline StoneMesh make_stone(int k, int level) {
    // (the six faces: a 17 x 17 grid each; the shared edges' points are the same directions, so no cracks)
    static const glm::vec3 F[6][3] = {      // normal, u, v
        { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } }, { { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } },
        { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 } }, { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } },
        { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 } }, { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } } };
    const auto at = [&](int f, int i, int j) {
        // (an equal-angle grid on the face: the cube-sphere's quads are more even)
        const float a = std::tan((float(i) / float(kGrid) * 2.0f - 1.0f) * 0.7853982f), b = std::tan((float(j) / float(kGrid) * 2.0f - 1.0f) * 0.7853982f);
        return glm::normalize(F[f][0] + F[f][1] * a + F[f][2] * b) * (float(kStoneRadius[k][(f * (kGrid + 1) + j) * (kGrid + 1) + i]) * 1e-4f);
    };
    StoneMesh M;
    std::vector<uint32_t> rim;      // (the points two faces of the cube share)
    if (level == 3) {
        // Six points along the widest part, three on the shoulder and two poles.
        for (int i = 0; i < 11; ++i) M.p.push_back(glm::vec3(kStoneFar[k][3 * i], kStoneFar[k][3 * i + 1], kStoneFar[k][3 * i + 2]) * 1e-4f);
        for (uint32_t i = 0; i < 3; ++i) {
            const uint32_t a = 2*i, b = a+1, c = (a+2)%6, u = 6+i, v = 6+(i+1)%3;
            M.idx.insert(M.idx.end(), {10,a,b, 10,b,c, a,b,u, b,c,u, u,c,v, u,v,9});
        }
    } else for (int f = 0; f < 6; ++f) {
        const int step = level <= 0 ? 1 : level == 1 ? 2 : 4, Q = kGrid / step;
        const uint32_t base = uint32_t(M.p.size());
        for (int j = 0; j <= Q; ++j) for (int i = 0; i <= Q; ++i) {
            if (i == 0 || j == 0 || i == Q || j == Q) rim.push_back(uint32_t(M.p.size()));
            M.p.push_back(at(f, i * step, j * step));
        }
        for (int j = 0; j < Q; ++j)
            for (int i = 0; i < Q; ++i) {
                const uint32_t a = base + uint32_t(j * (Q + 1) + i), b = a + 1, c = a + uint32_t(Q + 1), d = c + 1;
                M.idx.insert(M.idx.end(), { a, b, d, a, d, c });
            }
    }
    // outward winding: flip any triangle whose normal points in; the points' normals are the mean of the faces round them
    M.n.assign(M.p.size(), glm::vec3(0.0f));
    for (size_t t = 0; t + 2 < M.idx.size(); t += 3) {
        const glm::vec3 &A = M.p[M.idx[t]], &B = M.p[M.idx[t + 1]], &C = M.p[M.idx[t + 2]];
        glm::vec3 n = glm::cross(B - A, C - A);
        if (glm::dot(n, A + B + C) < 0.0f) { std::swap(M.idx[t + 1], M.idx[t + 2]); n = -n; }
        for (int i = 0; i < 3; ++i) M.n[M.idx[t + size_t(i)]] += n;
    }
    std::vector<glm::vec3> sum = M.n;
    for (const uint32_t i : rim) for (const uint32_t j : rim) if (j != i && glm::dot(M.p[i] - M.p[j], M.p[i] - M.p[j]) < 1e-8f) sum[i] += M.n[j];
    for (glm::vec3& n : sum) n = glm::normalize(n);
    M.n = std::move(sum);
    // exactly 1 m across (the wider of x / z), the box's middle on the origin; the same for every level (the finest one's box)
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (int f = 0; f < 6; ++f) for (int j = 0; j <= kGrid; ++j) for (int i = 0; i <= kGrid; ++i) { const glm::vec3 p = at(f, i, j); lo = glm::min(lo, p); hi = glm::max(hi, p); }
    const float sc = 1.0f / std::fmax(std::fmax(hi.x - lo.x, hi.z - lo.z), 1e-3f);
    const glm::vec3 mid = 0.5f * (lo + hi);
    for (glm::vec3& p : M.p) p = (p - mid) * sc;
    M.half_h = 0.5f * (hi.y - lo.y) * sc;
    // A coarser level leaves out points of the outline and so is a smaller stone (12 % with 192 triangles): it shrank as one walked
    // away. Grown to the same volume, its corners out as far as its faces are in.
    if (level > 0) {
        const float grow = std::cbrt(std::fmax(volume(make_stone(k, 0)), 1e-6f) / std::fmax(volume(M), 1e-6f));
        for (glm::vec3& p : M.p) p *= grow;
    }
    return M;
}

}  // namespace vibe::scarpet
