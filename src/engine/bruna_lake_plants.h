#pragma once
#include "engine/river_plants.h"
#include "engine/volcano.h"
#include "../../shaders/bruna_lake.glsl"

namespace vibe::volcano::lake {
// Stream one arc at a time through the existing freshwater plant slots.
constexpr int arcs=12, stations=18;
inline glm::vec2 bank_radius(float turn) {
    const float a=glm::two_pi<float>()*turn;
    return glm::vec2(.8f,-.6f)*(280.f*std::cos(a)) + glm::vec2(.6f,.8f)*(220.f*std::sin(a));
}

inline void plants(int arc, float datum, std::vector<ScatterInstance>* per, river_rule::Counts& counts) {
    if (!there()) return;
    const float wl=datum+brunaLakeRise;
    const auto bed=[](float x,float z){return sample(x,z).height;};
    const auto blocked=[](float x,float z,bool) {
        // Keep a gap through the reed beds in front of the arrival beach.
        return (std::abs(x+2495.f)<10.f && z>5020.f) ||
               (std::abs(x+2507.f)<7.f && z>5027.f && z<5056.f);
    };
    for (int i=0;i<stations;++i) {
        const int seed=arc*stations+i;
        const auto radius=bank_radius((float(seed)+.5f)/float(arcs*stations));
        float lo=.56f, hi=1.24f;
        for (int n=0;n<8;++n) {
            const float m=.5f*(lo+hi);
            const auto p=brunaLakeCentre+radius*m;
            if (bed(p.x,p.y)<wl) lo=m;
            else hi=m;
        }
        const auto edge=brunaLakeCentre+radius*lo;
        const auto out=glm::normalize(radius);
        const auto pool=edge-6.f*out;
        const float depth=wl-bed(pool.x,pool.y);
        // Favour sheltered shelves. Leave the steep, scoured faces bare.
        const float shelter=1.f-glm::smoothstep(.45f,1.42f,depth);
        const float patch=float(river_rule::hash_u(seed/3,58u,3u)>>8)/16777216.f;
        if (depth<.14f || patch>.24f+.72f*shelter) continue;
        const river_rule::Station shore{edge-14.f*out,glm::vec2(out.y,-out.x),shelter-.32f};
        river_rule::plants_at(4300+seed,wl,bed,blocked,false,per,counts,&shore);
    }
}
} // namespace vibe::volcano::lake
