// Makes assets/planet/relief.png: a landscape worn by its own rivers, for the planet's land from high up
// (shaders/planet_relief.glsl). Run once, by hand; only the picture is part of the game.
//   cl /O2 /arch:AVX2 /EHsc /std:c++20 /I<stb folder> tools/planet/make_relief.cpp /Fe:make_relief.exe   then   make_relief.exe <out.png> [size] [steps]
// The land rises in belts, water runs down the steepest way, and every river cuts in proportion to the root of the land it
// drains (stream power law, solved downstream first: any step is stable). What comes out are ranges with branching valleys and
// wide floors. The square closes on itself on all sides. R height, G the size of the river, B and A the slope to the east and south.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <queue>
#include <vector>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static uint32_t hash(uint32_t x, uint32_t y, uint32_t s) {
    uint32_t h = x * 0x8da6b343u ^ y * 0xd8163841u ^ s * 0xcb1ab31fu;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12;
    return h;
}
static float rnd(int x, int y, int period, uint32_t s) {
    return float(hash(uint32_t((x % period + period) % period), uint32_t((y % period + period) % period), s) & 0xFFFFFF) / 16777215.f;
}
// Noise that repeats after `period` cells.
static float noise(float x, float y, int period, uint32_t s) {
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10); fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    const float a = rnd(ix, iy, period, s), b = rnd(ix + 1, iy, period, s), c = rnd(ix, iy + 1, period, s), d = rnd(ix + 1, iy + 1, period, s);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
static float fbm(float u, float v, int period, int oct, uint32_t s) {
    float a = .5f, t = 0, n = 0;
    for (int i = 0; i < oct; ++i) { t += a * noise(u * period, v * period, period, s + i); n += a; a *= .5f; period *= 2; }
    return t / n;
}
static float smooth(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : "relief.png";
    const int N = argc > 2 ? std::atoi(argv[2]) : 1024, steps = argc > 3 ? std::atoi(argv[3]) : 90;
    const float dx = 512.f / N;                                  // km
    const size_t M = size_t(N) * N;
    std::vector<float> h(M), up(M), fill(M), area(M), hard(M);
    std::vector<int> to(M), order; order.reserve(M);
    for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
        const size_t i = size_t(y) * N + x;
        float u = float(x) / N, v = float(y) / N;
        // (bent, so that the belts wind)
        const float bu = fbm(u, v, 3, 4, 11) - .5f, bv = fbm(u, v, 3, 4, 23) - .5f;
        u += .22f * bu; v += .22f * bv;
        const float belt = 1.f - std::fabs(2.f * fbm(u, v, 3, 3, 37) - 1.f);                 // a line where the noise crosses its middle
        const float broad = fbm(u, v, 2, 3, 51);
        up[i] = .06f + 1.0f * std::pow(smooth(.52f, 1.f, belt), 1.7f) * (.12f + .88f * smooth(.34f, .56f, broad)) + .20f * std::pow(fbm(u, v, 5, 3, 57), 2.f) + .16f * smooth(.45f, .75f, broad);
        up[i] *= .75f + .5f * fbm(float(x) / N, float(y) / N, 24, 3, 77);
        hard[i] = .45f + 1.1f * fbm(float(x) / N, float(y) / N, 40, 4, 91);
        h[i] = .10f * fbm(float(x) / N, float(y) / N, 32, 5, 5) + .05f * up[i];
    }
    // The lowest line of the country: the wide plains where everything ends (the sea, for the rivers).
    std::vector<uint8_t> sea(M);
    for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
        const float u = float(x) / N, v = float(y) / N;
        const float w = fbm(u + .17f * (fbm(u, v, 7, 5, 61) - .5f), v + .17f * (fbm(u, v, 7, 5, 67) - .5f), 2, 2, 71);
        sea[size_t(y) * N + x] = std::fabs(w - .47f) < .0022f;
    }
    const int ox[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, oy[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    auto at = [&](int x, int y) { return size_t((y + N) % N) * N + size_t((x + N) % N); };
    const float dt = 1.f, K = .115f;
    for (int s = 0; s < steps; ++s) {
        // Water finds its way: hollows filled from the plains upward, then down the steepest way.
        typedef std::pair<float, int> Q;
        std::priority_queue<Q, std::vector<Q>, std::greater<Q>> q;
        std::fill(fill.begin(), fill.end(), 1e9f); order.clear();
        for (size_t i = 0; i < M; ++i) if (sea[i]) { h[i] = 0; fill[i] = 0; q.push({ 0.f, int(i) }); }
        while (!q.empty()) {
            const auto [f, i] = q.top(); q.pop();
            order.push_back(i);
            const int x = i % N, y = i / N;
            for (int k = 0; k < 8; ++k) {
                const size_t j = at(x + ox[k], y + oy[k]);
                if (fill[j] < 1e8f) continue;
                fill[j] = std::max(h[j], f + 1e-5f * (1.f + float(hash(uint32_t(j), s, 3) & 255) / 255.f));
                q.push({ fill[j], int(j) });
            }
        }
        for (int i : order) {
            to[i] = i;
            if (sea[i]) continue;
            const int x = i % N, y = i / N;
            float best = 0;
            for (int k = 0; k < 8; ++k) {
                const size_t j = at(x + ox[k], y + oy[k]);
                float g = (fill[i] - fill[j]) / ((k & 1) ? 1.41421f : 1.f);
                g *= .72f + .56f * float(hash(uint32_t(i), uint32_t(k), 9) & 255) / 255.f;      // (not always along the eight ways of the grid)
                if (g > best) { best = g; to[i] = int(j); }
            }
        }
        std::fill(area.begin(), area.end(), dx * dx);
        for (size_t n = order.size(); n-- > 0;) if (to[order[n]] != order[n]) area[to[order[n]]] += area[order[n]];
        for (int i : order) {
            if (sea[i]) continue;
            const int r = to[i];
            const bool diag = (i % N != r % N) && (i / N != r / N);
            const float F = K / hard[i] * dt * std::sqrt(area[i]) / (dx * (diag ? 1.41421f : 1.f));
            h[i] = (h[i] + dt * up[i] * .05f + F * h[r]) / (1.f + F);
        }
        // Scree and soil: slopes wear round a little.
        std::vector<float> g = h;
        for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
            const float m = (g[at(x + 1, y)] + g[at(x - 1, y)] + g[at(x, y + 1)] + g[at(x, y - 1)]) * .25f, c = g[at(x, y)];
            h[at(x, y)] = c + (m - c) * .10f;
        }
    }
    std::vector<float> sorted = h; std::sort(sorted.begin(), sorted.end());
    const float top = sorted[size_t(M * .998)];
    std::vector<float> sl; sl.reserve(M);
    for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) sl.push_back(std::fabs(h[at(x + 1, y)] - h[at(x - 1, y)]) / (2 * dx));
    std::sort(sl.begin(), sl.end());
    const float smax = sl[size_t(M * .985)];
    // The rivers as lines: each point of a river moved between the one above it and the one below, a few times over (the water
    // went by the eight ways of the grid, in stairs), then drawn as strokes, soft at the edge, wider the more it carries.
    auto size = [&](size_t i) { return sea[i] ? 1.f : std::clamp((std::log2(area[i]) - 3.f) / 11.f, 0.f, 1.f); };        // 8 km2 .. 16 000 km2
    std::vector<float> rx(M), ry(M), riv(M);
    std::vector<int> from(M, -1);
    for (size_t i = 0; i < M; ++i) {
        rx[i] = float(i % N); ry[i] = float(i / N);
        const int r = to[i];
        if (r != int(i) && (from[r] < 0 || area[i] > area[from[r]])) from[r] = int(i);
    }
    auto wrap = [&](float d) { return d > N * .5f ? d - N : d < -N * .5f ? d + N : d; };
    for (int s = 0; s < 10; ++s) {
        std::vector<float> nx = rx, ny = ry;
        for (size_t i = 0; i < M; ++i) {
            const int r = to[i], u = from[i];
            if (r == int(i) || u < 0 || size(i) <= 0.f) continue;
            nx[i] += .25f * (wrap(rx[r] - rx[i]) + wrap(rx[u] - rx[i]));
            ny[i] += .25f * (wrap(ry[r] - ry[i]) + wrap(ry[u] - ry[i]));
        }
        rx.swap(nx); ry.swap(ny);
    }
    for (size_t i = 0; i < M; ++i) {
        const float v = size(i);
        if (v <= .05f) continue;
        const float ax = rx[i], ay = ry[i], bx = wrap(rx[to[i]] - ax), by = wrap(ry[to[i]] - ay), l2 = bx * bx + by * by, wide = .55f + .75f * v;
        for (int b = -3; b <= 3; ++b) for (int a = -3; a <= 3; ++a) {
            const float cx = std::floor(ax) + a, cy = std::floor(ay) + b, dx_ = cx - ax, dy_ = cy - ay;
            const float t = l2 > 0 ? std::clamp((dx_ * bx + dy_ * by) / l2, 0.f, 1.f) : 0.f;
            const float ex = dx_ - t * bx, ey = dy_ - t * by;
            float& p = riv[at(int(cx), int(cy))];
            p = std::max(p, v * std::exp(-(ex * ex + ey * ey) / (2 * wide * wide)));
        }
    }
    std::vector<uint8_t> px(M * 4);
    for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
        const size_t i = at(x, y);
        const float sx = (h[at(x + 1, y)] - h[at(x - 1, y)]) / (2 * dx * smax), sy = (h[at(x, y + 1)] - h[at(x, y - 1)]) / (2 * dx * smax);
        auto b = [](float v) { return uint8_t(std::clamp(v, 0.f, 1.f) * 255.f + .5f); };
        px[i * 4 + 0] = b(std::sqrt(std::clamp(h[i] / top, 0.f, 1.f)));
        px[i * 4 + 1] = b(riv[i]);
        px[i * 4 + 2] = b(.5f + .5f * std::clamp(sx, -1.f, 1.f));
        px[i * 4 + 3] = b(.5f + .5f * std::clamp(sy, -1.f, 1.f));
    }
    std::printf("top %.3f km, slope %.3f, median height %.3f\n", top, smax, sorted[M / 2]);
    return stbi_write_png(out, N, N, 4, px.data(), N * 4) ? 0 : 1;
}
