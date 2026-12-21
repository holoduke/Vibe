#pragma once

#include "npc/no_walk.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::npc {

// One reverse search from the apron perimeter serves the entire crowd.
// The launch site's authored colliders include the pipes, tanks and tower.
// Work in pad-local XZ. Floor and overhead boxes never close a lane.
struct PadClearance {
    glm::vec3 centre{};
    bool active = false;
    static constexpr int edge = 68, side = 2*edge+1;
    static constexpr int16_t blocked = -2, unseen = -1;
    std::vector<int16_t> next;
    std::vector<NoWalk> boxes;

    static float extent(glm::vec2 p) { return std::max(std::abs(p.x),std::abs(p.y)); }
    glm::vec2 local(glm::vec3 p) const { return {p.x-centre.x,p.z-centre.z}; }
    bool contains(glm::vec3 p) const {
        return active && std::abs(p.y-centre.y)<5.f && extent(local(p))<70.f;
    }
    static int cell(int x,int z) { return (z+edge)*side+x+edge; }
    static glm::vec2 point(int i) { return {i%side-edge,i/side-edge}; }
    void begin(glm::vec3 at) {
        centre=at;
        boxes.clear();
        next.assign(side*side,unseen);
    }
    void block(glm::vec3 lo, glm::vec3 hi) {
        if (hi.y<centre.y+.8f || lo.y>centre.y+2.25f ||
            hi.x<centre.x-70 || hi.z<centre.z-70 || lo.x>centre.x+70 || lo.z>centre.z+70) return;
        const auto a=local(lo), b=local(hi);
        boxes.push_back({a-.28f,b+.28f});
        for (int z=std::max(-edge,int(std::ceil(a.y-.65f)));z<=std::min(edge,int(std::floor(b.y+.65f)));++z)
            for (int x=std::max(-edge,int(std::ceil(a.x-.65f)));x<=std::min(edge,int(std::floor(b.x+.65f)));++x)
                next[cell(x,z)]=blocked;
    }
    void start() {
        std::vector<int> queue;
        queue.reserve(next.size());
        auto visit=[&](int i,int parent) {
            if (next[i]==unseen) { next[i]=int16_t(parent); queue.push_back(i); }
        };
        for (int j=-edge;j<=edge;++j)
            for (int i:{cell(j,-edge),cell(j,edge),cell(-edge,j),cell(edge,j)}) visit(i,i);
        for (size_t j=0;j<queue.size();++j) {
            const int i=queue[j];
            if (i%side) visit(i-1,i);
            if (i%side<side-1) visit(i+1,i);
            if (i>=side) visit(i-side,i);
            if (i+side<side*side) visit(i+side,i);
        }
        active=true;
    }
    // Clip a stride or a look-ahead segment against the actual footprints,
    // including thin pipe supports between cells. Allow leaving an overlap.
    bool clear(glm::vec2 a,glm::vec2 b) const {
        for (const auto& box:boxes) if (box.crosses(a,b) && !box.inside(a)) return false;
        return true;
    }
    glm::vec2 target(glm::vec2 p, bool materialising=false) const {
        int i=-1;
        const int x=std::clamp(int(std::round(p.x)),-edge,edge);
        const int z=std::clamp(int(std::round(p.y)),-edge,edge);
        // A worker at a valve can be inside the grid's clearance margin.
        for (int r=0;i<0 && r<=8;++r) {
            for (int dz=-r;dz<=r && i<0;++dz) for (int dx=-r;dx<=r;++dx) {
                if (std::max(std::abs(dx),std::abs(dz))!=r || std::abs(x+dx)>edge || std::abs(z+dz)>edge) continue;
                const int n=cell(x+dx,z+dz);
                if (next[n]>=0 && (r==0 || materialising || clear(p,point(n)))) { i=n; break; }
            }
        }
        if (i<0) return p;
        for (int n=0;next[i]!=i && (materialising || n<5);++n) {
            if (!materialising && !clear(p,point(next[i]))) break;
            i=next[i];
        }
        return point(i);
    }
};
} // namespace vibe::npc
