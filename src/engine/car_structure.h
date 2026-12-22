#pragma once
#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>
#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

namespace car_structure {
// Engineering estimates, not measured crash data. Cabin limits are fractions
// of shell length. Stops are remaining fractions of floor and pillar span at
// which the compressed structure starts bearing against the inner frame.
struct Layout {
    std::string_view model;
    float bulkhead, back, floor_stop, pillar_stop, rail_depth;
    bool aft=false;
};
inline constexpr Layout fleet[]={
    {"strada", .25f,.69f,.83f,.65f,.14f,true},
    {"faro", .25f,.82f,.81f,.65f,.13f},
    {"quill", .26f,.84f,.82f,.66f,.14f},
    {"mesa", .30f,.84f,.84f,.70f,.19f},
    {"luma", .31f,.65f,.85f,.44f,.15f},
    {"sportscar", .27f,.69f,.84f,.67f,.14f,true},
    {"saloon", .29f,.74f,.79f,.64f,.13f},
    {"muscle", .34f,.76f,.76f,.59f,.14f},
    {"hatchback", .26f,.81f,.78f,.63f,.12f},
    {"roadster", .33f,.71f,.82f,.42f,.14f},
    {"jeep", .30f,.82f,.82f,.58f,.17f},
    {"pickup", .27f,.61f,.84f,.64f,.19f},
    {"suv", .27f,.82f,.82f,.68f,.18f},
    {"van", .17f,.43f,.78f,.61f,.16f},
    {"truck", .06f,.31f,.85f,.69f,.24f},
    {"bus", .06f,.86f,.83f,.62f,.22f,true},
    {"banger", .27f,.76f,.88f,.76f,.16f},
    {"police", .29f,.75f,.83f,.69f,.14f},
    {"estate", .28f,.83f,.79f,.64f,.13f},
    {"ambulance", .19f,.44f,.81f,.65f,.17f},
    {"tipper", .07f,.34f,.87f,.70f,.25f},
    {"towtruck", .09f,.36f,.84f,.66f,.22f},
    {"roller", .33f,.70f,.88f,.64f,.25f},
    {"tug", .18f,.61f,.88f,.60f,.22f},
    {"refueller", .05f,.26f,.86f,.67f,.24f},
    {"crashtender", .06f,.33f,.87f,.71f,.26f},
    {"apex8", .37f,.63f,.91f,.82f,.16f,true},
    {"comet27", .32f,.74f,.87f,.76f,.16f}
};
inline constexpr Layout layout(std::string_view name) {
    name.remove_prefix(name.find_last_of("/\\")+1);
    // Dedicated tower vehicles have their own load paths, outside the traffic roster.
    if (name=="bries") return {"bries",.125f,.85f,.86f,.66f,.15f};
    if (name=="storm") return {"storm",.135f,.83f,.89f,.69f,.18f};
    for (auto v:fleet) if (v.model==name) return v;
    return {"",.29f,.74f,.79f,.64f,.13f};
}

// Relative stiffness of load paths at the cabin and the share of the
// central mass concentrated at the power unit. The original axle loads,
// centre height and roll inertia remain targets for the mass fit.
struct Frame {
    float bulkhead, tunnel, roof, door, tower, motor;
    bool ladder=false;
};
inline constexpr Frame frame(const Layout& body) {
    const auto id=body.model;
    if (id=="strada") return {1.19f,1.15f,1.01f,1.03f,1.17f,.35f};
    if (id=="faro") return {1.03f,.95f,1.12f,.92f,1.16f,.27f};
    if (id=="quill") return {1.08f,1.12f,1.09f,1.04f,1.08f,.26f};
    if (id=="mesa") return {1.04f,1.39f,.91f,.93f,1.19f,.26f,true};
    if (id=="luma") return {1.13f,1.46f,0,.94f,1.06f,.31f};
    if (id=="apex8") return {1.65f,1.70f,0,0,1.30f,.44f};
    if (id=="comet27") return {1.33f,1.19f,1.65f,1.40f,1.32f,.33f};
    if (id=="roadster") return {.94f,1.42f,0,.81f,.96f,.32f};
    if (id=="banger") return {1.16f,1.1f,1.52f,1.39f,1.03f,.25f};
    if (id=="bus") return {.95f,1.11f,1.23f,.69f,.82f,.12f,true};
    if (id=="jeep" || id=="pickup" || id=="suv")
        return {1.f,1.34f,.80f,.91f,1.13f,.24f,true};
    if (id=="bries") return {.96f,1.31f,.90f,.83f,1.04f,.20f,true};
    if (id=="storm") return {1.15f,1.43f,.94f,.87f,1.19f,.20f,true};
    if (id=="van" || id=="ambulance") return {.91f,1.23f,.76f,.76f,1.f,.19f,true};
    if (id=="roller" || id=="tug") return {1.26f,1.63f,.73f,.48f,1.47f,.15f,true};
    if (id=="truck" || id=="tipper" || id=="towtruck" || id=="refueller" || id=="crashtender")
        return {1.29f,1.52f,.89f,.72f,1.39f,.17f,true};
    if (id=="sportscar") return {1.25f,1.13f,1.03f,.98f,1.21f,.36f};
    if (id=="muscle") return {1.f,1.16f,.74f,.79f,1.f,.38f};
    if (id=="hatchback") return {.89f,.81f,.93f,.83f,.93f,.28f};
    if (id=="police") return {1.12f,1.18f,1.07f,1.21f,1.1f,.27f};
    if (id=="estate") return {1.f,1.08f,.96f,1.f,1.02f,.23f};
    return {1.f,1.f,1.f,1.f,1.f,id.empty() ? 0.f:.25f};
}

inline float station_mass(const Layout& body,size_t station,size_t count) {
    if (count<5 || body.model.empty()) return 1.f;
    const auto f=frame(body);
    const size_t j=body.aft ? count-1-station:station;
    const float power=j==1 ? 1.f:j==2 ? .46f:0.f;
    // Redistribute the same central mass across stations, including
    // the gearbox one station inboard. No extra mass is added.
    return 1.f+f.motor*(power-1.46f/float(count));
}

// Longitudinal members outside the cell. The first bay buckles at
// a lower load than the one against the bulkhead. Metal stacks sooner
// at the engine. Diagonals carry only part of the axial load.
struct CrushPath {
    float trigger=1, packed=1, onset=0;
    float resistance(float shortening) const {
        const float t=std::clamp((shortening-onset)/.19f,0.f,1.f);
        return trigger+(packed-trigger)*t*t*(3-2*t);
    }
};
inline CrushPath crush_path(const Layout& body,bool rear_engine,size_t n,size_t a,size_t b,float axial) {
    if (n<16 || n%4 || a>=n || b>=n || a/4==b/4) return {};
    const size_t last=n/4-1, bay=std::min(a,b)/4;
    if (std::max(a,b)/4!=bay+1) return {};
    const size_t nose=std::max(size_t(1),size_t(body.bulkhead*last+.5f));
    const size_t tail=std::max(size_t(1),last-size_t(body.back*last+.5f));
    const bool front=bay<nose;
    if (!front && bay<last-tail) return {};
    // The roller's steel drum and fork carry longitudinal load well
    // ahead of the cab. Only the thin outer shrouds fold freely.
    if (front && body.model=="roller" && a%4<2 && b%4<2)
        return {.90f,2.1f,.08f};
    const bool motor=front!=rear_engine;
    const float depth=front ? float(bay)/float(nose) : float(last-1-bay)/float(tail);
    const float share=std::min(1.f,axial*axial);
    const float gauge=std::clamp((body.rail_depth-.12f)/.12f,0.f,1.f);
    const float trigger=(motor ? .80f:.74f)+.10f*gauge+.36f*depth;
    const float packed=(motor ? 1.55f:1.35f)+.26f*depth;
    return {1+share*(trigger-1),1+share*(packed-1),(motor ? .22f:.29f)-.10f*depth};
}

enum class Stop { Floor, Pillar, Cross, Fold };
struct Link { size_t a,b; float span; Stop kind; };
// Unilateral constraints. No extra vehicle mass and no tensile springs that
// could pull a torn shell back together. The original rest shape defines
// the limits, including on reactivation of a previously damaged car.
inline std::vector<Link> build(const Layout& body,const std::vector<glm::vec3>& points,size_t n) {
    std::vector<Link> links;
    if (n<12 || n%4 || n>points.size()) return links;
    const size_t last=n/4-1;
    const auto first=std::min(last-1,size_t(body.bulkhead*last+.5f));
    const auto rear=std::clamp(size_t(body.back*last+.5f),first+1,last);
    auto add=[&](size_t a,size_t b,float ratio,Stop kind) {
        const float span=glm::distance(points[a],points[b]);
        if (span>.01f) links.push_back({a,b,span*ratio,kind});
    };
    for (size_t s=first;s<=rear;++s) {
        const size_t k=s*4;
        add(k,k+1,body.floor_stop-.13f,Stop::Cross);
        for (size_t j:{k,k+1}) {
            add(j,j+2,body.pillar_stop,Stop::Pillar);
            if (s<rear) add(j,j+4,body.floor_stop,Stop::Floor);
        }
    }
    // A folded nose or tail can bring separated rail sections together.
    // Include both upper and lower surfaces at each side of the car.
    for (size_t s=0;s+2<=last;++s) for (size_t t=s+2;t<=last;++t)
        for (size_t i=0;i<4;++i) for (size_t j:{i,i^size_t(2)}) {
            const size_t a=s*4+i,b=t*4+j;
            const float span=std::min(body.rail_depth,.35f*glm::distance(points[a],points[b]));
            if (span>.01f) links.push_back({a,b,span,Stop::Fold});
        }
    return links;
}
// Resist new compression only. Correcting an existing dent as velocity
// would inject energy each time a crushed car returns to simulation.
inline float limit(const Link& link,const glm::vec3& before,glm::vec3& a,glm::vec3& b,float ia,float ib,float alpha) {
    const auto d=b-a;
    const float d2=glm::dot(d,d);
    if (d2>=link.span*link.span || d2<1e-12f) return 0;
    const float length=std::sqrt(d2);
    const float compression=std::min(link.span,glm::length(before))-length;
    if (compression<=0) return 0;
    const float compliance=link.kind==Stop::Fold ? .15f:link.kind==Stop::Pillar ? .8f:.45f;
    const auto shift=d*(compression/(length*(ia+ib+alpha*compliance)));
    a-=ia*shift;
    b+=ib*shift;
    return compression;
}
}
