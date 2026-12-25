#pragma once
// THE TENNIS PLAYERS OF WEST COURT AS THEY ARE DRAWN (2026-12-25). The whole body is a clip: one 12 s loop per player in
// assets/character/tennis_motion.qanim, sampled at the courts' shared clock (npc/sports.h clip_time) - nothing is remembered
// from frame to frame. On top of it, for the body that wears it: shoes and strings where the clip's own skeleton has them
// (a tall and a short player hit the same ball), the racket in the fist, the free hand on it where it belongs, eyes on the ball.
#include "sports_pose.h"
#include "anim/runtime.h"
#include <array>
#include <memory>
#include <vector>

namespace vibe::tennis_pose {
namespace sp=npc::sports;
using namespace sports_pose;
inline constexpr const char* names[3][2]={{"kimodo_tennis_court_near","kimodo_tennis_court_far"},
    {"kimodo_tennis_serve_near","kimodo_tennis_serve_far"},{"kimodo_tennis_net_near","kimodo_tennis_net_far"}};

// The six clips and the room to sample one. One per thread that poses.
struct Sampler {
    anim::ClipId id[3][2]{{-1,-1},{-1,-1},{-1,-1}};
    const anim::IAnimationRuntime* of=nullptr;
    std::unique_ptr<anim::EvalContext> ctx;
    std::vector<anim::Transform> local;
    anim::Transform start[3][2];      // (a clip's root at its first picture; root_motion would rewind twelve seconds every time)
    std::vector<mat4> model;
    // The clip's body, its root travel included, in the frame of the player's station: x right, y up, -z to the net.
    std::span<const mat4> at(const anim::IAnimationRuntime& rt,int style,float t,float end) {
        if (of!=&rt) {
            of=&rt;
            ctx=rt.create_context(6);
            local.resize(size_t(rt.skeleton().size()));
            model.resize(local.size());
            for (int c=0;c<3;++c) for (int e=0;e<2;++e) {
                id[c][e]=rt.find_clip(names[c][e]);
                if (id[c][e]<0) continue;
                rt.sample(*ctx,c*2+e,id[c][e],0.f,local);
                start[c][e]=local[0];
            }
        }
        const int c=style-sp::court, e=end<0;
        if (id[c][e]<0) return {};
        const float when=sp::clip_time(style,t,end);
        rt.sample(*ctx,c*2+e,id[c][e],when,local);
        const glm::quat back=glm::inverse(glm::normalize(start[c][e].r));
        local[0].t=back*(local[0].t-start[c][e].t);
        local[0].r=glm::normalize(back*glm::normalize(local[0].r));
        rt.local_to_model(*ctx,local,model);
        return model;
    }
};

// 0 before a, 1 from b to c, 0 after d.
inline float window(float t,float a,float b,float c,float d) { return sp::smooth((t-a)/(b-a))*sp::smooth((d-t)/(d-c)); }

// THE GRIP. The handle lies across the palm, `slant` between the thumb's side and the fingers. A stroke turns the hand round
// it: + under the handle (semi-western, for topspin), - on top (continental and beyond). As in tools/anim/kimodo_tennis.py.
constexpr float slant=.7853982f, palm=.085f, thick=.02f;
inline float grip_turn(sp::Shot kind) {
    switch (kind) {
    case sp::Shot::Topspin: return 52.f;
    case sp::Shot::Drive: return 42.f;
    case sp::Shot::Backhand: return -60.f;
    case sp::Shot::Slice: return -35.f;
    default: return 0.f;
    }
}
inline float grip_angle(const sp::Phrase& p,float hand) {
    const float turn=p.kind==sp::Shot::Volley ? (hand>0?45.f:-52.f) : p.kind==sp::Shot::Serve ? -5.f : grip_turn(p.kind);
    return glm::radians(turn)*window(p.d,p.from,p.from+.4f,p.to-.4f,p.to);
}
inline bool solve(Body b,vec3 scale,std::span<const mat4> clip,int style,float clock,float end,Gear& out) {
    using enum sp::Shot;
    const auto& sk=b.sk;
    const auto& rig=b.rig;
    const size_t n=size_t(sk.size());
    if (!sp::tennis(style) || !rig.complete() || clip.size()<n || b.rest.size()<n || b.p.size()<n || b.r.size()<n) return false;
    const float t=sp::time(style,clock);
    const auto phrase=sp::phrase(style,t,end);
    const float hand=sp::stroke(style,t,end).target.hand;
    const auto way=sp::root(style,t,end);
    const vec3 base(end*way.x,0,way.y-sp::ready_depth(style,end));      // where the body stands, in the clip's frame
    auto at=[&](int i) { return vec3(clip[size_t(i)][3])-base; };
    auto rest=[&](int i) { return sk.rest_pos[size_t(i)]; };
    const auto role=[&](Role r) { return rig[r]; };
    out={}; out.style=style;

    // Every bone turned as the clip turns it. A limb whose bones hang differently at rest is laid along the clip's.
    const int hips=role(Role::Hips);
    const int leg[]{role(Role::LeftUpLeg),role(Role::RightUpLeg)}, knee[]{role(Role::LeftLeg),role(Role::RightLeg)};
    const int foot[]{role(Role::LeftFoot),role(Role::RightFoot)}, toe[]{role(Role::LeftToe),role(Role::RightToe)};
    const int arm[]{role(Role::LeftArm),role(Role::RightArm)}, fore[]{role(Role::LeftForeArm),role(Role::RightForeArm)};
    const int wrist[]{role(Role::LeftHand),role(Role::RightHand)};
    auto turned=[&](int i) { return mat3(clip[size_t(i)]); };
    auto laid=[&](int i,int child) { return turned(i)*align_bone(b.rest[size_t(child)]-b.rest[size_t(i)],rest(child)-rest(i)); };
    auto reach=[&](std::span<const vec3> r,int j) {
        return glm::distance(r[size_t(leg[j])],r[size_t(knee[j])])+glm::distance(r[size_t(knee[j])],r[size_t(foot[j])]);
    };
    const float tall=(b.rest[size_t(hips)].y*scale.y)/rest(hips).y;
    vec3 pelvis=at(hips);
    pelvis.y*=tall;
    vec3 ankle[2];
    for (int j=0;j<2;++j) {
        // The shoe where the clip's is; its sole as high as the clip's, never under the court.
        const vec3 tip=b.rest[size_t(toe[j])]-b.rest[size_t(foot[j])];
        const float sole=b.rest[size_t(foot[j])].y*scale.y;
        ankle[j]=at(foot[j]);
        const vec3 ball=at(toe[j])-turned(foot[j])*tip*scale;      // (a longer or shorter foot stands on its ball where the clip's does)
        ankle[j].x=ball.x;
        ankle[j].z=ball.z;
        ankle[j].y=std::max({ankle[j].y+sole-rest(foot[j]).y,sole,(b.rest[size_t(toe[j])].y-(turned(foot[j])*tip).y)*scale.y});
        ankle[j]/=scale;
    }
    pelvis/=scale;
    for (int j=0;j<2;++j) {      // (short legs in a wide stance: the hips give way)
        const vec3 diff=pelvis+turned(hips)*(b.rest[size_t(leg[j])]-b.rest[size_t(hips)])-ankle[j];
        const float most=reach(b.rest,j)-.004f;
        pelvis.y-=std::max(0.f,diff.y-std::sqrt(std::max(.01f,most*most-diff.x*diff.x-diff.z*diff.z)));
    }
    // Eyes on the ball: the head goes most of the way from where the clip has it, no further than a neck does.
    const auto ball=[&] {
        vec3 sum(0);
        for (int i=-2;i<=2;++i) sum+=sp::ball(style,sp::phase(t+.045f*i));
        return sum*.2f;
    }();
    const vec3 seen=vec3(end*ball.x,ball.y,end*ball.z)-vec3(base.x,0,way.y);
    std::array<bool,256> of_face{};
    for (int i=0;i<sk.size() && i<256;++i) {
        b.inherit(i);
        if (i==0) continue;
        if (i==hips) b.p[size_t(i)]=pelvis;
        // (the face is not the clip's: the generator moves the jaw as it likes, and a server gaped after his stroke)
        const int parent=sk.parents[size_t(i)];
        if (parent>=0) of_face[size_t(i)]=parent==role(Role::Head) || of_face[size_t(parent)];
        if (of_face[size_t(i)]) continue;
        b.r[size_t(i)]=turned(i);
        if (i==role(Role::Neck) || i==role(Role::Head)) {
            const vec3 from=turned(i)*vec3(0,0,-1), chest=turned(role(Role::Spine2))*vec3(0,0,-1);
            vec3 to=unit(seen-b.p[size_t(i)]*scale,from);
            const float yaw=std::atan2(chest.x,-chest.z);
            const float turn_to=std::clamp(std::remainder(std::atan2(to.x,-to.z)-yaw,tau),-1.15f,1.15f)+yaw;
            const float up=std::clamp(std::asin(std::clamp(to.y,-1.f,1.f)),-.65f,.95f);
            to={std::sin(turn_to)*std::cos(up),std::sin(up),-std::cos(turn_to)*std::cos(up)};
            const mat3 look=turn(up,-turn_to,0);
            const float part=i==role(Role::Head)?.8f:.4f;
            b.r[size_t(i)]=glm::mat3_cast(glm::slerp(glm::quat_cast(turned(i)),glm::quat_cast(look),part));
        }
    }
    // (an arm too short for the ball: he leans into it, the shoes stay)
    const float strike=window(phrase.d,-.20f,-.05f,.05f,.30f);
    if (strike>0.f) {
        const int a=arm[1],e=fore[1],w=wrist[1];
        const float length=glm::distance(b.rest[size_t(a)],b.rest[size_t(e)])+glm::distance(b.rest[size_t(e)],b.rest[size_t(w)])-.012f;
        const vec3 gap=at(wrist[1])/scale-b.p[size_t(a)];
        const vec3 lean=gap*std::max(0.f,1.f-length/std::max(glm::length(gap),.01f))*strike;
        for (int i=1;i<sk.size();++i) b.p[size_t(i)]+=lean;
    }
    // A limb solved to where its end belongs keeps the roll the clip gives its bones: the elbow's hinge, the forearm's turn.
    auto limb=[&](int a,int e,int w,vec3 to,vec3 pole) {
        const mat3 upper=laid(a,e),lower=laid(e,w);
        b.limb(a,e,w,to,pole);
        const vec3 rest_upper=b.rest[size_t(e)]-b.rest[size_t(a)],rest_lower=b.rest[size_t(w)]-b.rest[size_t(e)];
        const vec3 u0=upper*rest_upper,l0=lower*rest_lower,u1=b.p[size_t(e)]-b.p[size_t(a)],l1=b.p[size_t(w)]-b.p[size_t(e)];
        const vec3 line=unit(u0+l0,{0,-1,0}),bent=u0-line*glm::dot(u0,line),to_line=unit(u1+l1,line),bent1=u1-to_line*glm::dot(u1,to_line);
        const mat3 moved=align_bone(line,to_line);
        // (about the limb's own line first, as far as its plane turned; then each bone onto its place)
        const vec3 was=moved*bent;
        const float swing=std::atan2(glm::dot(glm::cross(was,bent1),to_line),glm::dot(was,bent1));
        const mat3 whole=rotation(swing*sp::smooth(glm::length(bent)/.05f),to_line)*moved;
        b.r[size_t(a)]=align_bone(whole*u0,u1)*whole*upper;
        b.r[size_t(e)]=align_bone(whole*l0,l1)*whole*lower;
    };
    for (int j=0;j<2;++j) {
        const vec3 pole=at(knee[j])-.5f*(at(leg[j])+at(foot[j]));
        limb(leg[j],knee[j],foot[j],ankle[j],pole+turned(hips)*vec3(0,0,-.02f));
        b.r[size_t(foot[j])]=turned(foot[j]);
        b.inherit(toe[j]);
        b.r[size_t(toe[j])]=turned(toe[j]);
    }

    // THE HANDS: thumb side, fingers, palm of the clip's own.
    struct Palm { vec3 side,along,flat; };
    auto palm_of=[&](int j) {
        const int w=wrist[j];
        const vec3 f=unit(rest(w+4)-rest(w),{0,-1,0});
        vec3 a=rest(w+1)-rest(w+7);
        a=unit(a-f*glm::dot(a,f),{0,0,-1});
        const mat3 r=turned(w);
        const vec3 side=r*a,along=r*f;
        return Palm{side,along,j?glm::cross(side,along):glm::cross(along,side)};
    };
    auto close=[&](int j,const Palm& q,vec3 axis,float curl) {
        const int w=wrist[j];
        if (w+15>=sk.size() || sk.parents[size_t(w+1)]!=w || sk.parents[size_t(w+7)]!=w) return;
        const auto r=b.rest;
        b.r[size_t(w)]=frame(q.side,q.along)*glm::transpose(frame(r[size_t(w+1)]-r[size_t(w+7)],r[size_t(w+4)]-r[size_t(w)]));
        axis=unit(q.side+axis,q.side);
        for (int i=1;i<=15;++i) {
            const int k=w+i;
            b.inherit(k);
            const int segment=(i-1)%3;
            const float bend=i>12 ? -.27f : segment==0?1.02f:segment==1?1.26f:.87f;
            b.r[size_t(k)]=rotation((j?1.f:-1.f)*curl*bend,axis)*b.r[size_t(k)];
        }
    };
    // An arm as the clip bends it, the wrist drawn toward `target` by `weight`.
    auto put=[&](int j,vec3 target,float weight) {
        const int a=arm[j],e=fore[j],w=wrist[j];
        const vec3 elbow=b.p[size_t(a)]+laid(a,e)*(b.rest[size_t(e)]-b.rest[size_t(a)]);
        const vec3 own=elbow+laid(e,w)*(b.rest[size_t(w)]-b.rest[size_t(e)]);
        const vec3 to=glm::mix(own,target/scale,weight);
        const vec3 line=unit(own-b.p[size_t(a)],{0,-1,0});
        vec3 pole=elbow-b.p[size_t(a)];
        pole=align_bone(line,to-b.p[size_t(a)])*(pole-line*glm::dot(pole,line));
        limb(a,e,w,to,pole);
        return b.p[size_t(w)]*scale;
    };
    const Palm right=palm_of(1);
    const vec3 fist=put(1,at(wrist[1]),strike)+palm*right.along+thick*right.flat;
    const vec3 handle=std::sin(slant)*right.along+std::cos(slant)*right.side;
    const vec3 face=rotation(-grip_angle(phrase,hand),handle)*right.flat;
    const mat3 racket=frame(handle,face);
    close(1,right,handle,.96f);
    out.hand[1]=placed(racket,fist);

    // THE FREE HAND is on the racket where the clip has it there - both hands on the handle for a backhand, the throat between
    // the strokes - and the server's under the ball from the catch to the toss.
    const Palm left=palm_of(0);
    const bool serves=style==sp::serve_court && end>0 && phrase.kind==Serve;
    const float cup=serves ? window(phrase.d,-3.25f,-3.04f,sp::release-sp::loop+.03f,sp::release-sp::loop+.3f) : 0.f;
    const vec3 rest_hand=at(wrist[0]), own=rest_hand+palm*left.along+thick*left.flat;
    const vec3 clip_fist=at(wrist[1])+palm*right.along+thick*right.flat;
    const float up=std::clamp(glm::dot(own-clip_fist,handle),.10f,.29f);
    const float hold=sp::smooth((.13f-glm::distance(own,clip_fist+handle*up))/.09f)*(1.f-cup);
    const vec3 on=fist+handle*up-palm*left.along-thick*left.flat;
    const vec3 there=put(0,cup>0.f?rest_hand:on,std::max(hold,cup));
    close(0,left,glm::mix(left.side,handle,hold),glm::mix(.28f+.24f*cup,glm::mix(.92f,.62f,sp::smooth((up-.13f)/.1f)),hold));
    out.hand[0]=placed(frame(left.side,left.along),there+palm*left.along+thick*left.flat);
    return true;
}
// The ball's middle on the strings: the sweet spot, on the side that hits. `forehand`: with the palm's side.
inline vec3 strings(const Gear& g,bool forehand) {
    return vec3(g.hand[1]*glm::vec4(0,sweet,forehand?sp::radius:-sp::radius,1));
}
constexpr bool forehand(sp::Strike s) { return s.hand>0; }
// Where a ball lies in the free hand.
inline vec3 cupped(const Gear& g) { return vec3(g.hand[0]*glm::vec4(-.022f,0,0,1)); }
} // namespace vibe::tennis_pose
