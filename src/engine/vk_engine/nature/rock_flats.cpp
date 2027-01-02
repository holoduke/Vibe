// OLD ROCK ON THE FLATS BESIDE A STEEP FACE: rock_flats.h.
//   * AT THE FOOT what fell off it: scanned blocks, large at the wall, few and small 16 m off, in fans (a noise of 11 m), not in a row.
//   * The same at the foot of any steep slope and on sharp crests, with no face near (flats_by_land).
//   * OVER THE CREST the same bed shows through the turf: wide low slabs, all lying along the rock's strike, two thirds in the ground.
// Each is let in until the LOWEST ground under its outline covers its foot - on its uphill side it is deeper in - and left out where too
// little of it would show. Its soil line, moss and the grass round it are what every rock on the ground has (shaders/ground_paste.glsl).
#include "engine/vk_engine/rock_flats.h"

#include "engine/log.h"
#include "engine/rock_folds.h"
#include "engine/bruna_vent.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace vibe::rockf {

namespace {

constexpr float kFootWide = 16.0f, kTopWide = 10.0f;      // m from the face

uint32_t mix3(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x8DA6B343u ^ b * 0xD8163841u ^ c * 0xCB1AB31Fu;
    h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; return h ^ (h >> 16);
}
float u01(uint32_t h) { return float(h >> 8) / 16777216.0f; }
float lattice(int x, int z) { return u01(mix3(uint32_t(x) + 65536u, uint32_t(z) + 65536u, 0x3E1Du)); }
float patches(glm::vec2 p) {
    const glm::vec2 i = glm::floor(p); glm::vec2 f = p - i; f = f * f * (3.0f - 2.0f * f);
    const int x = int(i.x), z = int(i.y);
    return glm::mix(glm::mix(lattice(x, z), lattice(x + 1, z), f.x), glm::mix(lattice(x, z + 1), lattice(x + 1, z + 1), f.x), f.y);
}

struct Kinds { std::vector<int> block, small, slab; };
const Kinds& kinds() {      // (the boulders' kit is the first: cliff_assets.h)
    static const Kinds k = [] {
        Kinds q;
        for (int p = 0; p < int(kit().size()) && p < 32; ++p) {
            const std::string& n = kit()[size_t(p)].name;
            if (n.rfind("boulder_l", 0) == 0 || n == "giant_whole" || n == "giant_tall") q.block.push_back(p);
            if (n.rfind("boulder_m", 0) == 0) q.small.push_back(p);
            if (n == "giant_slab" || n == "outcrop" || n == "boulder_l4" || n == "boulder_l2" || n == "boulder_m4") q.slab.push_back(p);
        }
        return q;
    }();
    return k;
}

} // namespace

FlatsNear flats_near(const FlatsGround& g, const std::vector<glm::vec3>& faces, const std::vector<const Inst*>& walls) {
    const int E = g.G - 2;
    FlatsNear F;
    F.off.assign(size_t(E) * size_t(E), 1e9f); F.level.assign(F.off.size(), 0.0f);
    const auto seed = [&](int i, int j, float y) { if (i >= 0 && j >= 0 && i < E && j < E) { F.off[size_t(j) * E + i] = 0.0f; F.level[size_t(j) * E + i] = y; } };
    for (const glm::vec3& p : faces) seed(int(std::lround((p.x - g.x0) / g.grid)), int(std::lround((p.z - g.z0) / g.grid)), p.y);
    for (const Inst* w : walls) {
        const Piece& P = kit()[size_t(w->piece)];
        const glm::mat4 Mi = glm::inverse(transform(*w));
        const int i0 = std::max(0, int((w->lo.x - g.x0) / g.grid)), i1 = std::min(E - 1, int((w->hi.x - g.x0) / g.grid) + 1);
        const int j0 = std::max(0, int((w->lo.z - g.z0) / g.grid)), j1 = std::min(E - 1, int((w->hi.z - g.z0) / g.grid) + 1);
        for (int j = j0; j <= j1; ++j)
            for (int i = i0; i <= i1; ++i) {
                const float y = g.h[size_t(j + 1) * size_t(g.G) + size_t(i) + 1];
                const glm::vec3 l = glm::vec3(Mi * glm::vec4(g.x0 + float(i) * g.grid, y, g.z0 + float(j) * g.grid, 1.0f));
                if (l.x > P.bmin.x && l.x < P.bmax.x && l.z > P.bmin.z && l.z < P.bmax.z && l.y > P.bmin.y - 1.0f && l.y < P.bmax.y) seed(i, j, 0.5f * (w->lo.y + w->hi.y));
            }
    }
    const auto from = [&](int i, int j, int a, int b, float d) {
        if (a < 0 || b < 0 || a >= E || b >= E) return;
        const size_t to = size_t(j) * E + i, at = size_t(b) * E + a;
        if (F.off[at] + d < F.off[to]) { F.off[to] = F.off[at] + d; F.level[to] = F.level[at]; }
    };
    const float s = g.grid, q = 1.4142f * g.grid;
    for (int j = 0; j < E; ++j) for (int i = 0; i < E; ++i) { from(i, j, i - 1, j, s); from(i, j, i, j - 1, s); from(i, j, i - 1, j - 1, q); from(i, j, i + 1, j - 1, q); }
    for (int j = E - 1; j >= 0; --j) for (int i = E - 1; i >= 0; --i) { from(i, j, i + 1, j, s); from(i, j, i, j + 1, s); from(i, j, i + 1, j + 1, q); from(i, j, i - 1, j + 1, q); }
    return F;
}

