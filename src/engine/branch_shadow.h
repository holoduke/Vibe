#pragma once
#include "game/level.h"
#include <glm/geometric.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace vibe::branch_shadow {

// Four sides and two heights keep crossed cards with their twig. Each
// group reuses the draw vertices and a range of the extra ray-only indices.
constexpr int sectors = 8;
constexpr uint32_t max_trees = 24;
struct Sector {
    glm::vec3 centre{};
    uint32_t first = 0, count = 0, shape = 0;
};
struct Tree {
    std::array<Sector, sectors> groups{};
    uint32_t wood = 0, parts = 0;
};

inline Tree split(const game::LevelMesh& mesh, std::span<const uint32_t> remap, float height,
                  std::vector<uint32_t>& out) {
    Tree tree;
    const auto start = mesh.card_index_start;
    if (start <= mesh.rt_index_start || start >= mesh.idx.size() || (mesh.idx.size()-start)%6 ||
        !(height > 0) || remap.size() != mesh.verts.size()) return tree;
    // Keep both triangles together. The cutout UV and micromap index
    // are selected by triangle parity within the geometry.
    std::vector<uint8_t> region;
    region.reserve((mesh.idx.size()-start)/6);
    for (size_t i=start; i<mesh.idx.size(); i+=6) {
        for (size_t j=0; j<6; ++j) {
            const auto v = mesh.idx[i+j];
            if (v >= remap.size() || remap[v] >= remap.size()) return {};
        }
        const auto& v = mesh.verts[mesh.idx[i]];
        const auto origin = v.p-v.n;
        const int group = (origin.x >= 0 ? 1 : 0) | (origin.z >= 0 ? 2 : 0) | (origin.y > .65f*height ? 4 : 0);
        region.push_back(uint8_t(group));
        auto& g = tree.groups[group];
        g.centre += origin;
        g.count += 6;
    }
    const size_t base = out.size();
    size_t cursor = base;
    for (auto& g : tree.groups) {
        if (!g.count) continue;
        g.centre /= float(g.count/6);
        g.first = uint32_t(cursor);
        cursor += g.count;
        ++tree.parts;
    }
    if (tree.parts < 2) return {};
    out.resize(cursor);
    std::array<uint32_t,sectors> used{};
    for (size_t i=0; i<region.size(); ++i) {
        const auto k = region[i];
        for (size_t j=0; j<6; ++j)
            out[tree.groups[k].first + used[k]++] = remap[mesh.idx[start+i*6+j]];
    }
    return tree;
}

// Same moving fronts, strength, phase and branch oscillation as
// wind_gust.glsl and vw_bend in veg_wind.glsl. Local impulses and
// individual leaf flutter stay on the raster mesh.
inline float envelope(float distance) {
    const float x = std::clamp((38.f-distance)/18.f,0.f,1.f);
    return x*x*(3.f-2.f*x);
}
inline float wave(float t) {
    const float x = std::abs((t-std::floor(t))*2.f-1.f);
    return x*x*(3.f-2.f*x)-.5f;
}
struct Gust {
    glm::vec3 direction;
    float strength, sway, clock;
};
inline Gust wind(glm::vec3 base, float distance, float setting, float t) {
    const auto dir = glm::normalize(glm::vec3(.871f,0.f,.490f));
    const float u = glm::dot(base,dir)-t*6.f;
    const float c = base.z*dir.x-base.x*dir.z;
    float g = std::sin(u*.20f+1.4f*std::sin(c*.043f+t*.09f))*.5f+.5f;
    g *= .55f+.45f*std::sin(u*.053f+c*.029f+2.f);
    const float f = std::sin(u*.85f+c*.33f+2.5f*std::sin(c*.12f+t*.2f))*.5f+.5f;
    const float strength = std::min(1.f,std::clamp(setting*12.5f,0.f,1.f)*(.3f+g*g+.25f*f*g));
    const float a = 2.f*wave(t*.8f+base.y+.5f);
    return {dir, strength*envelope(distance), a*a+2.f*wave(t+.5f+base.x)+1.f, t*.5f+base.x};
}

inline glm::vec3 displacement(const Gust& gust, glm::vec3 relative, float height, float phase) {
    if (!(gust.strength>0.f && height>.3f && relative.y>0.f)) return {};
    const float h = std::min(relative.y/height,1.f);
    const float radius = std::sqrt(relative.x*relative.x+relative.z*relative.z);
    const float w = std::min(.85f*h*h+.25f*std::min(radius/(.35f*height),1.f),1.f);
    const float b = phase + glm::dot(relative,glm::vec3(.9f,.6f,1.3f))*.35f;
    const float t = gust.clock + b;
    const float a = wave(t+.5f), o = 4.f*a*wave(.5f*t+.5f);
    const float k = 1.f-std::abs(o);
    const float branch = o*k*k + std::copysign(1.f-k*k,o) + 2.f*a;
    const auto dir = glm::normalize(gust.direction + glm::vec3(0.f,.35f*std::sin(b*1.7f),0.f));
    const auto lean = gust.direction - glm::vec3(0.f,.15f,0.f);
    const float tip = .005f*gust.sway*std::clamp(relative.y-.5f*height,0.f,1.f);
    return gust.strength * (gust.direction*tip + (.6f*lean + .2f*branch*dir)*(.06f*height*w*w));
}

