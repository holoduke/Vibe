#pragma once
// THE LAMP POSTS OF THE PLACES CAN BE KNOCKED DOWN (2026-12-26, the owner: "lightpoles are indestructable"). A place's model is one
// piece: its posts are in the same groups as its kerbs and benches. Its sidecar says where they stand - a thin tall `box` with a
// `light` by it - and in the model a post is made of separate pieces (shaft, arm, lamp) that touch only one another. So nobody lists
// them: find() takes the posts from the sidecar, split() takes their triangles out of the model as it is read (a worker, any level of
// detail), and each post becomes a thing of roadside_break.cpp (prop_break::Source::PlacePole) with its own mesh. Pure; test [poles].
#include "engine/prop_break.h"
#include "game/collision.h"
#include "game/level.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace vibe::place_poles {

constexpr float kThin = 0.55f;        // m: a thicker box is a pillar of a building
constexpr float kLeast = 3.3f;        // m: a lower one is a gate post, a bollard, a sign
constexpr float kTallest = 12.5f;     // m: a higher one is a flood-light mast, which no car fells
constexpr float kArm = 3.2f;          // m: how far from its foot a post's lamp may hang
constexpr size_t kMost = 256;         // posts a place (id(): 8 bits)

struct Pole {
    glm::vec3 foot{ 0.0f };           // the package's frame
    float height = 0.0f, half = 0.1f;
    int   box = -1;                   // its collider, a number in the list find() was given
    std::vector<int> lights;          // and its lights
    glm::vec3 light{ 0.0f };          // a point its arm reaches to (as `lights` were given)
    int   plot = -1;                  // the plot whose whole design it is (one_post), -1: a piece of the place's own model
};

// `boxes`, `lights`: the sidecar's, in one frame. A light belongs to the nearest post that reaches it.
inline std::vector<Pole> find(const std::vector<collision::AABB>& boxes, const std::vector<glm::vec3>& lights) {
    std::vector<Pole> all;
    for (size_t i = 0; i < boxes.size(); ++i) {
        const glm::vec3 s = boxes[i].max - boxes[i].min;
        if (s.x > kThin || s.z > kThin || s.y < kLeast || s.y > kTallest || std::max(s.x, s.z) > 1.6f * std::min(s.x, s.z)) continue;
        Pole p;
        p.foot = { 0.5f * (boxes[i].min.x + boxes[i].max.x), boxes[i].min.y, 0.5f * (boxes[i].min.z + boxes[i].max.z) };
        p.height = s.y; p.half = 0.5f * std::max(s.x, s.z); p.box = int(i);
        all.push_back(std::move(p));
    }
    for (size_t l = 0; l < lights.size(); ++l) {
        int best = -1; float bd = kArm;
        for (size_t k = 0; k < all.size(); ++k) {
            const Pole& p = all[k];
            const float d = glm::length(glm::vec2(lights[l].x - p.foot.x, lights[l].z - p.foot.z)), up = lights[l].y - p.foot.y;
            if (d < bd && up > 0.6f * p.height && up < p.height + 1.0f) { bd = d; best = int(k); }
        }
        if (best >= 0) all[size_t(best)].lights.push_back(int(l));
    }
    all.erase(std::remove_if(all.begin(), all.end(), [](const Pole& p) { return p.lights.empty(); }), all.end());
    if (all.size() > kMost) all.resize(kMost);
    for (Pole& p : all) p.light = lights[size_t(p.lights.front())];
    return all;
}

// Is a design on plots a lamp post and nothing else (one box, one lamp on it)? Then each of its plots is a post that can fall.
inline bool one_post(const std::vector<collision::AABB>& boxes, const std::vector<glm::vec3>& lights) {
    return boxes.size() == 1 && lights.size() == 1 && find(boxes, lights).size() == 1;
}

// The id of post k of a place (prop_break::Source::PlacePole): the same on every machine - 16 bits of the place's name, 8 of its number.
inline uint32_t id(const std::string& place, size_t k) {
    uint32_t h = 2166136261u;
    for (char c : place) h = (h ^ uint8_t(c)) * 16777619u;
    return prop_break::make_id(prop_break::Source::PlacePole, (((h >> 16) ^ (h & 0xFFFFu)) << 8) | uint32_t(k & 0xFFu));
}

// The triangles of post `pole` out of group `group`, vertices as they were.
struct Part { int pole, group; game::LevelMesh mesh; };

