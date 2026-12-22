#pragma once
// A mesh cut along a plane (moved out of jeep.cpp 2026-12-22, for the tests of the cars' doors).
#include "game/level.h"

#include <glm/geometric.hpp>

#include <cstdint>
#include <vector>

namespace vibe {

// CLEAN SEAMS (2026-11-27): every triangle a plane `x[axis] = at` crosses is cut along it into the
// pieces on either side - so a piece cut out by a rule on the triangles' middles (car_damage::piece_of)
// has a straight edge, and so has the hole it leaves, instead of a staircase of whole triangles.
// Only triangles that reach into the box [lo, hi] are cut (the rest of the body keeps its triangles).
inline void split_by_plane(game::LevelMesh& m, int axis, float at, glm::vec3 lo = glm::vec3(-1e9f), glm::vec3 hi = glm::vec3(1e9f)) {
    std::vector<game::LevelVertex> verts;
    std::vector<uint32_t> idx;
    verts.reserve(m.verts.size()); idx.reserve(m.idx.size());
    auto lerp = [](const game::LevelVertex& a, const game::LevelVertex& b, float t) {
        game::LevelVertex o;
        o.p = a.p + (b.p - a.p) * t;
        o.n = glm::normalize(a.n + (b.n - a.n) * t);
        o.u = a.u + (b.u - a.u) * t; o.v = a.v + (b.v - a.v) * t;
        return o;
    };
    auto emit = [&](const std::vector<game::LevelVertex>& poly) {
        for (size_t k = 1; k + 1 < poly.size(); ++k) {
            const uint32_t b = uint32_t(verts.size());
            verts.push_back(poly[0]); verts.push_back(poly[k]); verts.push_back(poly[k + 1]);
            idx.insert(idx.end(), { b, b + 1, b + 2 });
        }
    };
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        const game::LevelVertex* v[3] = { &m.verts[m.idx[t]], &m.verts[m.idx[t + 1]], &m.verts[m.idx[t + 2]] };
        float d[3];
        bool pos = false, neg = false;
        for (int k = 0; k < 3; ++k) { d[k] = v[k]->p[axis] - at; pos |= d[k] > 1e-4f; neg |= d[k] < -1e-4f; }
        glm::vec3 tlo = glm::min(glm::min(v[0]->p, v[1]->p), v[2]->p), thi = glm::max(glm::max(v[0]->p, v[1]->p), v[2]->p);
        const bool in_box = tlo.x <= hi.x && tlo.y <= hi.y && tlo.z <= hi.z && thi.x >= lo.x && thi.y >= lo.y && thi.z >= lo.z;
        if (!(pos && neg) || !in_box) { emit({ *v[0], *v[1], *v[2] }); continue; }
        std::vector<game::LevelVertex> a, b;
        for (int k = 0; k < 3; ++k) {
            const int n = (k + 1) % 3;
            if (d[k] >= 0.0f) a.push_back(*v[k]); else b.push_back(*v[k]);
            if ((d[k] > 0.0f && d[n] < 0.0f) || (d[k] < 0.0f && d[n] > 0.0f)) {
                const game::LevelVertex x = lerp(*v[k], *v[n], d[k] / (d[k] - d[n]));
                a.push_back(x); b.push_back(x);
            }
        }
        emit(a); emit(b);
    }
    m.verts.swap(verts); m.idx.swap(idx);
}

}  // namespace vibe
