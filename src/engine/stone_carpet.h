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
constexpr uint32_t kPerCell = uint32_t(kCandidates * kCell * kCell);
constexpr float kSizeMin = 0.02f, kSizeMax = 0.30f, kSizeAlpha = 2.2f;     // across (m); p(s) ~ s^-alpha
constexpr float kMinPx = 1.15f;
constexpr float kLod0Px = 40.0f, kLod1Px = 12.0f, kLod2Px = 5.8f;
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
inline float size_of(float u) {
    const float e = 1.0f - kSizeAlpha, a = std::pow(kSizeMin, e), b = std::pow(kSizeMax, e);
    return std::pow(a + u * (b - a), 1.0f / e);
}

// Rank sizes within a fixed world cell. A rank keeps its position, shape and size
// when the camera moves. One jittered sample per quantile preserves the size law.
inline float ranked_size(int cx, int cz, uint32_t rank, uint32_t kind) {
    return size_of(1.0f - (float(rank) + hash01(cx, cz, 0x31000000u + rank, kind)) / float(kPerCell));
}
inline float reach(float size) {
    return kRange * (size / kSizeMax) * (0.46f + 0.54f * sstep(0.03f, 0.20f, size));
}

// Each row describes one square of cells. Only the largest ranks visit the
// outer squares. The shader receives the exact same bounds in rows 6..11.
struct Band { uint32_t start, first, count, side; };
struct Schedule {
    std::array<Band, 6> bands{};
    uint32_t threads = 0;
    Schedule() {
        // Sizes roughly 30, 22, 15, 9.6, 6, 3.5 and 2 cm at the boundaries.
        constexpr uint32_t ends[] = {196, 565, 1275, 2570, 5300, kPerCell};
        uint32_t first = 0;
        for (size_t i = 0; i < bands.size(); ++i) {
            const float max_size = size_of(1.0f - float(first) / float(kPerCell));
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
inline float stony(float x, float z, float above) {      // stone_carpet.glsl scp_stony
    return land_rule::stonyLand(noise(x, z, 1.0f / 520.0f, 91.0f, 17.0f), noise(x, z, 1.0f / 170.0f, 7.0f, 53.0f),
                                noise(x, z, 1.0f / 47.0f, 29.0f, 3.0f), above, std::fmax(std::fabs(x), std::fabs(z)));
}
inline float weight(float x, float z, float h, float ny, float wl, float sand) {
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
    w = std::fmax(w, 0.92f * stony(x, z, h - wl) * (0.45f + 0.55f * patchy));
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

// ---- THE MESHES: field stones made by rule (2026-12-13). A cube-sphere pushed out to the stone's surface: an ellipsoid
// (flattened, a little long), broken by 6 - 11 planes (the faces of a stone split from rock - soft-cornered on the
// rounded ones, sharp on the angular ones), roughened by a little 3D noise; then scaled to 1 m across, its middle on
// the origin. half_h: half its height (the shader sinks it by its `bury` share of the height). The first three
// levels have 768 / 192 / 48 triangles. The distant shell samples the same shape in eleven directions.
struct StoneMesh { std::vector<glm::vec3> p, n; std::vector<uint32_t> idx; float half_h = 0.0f; };

struct StoneShape {
    glm::vec3 axes{ 1.0f };
    int planes = 0;
    glm::vec3 pn[13]; float po[13];
    float round_k = 0.02f;           // the corners' soft minimum (m at radius 1)
    float rough = 0.02f;             // the noise's height
    uint32_t seed = 0;
};
inline float srnd(uint32_t& s) { s = s * 1664525u + 1013904223u; return float(s >> 8) * (1.0f / 16777216.0f); }
inline StoneShape shape_of(int k) {
    StoneShape S;
    uint32_t s = 0x51ED0000u + uint32_t(k) * 7919u;
    for (int i = 0; i < 3; ++i) srnd(s);
    S.seed = s;
    const bool angular = k != 3 && k != 7;      // six sharp-edged (split stone), two rounded (weathered)
    S.axes = glm::vec3(1.0f, 0.42f + 0.33f * srnd(s), 0.66f + 0.30f * srnd(s));
    if (k == 3 || k == 6) S.axes.y *= 0.72f;    // (two slabby ones)
    S.planes = angular ? 9 + int(srnd(s) * 3.99f) : 6 + int(srnd(s) * 2.99f);
    for (int i = 0; i < S.planes; ++i) {
        // (the planes' normals spread over the sphere; the first two roughly level - a top and a bottom bed)
        glm::vec3 d;
        if (i < 2) d = glm::vec3(srnd(s) - 0.5f, i == 0 ? 2.5f : -2.5f, srnd(s) - 0.5f);
        else { const float a = 6.2831853f * srnd(s), y = srnd(s) * 1.6f - 0.8f; d = glm::vec3(std::cos(a), y, std::sin(a)); }
        S.pn[i] = glm::normalize(d);
        S.po[i] = angular ? 0.40f + 0.26f * srnd(s) : 0.58f + 0.28f * srnd(s);
    }
    S.round_k = angular ? 0.006f : 0.08f;
    S.rough = angular ? 0.018f : 0.012f;
    return S;
}
inline float vnoise3(glm::vec3 p, uint32_t seed) {
    const glm::vec3 i = glm::floor(p), f = p - i, u = f * f * (3.0f - 2.0f * f);
    auto h = [seed](float x, float y, float z) { return float(pcg(uint32_t(int(x)) * 73856093u ^ uint32_t(int(y)) * 19349663u ^ uint32_t(int(z)) * 83492791u ^ seed) >> 8) * (1.0f / 16777216.0f); };
    const float a = h(i.x, i.y, i.z), b = h(i.x + 1, i.y, i.z), c = h(i.x, i.y + 1, i.z), d = h(i.x + 1, i.y + 1, i.z);
    const float e = h(i.x, i.y, i.z + 1), f2 = h(i.x + 1, i.y, i.z + 1), g = h(i.x, i.y + 1, i.z + 1), hh = h(i.x + 1, i.y + 1, i.z + 1);
    const float x0 = a + (b - a) * u.x, x1 = c + (d - c) * u.x, x2 = e + (f2 - e) * u.x, x3 = g + (hh - g) * u.x;
    const float y0 = x0 + (x1 - x0) * u.y, y1 = x2 + (x3 - x2) * u.y;
    return y0 + (y1 - y0) * u.z;
}
// The surface's distance from the middle along the unit direction d.
inline float radius(const StoneShape& S, glm::vec3 d) {
    const glm::vec3 q = d / S.axes;
    float r = 1.0f / std::sqrt(glm::dot(q, q));
    for (int i = 0; i < S.planes; ++i) {
        // (the plane in the ellipsoid's own frame: its offset scaled by the ellipsoid's reach along its normal)
        const float reach = glm::length(S.axes * S.pn[i]);
        const float dn = glm::dot(d, S.pn[i]);
        if (dn <= 1e-4f) continue;
        const float c = S.po[i] * reach / dn;
        // (soft minimum: the corner rounded over round_k)
        const float k = S.round_k;
        const float hh = std::fmax(k - std::fabs(r - c), 0.0f) / k;
        r = std::fmin(r, c) - hh * hh * k * 0.25f;
    }
    const glm::vec3 p = d * 3.1f;
    r *= 1.0f + S.rough * (vnoise3(p, S.seed) * 2.0f - 1.0f) + 0.5f * S.rough * (vnoise3(p * 2.3f, S.seed ^ 0x9E37u) * 2.0f - 1.0f);
    return r;
}
inline StoneMesh make_stone(int k, int level) {
    const StoneShape S = shape_of(k);
    const int Q = level <= 0 ? 8 : level == 1 ? 4 : 2;
    StoneMesh M;
    auto surf = [&](glm::vec3 d) { d = glm::normalize(d); return d * radius(S, d); };
    // (the six faces: a grid each; the shared edges' points are the same directions, so no cracks)
    static const glm::vec3 F[6][3] = {      // normal, u, v
        { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } }, { { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } },
        { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 } }, { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } },
        { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 } }, { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } } };
    if (level == 3) {
        // Six points along the widest part, three on the shoulder and two
        // poles. Smooth the normals over each facet to limit distant glints.
        auto add = [&](float angle, float y) {
            const glm::vec3 dir = S.axes * glm::vec3(std::cos(angle), y, std::sin(angle));
            M.p.push_back(surf(dir));
        };
        for (int i = 0; i < 6; ++i) add(float(i) * 1.04719755f, -0.10f);
        for (int i = 0; i < 3; ++i) add(float(2*i+1) * 1.04719755f, 1.0f);
        M.p.push_back(surf({0, 1, 0}));
        M.p.push_back(surf({0,-1, 0}));
        for (uint32_t i = 0; i < 3; ++i) {
            const uint32_t a = 2*i, b = a+1, c = (a+2)%6, u = 6+i, v = 6+(i+1)%3;
            M.idx.insert(M.idx.end(), {10,a,b, 10,b,c, a,b,u, b,c,u, u,c,v, u,v,9});
        }
        for (const auto& p : M.p) M.n.push_back(glm::normalize(p / (S.axes * S.axes)));
    } else for (int f = 0; f < 6; ++f) {
        const uint32_t base = uint32_t(M.p.size());
        for (int j = 0; j <= Q; ++j)
            for (int i = 0; i <= Q; ++i) {
                // (an equal-angle grid on the face: the cube-sphere's quads are more even)
                const float a = std::tan((float(i) / float(Q) * 2.0f - 1.0f) * 0.7853982f), b = std::tan((float(j) / float(Q) * 2.0f - 1.0f) * 0.7853982f);
                const glm::vec3 d = glm::normalize(F[f][0] + F[f][1] * a + F[f][2] * b);
                M.p.push_back(surf(d));
                // (the normal from two near directions on the sphere - the surface's, not the grid's; a coarser level
                //  takes it over a wider step: its light is the smoothed stone's)
                const float e = level <= 0 ? 0.02f : level == 1 ? 0.06f : 0.14f;
                const glm::vec3 t1 = glm::normalize(glm::cross(d, std::fabs(d.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
                const glm::vec3 t2 = glm::cross(d, t1);
                const glm::vec3 p0 = surf(d), p1 = surf(d + t1 * e) - surf(d - t1 * e), p2 = surf(d + t2 * e) - surf(d - t2 * e);
                glm::vec3 n = glm::cross(p1, p2);
                if (glm::dot(n, p0) < 0.0f) n = -n;
                M.n.push_back(glm::normalize(n));
            }
        for (int j = 0; j < Q; ++j)
            for (int i = 0; i < Q; ++i) {
                const uint32_t a = base + uint32_t(j * (Q + 1) + i), b = a + 1, c = a + uint32_t(Q + 1), d = c + 1;
                M.idx.insert(M.idx.end(), { a, b, d, a, d, c });
            }
    }
    // (outward winding: flip any triangle whose normal points in)
    for (size_t t = 0; t + 2 < M.idx.size(); t += 3) {
        const glm::vec3 &A = M.p[M.idx[t]], &B = M.p[M.idx[t + 1]], &C = M.p[M.idx[t + 2]];
        if (glm::dot(glm::cross(B - A, C - A), A + B + C) < 0.0f) std::swap(M.idx[t + 1], M.idx[t + 2]);
    }
    // 1 m across (the wider of x / z), the box's middle on the origin; the same factor for every level (the level-0 box)
    glm::vec3 lo(1e9f), hi(-1e9f);
    if (level > 0) {
        // (the level-0 stone's box, unscaled: its own points before the scaling below)
        const int Q0 = 8;
        for (int f = 0; f < 6; ++f)
            for (int j = 0; j <= Q0; ++j)
                for (int i = 0; i <= Q0; ++i) {
                    const float a = std::tan((float(i) / float(Q0) * 2.0f - 1.0f) * 0.7853982f), b = std::tan((float(j) / float(Q0) * 2.0f - 1.0f) * 0.7853982f);
                    const glm::vec3 p = surf(F[f][0] + F[f][1] * a + F[f][2] * b);
                    lo = glm::min(lo, p); hi = glm::max(hi, p);
                }
    } else for (const glm::vec3& p : M.p) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
    const float sc = 1.0f / std::fmax(std::fmax(hi.x - lo.x, hi.z - lo.z), 1e-3f);
    const glm::vec3 mid = 0.5f * (lo + hi);
    for (glm::vec3& p : M.p) p = (p - mid) * sc;
    M.half_h = 0.5f * (hi.y - lo.y) * sc;
    return M;
}

}  // namespace vibe::scarpet
