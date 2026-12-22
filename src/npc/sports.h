#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <glm/glm.hpp>

namespace vibe::npc::sports {
// Five bits on the wire. The idle action's otherwise unused time carries a
// 12-second loop at 20 Hz. Both players and the ball sample the same phase.
constexpr uint8_t angling=16, spinning=17;
constexpr bool fishing(int style) { return style==angling || style==spinning; }
constexpr uint8_t treadmill=22, curl=23, squat=24, court=25;
constexpr uint8_t resting=28, court_rest=29;
constexpr std::string_view stations[]{"treadmill","curl","squat","tennis1","tennis2","tennis3"};
inline uint8_t station(std::string_view name) {
    if (name=="float_fishing") return angling;
    if (name=="spinning") return spinning;
    for (int i=0;i<6;++i) if (name==stations[i]) return uint8_t(treadmill+i);
    return 0;
}
constexpr bool active(int style) { return fishing(style) || (style>=treadmill && style<court+3); }
constexpr bool tennis(int style) { return style>=court && style<court+3; }
constexpr bool court_kit(int style) { return tennis(style) || style==court_rest; }
constexpr bool in_kit(int style) { return (active(style) && !fishing(style)) || style==resting || style==court_rest; }
constexpr float loop=12.f, shot=1.5f, depth=12.25f, reach=.95f, forward=.43f;
// Keep the existing 240-tick record. Anglers follow distinct 36 and 30 s cycles.
constexpr float clock_rate(int style) {
    return style==angling ? loop/36.f : style==spinning ? loop/30.f : 1.f;
}
inline float phase(float t) { return t-loop*std::floor(t/loop); }
inline float blend(float a,float b,float u) {
    return phase(a+std::remainder(b-a,loop)*u);
}
inline float smooth(float u) { u=std::clamp(u,0.f,1.f); return u*u*(3.f-2.f*u); }
inline float time(int style,float t) { return phase(t+(style-court)*.79f); }

// The three courts share a network clock. The net drill fits five exchanges
// in the same time that the two baseline drills take for four.
enum class Shot { Drive, Topspin, Backhand, Slice, Volley, Smash, Serve, Catch, Wait };
constexpr bool overhead(Shot k) { return k==Shot::Serve || k==Shot::Smash; }
constexpr bool swings(Shot k) { return k!=Shot::Catch && k!=Shot::Wait; }
constexpr int serve_court=court+1, net_court=court+2;
constexpr int count(int style) { return style==net_court ? 10 : 8; }
constexpr float interval(int style) { return loop/count(style); }
constexpr float radius=.034f, gravity=9.81f;
constexpr float release=loop-.65f, service_x=1.04f;

// X is in court space. Advance measures how far the hitter steps in from
// their ready position. The far player in the volley drill guards the net.
struct Strike {
    float x,height,hand;
    Shot kind;
    float advance=0.f;
};
inline Strike strike(int style,int i) {
    using enum Shot;
    constexpr Strike baseline[]{
        {2.86f,.94f,1,Topspin}, {1.94f,1.08f,-1,Backhand}, {-2.30f,.80f,-1,Slice,.34f},
        {-2.95f,1.00f,1,Drive}, {1.27f,1.22f,1,Drive,.25f}, {-2.08f,.85f,1,Topspin},
        {-3.08f,1.03f,-1,Backhand}, {2.68f,.89f,-1,Slice,.20f}
    };
    constexpr Strike service[]{
        {service_x+.26f,2.26f,1,Serve}, {-2.03f,1.04f,1,Drive}, {-1.66f,1.06f,-1,Backhand},
        {2.30f,.83f,-1,Slice,.25f}, {1.83f,1.01f,1,Topspin}, {1.17f,1.12f,-1,Backhand},
        {service_x-.26f,1.04f,-1,Catch}, {0.f,1.f,1,Wait}
    };
    constexpr Strike net[]{
        {1.89f,.92f,1,Drive}, {1.58f,1.24f,-1,Volley,.62f}, {-1.82f,.86f,-1,Slice,.31f},
        {-1.78f,1.03f,1,Volley,.43f}, {2.65f,.91f,1,Topspin}, {-.58f,2.23f,1,Smash,-1.03f},
        {-2.10f,1.13f,-1,Backhand}, {1.87f,1.11f,-1,Volley,.48f},
        {1.39f,1.06f,1,Drive}, {-1.27f,1.36f,1,Volley,.73f}
    };
    const int n=count(style);
    i=(i%n+n)%n;
    return style==serve_court ? service[i] : style==net_court ? net[i] : baseline[i];
}
inline float side(float yaw) { return std::cos(yaw)>0.f?1.f:-1.f; }
inline float ready_depth(int style,float end) { return style==net_court && end<0 ? 5.35f : depth; }
inline float offset(Strike s) {
    if (s.kind==Shot::Wait) return 0.f;
    if (overhead(s.kind) || s.kind==Shot::Catch) return .26f*s.hand;
    if (s.kind==Shot::Volley) return .81f*s.hand;
    return s.hand*reach;
}
inline float out_front(Shot k) {
    if (overhead(k)) return .29f;
    if (k==Shot::Volley) return .55f;
    return forward;
}
inline glm::vec3 hit(int style,int i) {
    const auto s=strike(style,i);
    const float end=(i&1)?-1.f:1.f;
    return {s.x,s.height,end*(ready_depth(style,end)-s.advance-out_front(s.kind))};
}
struct Stroke { Strike target; float dt; };
inline Stroke stroke(int style,float t,float end) {
    const float step=interval(style);
    int i=2*int(std::floor((t+(end>0?step:0.f))/(2.f*step)))+(end<0?1:0);
    return {strike(style,i),t-step*i};
}
// Footwork and world movement must sample the same path, even when a shoe
// plants across the clock wrap. X is court X, Y is distance from the net.
inline glm::vec2 root(int style,float t,float end) {
    auto [s,d]=stroke(style,t,end);
    float u=d/interval(style);
    float w=u<0 ? smooth((u+.95f)/.81f) : 1.f-smooth((u-.16f)/.79f);
    if ((s.kind==Shot::Serve && d<0) || (s.kind==Shot::Catch && d>0)) w=1;
    return {(s.x-end*offset(s))*w,ready_depth(style,end)-s.advance*w};
}
inline glm::vec3 position(glm::vec3 anchor,float yaw,int style,float clock) {
    if (tennis(style)) {
        const float end=side(yaw);
        auto p=root(style,time(style,clock),end);
        anchor.x+=p.x;
        anchor.z+=end*(p.y-depth);
    }
    return anchor;
}

// The last return goes into the server's free hand. The held ball dips
// before release, then follows a ballistic toss to the overhead contact.
inline glm::vec3 service_ball(float t) {
    const glm::vec3 set(service_x-.12f,.93f,depth-.34f);
    const glm::vec3 lift(service_x-.18f,.80f,depth-.43f);
    const glm::vec3 launch(service_x-.09f,1.42f,depth-.47f);
    if (t<release) {
        auto p=glm::mix(hit(serve_court,6),set,smooth((t-6.f*shot)/.54f));
        p=glm::mix(p,lift,smooth((t-10.54f)/.55f));
        float u=std::clamp((t-(release-.26f))/.26f,0.f,1.f);
        return glm::mix(p,launch,u*u);
    }
    float u=t-release;
    auto p=glm::mix(launch,hit(serve_court,0),u/(loop-release));
    p.y+=.5f*gravity*u*(loop-t);
    return p;
}

// A volley or smash intercepts the unbroken flight. For a ground stroke,
// join two parabolas at the bounce and lose horizontal speed on the court.
inline bool bounced(int style,int i) {
    if (style==serve_court && i>=6) return false;
    return style!=net_court || (i&1);
}
inline float bounce_time(int style,int i) {
    if (style==serve_court && i==0) return .96f;
    return (style==net_court?.87f:1.10f)+.018f*float((i%3)-1);
}
inline glm::vec3 ball(int style,float t) {
    t=phase(t);
    if (style==serve_court && t>=6.f*shot) return service_ball(t);
    const float step=interval(style);
    const int i=std::min(count(style)-1,int(t/step));
    const auto a=hit(style,i), b=hit(style,i+1);
    float x=t-i*step;
    if (!bounced(style,i)) {
        auto p=glm::mix(a,b,x/step);
        p.y+=.5f*gravity*x*(step-x);
        return p;
    }
    const float tb=bounce_time(style,i);
    const float drag=style==net_court?.72f:.80f;
    glm::vec3 p=glm::mix(a,b,(std::min(x,tb)+drag*std::max(0.f,x-tb))/(tb+drag*(step-tb)));
    float span=x<tb?tb:step-tb;
    float u=x<tb?tb-x:x-tb;
    float height=x<tb?a.y:b.y;
    p.y=radius+(height-radius)*u/span+.5f*gravity*u*(span-u);
    return p;
}
} // namespace vibe::npc::sports
