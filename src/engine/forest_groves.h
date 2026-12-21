#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace vibe::groves {
// Each group is built once. A tree keeps its original slot, so a failed
// membership test can fall back without touching the streamed mesh bank.
constexpr uint32_t tagBase = 1u<<22;
constexpr uint32_t absent = ~0u;
constexpr uint32_t maxMembers=8;
struct Member {
    uint32_t placement, model;
    glm::vec4 pos, rot;
};
struct Cell {
    uint32_t first, count;
    uint64_t address=0;
};
struct Placement {
    uint32_t cell=absent, index=absent;
};
struct Forest {
    std::vector<Member> members;
    std::vector<Cell> cells;
    std::vector<Placement> placement;

    // Split large or sparse cells on their longest axis. A small span
    // matters: widely separated crowns seldom reach the same LOD together.
    void split(uint32_t begin,uint32_t end) {
        if (end-begin<2) return;
        auto at=[&](uint32_t i){return glm::vec2(members[i].pos.x,members[i].pos.z);};
        auto lo=at(begin),hi=lo;
        for (auto i=begin+1;i<end;++i) {
            lo=glm::min(lo,at(i)); hi=glm::max(hi,at(i));
        }
        auto extent=hi-lo;
        if (end-begin>maxMembers || std::max(extent.x,extent.y)>36.f) {
            if (end-begin==2) return;
            uint32_t mid=begin+(end-begin)/2;
            int k=extent.x>=extent.y?0:2;
            std::nth_element(members.begin()+begin,members.begin()+mid,members.begin()+end,
                [k](const Member& a,const Member& b) {
                    return a.pos[k]!=b.pos[k]?a.pos[k]<b.pos[k]:a.placement<b.placement;
                });
            split(begin,mid); split(mid,end); return;
        }
        for (uint32_t i=begin;i<end;++i)
            placement[members[i].placement]={uint32_t(cells.size()),i};
        cells.push_back({begin,end-begin});
    }
    template<class Plants>
    void prepare(const Plants& plants,std::span<const int> offsets) {
        members.clear(); cells.clear(); placement.assign(plants.size(),{});
        for (uint32_t i=0;i<plants.size() && members.size()<32768;++i) {
            const auto& p=plants[i];
            if (!(p.pos_scale.w>0 && p.rot_arch_phase.z>=-.5f && p.rot_arch_phase.y>=0)) continue;
            uint32_t model=uint32_t(p.rot_arch_phase.y+.5f);
            if (model>=offsets.size() || offsets[model]<0) continue;
            members.push_back({i,model,p.pos_scale,p.rot_arch_phase});
        }
        split(0,uint32_t(members.size()));
    }
};

// One record doubles as the BLAS input transform and the shader's
// local-to-world frame. Normals use the inverse transpose of this frame.
struct alignas(16) Record {
    float matrix[3][4]{};
    uint32_t first;
    float season, inverseStretch;
    uint32_t spare=0;
    Record(const Member& m,uint32_t face,bool deciduous): first(face),season(-1.f) {
        const float h=m.rot.w>0.f?m.rot.w:1.f, s=m.pos.w;
        const float c=std::cos(m.rot.x)*s, r=std::sin(m.rot.x)*s;
        matrix[0][0]=c; matrix[0][2]=-r;
        matrix[1][1]=s*h;
        matrix[2][0]=r; matrix[2][2]=c;
        for (int i=0;i<3;++i) matrix[i][3]=m.pos[i];
        if (deciduous) {
            const float v=std::sin(m.pos.x*12.9898f + m.pos.z*78.233f)*43758.5453f;
            season=v-std::floor(v);
        }
        inverseStretch=1.f/(h*h);
    }
};
static_assert(sizeof(Record)==64);

struct Selection {
    struct Batch { uint32_t members=0, head=absent, mask=0, epoch=0; };
    std::vector<Batch> state;
    std::vector<uint32_t> owner;
    uint32_t epoch=0, active=0, removed=0;
    template<class Instance,class Plants>
    uint32_t compact(const Forest& forest,Instance* instances,uint32_t n,
                     std::span<const uint32_t> list,const Plants& plants,uint64_t& hash) {
        active=removed=0;
        if (!n || forest.cells.empty() || list.size()<n) return n;
        if (!++epoch) { state.clear(); ++epoch; }
        state.resize(forest.cells.size());
        owner.assign(n,absent);
        for (uint32_t i=0;i<n;++i) {
            auto& src=instances[i];
            uint32_t packed=list[i], id=packed&0xffffffu;
            // Last mesh bucket only, fully grown. Winter, exploded trees,
            // repainted patches, recycled slots and rim fades stay individual.
            if ((packed>>24)!=192u || !src.mask || src.instanceShaderBindingTableRecordOffset<128u ||
                id>=forest.placement.size() || id>=plants.size()) continue;
            auto [key,index]=forest.placement[id];
            if (key==absent || !forest.cells[key].address) continue;
            const auto& m=forest.members[index];
            if (plants[id].pos_scale!=m.pos || plants[id].rot_arch_phase!=m.rot) continue;
            auto& b=state[key];
            if (b.epoch!=epoch) b={0,i,uint32_t(src.mask),epoch};
            if (b.mask!=src.mask) continue;
            b.members|=1u<<(index-forest.cells[key].first);
            owner[i]=key;
        }
        uint32_t write=0;
        for (uint32_t i=0;i<n;++i) {
            auto key=owner[i];
            if (key!=absent) {
                const auto& batch=state[key];
                const auto& cell=forest.cells[key];
                if (batch.members==(1u<<cell.count)-1) {
                    if (batch.head!=i) continue;
                    auto& dst=instances[i];
                    dst.transform={};
                    for (int j=0;j<3;++j) dst.transform.matrix[j][j]=1.f;
                    for (int j=0;j<3;++j) dst.transform.matrix[j][3]=forest.members[cell.first].pos[j];
                    dst.instanceShaderBindingTableRecordOffset=tagBase+cell.first;
                    dst.accelerationStructureReference=cell.address;
                    hash=(hash^cell.address^uint64_t(i))*0x100000001B3ULL;
                    ++active;
                }
            }
            if (i!=write) instances[write]=instances[i];
            ++write;
        }
        removed=n-write;
        return write;
    }
};
inline Forest forest;
inline Selection selection;
} // namespace vibe::groves
