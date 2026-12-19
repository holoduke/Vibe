#pragma once
#include "npc/sports.h"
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
};
struct Gear {
    int style=0;
    mat4 hand[2]{mat4(1),mat4(1)};
    vec3 ball{};
};
constexpr float sweet=.485f;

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

// The supporting shoe stays on the court while the other recovers.
// Sample the root at the centre of each planted interval.
inline Foot shuffle(int style,float t,float end,int j) {
    const float s=j?1.f:-1.f;
    const float u=t/.5f+j*.5f;
    const float start=t-glm::fract(u)*.5f;
    float a=sp::lateral(style,start,end),b=sp::lateral(style,start+.5f,end);
    float x=glm::mix(a,b,sp::smooth((glm::fract(u)-.25f)*2.f));
    float h=pulse(glm::fract(u),.25f,.5f,.75f)*std::min(.095f,.12f*std::abs(a-b));
    return {s*.26f+end*(x-sp::lateral(style,t,end)),s*.092f,h,0,-s*.21f};
}

// Low to high drive. Decouple shoulder preparation, hand acceleration,
// racket lag and recovery. The left hand joins the grip for a backhand.
inline Motion rally(int style,float clock,float end) {
    Motion m;
    const float t=sp::time(style,clock);
    const auto stroke=sp::stroke(style,t,end);
    const float d=stroke.dt, s=stroke.target.hand;
    float load=pulse(d,-1.13f,-.35f,.13f), follow=pulse(d,-.07f,.27f,1.05f);
    float plant=pulse(d,-.72f,-.08f,.53f);
    float split=pulse(std::abs(d),1.25f,1.45f,1.65f);
    float track=sp::smooth((d+.23f)/.23f)*sp::smooth((.23f-d)/.23f);
    m.pelvis={s*(.14f*plant+.018f*load),-.112f-.08f*load+.024f*split,.077f*load-.068f*follow};
    m.spine={-.27f-.18f*load, -s*.92f*load+s*.81f*follow,-s*(.14f*plant+.11f*load)};
    vec3 ball=sp::ball(style,t);
    float dx=end*(ball.x-sp::lateral(style,t,end)), dz=sp::depth-end*ball.z;
    m.gaze={-std::min(.46f,std::atan2(1.47f-ball.y,dz+.48f)),
            -std::clamp(std::atan2(dx,dz+.37f),-.83f,.83f),-.06f*s*plant};
    for (int j=0;j<2;++j) m.foot[j]=shuffle(style,t,end,j);
    m.join=s<0.f ? sp::smooth((d+1.1f)/.56f)*sp::smooth((.66f-d)/.49f) : 0.f;
    // Let the right shoulder travel across the body for the two-handed drive.
    m.spine.y+=.59f*m.join*plant;
    m.pelvis.y-=.042f*m.join*plant;
    float back=pulse(d,-1.01f,-.34f,0.f);
    float through=pulse(d,0.f,.30f,1.0f);
    float turnOver=pulse(d,.12f,.41f,1.1f);
    vec3 axis=glm::mix(vec3(-.2f,.86f,-.6f),vec3(s*.86f,.50f,.47f),back);
    axis=glm::mix(axis,vec3(-s*.70f,.76f,.07f),through);
    axis=glm::mix(axis,vec3(.98f*s,(stroke.target.height-1.10f)*1.24f,-.16f),track);
    m.racket=frame(axis,{.68f*s*(back-through),-.26f*turnOver,1.f});
    vec3 contact=vec3(s*sp::reach,stroke.target.height,-sp::forward+sp::radius);
    vec3 grip=glm::mix(vec3(.12f,1.03f,-.48f),vec3(.61f*s,.91f,-.075f),back);
    grip=glm::mix(grip,vec3(-s*.21f,1.50f,-.38f),through);
    // Keep forward speed through contact instead of stopping on a key.
    grip=glm::mix(grip,contact-m.racket[1]*sweet+vec3(-s*.55f,.80f,-3.3f)*d,track);
    m.grip[1]=grip;
    vec3 off=vec3(-.29f-.27f*load,1.13f+.21f*load,-.48f+.19f*follow);
    m.grip[0]=glm::mix(off,grip+m.racket[1]*.093f,m.join);
    m.curl[1]=.96f;
    m.curl[0]=.23f+.71f*m.join;
    return m;
}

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

inline bool solve(Body b,vec3 scale,int style,float clock,float end,unsigned id,Gear& out) {
    const auto& rig=b.rig;
    if (!sp::active(style) || !rig.complete() || b.rest.size()<size_t(b.sk.size()) ||
        b.p.size()<size_t(b.sk.size()) || b.r.size()<size_t(b.sk.size())) return false;
    bool court=sp::tennis(style);
    Motion m=court?rally(style,clock,end):gym(style,clock,id);
    out={}; out.style=style;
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
        if (style==sp::curl || style==sp::treadmill) fingers=unit(m.grip[j],{0,0,-1});
        // Sweep the elbow plane with the arm. A fixed world-space pole
        // flips when the wrist comes past the shoulder in the backswing.
        if (court) pole=vec3(s*.54f,fingers.z,-fingers.y);
        vec3 wrist=target-palm*fingers;
        b.limb(a,e,w,wrist,pole);
        vec3 grip=(b.p[w]+palm*fingers)*scale;
        mat3 basis;
        if (court && j) basis=m.racket;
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
