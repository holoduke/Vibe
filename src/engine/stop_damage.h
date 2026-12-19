#pragma once
#include "engine/prop_break.h"
#include <string_view>

// Names are the assembly suffixes in tools/bus/make_stop.py. The model
// origin stays at the kerb. Each moving piece has its own local frame.
namespace vibe::stop_damage {
using prop_break::Kind;
enum Part : unsigned { Base, PaneL, PaneC, PaneR, EndL, EndR, FrontL, FrontR, RearL, RearR,
                       Roof, Bench, Bin, Map, Sign, Lamp, Count };
struct Mount {
    const char* name;
    Kind kind;
    glm::vec3 foot; // model space, Y up
    glm::vec3 half; // primary contact box
    bool side = false;
};
inline constexpr Mount mounts[Count] = {
    {"", Kind::kCount, {}, {}},
    {"pane0",Kind::StopGlass,{-1.32f,.34f,-2.9f},{.63f,1.005f,.012f}},
    {"pane1",Kind::StopGlass,{0,.34f,-2.9f},{.65f,1.005f,.012f}},
    {"pane2",Kind::StopGlass,{1.32f,.34f,-2.9f},{.63f,1.005f,.012f}},
    {"endL",Kind::StopGlass,{-2,.34f,-2.35f},{.50f,1.005f,.012f},true},
    {"endR",Kind::StopGlass,{2,.34f,-2.35f},{.50f,1.005f,.012f},true},
    {"frontL",Kind::StopPost,{-2,.17f,-1.5f},{.048f,1.14f,.048f}},
    {"frontR",Kind::StopPost,{2,.17f,-1.5f},{.048f,1.14f,.048f}},
    {"rearL",Kind::StopPost,{-2,.17f,-2.9f},{.048f,1.14f,.048f}},
    {"rearR",Kind::StopPost,{2,.17f,-2.9f},{.048f,1.14f,.048f}},
    {"roof",Kind::StopRoof,{0,2.42f,-1.99f},{2.25f,.077f,1.20f}},
    {"bench",Kind::StopBench,{0,.14f,-2.54f},{1.50f,.235f,.265f}},
    {"bin",Kind::StopBin,{-2.9f,.14f,-2.2f},{.207f,.45f,.207f}},
    {"map",Kind::StopMap,{1.975f,.50f,-2.35f},{.45f,.8f,.04f},true},
    {"sign",Kind::StopSign,{3.2f,.14f,-.55f},{.066f,1.455f,.066f}},
    {"lamp",Kind::LightPole,{-4.1f,.14f,-3.f},{.07f,2.23f,.07f}}
};
constexpr Part named(std::string_view s) {
    for (unsigned i=1; i<Count; ++i) if (s==mounts[i].name) return Part(i);
    return Base;
}
constexpr uint32_t id(unsigned stop, Part p) { return prop_break::make_id(prop_break::Source::Shelter, stop*32u+p); }
constexpr Part part(uint32_t key) { return (key&31u)<Count ? Part(key&31u) : Base; }
constexpr unsigned index(uint32_t key) { return prop_break::index_of(key)/32u; }
inline bool overlaps(Part part, float foot, float bottom, float top) {
    return foot<=top && foot+2.f*mounts[part].half.y>=bottom;
}
constexpr uint32_t bit(Part p) { return 1u<<p; }
constexpr uint32_t supports = bit(FrontL)|bit(FrontR)|bit(RearL)|bit(RearR);
constexpr uint32_t glazing = bit(PaneL)|bit(PaneC)|bit(PaneR)|bit(EndL)|bit(EndR);

// A lost corner releases the glass clamped to it. Once the load
// falls outside the remaining supports the canopy tears free.
constexpr uint32_t released(uint32_t lost) {
    const uint32_t posts = lost & supports;
    uint32_t loose = 0;
    if (posts & (bit(FrontL)|bit(RearL))) loose |= bit(EndL);
    if (posts & (bit(FrontR)|bit(RearR))) loose |= bit(EndR)|bit(Map);
    if (posts & bit(RearL)) loose |= bit(PaneL)|bit(PaneC);
    if (posts & bit(RearR)) loose |= bit(PaneR)|bit(PaneC);
    if ((posts & (posts-1)) || (lost & bit(Roof)))
        loose |= supports|bit(Roof)|glazing|bit(Map);
    return loose & ~lost;
}
} // namespace vibe::stop_damage
