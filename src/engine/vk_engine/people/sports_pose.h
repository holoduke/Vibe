#pragma once
#include "npc/sports.h"
#include "npc/fishing.h"
#include "npc/football.h"
#include "anim/skeleton_def.h"
#include <glm/gtc/quaternion.hpp>
#include <span>

namespace vibe::sports_pose {
namespace sp=npc::sports;
using glm::vec3;
using glm::mat3;
using glm::mat4;
using anim::Role;
constexpr float tau=6.283185307f;
inline mat3 rotation(float angle,vec3 axis) { return glm::mat3_cast(glm::angleAxis(angle,axis)); }
inline mat3 turn(float x,float y,float z) {
    return rotation(z,{0,0,1})*rotation(y,{0,1,0})*rotation(x,{1,0,0});
}
inline vec3 unit(vec3 v,vec3 fallback) {
    const float d=glm::dot(v,v);
    return d>.000001f?v/std::sqrt(d):fallback;
}
// Y runs along the handle. Z is the string bed's normal.
inline mat3 frame(vec3 y,vec3 z) {
    y=unit(y,{0,1,0});
    vec3 x=unit(glm::cross(y,z),{1,0,0});
    return mat3(x,y,glm::cross(x,y));
}
inline mat4 placed(mat3 r,vec3 p) { mat4 m(r); m[3]=glm::vec4(p,1); return m; }
inline float pulse(float t,float start,float peak,float end) {
    return sp::smooth((t-start)/(peak-start))*sp::smooth((end-t)/(end-peak));
}

struct Foot { float x=0, z=0, lift=0, pitch=0, yaw=0; };
struct Motion {
    vec3 pelvis{}, spine{}, gaze{};
    Foot foot[2]{};
    vec3 grip[2]{}, elbow[2]{};
    float curl[2]{.38f,.38f};
    mat3 racket{1};
    float join=0;
    float running=0,arm_phase=0;
};
struct Gear {
    int style=0;
    mat4 hand[2]{mat4(1),mat4(1)};
    vec3 ball{};
    float fishing_time=0;
};
constexpr float sweet=.485f;

inline vec3 reel_knob(float t) {
    auto ramp=[t](float a,float b){return sp::smooth((t-a)/(b-a));};
    float spool=ramp(12.8f,15.9f)*3.f+ramp(19.2f,22.58f)*3.f+ramp(22.58f,26.38f)*6.f;
    float angle=tau*spool;
    return {-.161f,-.04f+.064f*std::cos(angle),-.103f+.064f*std::sin(angle)};
}

// The rod rotates around the right palm. The left palm follows the
// handle of the reel, releasing it to guide the line during the cast.
inline Motion fishing_motion(int style,float t) {
    auto ramp=[t](float a,float b){return sp::smooth((t-a)/(b-a));};
    const bool spin=style==sp::spinning;
    const float breath=std::sin(t*tau/5.f);
    float check=pulse(t,.05f,.83f,2.1f);
    float draw=pulse(t,1.9f,3.28f,3.80f);
    float cast=pulse(t,3.28f,3.86f,5.55f);
    float twitch=pulse(t,9.7f,9.98f,10.48f)+pulse(t,10.66f,10.9f,11.44f)+pulse(t,12.12f,12.33f,12.76f);
    float bite=pulse(t,15.9f,18.16f,18.6f);
    float strike=pulse(t,18.2f,18.59f,19.74f);
    float fight=ramp(18.47f,19.74f)*(1-ramp(24.8f,26.8f));
    float pull=fight*(.5f+.5f*std::cos(t*4.25f));
    float lift=pulse(t,25.9f,27.56f,29.89f);
    float release=pulse(t,27.51f,28.28f,29.6f);
    float scan=pulse(t,6.1f,7.44f,9.52f)*(spin?-1.f:1.f);

    float pitch=.32f+.034f*breath+.20f*check+(spin?1.33f:1.75f)*draw-.32f*cast+
                .245f*twitch-.185f*bite+.90f*strike+.22f*fight+.39f*pull+.68f*lift;
    float yaw=.05f+(spin?.67f:.16f)*draw-.16f*check+.23f*std::sin(t*1.98f)*fight-.18f*lift;
    Motion m;
    m.pelvis={.043f*(draw-cast+pull),-.037f-.068f*bite-.082f*fight-.047f*release,
              .07f*draw-.074f*cast+.065f*pull};
    m.spine={-.095f+.15f*draw-.22f*cast-.21f*bite+.17f*strike+.151f*pull-.25f*release+.018f*breath,
             -.53f*draw+.30f*cast-.135f*pull+.076f*twitch,.053f*draw-.08f*lift};
    m.gaze={-.145f-.48f*check-.08f*bite-.32f*release+.10f*strike+.024f*breath,
            .40f*scan-.21f*draw-.17f*fight*std::sin(t*1.98f),-.08f*check};
    m.foot[0]={-.169f,-.132f,0,0,.15f};
    m.foot[1]={.185f,.115f,0,0,-.34f};
    m.grip[1]={.125f+.16f*draw-.07f*cast+.064f*std::sin(t*1.98f)*fight,
               1.145f+.015f*breath+.43f*draw+.17f*strike+.09f*twitch-.15f*bite-.072f*fight+.15f*pull+.27f*lift,
               -.411f+.31f*draw-.148f*cast+.124f*check+.094f*pull-.092f*release};
    m.racket=turn(pitch-1.57079633f,-yaw,0);
    vec3 reel=reel_knob(t);
    m.grip[0]=glm::mix(m.grip[1]+m.racket*reel,vec3(-.21f,1.17f,-.36f),draw);
    m.grip[0]+=vec3(-.115f,.112f,-.09f)*check+vec3(-.128f,.152f,-.21f)*release;
    m.curl[0]=.80f-.54f*std::max({draw,check,release});
    m.curl[1]=.96f;
    return m;
}

// Heel strike, support moving with the belt, toe-off, fold underneath,
// then lead with the knee. The shoe travels backwards at contact.
inline Foot run_step(float cycle,float stride,float side) {
    const float t=glm::fract(cycle);
    const float swing=std::max(0.f,(t-.36f)/.64f);
    const float fold=pulse(t,.32f,.58f,.91f);
    const float toe=pulse(t,.29f,.49f,.85f);
    float z=(t/.36f-.5f)*stride;
    if (t>.36f) z=stride*(.5f-sp::smooth(swing)+.19f*std::sin(tau*swing));
    return {.095f*side,z,.215f*fold+.041f*pulse(t,.62f,.81f,1.f),
            .16f*std::cos(tau*t)-.94f*toe,-side*.065f};
}
inline Motion gym(int style,float clock,unsigned id) {
    Motion m;
    const float part=glm::fract(id*.618034f);
    const float time=clock/12.f;
    float breath=std::sin(tau*(3.f*time+part));
    m.spine.x=-.035f+.012f*breath;
    m.gaze.x=-.09f+.04f*breath;
    if (style==sp::treadmill) {
        float cycle=time*(16+id%4)+part;
        float swing=std::sin(tau*(cycle+.075f));
        m.pelvis={-.024f*std::sin(tau*cycle),-.069f+.033f*std::cos(2*tau*(cycle-.40f)),0.f};
        m.spine={-.16f,.21f*swing,.044f*std::cos(tau*cycle)};
        m.gaze.x=-.11f-.14f*pulse(glm::fract(time+part),.13f,.19f,.32f);
        for (int j=0;j<2;++j) {
            float s=j?1.f:-1.f;
            m.foot[j]=run_step(cycle+.5f*j,.60f+.085f*part,s);
            float drive=s*std::cos(tau*(cycle-.04f));
            m.elbow[j]={s*.035f,-.265f,-.155f*drive+.055f};
            m.grip[j]={-.16f*s,.38f+.61f*drive,-1.f};
            m.curl[j]=.69f;
        }
    } else if (style==sp::curl) {
        m.spine.y=.038f*breath;
        m.pelvis.y=-.022f;
        for (int j=0;j<2;++j) {
            float s=j?1.f:-1.f;
            float u=glm::fract(time*(3+id%2)+part+.50f*j);
            float lift=sp::smooth(u/.34f)*sp::smooth((.92f-u)/.48f);
            float bend=.22f+2.18f*lift;
            m.foot[j]={s*.20f,s*.05f,0,0,-s*.13f};
            m.elbow[j]={s*.049f,-.28f,-.025f-.053f*lift};
            // Measured from the elbow along the forearm.
            m.grip[j]={.04f*s,-std::cos(bend),-std::sin(bend)};
            m.curl[j]=.98f;
            m.gaze.y-=s*.15f*lift;
        }
    } else {
        const float u=glm::fract(time*(3+id%2)+part);
        float down=sp::smooth(u/.4f)*sp::smooth((.83f-u)/.33f);
        m.pelvis={0,-.024f-.37f*down,.23f*down};
        m.spine.x-=.57f*down;
        for (int j=0;j<2;++j) {
            float s=j?1.f:-1.f;
            m.foot[j]={s*.264f,0,0,0,-s*.24f};
            m.grip[j]={s*(.28f-.17f*down),.86f+.12f*down,-.14f-.50f*down};
        }
    }
    return m;
}

// Sample the court path at consecutive foot plants. A shoe stays fixed in
// world space between steps, including when moving forward to the net.
inline Foot shuffle(int style,float t,float end,int j,glm::vec2 root) {
    const float s=j?1.f:-1.f;
    float period=sp::interval(style)/(style==sp::court?5.f:4.f);
    float u=glm::fract(t/period+j*.5f);
    float start=t-u*period;
    auto a=sp::root(style,start,end),b=sp::root(style,start+period,end);
    auto delta=glm::mix(a,b,sp::smooth((u-.24f)/.52f))-root;
    float h=pulse(u,.24f,.5f,.76f)*std::min(.095f,.15f*glm::distance(a,b));
    return {s*.27f+end*delta.x,s*.09f+delta.y,h,0,-s*.21f};
}

// A racket key gives the palm, direction along the handle and string normal.
// The grip travels through impact with a common tangent on both sides.
struct SwingKey { vec3 grip,axis,face; };
inline SwingKey between(SwingKey a,SwingKey b,float t) {
    return {glm::mix(a.grip,b.grip,t),glm::mix(a.axis,b.axis,t),glm::mix(a.face,b.face,t)};
}
constexpr SwingKey ready{{.12f,1.03f,-.48f},{-.2f,.86f,-.6f},{0,0,1}};
inline SwingKey swing(sp::Strike hit,float d) {
    using enum sp::Shot;
    const float s=hit.hand;
    const auto kind=hit.kind;
    const bool high=sp::overhead(kind);
    vec3 reach{sp::offset(hit),hit.height,-sp::out_front(kind)+sp::radius};
    vec3 axis=high ? vec3(.19f,.97f,-.14f)
              : kind==Volley ? vec3(.83f*s,.40f,-.18f)
              : vec3(.98f*s,(hit.height-1.10f)*1.24f,-.16f);
    SwingKey centre{reach-unit(axis,{0,1,0})*sweet,axis,{0,kind==Slice?-.27f:high?.21f:0.f,1.f}};
    SwingKey wind{{s*.54f,1.16f,-.03f},{s*.63f,.73f,.38f},{s*.55f,0,1}};
    SwingKey drop{{s*.59f,1.0f,.02f},{s*.82f,-.10f,.63f},{-s*.52f,0,1}};
    SwingKey finish{{-s*.19f,1.42f,-.43f},{-s*.74f,.60f,-.31f},{-s*.36f,-.30f,1}};
    vec3 speed(-s*.48f,.54f,-3.45f);
    float take=.95f,accel=.21f,follow=.32f,recover=1.04f;
    if (kind==Topspin) {
        drop.grip.y=.82f;
        drop.axis={s*.69f,-.56f,.54f};
        speed.y=1.67f;
        finish={{-.17f,1.53f,-.35f},{-.83f,.43f,-.09f},{.16f,-.61f,1}};
    } else if (kind==Backhand) {
        wind.grip={-.38f,1.17f,-.27f};
        drop.grip={-.46f,.92f,-.16f};
        finish.grip={.27f,1.43f,-.41f};
        speed.y=1.08f;
    } else if (kind==Slice) {
        wind={{-.32f,1.32f,-.29f},{-.49f,.85f,.18f},{.56f,-.17f,1}};
        drop={{-.45f,1.27f,-.34f},{-.89f,.42f,.42f},{.46f,-.15f,1}};
        speed={.95f,-1.34f,-1.96f};
        finish={{.32f,.92f,-.58f},{.78f,.24f,-.52f},{.26f,-.64f,1}};
    } else if (kind==Volley) {
        // A brief shoulder turn and punch. Keep the racket above the wrist.
        take=.58f; accel=.14f; follow=.18f; recover=.70f;
        wind={{s*.30f,1.18f,-.45f},{s*.56f,.78f,-.1f},{s*.28f,0,1}};
        drop={centre.grip+vec3(s*.024f,.11f,.16f),{s*.75f,.63f,.04f},{s*.23f,0,1}};
        finish={centre.grip+vec3(-s*.15f,-.04f,-.16f),{s*.69f,.48f,-.54f},{-s*.12f,-.18f,1}};
        speed={-s*.56f,-.53f,-1.54f};
    } else if (high) {
        // Trophy pose, elbow leads as the tip drops behind the shoulder,
        // full extension over the head and a wrap across the opposite hip.
        take=kind==Serve?1.12f:.91f; accel=.19f; follow=.36f;
        wind={{.43f,1.51f,.11f},{.20f,.93f,.27f},{-.46f,0,1}};
        drop={{.39f,1.51f,.23f},{.52f,-.28f,.83f},{-.76f,.06f,.64f}};
        finish={{-.12f,.93f,-.48f},{-.76f,-.54f,-.42f},{-.48f,-.16f,1}};
        speed={-.89f,1.62f,-4.22f};
    }
    const float u=d<0 ? 1.f+d/accel : d/follow;
    if (d < -accel) {
        float mid=.5f*(take+accel);
        auto key=between(ready,wind,sp::smooth((d+take)/(take-mid)));
        return between(key,drop,sp::smooth((d+mid)/(mid-accel)));
    }
    if (d>follow) return between(finish,ready,sp::smooth((d-follow)/(recover-follow)));
    auto key=d<0 ? between(drop,centre,sp::smooth(u)) : between(centre,finish,sp::smooth(u));
    float tangent=d<0 ? u*u : (1.f-u)*(1.f-u);
    key.grip+=speed*(d*tangent);
    key.axis+=vec3(0,high?0.f:kind==Slice?-2.8f:1.55f,-4.f)*(d*tangent);
    // Keep the tip outside the wrist as it sweeps across the chest.
    if (kind==Topspin || kind==Drive || kind==Backhand)
        key.axis.y+=.46f*pulse(d,0.f,.17f,follow);
    return key;
}

inline Motion rally(int style,float clock,float end) {
    using enum sp::Shot;
    Motion m;
    const float t=sp::time(style,clock);
    const auto [hit,d]=sp::stroke(style,t,end);
    const auto kind=hit.kind;
    const bool high=sp::overhead(kind), volley=kind==Volley, playing=sp::swings(kind);
    const float s=hit.hand;
    const auto root=sp::root(style,t,end);
    const auto ball=sp::ball(style,t);
    vec3 local{end*(ball.x-root.x),ball.y,end*ball.z-root.y};
    float load=playing?pulse(d,volley?-.66f:-1.08f,-.34f,.13f):0.f;
    float follow=playing?pulse(d,-.07f,.27f,volley?.71f:1.03f):0.f;
    float plant=playing?pulse(d,-.72f,-.08f,.53f):0.f;
    float split=pulse(std::abs(d)/sp::interval(style),.87f,1.f,1.13f);
    if (style==sp::serve_court && t>8.f && t<11.5f) split=0;
    float leap=high?pulse(d,-.15f,.015f,.22f):0.f;
    float lift=.038f*split+.086f*leap;
    float coil=volley?.44f:.92f, unwind=volley?.42f:.81f;
    m.pelvis={s*(.14f*plant+.018f*load),-.112f-.08f*load+lift,.077f*load-.068f*follow};
    m.spine={-.27f-.18f*load,-s*coil*load+s*unwind*follow,-s*(.14f*plant+.11f*load)};
    // Keep the head on the ball through the toss and over the shoulder turn.
    m.gaze={std::clamp(std::atan2(local.y-1.47f,.48f-local.z),-.56f,.98f),
            -std::clamp(std::atan2(local.x,.37f-local.z),-.83f,.83f),-.06f*s*plant};
    m.join=kind==Backhand ? sp::smooth((d+1.05f)/.52f)*sp::smooth((.68f-d)/.45f) : 0.f;
    if (s<0 && playing) {
        m.spine.y+=(volley?.48f:.61f)*plant;
        m.pelvis.y-=(kind==Slice?.096f:.042f)*plant;
    }
    if (high) {
        float extend=pulse(d,-.36f,-.035f,.25f);
        m.spine.x+=.51f*load+.22f*extend-.24f*follow;
        m.spine.z+=.40f*extend;
        m.pelvis.y+=.12f*extend;
        m.pelvis.z-=.067f*extend;
    }
    for (int j=0;j<2;++j) {
        auto& f=m.foot[j];
        f=shuffle(style,t,end,j,root);
        f.lift+=lift;
        f.pitch-=.15f*split;
        if (high) {
            float kick=pulse(d,-.13f,.19f,.56f);
            f.z+=j?.27f*kick:-.18f*kick;
            f.lift+=j?.19f*kick:0.f;
            f.pitch-=j?.66f*kick:.13f*leap;
        }
    }

    auto key=playing ? swing(hit,d) : ready;
    vec3 off(-.29f-.27f*load,1.13f+.21f*load,-.48f+.19f*follow);
    if (kind==Slice) off=glm::mix(off,vec3(-.70f,.97f,.11f),pulse(d,-.72f,-.035f,.63f));
    if (high) {
        float point=pulse(d,-.88f,-.46f,-.06f);
        off=glm::mix(off,vec3(-.12f,1.89f,-.34f),point);
        off=glm::mix(off,vec3(-.22f,1.03f,-.20f),follow);
    }
    if (style==sp::serve_court && end>0 && t>=8.33f) {
        // Cushion the return with the free hand. The palm follows the held
        // ball exactly until release, then stays up to sight the toss.
        float catch_ball=sp::smooth((t-8.33f)/.61f);
        float hold=catch_ball*sp::smooth((sp::release+.15f-t)/.15f);
        vec3 held=t<9.f ? vec3(-.26f,1.04f,-sp::forward) : local;
        off=glm::mix(off,held-vec3(0,sp::radius,0),hold);
        key=between(key,{{.39f,1.04f,-.30f},{.55f,.39f,-.68f},{0,0,1}},
                    catch_ball*sp::smooth((11.12f-t)/.56f));
    }
    m.racket=frame(key.axis,key.face);
    m.grip[1]=key.grip;
    m.grip[0]=off;
    m.curl[1]=.96f;
    m.curl[0]=.23f+.71f*m.join;
    return m;
}

// The match advances the stride by the ground distance covered. The same
// contact point is used for a short inside-foot pass and a full instep drive.
inline Motion football_motion(float cue,float speed,bool keeper,vec3 ball) {
    using enum npc::football::Move;
    auto move=npc::football::action(cue);
    float t=glm::fract(cue);
    float gait=sp::smooth(speed/2.5f);
    float sprint=sp::smooth((speed-2.f)/4.f);
    float pump=std::sin(tau*(t+.09f));
    bool kick=move==Pass || move==Shoot;
    bool dive=move==DiveLeft || move==DiveRight;
    bool run=move==Run || move==Dribble || move==Guard;
    Motion m;
    float low=keeper?.12f:.038f;
    m.pelvis={0,-low,0};
    m.spine.x=keeper?-.31f:-.11f;
    m.gaze={std::clamp(std::atan2(ball.y-1.48f,2.f+std::abs(ball.z)),-.49f,.31f),
            std::clamp(-std::atan2(ball.x,.7f-ball.z),-.94f,.94f),0};
    if (run) {
        m.running=gait;
        m.arm_phase=std::cos(tau*(t-.04f));
        m.pelvis.x=.03f*gait*std::sin(tau*t);
        m.pelvis.y+=gait*(.036f*std::cos(2*tau*(t-.40f))-.035f);
        m.spine+=vec3(-.14f*sprint,.22f*pump*gait,.045f*std::cos(tau*t)*gait);
    }
    for (int j=0;j<2;++j) {
        float s=j?1.f:-1.f;
        auto& f=m.foot[j];
        f={s*(keeper?.32f:.17f),s*.035f,0,0,-s*.13f};
        m.grip[j]={s*(keeper?.51f:.33f),keeper?.86f:.77f,-.21f};
        if (run) {
            Foot step=run_step(t+.5f*j,.53f+.39f*sprint,s);
            f.x=glm::mix(f.x,step.x,gait);
            f.z=glm::mix(f.z,step.z,gait);
            f.lift=step.lift*gait*(.63f+.37f*sprint);
            f.pitch=step.pitch*gait;
            m.curl[j]=.38f+.25f*gait;
            if (move==Dribble && j) {
                float tap=pulse(t,.23f,.47f,.66f);
                f.z-=.12f*tap; f.pitch-=.16f*tap;
            }
        }
        if (move==Cheer) {
            float up=pulse(t,0,.24f,1.f);
            m.grip[j]=glm::mix(m.grip[j],vec3(.46f*s,1.91f+.08f*std::sin(3*tau*t),-.21f),up);
            float hop=pulse(t,.25f,.40f,.54f)+pulse(t,.58f,.72f,.88f);
            f.lift=.12f*hop; m.pelvis.y=-low+f.lift;
            m.gaze.x=.21f*up;
        }
    }
    if (kick) {
        float back=pulse(t,0,.22f,.43f);
        float strike=pulse(t,.22f,.46f,.77f);
        float follow=pulse(t,.43f,.64f,1.f);
        float plant=pulse(t,0,.42f,1.f);
        float power=move==Shoot?1.f:.58f;
        m.pelvis+=vec3(-.115f*plant,-.055f*plant,-.06f*strike);
        m.spine={-.12f-.22f*strike,-.51f*back+.48f*follow,.19f*plant};
        m.foot[0].z=-.14f*plant;
        m.foot[1]={.15f-.23f*follow,.035f+power*.51f*back-.46f*strike-.47f*power*follow,
                   power*.33f*back+.048f*strike+.36f*power*follow,
                   -.88f*back-.26f*strike+.25f*follow,(move==Pass?-.68f:-.12f)*strike};
        m.grip[0]+=vec3(-.34f,.52f,-.13f)*plant;
        m.grip[1]+=vec3(.22f,.31f,.45f)*plant;
    } else if (move==Trap) {
        float cushion=pulse(t,0,.36f,1.f);
        m.pelvis.x-=.09f*cushion;
        m.foot[1].lift=.14f*cushion;
        m.foot[1].z-=.34f*cushion;
        m.foot[1].yaw-=.78f*cushion;
        m.spine.x-=.22f*cushion;
    } else if (dive) {
        float s=move==DiveLeft?-1.f:1.f;
        float push=pulse(t,0,.28f,.95f);
        float land=pulse(t,.19f,.53f,1.f);
        m.pelvis+=vec3(.28f*s*push,-.39f*land,.06f*land);
        m.spine.z=-s*1.14f*push;
        int side=move==DiveRight?1:0;
        m.foot[side].x+=s*.26f*push;
        m.foot[1-side].lift=.22f*push;
        for (auto& hand:m.grip)
            hand=glm::mix(hand,vec3(s*1.23f,std::clamp(ball.y,.29f,1.65f),-.38f),push);
    }
    return m;
}


// Ease from the previous stance into each new action before solving the
// limbs. The planted foot stays on the grass and the kick still hits on time.
struct FootballBlend {
    Motion previous;
    npc::football::Move move=npc::football::Move::Rest;
    float remaining=0;
    void apply(Motion& m,float cue,float dt) {
        const auto next=npc::football::action(cue);
        if (next!=move) {
            remaining=move==npc::football::Move::Rest?0.f:.105f;
            move=next;
        }
        float w=remaining>0?std::min(1.f,dt/remaining):1.f;
        remaining=std::max(0.f,remaining-dt);
        auto mix=[&](auto& a,auto b) { a=glm::mix(b,a,w); };
        mix(m.pelvis,previous.pelvis);
        mix(m.spine,previous.spine);
        mix(m.running,previous.running);
        mix(m.arm_phase,previous.arm_phase);
        for (int j=0;j<2;++j) {
            mix(m.grip[j],previous.grip[j]);
            auto& f=m.foot[j];
            const auto& old=previous.foot[j];
            mix(f.x,old.x); mix(f.z,old.z); mix(f.lift,old.lift);
            mix(f.pitch,old.pitch); mix(f.yaw,old.yaw);
        }
        previous=m;
    }
};

inline mat3 align_bone(vec3 from,vec3 to) {
    vec3 a=unit(from,{0,1,0}),b=unit(to,a),axis=glm::cross(a,b);
    float d=glm::dot(a,b);
    if (d<-.9999f) return rotation(.5f*tau,unit(glm::cross(a,vec3(0,0,1)),{1,0,0}));
    return glm::mat3_cast(glm::normalize(glm::quat(1.f+d,axis.x,axis.y,axis.z)));
}

// Absolute joint rotations on the wearer's own rest skeleton. Each hinge
// uses the two actual bone lengths, so a change of build cannot stretch it.
struct Body {
    const anim::SkeletonDef& sk;
    const anim::Rig& rig;
    std::span<const vec3> rest;
    std::span<vec3> p;
    std::span<mat3> r;
    void inherit(int i) {
        int parent=sk.parents[i];
        if (parent<0) { p[i]=rest[i]; r[i]=mat3(1); return; }
        p[i]=p[parent]+r[parent]*(rest[i]-rest[parent]);
        r[i]=r[parent];
    }
    void limb(int a,int b,int c,vec3 target,vec3 pole) {
        float l=glm::distance(rest[a],rest[b]),h=glm::distance(rest[b],rest[c]);
        vec3 axis=unit(target-p[a],{0,-1,0});
        float d=std::clamp(glm::distance(target,p[a]),std::abs(l-h)+.001f,l+h-.001f);
        vec3 bend=unit(pole-axis*glm::dot(axis,pole),unit(glm::cross(axis,vec3(1,0,0)),{0,0,1}));
        float mid=(l*l+d*d-h*h)/(2.f*d);
        p[b]=p[a]+axis*mid+bend*std::sqrt(std::max(0.f,l*l-mid*mid));
        p[c]=p[a]+axis*d;
        r[a]=align_bone(rest[b]-rest[a],p[b]-p[a]);
        r[b]=align_bone(r[a]*(rest[c]-rest[b]),p[c]-p[b])*r[a];
    }
    void fingers(int wrist,bool right,vec3 axis,vec3 knuckles,float curl) {
        // Canonical hand chains have three phalanges each. Use the actual
        // spread of the index and little fingers to fit the handle across the palm.
        int index=wrist+1, middle=wrist+4, little=wrist+7;
        if (wrist+15>=sk.size() || sk.parents[index]!=wrist || sk.parents[little]!=wrist) return;
        mat3 basis=frame(rest[index]-rest[little],rest[middle]-rest[wrist]);
        r[wrist]=frame(axis,knuckles)*glm::transpose(basis);
        for (int i=1;i<=15;++i) {
            int k=wrist+i;
            inherit(k);
            int segment=(i-1)%3;
            float bend=i>12 ? -.27f : segment==0?1.02f:segment==1?1.26f:.87f;
            r[k]=rotation((right?1.f:-1.f)*curl*bend,axis)*r[k];
        }
    }
};

inline bool solve(Body b,vec3 scale,int style,float clock,float end,unsigned id,Gear& out,
                  float speed=0,bool keeper=false,vec3 ball={},FootballBlend* blend=nullptr,float dt=0) {
    const auto& rig=b.rig;
    const bool football=npc::football::playing(style);
    if ((!sp::active(style) && !football) || !rig.complete() || b.rest.size()<size_t(b.sk.size()) ||
        b.p.size()<size_t(b.sk.size()) || b.r.size()<size_t(b.sk.size())) return false;
    bool court=sp::tennis(style);
    const bool fishing=sp::fishing(style);
    const float t=fishing ? npc::fishing::time(style,clock) : 0.f;
    Motion m=fishing?fishing_motion(style,t):football?football_motion(clock,speed,keeper,ball):
             court?rally(style,clock,end):gym(style,clock,id);
    if (football && blend) blend->apply(m,clock,dt);
    out={}; out.style=style; out.fishing_time=t;
    const int hips=rig[Role::Hips];
    const int leg[]{rig[Role::LeftUpLeg],rig[Role::RightUpLeg]};
    const int knee[]{rig[Role::LeftLeg],rig[Role::RightLeg]};
    const int foot[]{rig[Role::LeftFoot],rig[Role::RightFoot]};
    const int toe[]{rig[Role::LeftToe],rig[Role::RightToe]};
    const int arm[]{rig[Role::LeftArm],rig[Role::RightArm]};
    const int fore[]{rig[Role::LeftForeArm],rig[Role::RightForeArm]};
    const int hand[]{rig[Role::LeftHand],rig[Role::RightHand]};
    const mat3 hip=turn(.2f*m.spine.x,.36f*m.spine.y,.28f*m.spine.z);
    const mat3 chest=turn(m.spine.x,m.spine.y,m.spine.z);
    vec3 pelvis=b.rest[hips]+m.pelvis/scale,ankle[2];
    mat3 shoe[2];
    for (int j=0;j<2;++j) {
        const auto f=m.foot[j];
        shoe[j]=turn(f.pitch,f.yaw,0.f);
        const vec3 tip=b.rest[toe[j]]-b.rest[foot[j]];
        float y=std::max(b.rest[foot[j]].y,b.rest[toe[j]].y-(shoe[j]*tip).y);
        ankle[j]=vec3(f.x,f.lift,f.z)/scale+vec3(0,y,0);
        const vec3 start=pelvis+hip*(b.rest[leg[j]]-b.rest[hips]);
        const float reach=glm::distance(b.rest[leg[j]],b.rest[knee[j]])+
                          glm::distance(b.rest[knee[j]],b.rest[foot[j]])-.004f;
        const vec3 diff=start-ankle[j];
        float dy=std::sqrt(std::max(.01f,reach*reach-diff.x*diff.x-diff.z*diff.z));
        pelvis.y-=std::max(0.f,diff.y-dy);
    }
    for (int i=0;i<b.sk.size();++i) {
        b.inherit(i);
        if (i==hips) { b.p[i]=pelvis; b.r[i]=hip; }
        if (i==rig[Role::Spine]) b.r[i]=turn(.55f*m.spine.x,.6f*m.spine.y,.55f*m.spine.z);
        if (i==rig[Role::Spine1] || i==rig[Role::Spine2]) b.r[i]=chest;
        if (i==rig[Role::Neck] || i==rig[Role::Head]) b.r[i]=turn(m.gaze.x,m.gaze.y,m.gaze.z);
    }
    for (int j=0;j<2;++j) {
        float s=j?1.f:-1.f;
        b.limb(leg[j],knee[j],foot[j],ankle[j],{s*(style==sp::squat?.30f:.10f),0,-1});
        b.r[foot[j]]=shoe[j];
        b.inherit(toe[j]);
    }
    // Fit the dominant hand first. Both backhand grips follow the same handle.
    for (int j=1;j>=0;--j) {
        float s=j?1.f:-1.f;
        int a=arm[j],e=fore[j],w=hand[j];
        vec3 pole(s*.30f,-.46f,1.48f);
        vec3 target=m.grip[j]/scale;
        if (style==sp::curl || style==sp::treadmill) {
            vec3 upper=unit(m.elbow[j],{0,-1,0})*glm::distance(b.rest[e],b.rest[a]);
            pole=upper;
            target=b.p[a]+upper+unit(m.grip[j],{0,0,-1})*(glm::distance(b.rest[e],b.rest[w])+.087f);
        }
        if (court && j==0)
            target=glm::mix(target,(vec3(out.hand[1][3])+m.racket[1]*.093f)/scale,m.join);
        float palm=.087f;
        vec3 fingers=unit(target-b.p[a],{0,-1,0});
        if (football && m.running>0) {
            // Swing from the moving shoulder. Keep an elbow bend on short
            // and tall builds, even as the torso twists on a sprint.
            float drive=s*m.arm_phase;
            vec3 upper=unit({.14f*s,-1,.27f-.69f*drive},{0,-1,0});
            vec3 forearm=unit({-.17f*s,.17f+.71f*drive,-1},{0,0,-1});
            auto elbow=b.p[a]+upper*glm::distance(b.rest[a],b.rest[e]);
            auto fist=elbow+forearm*(glm::distance(b.rest[e],b.rest[w])+palm);
            pole=glm::mix(pole,upper,m.running);
            target=glm::mix(target,fist,m.running);
            fingers=unit(glm::mix(fingers,forearm,m.running),forearm);
        }
        if (style==sp::curl || style==sp::treadmill) fingers=unit(m.grip[j],{0,0,-1});
        // Sweep the elbow plane with the arm. A fixed world-space pole
        // flips when the wrist comes past the shoulder in the backswing.
        if (court) pole=vec3(s*.54f,fingers.z,-fingers.y);
        if (fishing) pole={s*.72f,-1.f,.26f};
        vec3 wrist=target-palm*fingers;
        b.limb(a,e,w,wrist,pole);
        vec3 grip=(b.p[w]+palm*fingers)*scale;
        mat3 basis;
        if ((court || fishing) && j) basis=m.racket;
        else if (style==sp::curl) basis=frame({s,0,0},fingers);
        else if (style==sp::squat) basis=frame({-s,0,0},fingers);
        else {
            vec3 axis=unit(glm::cross(fingers,vec3(-1,0,0)),{0,1,0});
            if (court) axis=unit(glm::mix(axis,m.racket[1],m.join),axis);
            basis=frame(axis,fingers);
        }
        b.fingers(w,j!=0,basis[1],fingers,m.curl[j]);
        out.hand[j]=placed(basis,grip);
    }
    return true;
}
} // namespace vibe::sports_pose
