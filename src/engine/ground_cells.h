#pragma once
// The open ground's OUTCROPS on the CPU (2026-12-12, agent "ground", round 2): the C++ twin of
// shaders/ground_relief_cells.glsl grc_stony / grc_outcrop - KEEP IN STEP. The terrain draws the bare
// earth round an outcrop and the plants' placement leaves a gap there and lays stones round its foot
// (both on the GPU, from the GLSL); the rock itself is a mesh of the rock kit, placed from this
// (vk_engine/places/objects.cpp, an object field). In float, with the GLSL's own operations, so the
// two find the same outcrops (a rare one at a threshold may differ by the last bits: then a rock has
// grass to its foot, or a patch of earth has no rock - nothing breaks). No engine types; tested in
// tests/test_ground_cells.cpp. Coordinates: home's (the tile's hash makes the pattern the same in
// every tile of 6400 m, as scene_ubo.glsl tile_* does).
#include <cmath>

namespace vibe::gcell {

constexpr float kTile = 6400.0f;
inline float fractf(float v) { return v - std::floor(v); }
inline float wrap(float id, float n) { return id - n * std::floor(id / n + 0.5f); }
inline float h21(float x, float y) {
    float a = fractf(x * 0.1031f), b = fractf(y * 0.1031f), c = fractf(x * 0.1031f);
    const float d = a * (b + 19.19f) + b * (c + 19.19f) + c * (a + 19.19f);
    a += d; b += d; c += d;
    return fractf((a + b) * c);
}
inline float smooth(float e0, float e1, float x) { float t = std::fmin(std::fmax((x - e0) / (e1 - e0), 0.0f), 1.0f); return t * t * (3.0f - 2.0f * t); }
// value noise at about k cells a metre (+ off, in cells), the same in every tile (= tile_noise2)
inline float noise(float x, float z, float k, float ox, float oz) {
    const float n = std::fmax(std::round(kTile * k), 1.0f);
    const float px = x * (n / kTile) + ox, pz = z * (n / kTile) + oz;
    const float ix = std::floor(px), iz = std::floor(pz), fx = px - ix, fz = pz - iz;
    const float ux = fx * fx * (3.0f - 2.0f * fx), uz = fz * fz * (3.0f - 2.0f * fz);
    const float x0 = wrap(ix, n), z0 = wrap(iz, n), x1 = wrap(ix + 1.0f, n), z1 = wrap(iz + 1.0f, n);
    const float a = h21(x0, z0), b = h21(x1, z0), c = h21(x0, z1), d = h21(x1, z1);
    return a + (b - a) * ux + (c - a) * uz + (a - b - c + d) * ux * uz;
}
inline float cell_size(float c) { return kTile / std::fmax(std::round(kTile / c), 1.0f); }
inline float cells(float c) { return std::fmax(std::round(kTile / c), 1.0f); }
inline float cell_rnd(float ix, float iz, float n, float s) { return h21(wrap(ix, n) + s, wrap(iz, n) + 0.37f * s); }

// how likely a cell's outcrop (0..~0.7); ny = the ground's normal's y
inline float stony(float x, float z, float ny) {
    return 0.06f + 0.35f * smooth(0.45f, 0.75f, noise(x, z, 0.035f, 71.0f, 71.0f)) + 0.30f * (1.0f - smooth(0.80f, 0.95f, ny));
}

struct Outcrop {
    float r = 0.0f;               // its radius (m); 0 = none in this cell
    float cx = 0.0f, cz = 0.0f;   // its middle
    float rr[3] = { 0.0f, 0.0f, 0.0f };   // its random numbers
    float yaw = 0.0f;             // its turn (radians)
    float h = 0.0f;               // how far the formula's slab stood proud (m) - the mesh's lift follows it
};
// The outcrop of the 5 m cell (ix, iz), if it has one (ny = the ground's normal's y; the share is asked at the cell's middle).
inline Outcrop outcrop_of_cell(float ix, float iz, float ny) {
    const float kR = cell_size(5.0f), nR = cells(5.0f);
    Outcrop O;
    if (cell_rnd(ix, iz, nR, 21.0f) >= stony((ix + 0.5f) * kR, (iz + 0.5f) * kR, ny)) return O;
    O.rr[0] = cell_rnd(ix, iz, nR, 22.0f); O.rr[1] = cell_rnd(ix, iz, nR, 23.0f); O.rr[2] = cell_rnd(ix, iz, nR, 24.0f);
    O.r  = 0.45f + (1.35f - 0.45f) * O.rr[0];
    O.cx = (ix + 0.5f + (1.0f - 2.0f * O.r / kR) * (O.rr[1] - 0.5f)) * kR;
    O.cz = (iz + 0.5f + (1.0f - 2.0f * O.r / kR) * (O.rr[2] - 0.5f)) * kR;
    O.yaw = 6.2832f * cell_rnd(ix, iz, nR, 25.0f);
    O.h = (0.06f + (0.15f - 0.06f) * cell_rnd(ix, iz, nR, 26.0f)) * (0.6f + 0.3f * O.r);
    return O;
}
// The outcrop of the cell the point (x, z) lies in.
inline Outcrop outcrop_at(float x, float z, float ny) {
    const float kR = cell_size(5.0f);
    return outcrop_of_cell(std::floor(x / kR), std::floor(z / kR), ny);
}

}  // namespace vibe::gcell
