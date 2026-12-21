#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <glm/glm.hpp>

namespace vibe::npc::sports {
// Five bits on the wire. The idle action's otherwise unused time carries a
// 12-second loop at 20 Hz. Both players and the ball sample the same phase.
constexpr uint8_t treadmill=22, curl=23, squat=24, court=25;
constexpr uint8_t resting=28, court_rest=29;
constexpr std::string_view stations[]{"treadmill","curl","squat","tennis1","tennis2","tennis3"};
inline uint8_t station(std::string_view name) {
    for (int i=0;i<6;++i) if (name==stations[i]) return uint8_t(treadmill+i);
    return 0;
}
constexpr bool active(int style) { return style>=treadmill && style<court+3; }
constexpr bool tennis(int style) { return style>=court && style<court+3; }
constexpr bool court_kit(int style) { return tennis(style) || style==court_rest; }
constexpr bool in_kit(int style) { return active(style) || style==resting || style==court_rest; }
constexpr float loop=12.f, shot=1.5f, depth=12.25f, reach=.95f, forward=.43f;
inline float phase(float t) { return t-loop*std::floor(t/loop); }
inline float blend(float a,float b,float u) {
    return phase(a+std::remainder(b-a,loop)*u);
}
inline float smooth(float u) { u=std::clamp(u,0.f,1.f); return u*u*(3.f-2.f*u); }
inline float time(int style,float t) { return phase(t+(style-court)*.79f); }

// Each entry is a strike in court space. Positive side stands at the south
// baseline, looking north. The second player turns through half a circle.
struct Strike { float x, height, hand; };
inline Strike strike(int style,int i) {
    constexpr Strike shots[8]{
        {2.86f,.94f,1}, {1.94f,1.08f,-1}, {-2.30f,.88f,-1}, {-2.95f,1.00f,1},
        {1.27f,1.14f,1}, {-2.08f,.93f,1}, {-3.08f,1.03f,-1}, {2.68f,.89f,-1}
    };
    Strike s=shots[(i+2*(style-court))&7];
    if (style==court+1) { s.x*=-.88f; s.hand=-s.hand; }
    if (style==court+2) s.x*=.82f;
    return s;
}
inline float side(float yaw) { return std::cos(yaw)>0.f?1.f:-1.f; }
inline glm::vec3 hit(int style,int i) {
    auto s=strike(style,i);
    return {s.x,s.height,(i&1?-1.f:1.f)*(depth-forward)};
}
struct Stroke { Strike target; float dt; };
inline Stroke stroke(int style,float t,float end) {
    int i=2*int(std::floor((t+(end>0?shot:0.f))/(2.f*shot)))+(end<0?1:0);
    return {strike(style,i),t-shot*i};
}
// Recover toward the middle after the follow-through, split step on the
// opponent's hit, then plant before our own impact.
inline float lateral(int style,float t,float end) {
    const auto s=stroke(style,t,end);
    float w=s.dt<0 ? smooth((s.dt+1.40f)/1.20f) : 1.f-smooth((s.dt-.23f)/1.17f);
    return (s.target.x-end*s.target.hand*reach)*w;
}
inline glm::vec3 position(glm::vec3 anchor,float yaw,int style,float clock) {
    if (tennis(style)) anchor.x+=lateral(style,time(style,clock),side(yaw));
    return anchor;
}

// One continuous parabolic arc per side of the bounce. Pick the post-bounce
// velocities from the next contact, losing horizontal speed at the surface.
constexpr float radius=.034f, gravity=9.81f;
inline float bounce_time(int style,int i) {
    return (style==court+2?1.06f:1.10f)+.018f*float((i%3)-1);
}
inline glm::vec3 ball(int style,float t) {
    t=phase(t);
    const int i=int(t/shot);
    const auto a=hit(style,i), b=hit(style,i+1);
    float x=t-i*shot, tb=bounce_time(style,i);
    const float drag=style==court+2?.70f:.80f;
    glm::vec3 p=glm::mix(a,b,(std::min(x,tb)+drag*std::max(0.f,x-tb))/(tb+drag*(shot-tb)));
    float span=x<tb?tb:shot-tb;
    float u=x<tb?tb-x:x-tb;
    float height=x<tb?a.y:b.y;
    p.y=radius+(height-radius)*u/span+.5f*gravity*u*(span-u);
    return p;
}
} // namespace vibe::npc::sports
