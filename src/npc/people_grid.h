#pragma once
#include "npc/limits.h"
#include <array>
#include <bit>
#include <cmath>
#include <glm/glm.hpp>

namespace vibe::npc {
// Six metre cells cover the largest steering query (5.5 m). Hash collisions
// only add candidates. The narrow phase checks actual distance and floor.
// Bit order keeps the old, deterministic agent order even after relocation.
class PeopleGrid {
    static constexpr int words=(kMaxAgents+63)/64;
    using Mask=std::array<uint64_t,words>;
    std::array<Mask,512> cells{};
    std::array<int,kMaxAgents> home{};
    static int hash(int x,int z) { return int((uint32_t(x)*73856093u ^ uint32_t(z)*19349663u)&511u); }
    static int cell(float x) { return int(std::floor(x/6.f)); }
public:
    struct Nearby {
        Mask mask{};
        struct Iterator {
            const Mask* mask;
            int word;
            uint64_t bits;
            void skip() { while (!bits && word<words) { ++word; if (word<words) bits=(*mask)[word]; } }
            int operator*() const { return word*64+std::countr_zero(bits); }
            void operator++() { bits&=bits-1; skip(); }
            bool operator!=(const Iterator& b) const { return word!=b.word; }
        };
        Iterator begin() const { Iterator it{&mask,0,mask[0]}; it.skip(); return it; }
        Iterator end() const { return {&mask,words,0}; }
    };
    PeopleGrid() { home.fill(-1); }
    void reset() { cells={}; home.fill(-1); }
    void move(int i,glm::vec3 p) {
        const int h=hash(cell(p.x),cell(p.z));
        if (home[i]==h) return;
        const uint64_t bit=uint64_t(1)<<(i%64);
        if (home[i]>=0) cells[home[i]][i/64]&=~bit;
        cells[h][i/64]|=bit;
        home[i]=h;
    }
    Nearby nearby(glm::vec3 p) const {
        Nearby result;
        const int x=cell(p.x), z=cell(p.z);
        for (int a=x-1;a<=x+1;++a) for (int b=z-1;b<=z+1;++b) {
            const auto& mask=cells[hash(a,b)];
            for (int w=0;w<words;++w) result.mask[w]|=mask[w];
        }
        return result;
    }
};
}
