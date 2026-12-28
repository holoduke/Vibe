// A TUNNEL'S PORTAL (sector_tunnel.h; the owner, 2026-12-28: "high quality, Swiss like"): a wall of hewn granite in courses with half a stone's
// bond, its wings going down into the slope, a ring of dressed stones round the opening with a keystone, a coping with a railing on it, the
// tunnel's name in dark cast letters over the arch, a lamp either side, a signal; and before it the blue sign with how long the tunnel is.
#include "engine/sector_tunnel_kit.h"

#include <string>

namespace vibe::sector_roads::kit {
namespace {
constexpr float kWallFace = 0.45f, kFoot = -1.2f, kThick = 0.66f, kProud = 0.20f, kEnd = kPortalHalf + kPortalWing;

struct Portal { Frame F; float X; };      // (x from the road's middle, y over the road's edge, z out of the mountain)
Portal portal(const Where& at, float u, float f) {
    const At a = at.spot(u, 1.0f), b = at.spot(u, -1.0f);
    return { facing(0.5f * (a.edge + b.edge), f * glm::vec3(a.on.x, 0.0f, a.on.y)), a.w + kWallOut };
}
// How far from the middle the opening's outline, `more` wider all round, is at a height; 0: over it.
float arch_x(float y, float X, float more) {
    if (y <= kWallTop) return X + more;
    const float b = kVault + more, k = (y - kWallTop) / b; return k >= 1.0f ? 0.0f : (X + more) * std::sqrt(1.0f - k * k);
}

// The weathered granite's uv (shaders/tunnel_stone.glsl): where on the portal, which stone, how wide the opening is.
enum : uint32_t { kHewn = 48, kDressed = 48, kMortar = 60, kSill = 61, kPlate = 62 };
glm::vec2 stone(const Portal& P, uint32_t id) { return { 32.0f * float(id), 64.0f * std::round(8.0f * P.X) }; }

void wall(Text& T, const Portal& P) {
    const Frame& F = P.F;
    // the mortar behind the stones: a plain wall with the opening left out, in upright strips
    std::vector<float> xs{ -kEnd, -kPortalHalf, -P.X, P.X, kPortalHalf, kEnd };
    for (int i = 1; i < 24; ++i) xs.push_back(P.X * std::cos(kPi * float(i) / 24.0f));
    std::sort(xs.begin(), xs.end());
    const auto over = [&](float x) { const float k = x / P.X; return std::abs(k) >= 1.0f ? kFoot : kWallTop + kVault * std::sqrt(1.0f - k * k); };
    const glm::vec2 mo = stone(P, kMortar), si = stone(P, kSill);
    for (size_t i = 1; i < xs.size(); ++i) {
        const float a = xs[i - 1], b = xs[i]; const bool open = std::abs(a + b) < 2.0f * P.X; const float ya = open ? std::max(over(a), kWallTop) : kFoot, yb = open ? std::max(over(b), kWallTop) : kFoot;
        T.curved("s.t_mortar", { F.p(a, ya, kWallFace), F.z, mo + glm::vec2(a, ya) }, { F.p(b, yb, kWallFace), F.z, mo + glm::vec2(b, yb) }, { F.p(b, wall_top(b), kWallFace), F.z, mo + glm::vec2(b, wall_top(b)) }, { F.p(a, wall_top(a), kWallFace), F.z, mo + glm::vec2(a, wall_top(a)) });
    }
    // the courses: 36 to 46 cm high, stones of 60 to 130 cm
    float y = kFoot; int row = 0;
    while (y < kPortalTop - 0.05f) {
        float h = 0.36f + 0.10f * part(77u, uint32_t(row)); if (y + h > kPortalTop - 0.18f) h = kPortalTop - y;
        const float y1 = y + h;
        for (const float side : { -1.0f, 1.0f }) {
            const float in0 = arch_x(y, P.X, kThick - 0.05f), in1 = arch_x(y1, P.X, kThick - 0.05f), out0 = kPortalHalf + std::min(kPortalTop - y, kPortalWing), out1 = kPortalHalf + std::min(kPortalTop - y1, kPortalWing);
            float x = std::min(in0, in1); int k = 0; const float last = std::max(out0, out1);
            x -= row % 2 ? 0.45f : 0.0f;
            while (x < last) {
                const uint32_t seed = uint32_t(row * 512 + k * 2 + (side > 0 ? 1 : 0)); const float w = 0.62f + 0.62f * part(131u, seed), x1 = last - (x + w) < 0.40f ? last : x + w;
                const float a0 = std::clamp(x, in0, out0), a1 = std::clamp(x, in1, out1), b0 = std::clamp(x1, in0, out0), b1 = std::clamp(x1, in1, out1);
                if (std::max(b0 - a0, b1 - a1) > 0.12f) {
                    Corners q{ { side * a0, y }, { side * b0, y }, { side * b1, y1 }, { side * a1, y1 } }; if (side < 0.0f) { std::swap(q.a, q.b); std::swap(q.c, q.d); }
                    const auto j = [&](uint32_t c) { return 0.006f + 0.011f * part(521u + c, seed); };      // (hewn by hand: no joint as wide as the next)
                    q.a += glm::vec2(j(0), j(1)); q.b += glm::vec2(-j(2), j(3)); q.c += glm::vec2(-j(4), -j(5)); q.d += glm::vec2(j(6), -j(7));
                    const float t = part(211u, seed); const char* const tone = t < 0.45f ? "s.t_stone" : t < 0.78f ? "s.t_stone2" : "s.t_stone3";
                    slab(T, tone, F, q, kWallFace - 0.01f, kWallFace + 0.035f + 0.045f * part(311u, seed), 0.020f, 0.030f + 0.045f * part(331u, seed), seed, stone(P, uint32_t(part(401u, seed) * 47.99f)));
                }
                x = x1; ++k;
            }
        }
        y = y1; ++row;
    }
    // its threshold: the walkways go down to the road's own edge where they come out of the wall
    for (const float e : { -1.0f, 1.0f }) {
        const float in = P.X - kWallOut, a = e * in, b = e * (P.X + 0.02f), z1 = kWallFace + 1.15f; const glm::vec3 up = F.d(0.0f, 1.0f, (kKerb + 0.03f) / z1);
        const auto uv = [&](float x, float y, float z) { return si + glm::vec2(x + 0.0f * z, y); };
        T.curved("s.t_stone", { F.p(a, kKerb, -0.02f), up, uv(a, kKerb, 0) }, { F.p(b, kKerb + 0.01f, -0.02f), up, uv(b, kKerb, 0) }, { F.p(b, -0.02f, z1), up, uv(b, 0, z1) }, { F.p(a, -0.03f, z1), up, uv(a, 0, z1) });
        T.curved("s.t_stone2", { F.p(a, -0.25f, -0.02f), F.x * -e, si + glm::vec2(a, -0.25f) }, { F.p(a, -0.25f, z1), F.x * -e, si + glm::vec2(a + z1, -0.25f) }, { F.p(a, -0.03f, z1), F.x * -e, si + glm::vec2(a + z1, -0.03f) }, { F.p(a, kKerb, -0.02f), F.x * -e, si + glm::vec2(a, kKerb) });
        T.curved("s.t_stone2", { F.p(a, -0.03f, z1), F.z, si + glm::vec2(a, -0.03f) }, { F.p(b, -0.02f, z1), F.z, si + glm::vec2(b, -0.02f) }, { F.p(b, -0.45f, z1), F.z, si + glm::vec2(b, -0.45f) }, { F.p(a, -0.45f, z1), F.z, si + glm::vec2(a, -0.45f) });      // (its end, down into the ground)
        T.curved("s.t_stone2", { F.p(b, -0.45f, -0.02f), F.x * e, si + glm::vec2(b, -0.45f) }, { F.p(b, -0.45f, z1), F.x * e, si + glm::vec2(b + z1, -0.45f) }, { F.p(b, -0.02f, z1), F.x * e, si + glm::vec2(b + z1, -0.02f) }, { F.p(b, kKerb + 0.01f, -0.02f), F.x * e, si + glm::vec2(b, kKerb) });
    }
    // iron pipes that let the water out of the slope behind it (what runs out of them: tunnel_stone.glsl)
    for (const float x : { -10.1f, -7.3f, 7.3f, 10.1f }) { const glm::vec3 a = F.p(x, 1.06f, kWallFace - 0.05f), b = F.p(x, 1.04f, kWallFace + 0.19f); pipe(T, "s.t_pipe", a, b, 0.050f, 14); disc(T, "s.t_dark", { F.p(x, 1.04f, kWallFace + 0.0f), F.x, F.y, F.z }, 0.049f, 0.17f, 14); }
    // its ends, and the strip of gravel behind its top, up to where the mountain begins
    const auto en = [&](float e, float d, float y) { return stone(P, 5) + glm::vec2(e * (kEnd + d), y); };
    for (const float e : { -1.0f, 1.0f }) T.curved("s.t_stone", { F.p(e * kEnd, kFoot, kWallFace), F.x * e, en(e, 0.0f, kFoot) }, { F.p(e * kEnd, kFoot, -0.7f), F.x * e, en(e, 1.1f, kFoot) }, { F.p(e * kEnd, wall_top(kEnd), -0.7f), F.x * e, en(e, 1.1f, wall_top(kEnd)) }, { F.p(e * kEnd, wall_top(kEnd), kWallFace), F.x * e, en(e, 0.0f, wall_top(kEnd)) });
    const float cx[4] = { -kEnd - 0.4f, -kPortalHalf, kPortalHalf, kEnd + 0.4f };
    for (int i = 0; i < 3; ++i) { const float a = cx[i], b = cx[i + 1], ya = wall_top(a) - 0.10f, yb = wall_top(b) - 0.10f; const glm::vec3 up = F.d(-(yb - ya) / (b - a), 1.0f, 0.0f); T.curved("s.t_gravel", { F.p(a, ya, -3.6f), up, { a, 0 } }, { F.p(b, yb, -3.6f), up, { b, 0 } }, { F.p(b, yb, -0.6f), up, { b, 3 } }, { F.p(a, ya, -0.6f), up, { a, 3 } }); }
}

void ring(Text& T, const Portal& P) {      // dressed stones, each a wedge of the arch, two courses of long and short; down to the ground either side
    const Frame& F = P.F; const float z0 = kWallFace - 0.02f;
    const int n = 21;
    const auto at = [&](float k, float more) { const float a = kPi * k / float(n); return glm::vec2((P.X + more) * std::cos(a), kWallTop + (kVault + more) * std::sin(a)); };
    for (int i = 0; i < n; ++i) {
        const bool key = i == n / 2; const float gap = 0.010f, thick = key ? kThick + 0.16f : i % 2 ? kThick : kThick - 0.10f, out = 0.022f * part(611u, uint32_t(i)), a = float(i) + 0.012f, b = float(i + 1) - 0.012f; (void)gap;
        const glm::vec2 c0 = at(a, 0.0f), c1 = at(b, 0.0f), d0 = at(a, thick), d1 = at(b, thick);
        const glm::vec2 su = stone(P, kDressed + uint32_t(i) % 12u);
        slab(T, "s.t_dressed", F, { c1, c0, d0, d1 }, z0, kWallFace + (key ? kProud + 0.07f : kProud + out), 0.022f, 0.014f, uint32_t(9000 + i), su);
        // its underside, seen from the road: from the ring's face to where the tube's lining begins
        const glm::vec3 n0 = F.d(-c0.x / (P.X * P.X), -(c0.y - kWallTop) / (kVault * kVault), 0), n1 = F.d(-c1.x / (P.X * P.X), -(c1.y - kWallTop) / (kVault * kVault), 0);
        for (int q = 0; q < 3; ++q) { const float s = float(q) / 3.0f, t = float(q + 1) / 3.0f; const glm::vec2 e0 = at(glm::mix(a, b, s), 0.0f), e1 = at(glm::mix(a, b, t), 0.0f); const glm::vec3 m0 = glm::normalize(glm::mix(n0, n1, s)), m1 = glm::normalize(glm::mix(n0, n1, t));
            T.curved("s.t_dressed", { F.p(e0.x, e0.y, 0.0f), m0, su + e0 }, { F.p(e1.x, e1.y, 0.0f), m1, su + e1 }, { F.p(e1.x, e1.y, kWallFace + kProud - 0.02f), m1, su + e1 + glm::vec2(0.0f, 0.02f) }, { F.p(e0.x, e0.y, kWallFace + kProud - 0.02f), m0, su + e0 + glm::vec2(0.0f, 0.02f) }); }
    }
    for (const float e : { -1.0f, 1.0f }) {
        const float hs[7] = { kFoot, 0.16f, 0.71f, 1.26f, 1.81f, 2.36f, kWallTop };
        for (int i = 1; i < 7; ++i) {
            const float a = P.X, b = P.X + (i % 2 ? kThick + 0.10f : kThick - 0.08f), y0 = hs[i - 1] + 0.008f, y1 = hs[i] - 0.008f;
            Corners q{ { e * a, y0 }, { e * b, y0 }, { e * b, y1 }, { e * a, y1 } }; if (e < 0.0f) { std::swap(q.a, q.b); std::swap(q.c, q.d); }
            const glm::vec2 su = stone(P, kDressed + uint32_t(i + (e > 0 ? 6 : 0)) % 12u); const float zf = kWallFace + kProud - 0.02f;
            slab(T, "s.t_dressed", F, q, z0, kWallFace + kProud + 0.02f * part(613u, uint32_t(i) * 2u + (e > 0 ? 1u : 0u)), 0.022f, 0.014f, uint32_t(9100 + i + (e > 0 ? 10 : 0)), su);
            T.curved("s.t_dressed", { F.p(e * a, y0, 0.0f), F.x * -e, su + glm::vec2(e * a, y0) }, { F.p(e * a, y0, zf), F.x * -e, su + glm::vec2(e * (a + zf), y0) }, { F.p(e * a, y1, zf), F.x * -e, su + glm::vec2(e * (a + zf), y1) }, { F.p(e * a, y1, 0.0f), F.x * -e, su + glm::vec2(e * a, y1) });
        }
    }
}

void coping(Text& T, const Portal& P) {
    const Frame& F = P.F;
    const auto stones = [&](glm::vec2 a, glm::vec2 b) {      // (slabs of 1.25 m, their front edge rounded, a drip under it)
        const float len = glm::distance(a, b); const int n = std::max(1, int(std::lround(len / 1.25f))); const glm::vec2 t = (b - a) / len, up(-t.y, t.x); const Frame G{ F.p(a.x, a.y, 0.0f), F.d(t.x, t.y, 0), F.d(up.x, up.y, 0), F.z };
        for (int i = 0; i < n; ++i) {
            const float x0 = len * float(i) / float(n) + 0.006f, x1 = len * float(i + 1) / float(n) - 0.006f, z1 = kWallFace + 0.26f, zb = -0.75f, h = 0.27f, r = 0.05f;
            std::vector<glm::vec2> s{ { zb, 0.0f }, { zb, h } };      // (z, y: its section from the back over the top)
            for (int k = 0; k <= 4; ++k) { const float g = 0.5f * kPi * float(k) / 4.0f; s.push_back({ z1 - r + r * std::sin(g), h - r + r * std::cos(g) }); }
            for (const glm::vec2 q : { glm::vec2(z1, 0.03f), glm::vec2(z1 - 0.03f, 0.0f), glm::vec2(z1 - 0.10f, 0.0f), glm::vec2(z1 - 0.10f, 0.02f), glm::vec2(z1 - 0.13f, 0.02f), glm::vec2(z1 - 0.13f, 0.0f), glm::vec2(kWallFace, 0.0f) }) s.push_back(q);
            const glm::vec2 su = stone(P, kDressed + uint32_t(i * 5 + (a.x < -kPortalHalf - 1.0f ? 0 : 3)) % 12u);
            const auto uv = [&](float x, float y) { return su + a + t * x + up * y; };
            for (size_t k = 1; k < s.size(); ++k) { const glm::vec2 e = s[k] - s[k - 1]; const float l = glm::length(e); if (l < 1e-4f) continue; const glm::vec3 nn = glm::normalize(G.y * e.x - G.z * e.y);
                T.curved("s.t_dressed", { G.p(x0, s[k - 1].y, s[k - 1].x), nn, uv(x0, s[k - 1].y) }, { G.p(x1, s[k - 1].y, s[k - 1].x), nn, uv(x1, s[k - 1].y) }, { G.p(x1, s[k].y, s[k].x), nn, uv(x1, s[k].y) }, { G.p(x0, s[k].y, s[k].x), nn, uv(x0, s[k].y) }); }
            for (const float x : { x0, x1 }) T.curved("s.t_dressed", { G.p(x, 0.0f, zb), G.x * (x == x0 ? -1.0f : 1.0f), uv(x, 0.0f) }, { G.p(x, 0.0f, z1 - 0.03f), G.x * (x == x0 ? -1.0f : 1.0f), uv(x + 1.0f, 0.0f) }, { G.p(x, h - r, z1), G.x * (x == x0 ? -1.0f : 1.0f), uv(x + 1.0f, h) }, { G.p(x, h, zb), G.x * (x == x0 ? -1.0f : 1.0f), uv(x, h) });
        }
        // the railing: posts at every second joint, three bars
        std::vector<glm::vec3> posts; const int m = std::max(1, int(std::lround(len / 1.9f)));
        for (int i = 0; i <= m; ++i) posts.push_back(G.p(std::clamp(len * float(i) / float(m), 0.10f, len - 0.10f), 0.26f, -0.10f));
        for (size_t i = 0; i < posts.size(); ++i) {
            pipe(T, "s.t_steel", posts[i], posts[i] + glm::vec3(0, 1.08f, 0), 0.024f, 10); disc(T, "s.t_steel", { posts[i], F.x, F.z * -1.0f, F.y }, 0.05f, 0.012f, 10);
            if (i) for (const float y : { 0.36f, 0.72f, 1.08f }) pipe(T, "s.t_steel", posts[i - 1] + glm::vec3(0, y, 0), posts[i] + glm::vec3(0, y, 0), y > 1.0f ? 0.024f : 0.014f, y > 1.0f ? 10 : 8);
        }
    };
    stones({ -kEnd - 0.1f, wall_top(kEnd) - 0.1f }, { -kPortalHalf, kPortalTop }); stones({ -kPortalHalf, kPortalTop }, { kPortalHalf, kPortalTop }); stones({ kPortalHalf, kPortalTop }, { kEnd + 0.1f, wall_top(kEnd) - 0.1f });
}

void name_and_lamps(Text& T, const Portal& P, const std::string& name, int metres) {
    const Frame& F = P.F; const float y0 = kTubeTop + kThick + 0.20f, y1 = kPortalTop - 0.10f, w = std::max(2.6f, 0.5f * float(name.size()) * 0.42f + 0.6f);
    slab(T, "s.t_dressed", F, { { -w, y0 }, { w, y0 }, { w, y1 }, { -w, y1 } }, kWallFace, kWallFace + 0.13f, 0.03f, 0.0f, 0, stone(P, kPlate));
    const float h = std::min(0.50f, y1 - y0 - 0.45f);
    letters(T, "s.t_dark", F, 0.0f, y0 + 0.51f, h, name, 0.15f, kWallFace + 0.13f, 0.035f); letters(T, "s.t_dark", F, 0.0f, y0 + 0.15f, 0.18f, std::to_string(metres) + " m - 2026", 0.15f, kWallFace + 0.13f, 0.02f);
    for (const float e : { -1.0f, 1.0f }) {
        // a lamp on an arm over either lane's side, lighting the wall
        const Frame G = F.at(e * (P.X + 1.55f), 4.15f, kWallFace + 0.06f); slab(T, "s.t_lampbody", G, -0.09f, 0.09f, -0.16f, 0.16f, 0.0f, 0.05f, 0.012f); pipe(T, "s.t_lampbody", G.p(0, 0.02f, 0.04f), G.p(0, 0.12f, 0.36f), 0.022f, 10);
        const Frame L{ G.p(0, 0.10f, 0.36f), F.x, F.z, F.y }; turned(T, "s.t_lampbody", L, { { 0.0f, 0.10f }, { 0.06f, 0.09f }, { 0.15f, 0.02f }, { 0.17f, -0.06f }, { 0.155f, -0.06f } }, 20);
        const Frame D{ G.p(0, 0.10f, 0.36f), F.x, F.z * -1.0f, F.y * -1.0f }; disc(T, "s.t_lamp", D, 0.15f, 0.055f, 20);
        // the signal beside the opening: red over yellow, dark
        const Frame S = F.at(e * (P.X + 1.30f), 2.55f, kWallFace + 0.10f); slab(T, "s.t_dark", S, -0.17f, 0.17f, -0.34f, 0.34f, 0.0f, 0.14f, 0.02f);
        for (const float y : { 0.165f, -0.165f }) { const Frame R = S.at(0.0f, y, 0.14f); turned(T, "s.t_dark", R, { { 0.125f, 0.0f }, { 0.130f, 0.13f }, { 0.118f, 0.13f }, { 0.112f, 0.0f } }, 20); disc(T, y > 0 ? "s.t_red_off" : "s.t_amber_off", R, 0.112f, 0.012f, 20); }
        for (const float x : { -0.10f, 0.10f }) box(T, "s.t_steel", S, x - 0.02f, x + 0.02f, -0.30f, 0.30f, -0.10f, 0.0f, kLeft | kRight);
    }
}

void sign(Text& T, const At& a, float f, int metres) {      // (f 1: read by who comes along the road's way)
    const Frame F = facing(put(a, 1.80f, 0.0f), -f * glm::vec3(a.on.x, 0.0f, a.on.y)); const float h = 0.45f, y = 2.45f;
    for (const float x : { -0.24f, 0.24f }) { pipe(T, "s.t_steel", F.p(x, -1.5f, -0.05f), F.p(x, y + h - 0.02f, -0.05f), 0.030f, 12, true); for (const float q : { y - 0.25f, y + 0.25f }) box(T, "s.t_steel", F, x - 0.05f, x + 0.05f, q - 0.02f, q + 0.02f, -0.09f, -0.012f); }
    slab(T, "s.t_alu", F, -h, h, y - h, y + h, -0.012f, 0.010f, 0.006f); plate(T, "s.t_alu", { F.o, F.x * -1.0f, F.y, F.z * -1.0f }, -h, h, y - h, y + h, 0.012f);
    plate(T, "s.t_white", F, -h + 0.012f, h - 0.012f, y - h + 0.012f, y + h - 0.012f, 0.0115f); plate(T, "s.t_blue", F, -h + 0.032f, h - 0.032f, y - h + 0.032f, y + h - 0.032f, 0.0130f);
    const auto arc = [&](float k, float r) { const float t = kPi * k; return glm::vec2(r * std::cos(t), y + 0.02f + r * std::sin(t)); };
    const auto V = [&](glm::vec2 q) { return Text::V{ F.p(q.x, q.y, 0.0145f), F.z, q }; };
    for (int i = 0; i < 20; ++i) T.curved("s.t_white", V(arc(float(i) / 20.0f, 0.33f)), V(arc(float(i + 1) / 20.0f, 0.33f)), V(arc(float(i + 1) / 20.0f, 0.215f)), V(arc(float(i) / 20.0f, 0.215f)));
    for (const float e : { -1.0f, 1.0f }) { const float x0 = std::min(e * 0.33f, e * 0.215f), x1 = std::max(e * 0.33f, e * 0.215f); plate(T, "s.t_white", F, x0, x1, y - 0.32f, y + 0.02f, 0.0145f); }
    for (const float e : { -1.0f, 1.0f }) T.curved("s.t_white", V({ e * 0.13f, y - 0.32f }), V({ e * 0.09f, y - 0.32f }), V({ e * 0.018f, y + 0.04f }), V({ e * 0.030f, y + 0.04f }));      // (the road going in)
    slab(T, "s.t_alu", F, -h, h, y - h - 0.29f, y - h - 0.03f, -0.012f, 0.010f, 0.006f); plate(T, "s.t_white", F, -h + 0.012f, h - 0.012f, y - h - 0.278f, y - h - 0.042f, 0.0115f);
    letters(T, "s.t_dark", F, 0.0f, y - h - 0.225f, 0.135f, std::to_string(metres) + " m", 0.17f, 0.0130f);
}
}  // namespace

void draw_portal(Text& T, const Where& at, float u, float f, const std::string& name, int metres, bool far_away) {
    const Portal P = portal(at, u, f); const Frame& F = P.F;
    if (!far_away) {
        wall(T, P); ring(T, P); coping(T, P); name_and_lamps(T, P, name, metres);
        if (const float s = u + f * 32.0f; s > 1.0f && s < at.length() - 1.0f) sign(T, at.spot(s, -f), -f, metres);
        return;
    }
    std::vector<float> xs{ -kEnd, -kPortalHalf, -P.X, P.X, kPortalHalf, kEnd }; for (int i = 1; i < 8; ++i) xs.push_back(P.X * std::cos(kPi * float(i) / 8.0f)); std::sort(xs.begin(), xs.end());
    const auto over = [&](float x) { return kWallTop + kVault * std::sqrt(std::max(1.0f - x * x / (P.X * P.X), 0.0f)); };
    for (size_t i = 1; i < xs.size(); ++i) {
        const float a = xs[i - 1], b = xs[i]; const bool open = std::abs(a + b) < 2.0f * P.X; const float ya = open ? over(a) : kFoot, yb = open ? over(b) : kFoot;
        const glm::vec2 su = stone(P, 3); T.curved("l2.t_stone", { F.p(a, ya, kWallFace), F.z, su + glm::vec2(a, ya) }, { F.p(b, yb, kWallFace), F.z, su + glm::vec2(b, yb) }, { F.p(b, wall_top(b), kWallFace), F.z, su + glm::vec2(b, wall_top(b)) }, { F.p(a, wall_top(a), kWallFace), F.z, su + glm::vec2(a, wall_top(a)) });
    }
    const float cx[4] = { -kEnd, -kPortalHalf, kPortalHalf, kEnd };
    for (int i = 0; i < 3; ++i) { const float a = cx[i], b = cx[i + 1], ya = wall_top(a), yb = wall_top(b); const glm::vec3 up = F.d(-(yb - ya) / (b - a), 1.0f, 0.0f); T.curved("l2.t_dressed", { F.p(a, ya + 0.25f, -3.6f), up, { a, 0 } }, { F.p(b, yb + 0.25f, -3.6f), up, { b, 0 } }, { F.p(b, yb + 0.25f, kWallFace + 0.2f), up, { b, 4 } }, { F.p(a, ya + 0.25f, kWallFace + 0.2f), up, { a, 4 } });
        T.curved("l2.t_dressed", { F.p(a, ya - 0.05f, kWallFace + 0.2f), F.z, { a, 0 } }, { F.p(b, yb - 0.05f, kWallFace + 0.2f), F.z, { b, 0 } }, { F.p(b, yb + 0.25f, kWallFace + 0.2f), F.z, { b, 0.3f } }, { F.p(a, ya + 0.25f, kWallFace + 0.2f), F.z, { a, 0.3f } }); }
}
}  // namespace vibe::sector_roads::kit