inline float budget_fade(float distance, float limit) {
    const float x = std::clamp((limit-distance)/4.f,0.f,1.f);
    return x*x*(3.f-2.f*x);
}

// Append only after every ordinary scene instance has its slot. Split a
// placement atomically: a full list must retain the intact, static tree.
template<class Instance, class Plants, class Shapes, class Models>
uint32_t animate(Instance* dst, uint32_t& n, uint32_t capacity, uint64_t& hash,
                 uint32_t first, uint32_t end, const Instance* originals, std::span<const uint32_t> selection,
                 std::span<const Tree> models, const Plants& plants, const Shapes& bank, const Models& archetypes,
                 uint32_t levels, glm::vec3 eye, float setting, float clock) {
    if (!(setting>0.f) || n>=capacity || first>=end) return 0;
    struct Pick { uint32_t slot, plant, model; float distance; };
    std::array<Pick,max_trees+1> picks;
    uint32_t count = 0;
    for (uint32_t slot=first; slot<end && slot-first<selection.size(); ++slot) {
        const auto id = selection[slot-first];
        if ((id >> 30) != 0 || !originals[slot-first].mask) continue; // highest detail only
        const auto plant = id & 0xFFFFFFu;
        if (plant >= plants.size()) continue;
        const auto& p = plants[plant];
        if (p.rot_arch_phase.z < -.5f || !(p.pos_scale.w>0.f)) continue;
        const auto a = uint32_t(p.rot_arch_phase.y+.5f);
        if (a>=models.size() || !models[a].wood ||
            bank[size_t(a)*levels].addr != originals[slot-first].accelerationStructureReference) continue; // winter
        const auto delta = glm::vec3(p.pos_scale)-eye;
        const float d2 = glm::dot(delta,delta);
        if (d2 >= 38.f*38.f) continue;
        const float d = std::sqrt(d2);
        // Keep the closest trees, breaking ties in stable slot order.
        uint32_t j = count;
        while (j && picks[j-1].distance>d) {
            if (j<picks.size()) picks[j] = picks[j-1];
            --j;
        }
        if (j==picks.size()) continue;
        picks[j] = {slot,plant,a,d};
        if (count < picks.size()) ++count;
    }
    // The first excluded tree supplies a moving fade boundary. When two
    // neighbours trade places at the limit, both are at their rest pose.
    float limit = 38.f;
    uint32_t room = capacity-n;
    for (uint32_t j=0; j<count; ++j) {
        const auto parts = models[picks[j].model].parts;
        if (j==max_trees || parts>room) {
            limit = picks[j].distance;
            count = j;
            break;
        }
        room -= parts;
    }
    std::sort(picks.begin(),picks.begin()+count,[](auto x, auto y){ return x.slot<y.slot; });
    uint32_t active = 0;
    for (uint32_t i=0; i<count; ++i) {
        const auto [slot,plant,a,d] = picks[i];
        const auto& tree = models[a];
        const auto& p = plants[plant];
        auto root = originals[slot-first];
        const auto& m = root.transform.matrix;
        auto gust = wind(glm::vec3(p.pos_scale),d,setting,clock);
        gust.strength *= budget_fade(d,limit);
        const float height = archetypes[a].height*m[1][1];
        root.accelerationStructureReference = bank[tree.wood].addr;
        dst[slot] = root;
        hash = hash*0x100000001B3ULL ^ root.accelerationStructureReference ^ slot;
        for (const auto& group: tree.groups) {
            if (!group.count) continue;
            const auto& c = group.centre;
            glm::vec3 rel;
            for (int r=0; r<3; ++r) rel[r] = m[r][0]*c.x+m[r][1]*c.y+m[r][2]*c.z;
            const auto offset = displacement(gust,rel,height,p.rot_arch_phase.z);
            // Shear about the root. The centre gets the sampled branch
            // displacement and the movement tapers to zero at ground level.
            auto leaf = root;
            leaf.accelerationStructureReference = bank[group.shape].addr;
            for (int r=0; r<3; ++r) leaf.transform.matrix[r][1] += offset[r]/std::max(.25f,c.y);
            dst[n++] = leaf;
            hash = hash*0x100000001B3ULL ^ leaf.accelerationStructureReference;
        }
        ++active;
    }
    return active;
}
} // namespace vibe::branch_shadow
