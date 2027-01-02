#pragma once

#include "engine/cloth_lines.h"
#include "engine/hair_line.h"
#include "engine/kit_fit.h"
#include "engine/mesh.h"
#include "engine/skin_lod.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace vibe::startup {
// All passes must use the same resident level, including the face
// compute pass. Prefer a finer level, then the closest coarser one.
template<class Mesh>
int resident_level(const Mesh* set,int levels,int desired) {
    if (desired<0 || desired>=levels) return -1;
    for (int i=desired;i>=0;--i) if (set[i].rest.vertex_buffer) return i;
    for (int i=desired+1;i<levels;++i) if (set[i].rest.vertex_buffer) return i;
    return -1;
}

// A piece that hangs on a palette row of its own, written as it is drawn (state/people.h kHelmetRow): no bone of the file's.
constexpr uint8_t kOwnRow = 95;

// The rig has already been checked against the player. Keep the stream
// conversion CPU-only so a worker can prepare it without a device or engine.
struct SkinData {
    std::vector<Vertex> rest, skin;
    std::vector<uint32_t> indices;
    skinlod::Lods lods;      // (the coarser index lists; their own points are after the file's in `rest` and `skin`)
    size_t bytes() const { return rest.size()*2*sizeof(Vertex)+indices.size()*4; }
    bool decode(const std::vector<uint8_t>& raw, float scale, uint32_t nv, uint32_t ni) {
        struct FileVert { float p[3], n[3], uv[2]; uint8_t b[4], w[4]; };
        static_assert(sizeof(FileVert) == 40);
        uint32_t h[4];
        if (raw.size()<16 || std::memcmp(raw.data(),"QCH1",4)) return false;
        std::memcpy(h,raw.data(),16);
        const uint32_t nb=h[1];
        if (!nb || nb>255 || !nv || nv>2000000 || ni<3 || ni>12000000 || ni%3 ||
            nv!=h[2] || ni!=h[3] || 16ull+nb*60ull+nv*40ull+ni*4ull>raw.size()) return false;
        const auto* src=raw.data()+16+nb*60;
        indices.resize(ni);
        std::memcpy(indices.data(),src+nv*40,ni*4);
        if (std::any_of(indices.begin(),indices.end(),[nv](uint32_t i){return i>=nv;})) return false;
        rest.resize(nv); skin.resize(nv);
        for (size_t i=0;i<nv;++i) {
            FileVert v;
            std::memcpy(&v,src+i*sizeof(v),sizeof(v));
            rest[i] = { glm::vec3(v.p[0],v.p[1],v.p[2])*scale,
                        glm::vec3(v.n[0],v.n[1],v.n[2]),glm::vec2(v.uv[0],v.uv[1]) };
            float b[4],w[4];
            for (int k=0;k<4;++k) { b[k]=float(v.b[k]==kOwnRow ? kOwnRow : std::min<uint8_t>(v.b[k],uint8_t(nb-1))); w[k]=v.w[k]/255.f; }
            skin[i] = {glm::vec3(b[0],b[1],b[2]),glm::vec3(b[3],w[0],w[1]),glm::vec2(w[2],w[3])};
        }
        kit_fit::own_picture(rest);                  // (a knitted top of another cut)
        kit_fit::fit(rest, indices, scale);          // (a soldier's vest and helmet)
        cloth_lines::turn_patches(rest, indices);
        cloth_lines::stray_normals(rest, indices);
        cloth_lines::iron(rest, indices);
        cloth_lines::edging(rest, indices);
        cloth_lines::lay_over(rest, skin, indices);
        cloth_lines::buttons(rest, skin, indices);
        hair_line::mark(rest, indices, scale);       // (how near the edge of the haircut: in the normal's length)
        cloth_lines::straighten(rest, indices);      // (button strips, collars and hems: a line, not a zigzag)
        return true;
    }
    // The levels of detail (engine/skin_lod.h). split: a hair file's indices that are hair of the head. On a worker.
    size_t split = size_t(-1);      // (a hair file: how many of its indices are hair of the head)
    void add_lods(size_t of_head) {
        split = std::min(of_head, indices.size());
        lods = skinlod::cached(rest.data(), rest.size(), indices.data(), indices.size(), split);
        rest.reserve(rest.size() + lods.copy_of.size()); skin.reserve(skin.size() + lods.copy_of.size());
        for (size_t i = 0; i < lods.copy_of.size(); ++i) {
            Vertex v = rest[lods.copy_of[i]]; v.position = lods.copy_at[i];
            rest.push_back(v); skin.push_back(Vertex(skin[lods.copy_of[i]]));
        }
    }
};
} // namespace vibe::startup