// Takes the posts out of `groups` (their meshes keep the rest). A post without a shaft in this model is left alone.
template <class Group>   // (anything with a `mesh`: game::MeshGroup)
inline std::vector<Part> split(std::vector<Group>& groups, const std::vector<Pole>& poles) {
    std::vector<Part> out;
    if (poles.empty()) return out;
    constexpr float kCell = 8.0f;
    const auto cell = [&](float x, float z) { return (int64_t(std::floor(x / kCell)) << 32) ^ int64_t(uint32_t(int32_t(std::floor(z / kCell)))); };
    std::unordered_map<int64_t, std::vector<int>> near_;
    for (size_t k = 0; k < poles.size(); ++k)
        for (float dx : { -kCell, 0.0f, kCell }) for (float dz : { -kCell, 0.0f, kCell }) near_[cell(poles[k].foot.x + dx, poles[k].foot.z + dz)].push_back(int(k));
    // the connected pieces of each group that lie near a post
    struct Piece { int group; glm::vec3 lo{ 1e9f }, hi{ -1e9f }; std::vector<uint32_t> tris; int pole = -1; };
    std::vector<Piece> pieces;
    for (size_t g = 0; g < groups.size(); ++g) {
        const game::LevelMesh& m = groups[g].mesh;
        std::unordered_map<uint64_t, int> weld;
        std::vector<int> up;
        const auto root = [&](int a) { while (up[size_t(a)] != a) a = up[size_t(a)] = up[size_t(up[size_t(a)])]; return a; };
        std::vector<std::pair<uint32_t, int>> tris;
        for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
            const glm::vec3& a = m.verts[m.idx[t]].p;
            if (!near_.count(cell(a.x, a.z))) continue;
            int r[3];
            for (size_t c = 0; c < 3; ++c) {
                const glm::vec3& p = m.verts[m.idx[t + c]].p;
                const auto q = [](float v) { return uint64_t(int64_t(std::lround(v * 1000.0f)) & 0x1FFFFF); };      // (to the millimetre, +-1 km)
                const auto [it, made] = weld.try_emplace(q(p.x) | (q(p.y) << 21) | (q(p.z) << 42), int(up.size()));
                if (made) up.push_back(int(up.size()));
                r[c] = root(it->second);
            }
            up[size_t(r[1])] = r[0]; up[size_t(root(r[2]))] = root(r[0]);
            tris.push_back({ uint32_t(t), r[0] });
        }
        std::unordered_map<int, size_t> at;
        for (const auto& [t, r] : tris) {
            const auto [it, made] = at.try_emplace(root(r), pieces.size());
            if (made) { pieces.push_back({}); pieces.back().group = int(g); }
            Piece& P = pieces[it->second];
            P.tris.push_back(t);
            for (size_t c = 0; c < 3; ++c) { const glm::vec3& p = m.verts[m.idx[t + c]].p; P.lo = glm::min(P.lo, p); P.hi = glm::max(P.hi, p); }
        }
    }
    // the shaft first, then what touches what is already the post's
    std::vector<std::vector<size_t>> mine(poles.size());
    for (size_t k = 0; k < poles.size(); ++k) {
        const Pole& p = poles[k];
        const auto in_reach = [&](const Piece& q) {
            return q.pole < 0 && q.lo.x > p.foot.x - kArm && q.hi.x < p.foot.x + kArm && q.lo.z > p.foot.z - kArm && q.hi.z < p.foot.z + kArm && q.hi.y > p.foot.y + 0.02f &&
                   q.hi.y < p.foot.y + p.height + 1.5f && q.lo.y > p.foot.y - 1.5f;
        };
        const auto on_axis = [&](const Piece& q) { const glm::vec3 m = 0.5f * (q.lo + q.hi), s = q.hi - q.lo; return std::abs(m.x - p.foot.x) < 0.2f && std::abs(m.z - p.foot.z) < 0.2f && std::max(s.x, s.z) < 0.9f; };
        for (size_t i = 0; i < pieces.size(); ++i)
            if (in_reach(pieces[i]) && on_axis(pieces[i]) && pieces[i].hi.y - pieces[i].lo.y > 0.55f * p.height) { pieces[i].pole = int(k); mine[k].push_back(i); }
        for (size_t n = 0; n < mine[k].size(); ++n) {
            const glm::vec3 lo = pieces[mine[k][n]].lo - 0.04f, hi = pieces[mine[k][n]].hi + 0.04f;
            for (size_t i = 0; i < pieces.size(); ++i) {
                Piece& q = pieces[i];
                if (!in_reach(q) || glm::any(glm::greaterThan(q.lo, hi)) || glm::any(glm::lessThan(q.hi, lo))) continue;
                if (!on_axis(q) && q.lo.y < p.foot.y + 2.0f) continue;      // (a bench or a bin against it stays; its own collar, hatch and foot go)
                q.pole = int(k); mine[k].push_back(i);
            }
        }
    }
    std::vector<std::vector<char>> gone(groups.size());
    for (size_t k = 0; k < poles.size(); ++k) {
        std::sort(mine[k].begin(), mine[k].end());
        for (size_t i : mine[k]) {
            const Piece& q = pieces[i];
            const game::LevelMesh& m = groups[size_t(q.group)].mesh;
            if (out.empty() || out.back().pole != int(k) || out.back().group != q.group) out.push_back({ int(k), q.group, {} });
            game::LevelMesh& d = out.back().mesh;
            auto& cut = gone[size_t(q.group)];
            cut.resize(m.idx.size() / 3, 0);
            for (uint32_t t : q.tris) {
                cut[t / 3] = 1;
                for (size_t c = 0; c < 3; ++c) {
                    const auto& v = m.verts[m.idx[t + c]];
                    d.idx.push_back(uint32_t(d.verts.size())); d.verts.push_back(v);
                    d.bmin = glm::min(d.bmin, v.p); d.bmax = glm::max(d.bmax, v.p);
                }
            }
        }
    }
    for (size_t g = 0; g < groups.size(); ++g) {
        if (gone[g].empty()) continue;
        game::LevelMesh& m = groups[g].mesh;
        std::vector<int64_t> to(m.verts.size(), -1);
        std::vector<game::LevelVertex> v; std::vector<uint32_t> ix;
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
        for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
            if (gone[g][t / 3]) continue;
            for (size_t c = 0; c < 3; ++c) {
                const uint32_t o = m.idx[t + c];
                if (to[o] < 0) { to[o] = int64_t(v.size()); v.push_back(m.verts[o]); m.bmin = glm::min(m.bmin, m.verts[o].p); m.bmax = glm::max(m.bmax, m.verts[o].p); }
                ix.push_back(uint32_t(to[o]));
            }
        }
        m.verts = std::move(v); m.idx = std::move(ix);
    }
    return out;
}

}  // namespace vibe::place_poles
