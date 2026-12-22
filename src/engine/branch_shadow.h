#pragma once
#include "game/level.h"
#include "../../third_party/ommlod/ommlod.h"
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
// The crown is a reduced rig. Each pair of crossed cards is assigned to
// one bone. Bind boxes include the card tips, so a long spray costs more
// to collapse than a tuft at the same pivot.
struct MotionCut {
    std::array<Sector,sectors> groups{};
    std::array<uint8_t,sectors> owner{};
    uint32_t parts=0;
    float arc=0.f;
};
struct Tree {
    std::array<Sector, sectors> groups{};
    uint32_t wood = 0, parts = 0;
    MotionCut reduced{};
};

inline void translate(float* m, const glm::vec3& pivot) {
    m[0]=m[5]=m[10]=m[15]=1.f;
    m[12]=pivot.x; m[13]=pivot.y; m[14]=pivot.z;
}

inline void merge_schedule(Tree& tree, float height, const std::array<glm::vec3,sectors>& lo,
                           const std::array<glm::vec3,sectors>& hi, std::vector<uint32_t>& out) {
    if (tree.parts<3) return;
    std::array<ommlod_BoneDesc,sectors+1> bones{};
    std::array<ommlod_ElementAttachment,sectors> elements{};
    std::array<uint32_t,sectors+1> parent{};
    std::array<glm::vec3,sectors+1> pivots{};
    translate(bones[0].transform,{});
    bones[0].parentIndex=~0u;
    bones[0].leanAmplitude=.017f;
    size_t count=0;
    for (unsigned i=0;i<sectors;++i) {
        const auto& g=tree.groups[i];
        unsigned b=i+1;
        auto& bone=bones[b];
        // An upper bough springs from its lower quadrant, or the trunk
        // where the procedural generator has left that quadrant bare.
        unsigned p=i>=4 && tree.groups[i-4].count ? b-4:0;
        parent[b]=bone.parentIndex=p;
        pivots[b]=g.centre*glm::vec3(.36f,.81f,.36f);
        translate(bone.transform,pivots[b]-pivots[p]);
        if (!g.count) continue;
        float leverage=std::clamp(g.centre.y/height,0.f,1.f);
        bone.swayAmplitudeA=.004f+.014f*leverage;
        bone.swayAmplitudeB=.002f*leverage;
        auto& e=elements[count++];
        e.boneIndex=b;
        translate(e.transform,g.centre);
        for (int j=0;j<3;++j) { e.aabbMin[j]=lo[i][j]-g.centre[j]; e.aabbMax[j]=hi[i][j]-g.centre[j]; }
    }
    const ommlod_SkeletonDesc desc{bones.data(),bones.size(),0};
    auto* schedule=ommlod_createBoneMergeSchedule(&desc,elements.data(),count,1.f);
    if (!schedule) return;
    std::array<ommlod_BoneMergeStep,sectors> steps{};
    auto n=ommlod_getBoneMergeSteps(schedule,steps.data(),steps.size());
    ommlod_destroyBoneMergeSchedule(schedule);
    if (!n || n>steps.size()) return;
    auto& cut=tree.reduced;
    std::array<uint32_t,sectors+1> redirect{};
    for (unsigned b=0;b<=sectors;++b) redirect[b]=b;
    for (size_t s=0;s<n;++s) {
        const auto step=steps[s];
        if (!step.mergedBone || step.mergedBone>sectors || !std::isfinite(step.arcLength)) return;
        redirect[step.mergedBone]=parent[step.mergedBone];
        cut.arc=std::max(cut.arc,step.arcLength);
        if (step.elementBoneCount<=3 && step.elementBoneCount<tree.parts) break;
    }
    // Preserve triangle parity, and gather every survivor into one
    // contiguous BLAS range. No per-frame index or micromap writes.
    std::array<uint8_t,sectors+1> slot{};
    for (unsigned i=0;i<sectors;++i) {
        auto& g=tree.groups[i];
        if (!g.count) continue;
        unsigned b=i+1;
        while (redirect[b]!=b) b=redirect[b];
        if (!slot[b]) slot[b]=uint8_t(++cut.parts);
        cut.owner[i]=slot[b]-1;
        auto& dst=cut.groups[cut.owner[i]];
        dst.centre+=float(g.count)*g.centre;
        dst.count+=g.count;
    }
    if (cut.parts>=tree.parts) { cut={}; return; }
    for (unsigned k=0;k<cut.parts;++k) {
        auto& dst=cut.groups[k];
        dst.centre/=float(dst.count);
        dst.first=uint32_t(out.size());
        for (unsigned i=0;i<sectors;++i) {
            const auto& src=tree.groups[i];
            if (src.count && cut.owner[i]==k) for (uint32_t j=0;j<src.count;++j) {
                uint32_t index=out[src.first+j];
                out.push_back(index);
            }
        }
    }
}