// (as if a face stood half the strip's width off, or nearer where a lot of rock gathers)
bool flats_by_land(const FlatsGround& g, const land_lie::Map& land, FlatsNear& F) {
    const int E = g.G - 2;
    bool any = false;
    for (int j = 0; j < E; ++j)
        for (int i = 0; i < E; ++i) {
            const float x = g.x0 + float(i) * g.grid, z = g.z0 + float(j) * g.grid, much = land.loose_at(x, z);
            if (much < 0.2f) continue;
            const float d = land_lie::kStep;      // (what rolls down comes to rest on gentle ground: none half-way a slope)
            if (std::hypot(land.height_at(x + d, z) - land.height_at(x - d, z), land.height_at(x, z + d) - land.height_at(x, z - d)) > 2.0f * d * 0.48f) continue;
            const bool crest = land.at(x, z) < -0.45f;
            const float off = (crest ? kTopWide : kFootWide) * (1.0f - 0.55f * much);
            const size_t k = size_t(j) * size_t(E) + size_t(i);
            if (off < F.off[k]) { F.off[k] = off; F.level[k] = crest ? -1e9f : 1e9f; any = true; }
        }
    return any;
}

void flats_lay(const Env& env, const FlatsGround& g, const FlatsNear& F, const std::vector<const Inst*>& walls, float gentle, int most, std::vector<Inst>& out) {
    const Kinds& K = kinds();
    if (K.block.empty() || K.small.empty() || K.slab.empty()) return;
    const int E = g.G - 2, N = E - 2 * g.margin;
    std::vector<glm::vec3> lie;                        // (x, z, width)
    for (const Inst& o : out) lie.push_back({ o.pos.x, o.pos.z, 0.5f * (o.hi.x - o.lo.x + o.hi.z - o.lo.z) });
    int put = 0;
    int no[8] = {};      // (why not, for VIBE_LOG_CLIFFS)
    for (int step = 0; step < N * N && put < most; ++step) {
        const int at = (step * 397) % (N * N), i = g.margin + at % N, j = g.margin + at / N;      // (all over the cell, not row by row)
        const float d = F.off[size_t(j) * E + i];
        if (d <= 0.5f * g.grid || d > kFootWide) continue;
        const float* h = g.h + size_t(j + 1) * size_t(g.G) + size_t(i) + 1;
        const glm::vec2 slope(h[1] - h[-1], h[g.G] - h[-g.G]);
        const glm::vec2 grad = slope / (2.0f * g.grid);
        const float sl = glm::length(grad);
        if (sl > gentle) { ++no[0]; continue; }
        const bool top = h[0] > F.level[size_t(j) * E + i];
        const float t = d / (top ? kTopWide : kFootWide);
        if (t > 1.0f) continue;
        glm::vec2 p(g.x0 + float(i) * g.grid, g.z0 + float(j) * g.grid);
        const uint32_t key = mix3(uint32_t(int(std::floor(p.x)) + 65536), uint32_t(int(std::floor(p.y)) + 65536), 0xF1A7u);
        const float fan = glm::smoothstep(0.26f, 0.56f, patches(p / 11.0f));
        const float chance = top ? 0.62f * (1.0f - t) * fan + 0.03f : 0.85f * (1.0f - t) * std::sqrt(1.0f - t) * fan + 0.05f;
        if (u01(key) > chance) { ++no[1]; continue; }
        p += 1.8f * (glm::vec2(u01(mix3(key, 1u, 1u)), u01(mix3(key, 2u, 1u))) - 0.5f);
        Inst in;
        in.why = 11;
        const float big = u01(mix3(key, 3u, 1u));
        float width;
        if (top) {
            in.piece = K.slab[mix3(key, 4u, 1u) % uint32_t(K.slab.size())];
            width = 1.4f + 3.6f * big * big;
            in.yaw = structure_at(p.x, p.y).x + 0.5f * (u01(mix3(key, 5u, 1u)) - 0.5f) + (mix3(key, 6u, 1u) & 1u ? 3.1415927f : 0.0f);
        } else {
            width = glm::mix(3.0f, 0.9f, std::sqrt(t)) * (0.45f + 1.05f * big * big);
            in.piece = width > 1.5f ? K.block[mix3(key, 4u, 1u) % uint32_t(K.block.size())] : K.small[mix3(key, 4u, 1u) % uint32_t(K.small.size())];
            in.yaw = 6.2831853f * u01(mix3(key, 5u, 1u));
        }
        bool clear = true;
        for (const glm::vec3& o : lie) if (glm::distance(glm::vec2(o), p) < (top ? 0.52f : 0.40f) * (o.z + width)) { clear = false; break; }
        if (!clear) { ++no[2]; continue; }
        const Piece& P = kit()[size_t(in.piece)];
        const glm::vec3 ext = P.bmax - P.bmin;
        in.scale = width / std::max(ext.x, ext.z);
        // (its bed leans with the ground it lies in)
        in.tilt = sl > 1e-3f ? std::atan(sl) * glm::dot(-grad / sl, glm::vec2(std::sin(in.yaw), std::cos(in.yaw))) : 0.0f;
        float low = 1e9f, high = -1e9f;
        const float ca = std::cos(in.yaw), sa = std::sin(in.yaw);
        for (int k = 0; k < 9; ++k) {
            const float a = 0.7853982f * float(k), r = k == 8 ? 0.0f : 0.46f;
            const glm::vec2 l(r * std::cos(a) * ext.x * in.scale, r * std::sin(a) * ext.z * in.scale);
            const float y = env.ground(p.x + ca * l.x + sa * l.y, p.y - sa * l.x + ca * l.y);
            low = std::min(low, y); high = std::max(high, y);
        }
        const float tall = P.bmax.y * in.scale, sunk = (top ? 0.50f : 0.22f) + 0.20f * u01(mix3(key, 7u, 1u));
        in.pos = glm::vec3(p.x, glm::mix(low, 0.5f * (low + high), 0.35f) - sunk * tall, p.y);
        if (in.pos.y + tall - high < std::max(0.14f, 0.16f * tall)) { ++no[3]; continue; }      // (nothing of it would show)
        const float wl = env.level ? env.level(p.x, p.y) : env.water;
        if (low < wl + 0.3f || volcano::touches_lava(p.x, p.y, 1.0f + 0.5f * width)) { ++no[4]; continue; }
        if (env.blocked && env.blocked(p.x, p.y, 0.5f * width)) { ++no[5]; continue; }
        if (!clear_of_roads(in, 0.0f)) {      // (off the road and its verge; the metre beyond it is for what is taller than these)
            ++no[6]; continue; }
        const glm::mat4 M = transform(in);
        in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 w = glm::vec3(M * glm::vec4((k & 1) ? P.bmax.x : P.bmin.x, (k & 2) ? P.bmax.y : P.bmin.y, (k & 4) ? P.bmax.z : P.bmin.z, 1.0f));
            in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
        }
        // (not inside a wall's own rock)
        const glm::vec3 c(p.x, in.pos.y + 0.7f * tall, p.y);
        for (const Inst* w : walls) {
            if (c.x < w->lo.x || c.x > w->hi.x || c.z < w->lo.z || c.z > w->hi.z || c.y < w->lo.y || c.y > w->hi.y) continue;
            const Piece& Q = kit()[size_t(w->piece)];
            const glm::vec3 l = glm::vec3(glm::inverse(transform(*w)) * glm::vec4(c, 1.0f));
            if (glm::all(glm::greaterThan(l, Q.bmin)) && glm::all(glm::lessThan(l, Q.bmax))) { clear = false; break; }
        }
        if (!clear) { ++no[7]; continue; }
        in.reach = 0.3f;
        lie.push_back({ p.x, p.y, width });
        out.push_back(in);
        ++put;
    }
    static const bool verbose = std::getenv("VIBE_LOG_CLIFFS") != nullptr;
    if (verbose && put + no[1] > 0) log::infof("[flats] cell (%.0f, %.0f): %d lie there; steep %d, by chance %d, beside another %d, under the ground %d, water %d, kept clear %d, road %d, in a wall %d", double(g.x0), double(g.z0), put, no[0], no[1], no[2], no[3], no[4], no[5], no[6], no[7]);
}

} // namespace vibe::rockf
