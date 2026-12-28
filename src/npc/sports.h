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
constexpr float loop=12.f, shot=1.5f, depth=12.25f;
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
constexpr float release=loop-1.07f;

// Which hand's side a stroke is played on (1 the right, -1 the left of the hitter) and what it is.
struct Strike { float hand; Shot kind; };
inline Strike strike(int style,int i) {
    using enum Shot;
    constexpr Strike baseline[]{{1,Topspin},{-1,Backhand},{-1,Slice},{1,Drive},{1,Drive},{1,Topspin},{-1,Backhand},{-1,Slice}};
    constexpr Strike service[]{{1,Serve},{1,Drive},{-1,Backhand},{-1,Slice},{1,Topspin},{-1,Backhand},{-1,Catch},{1,Wait}};
    constexpr Strike net[]{{1,Drive},{-1,Volley},{-1,Slice},{1,Volley},{1,Topspin},{1,Smash},{-1,Backhand},{-1,Volley},{1,Drive},{1,Volley}};
    const int n=count(style);
    i=(i%n+n)%n;
    return style==serve_court ? service[i] : style==net_court ? net[i] : baseline[i];
}
inline float side(float yaw) { return std::cos(yaw)>0.f?1.f:-1.f; }
constexpr float ready_depth(int style,float end) { return style==net_court && end<0 ? 5.35f : depth; }

// THE PLAYERS ARE CLIPS (assets/character/tennis_motion.qanim, tools/anim/kimodo_tennis.py): one 12 s loop per player,
// split step to split step. Where their feet carry them, where the strings meet the ball and where the server's free hand
// holds it is read from the cooked clips into this file, so that ball, body and network position cannot disagree.
#include "npc/tennis_paths.inl"

// The clip opens with the split step before the first stroke in it (the server's: when his opponent's last return leaves).
constexpr float clip_from(int style,float end) { return end<0 ? 0.f : style==serve_court ? 5.f*shot : -interval(style); }
inline float clip_time(int style,float t,float end) { return phase(t-clip_from(style,end)); }

// Where the strings meet the ball: X in court space, Z from the net.
inline glm::vec3 hit(int style,int i) {
    const int n=count(style);
    return kHit[style-court][(i%n+n)%n];
}
struct Stroke { Strike target; float dt; };
inline Stroke stroke(int style,float t,float end) {
    const float step=interval(style);
    int i=2*int(std::floor((t+(end>0?step:0.f))/(2.f*step)))+(end<0?1:0);
    return {strike(style,i),t-step*i};
}
// The stroke a player is busy with, the time from its contact (< 0: before), and the split steps it lies between. The catch
// belongs to the serve that follows, the receiver's wait to the backhand before it.
struct Phrase { Shot kind; float d,from,to; };
inline Phrase phrase(int style,float t,float end) {
    const auto s=stroke(style,t,end);
    const float step=interval(style);
    if (s.target.kind==Shot::Catch) return {Shot::Serve,s.dt-2.f*step,-3.f*step,step};
    if (s.target.kind==Shot::Serve) return {Shot::Serve,s.dt,-3.f*step,step};
    if (s.target.kind==Shot::Wait) return {Shot::Backhand,s.dt+2.f*step,-step,3.f*step};
    if (style==serve_court && end<0 && t>=4.f*step) return {s.target.kind,s.dt,-step,3.f*step};
    return {s.target.kind,s.dt,-step,step};
}
// Footwork and world movement must sample the same path, even when a shoe
// plants across the clock wrap. X is court X, Y is distance from the net.
inline glm::vec2 root(int style,float t,float end) {
    const auto& way=kWay[style-court][end<0];
    const float u=clip_time(style,t,end)/loop*kWayN;
    const int i=int(u)%kWayN, j=(i+1)%kWayN;
    const float f=u-std::floor(u);
    return {end*(way[i][0]+(way[j][0]-way[i][0])*f),ready_depth(style,end)-(way[i][1]+(way[j][1]-way[i][1])*f)};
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

// The last return goes into the server's free hand and stays there, on the hand's own way, until the toss leaves it.
inline glm::vec3 service_ball(float t) {
    constexpr float caught=6.f*shot;
    if (t<release) {
        const float u=(t-caught)/(release-caught)*(kHeldN-1);
        const int i=std::clamp(int(u),0,kHeldN-2);
        return glm::mix(kHeld[i],kHeld[i+1],u-i);
    }
    float u=t-release;
    auto p=glm::mix(kHeld[kHeldN-1],hit(serve_court,0),u/(loop-release));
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