// Collapse only once the projected residual fits a small shadow footprint.
// Blend the child shears onto the parent before changing the hit geometry.
inline float collapse(const Tree& tree,float distance,float scale,float pixels,float setting) {
    if (!tree.reduced.parts) return 0.f;
    float error=tree.reduced.arc*scale*pixels*std::clamp(setting*12.5f,0.f,1.f);
    float boundary=std::clamp(error/2.5f,8.f,33.f);
    float t=std::clamp((distance-boundary+4.f)*.25f,0.f,1.f);
    return t*t*(3.f-2.f*t);
}

inline Tree split(const game::LevelMesh& mesh, std::span<const uint32_t> remap, float height,
                  std::vector<uint32_t>& out) {
    Tree tree;
    const auto start = mesh.card_index_start;
    if (start <= mesh.rt_index_start || start >= mesh.idx.size() || (mesh.idx.size()-start)%6 ||
        !(height > 0) || remap.size() != mesh.verts.size()) return tree;
    // Keep both triangles together. The cutout UV and micromap index
    // are selected by triangle parity within the geometry.
    std::vector<uint8_t> region;
    std::array<glm::vec3,sectors> lo{},hi{};
    lo.fill(glm::vec3(1e20f)); hi.fill(glm::vec3(-1e20f));
    region.reserve((mesh.idx.size()-start)/6);
    for (size_t i=start; i<mesh.idx.size(); i+=6) {
        for (size_t j=0; j<6; ++j) {
            const auto v = mesh.idx[i+j];
            if (v >= remap.size() || remap[v] >= remap.size()) return {};
        }
        const auto& v = mesh.verts[mesh.idx[i]];
        const auto origin = v.p-v.n;
        const int group = (origin.x >= 0 ? 1 : 0) | (origin.z >= 0 ? 2 : 0) | (origin.y > .65f*height ? 4 : 0);
        for (size_t j=0;j<6;++j) {
            const auto& p=mesh.verts[mesh.idx[i+j]].p;
            for (int axis=0;axis<3;++axis) {
                lo[group][axis]=std::min(lo[group][axis],p[axis]);
                hi[group][axis]=std::max(hi[group][axis],p[axis]);
            }
        }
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
    merge_schedule(tree,height,lo,hi,out);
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

// Rank by projected branch travel. The wind displacement is proportional
// to the actual scaled height. Camera pixels and the global wind setting
// cancel in comparisons. Ignore gust phase to keep slots stable over time.
inline float shadow_priority(float distance, float height) {
    return height>.3f ? height*envelope(distance)/std::max(.25f,distance) : 0.f;
}

inline float budget_fade(float priority, float cutoff) {
    if (!(cutoff>0.f)) return 1.f;
    // A quarter more projected travel than the first excluded plant
    // earns full motion. Both sides of a slot exchange meet at rest.
    const float x = std::clamp(4.f*(priority-cutoff)/cutoff,0.f,1.f);
    return x*x*(3.f-2.f*x);
}

// Append only after every ordinary scene instance has its slot. Split a
// placement atomically: a full list must retain the intact, static tree.
template<class Instance, class Plants, class Shapes, class Models>
uint32_t animate(Instance* dst, uint32_t& n, uint32_t capacity, uint64_t& hash,
                 uint32_t first, uint32_t end, const Instance* originals, std::span<const uint32_t> selection,
                 std::span<const Tree> models, const Plants& plants, const Shapes& bank, const Models& archetypes,
                 uint32_t levels, glm::vec3 eye, float setting, float clock, float pixels=750.f) {
    if (!(setting>0.f) || n>=capacity || first>=end) return 0;
    struct Pick { uint32_t slot, plant, model; float distance, priority; };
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
        const float height = archetypes[a].height*originals[slot-first].transform.matrix[1][1];
        const float priority = shadow_priority(d,height);
        if (!(priority>0.f)) continue;
        // Break ties in stable slot order.
        uint32_t j = count;
        while (j && picks[j-1].priority<priority) {
            if (j<picks.size()) picks[j] = picks[j-1];
            --j;
        }
        if (j==picks.size()) continue;
        picks[j] = {slot,plant,a,d,priority};
        if (count < picks.size()) ++count;
    }
    float cutoff = 0.f;
    auto blend = [&](const Pick& pick) {
        const auto& p=plants[pick.plant];
        return collapse(models[pick.model],pick.distance,p.pos_scale.w*std::max(1.f,p.rot_arch_phase.w),pixels,setting);
    };
    uint32_t room = capacity-n;
    for (uint32_t j=0; j<count; ++j) {
        const auto& model=models[picks[j].model];
        const auto parts=blend(picks[j])>=1.f?model.reduced.parts:model.parts;
        if (j==max_trees || parts>room) {
            cutoff = picks[j].priority;
            count = j;
            break;
        }
        room -= parts;
    }
    std::sort(picks.begin(),picks.begin()+count,[](auto x, auto y){ return x.slot<y.slot; });
    uint32_t active = 0;
    for (uint32_t i=0; i<count; ++i) {
        const auto [slot,plant,a,d,priority] = picks[i];
        const auto& tree = models[a];
        const auto& p = plants[plant];
        auto root = originals[slot-first];
        const auto& m = root.transform.matrix;
        auto gust = wind(glm::vec3(p.pos_scale),d,setting,clock);
        gust.strength *= budget_fade(priority,cutoff);
        const float height = archetypes[a].height*m[1][1];
        root.accelerationStructureReference = bank[tree.wood].addr;
        dst[slot] = root;
        hash = hash*0x100000001B3ULL ^ root.accelerationStructureReference ^ slot;
        const float t=blend(picks[i]);
        auto shear = [&](const glm::vec3& c) {
            glm::vec3 rel;
            for (int r=0; r<3; ++r) rel[r] = m[r][0]*c.x+m[r][1]*c.y+m[r][2]*c.z;
            return displacement(gust,rel,height,p.rot_arch_phase.z)/std::max(.25f,c.y);
        };
        const auto& groups=t>=1.f?tree.reduced.groups:tree.groups;
        for (unsigned k=0;k<groups.size();++k) {
            const auto& group=groups[k];
            if (!group.count) continue;
            auto offset=shear(group.centre);
            if (t>0.f && t<1.f)
                offset+=(shear(tree.reduced.groups[tree.reduced.owner[k]].centre)-offset)*t;
            // Shear about the root. The centre gets the sampled branch
            // displacement and the movement tapers to zero at ground level.
            auto leaf = root;
            leaf.accelerationStructureReference = bank[group.shape].addr;
            for (int r=0; r<3; ++r) leaf.transform.matrix[r][1] += offset[r];
            dst[n++] = leaf;
            hash = hash*0x100000001B3ULL ^ leaf.accelerationStructureReference;
        }
        ++active;
    }
    return active;
}
} // namespace vibe::branch_shadow
