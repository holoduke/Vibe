#pragma once
#include "engine/forest_bark.h"
#include "engine/tree_roots.h"
#include "engine/veg_lod.h"
#include "../../third_party/ommlod/ommlod.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numeric>
#include <span>
#include <vector>

namespace vibe::forest_lod {

// Species 2 includes both outdoor shrubs and potted garden meshes.
// Only the outdoor models use the procedural branch and card layout.
constexpr bool outdoor_wood(int species,int garden) {
    return species>=0 && species<=2 && garden<0;
}

struct Statistics {
    size_t schedules=0, ranges=0, before=0, after=0;
};

// Reuse the wood prefix of each finer level. Bucket 1 retains the entire
// crown, so only the roots of bucket 0 need to participate in that fade.
// Keep root triangles on both sides of the ray-tracing cutoff.
template<class Vertex,class Range,class Draw>
void wood_draws(std::span<const Vertex> vertices,std::vector<uint32_t>& indices,
                const Range* ranges,const Draw* draws,Draw* wood,bool split_roots,bool shrub) {
    for (unsigned level=1;level<veglod::wood_levels;++level) {
        // Only trees can fall back to 2 or 4 when a filtered stem is
        // still visible. Shrub transitions always use 1, 3 or 5.
        if (shrub && (level&1u)==0) continue;
        const auto& r=ranges[level];
        wood[level]=draws[level];
        wood[level].indexCount=std::min(r.card_start,r.index_count);
    }
    if (shrub || !split_roots) return;
    const auto& full=ranges[0];
    const uint32_t end=std::min(full.card_start,full.index_count);
    auto& roots=wood[0];
    roots=draws[0];
    roots.firstIndex=uint32_t(indices.size());
    for (uint32_t t=0;t+2<end;t+=3) {
        const uint32_t i=full.first_index+t;
        if (!vibe::roots::is_root(vertices[full.first_vertex+indices[i]].uv.y)) continue;
        const uint32_t a=indices[i],b=indices[i+1],c=indices[i+2];
        indices.insert(indices.end(),{a,b,c});
    }
    roots.indexCount=uint32_t(indices.size())-roots.firstIndex;
}

// Share one collapse history between a built model and its thinner index
// ranges. Only branch tubes enter the solver. Cards must keep both triangles
// and their winding, and the leading root range must stay outside ray queries.
template<class Vertex, class Range, class Draw>
void reduce(std::span<const Vertex> vertices, std::vector<uint32_t>& indices,
            Range* ranges, Draw* draws, int base, int last, float radius, Statistics& stats) {
    if (base<2 || last<base || last>=veglod::kDrawBuckets || !(radius>0.f)) return;
    const auto src=ranges[base];
    const uint32_t end=std::min(src.card_start,src.index_count);
    if (src.rt_start>=end || end%3 || src.rt_start%3 ||
        size_t(src.first_vertex)+src.vertex_count>vertices.size() ||
        size_t(src.first_index)+src.index_count>indices.size()) return;
    const auto* original=indices.data()+src.first_index;
    const auto* v=vertices.data()+src.first_vertex;
    std::vector<uint32_t> local(src.vertex_count,~0u), global, wood, faces;
    std::vector<std::array<float,3>> positions;
    for (uint32_t t=src.rt_start;t<end;t+=3) {
        bool tube=true;
        for (unsigned j=0;j<3;++j) {
            uint32_t i=original[t+j];
            if (i>=src.vertex_count) return;
            tube &= forest_bark::tube(v[i].uv.y);
        }
        if (!tube) continue;
        faces.push_back(t);
        for (unsigned j=0;j<3;++j) {
            uint32_t i=original[t+j];
            if (local[i]==~0u) {
                const auto& p=v[i].position;
                if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return;
                local[i]=uint32_t(global.size());
                global.push_back(i);
                positions.push_back({p.x,p.y,p.z});
            }
            wood.push_back(local[i]);
        }
    }
    if (faces.size()<24) return;
    std::unique_ptr<ommlod_Simplifier_s,decltype(&ommlod_destroySimplifier)> schedule(
        ommlod_createSimplifier(wood.data(),wood.size(),positions.front().data(),
                                positions.size(),sizeof(positions.front())),ommlod_destroySimplifier);
    if (!schedule) return;
    ++stats.schedules;
    std::vector<uint32_t> reduced(wood.size()), surviving(faces.size()), output;
    // Keep the original source intact until all its dependent ranges are done.
    for (int bucket=last;bucket>=base;--bucket) {
        auto& range=ranges[bucket];
        const auto limit=std::min(range.card_start,range.index_count);
        if (range.first_vertex!=src.first_vertex || range.rt_start>=limit ||
            limit%3 || range.rt_start%3 || size_t(range.first_index)+range.index_count>indices.size()) continue;
        // The inverse of tree_detail's radius curve, padded for hysteresis
        // and instance dithering. Limit error in world units on very tall trees.
        const float pixels=std::max(8.f,70.f*std::pow(veglod::kDrawDetail[bucket],1.f/1.4f));
        float error=std::min(.075f,.13f*radius/pixels);
        for (int k=0;k<8 && 5*ommlod_getSimplificationAtError(schedule.get(),error).triangleCount<2*faces.size();++k)
            error*=.5f;
        const size_t count=ommlod_simplify(reduced.data(),surviving.data(),schedule.get(),
                                           wood.data(),wood.size(),faces.data(),error);
        if (!count || count>=faces.size()) continue;
        auto* dst=indices.data()+range.first_index;
        output.clear();
        // Filtered lists are ordered subsets of their parent. The material
        // channel carries the original face offset, even at welded seams.
        uint32_t cursor=src.rt_start, before=0, after=0;
        size_t face=0, keep=0;
        bool valid=true;
        for (uint32_t i=range.rt_start;i<limit;i+=3) {
            while (cursor<end && !std::equal(dst+i,dst+i+3,original+cursor)) cursor+=3;
            if (cursor==end) { valid=false; break; }
            while (face<faces.size() && faces[face]<cursor) ++face;
            if (face==faces.size() || faces[face]!=cursor) {
                output.insert(output.end(),dst+i,dst+i+3);
            } else {
                ++before;
                while (keep<count && surviving[keep]<cursor) ++keep;
                if (keep<count && surviving[keep]==cursor) {
                    for (int j=0;j<3;++j) output.push_back(global[reduced[3*keep+j]]);
                    ++after;
                }
            }
            cursor+=3;
        }
        if (!valid || !after || after>=before || 5*after<2*before) continue;
        std::copy(output.begin(),output.end(),dst+range.rt_start);
        const uint32_t saved=3*(before-after);
        if (range.card_start<range.index_count) {
            std::move(dst+limit,dst+range.index_count,dst+limit-saved);
            range.card_start-=saved;
        }
        range.index_count-=saved;
        draws[bucket].indexCount=range.index_count;
        ++stats.ranges;
        stats.before+=before;
        stats.after+=after;
    }
}

// Drop the unused tails before upload. The mixed root bucket is physically
// after its neighbour. Move in storage order to avoid a second index bank.
template<class Ranges,class Draws>
void pack(std::vector<uint32_t>& indices,Ranges& ranges,Draws& draws) {
    std::vector<size_t> order(ranges.size());
    std::iota(order.begin(),order.end(),size_t(0));
    std::sort(order.begin(),order.end(),[&](size_t a,size_t b) {
        return ranges[a].first_index<ranges[b].first_index;
    });
    uint32_t to=0;
    for (auto i:order) {
        auto& r=ranges[i];
        if (r.index_count && to<r.first_index) {
            const auto begin=indices.begin()+r.first_index;
            std::move(begin,begin+r.index_count,indices.begin()+to);
        }
        r.first_index=draws[i].firstIndex=to;
        to+=r.index_count;
    }
    indices.resize(to);
}

} // namespace vibe::forest_lod
