#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace vibe {

// Read-only for the duration of a scene update. The 1 m streamed bake
// stores heights at half-metre centres in RGB (water_solver.comp nf_ground).
struct RainBake {
    const unsigned char* rgb = nullptr;
    int side = 0;
    float x0 = 0.f, z0 = 0.f;
    bool contains(float x,float z,float radius) const {
        return rgb && x-x0>radius+3 && x-x0<side-radius-3 &&
                      z-z0>radius+3 && z-z0<side-radius-3;
    }
    // All rain cells lie on integer metres, halfway between four texels.
    float height(float x,float z) const {
        const int col=int(x-x0), row=int(z-z0);
        const int i=row*side+col;
        auto at=[&](int k) {
            const unsigned char* p=rgb+4*k;
            return float(p[0])+float(p[1])/256.f+float(p[2])/65536.f-64.f;
        };
        return .25f*(at(i-side-1)+at(i-side)+at(i-1)+at(i));
    }
};

// Shallow rain film, in metres. Only the local wet ground needs a simulation.
// The global weather model supplies the open boundary and drying rate. Moving
// the window copies overlapping cells by world address, including when paused.
struct RainRunoff {
    static constexpr int side = 24, count = side * side;
    static constexpr float spacing = 2.f, step = .1f, sheet = .010f;
    using Field = std::array<float, count>;
    Field bed{}, depth{};
    int x0 = 0, z0 = 0;
    float clock = 0, remainder = 0;
    bool active = false;

    // Evaluate each shared edge once, from the old water surface on both
    // sides. Each of four faces can take at most 22% of a cell's contents.
    void transport() {
        Field next = depth;
        auto edge = [&](int a, int b) {
            float head = bed[a] - bed[b] + depth[a] - depth[b];
            if (head < 0.f) { std::swap(a,b); head = -head; }
            // Gravity along the slope with friction for shallow gradients.
            const float speed = std::sqrt(9.81f * std::min(head, spacing));
            const float fraction = std::min(.22f, speed * step / spacing);
            const float flux = std::min(.20f * head, fraction * depth[a]);
            next[a] -= flux;
            next[b] += flux;
        };
        for (int z=0;z<side;++z) for (int x=0;x<side;++x) {
            const int i = z*side+x;
            if (x+1<side) edge(i,i+1);
            if (z+1<side) edge(i,i+side);
        }
        depth=next;
    }

    void update(float now, float x, float z, float pool, float runoff,
                const auto& terrain, const auto& exposed) {
        if (std::max(pool,runoff)<.008f || !std::isfinite(x) || !std::isfinite(z)) {
            active=false;
            return;
        }
        const int ox=int(std::floor(x/spacing))-side/2;
        const int oz=int(std::floor(z/spacing))-side/2;
        if (now<clock) active=false;
        remainder = active ? remainder+std::min(.3f,now-clock) : step;
        clock=now;
        if (remainder<step && x0==ox && z0==oz) return;
        const float equilibrium=sheet*std::max(pool,.18f*runoff);
        Field target{};
        for (int j=0;j<side;++j) for (int i=0;i<side;++i) {
            const int k=j*side+i;
            const float wx=float(ox+i)*spacing, wz=float(oz+j)*spacing;
            bed[k]=terrain(wx,wz);
            target[k]=exposed(wx,bed[k],wz) ? equilibrium : 0.f;
        }
        if (!active || ox!=x0 || oz!=z0) {
            Field moved=target;
            if (active) for (int j=0;j<side;++j) for (int i=0;i<side;++i) {
                const int u=i+ox-x0, v=j+oz-z0;
                if (u>=0 && u<side && v>=0 && v<side) moved[j*side+i]=depth[v*side+u];
            }
            depth=moved;
            x0=ox; z0=oz; active=true;
        }
        while (remainder>=step) {
            remainder-=step;
            transport();
            for (int k=0;k<count;++k) {
                // Infiltration and evaporation are faster than recharge after
                // a shower. The rim exchanges water with the distant model.
                const bool rim=k<side || k>=count-side || k%side==0 || k%side==side-1;
                float rate = target[k]>depth[k] ? .005f+.028f*runoff : .018f;
                if (rim) rate=1.f;
                depth[k]=std::clamp(depth[k]+rate*(target[k]-depth[k]),0.f,.055f);
            }
        }
    }
};
} // namespace vibe
