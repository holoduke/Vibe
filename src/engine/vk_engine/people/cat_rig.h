#pragma once
#include "street_cats.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>

namespace vibe::street_cats {
using Vec=glm::vec3;
using Mat=glm::mat4;
using Skeleton=std::array<Mat,31>;

inline Mat translate_by(Vec v) { return glm::translate(Mat(1),v); }
inline Mat pivot(Vec p, Vec angles) {
    return translate_by(p)*glm::mat4_cast(glm::quat(angles))*translate_by(-p);
}
inline Vec point(const Mat& m, Vec p) { return Vec(m*glm::vec4(p,1)); }
inline Mat root_of(const Cat& c) {
    const auto normal=glm::normalize(Vec(-c.slope.x,1,-c.slope.y));
    return glm::rotate(translate_by(c.at)*glm::mat4_cast(glm::quat(Vec(0,1,0),normal)),c.yaw,Vec(0,1,0));
}

// Bind-space landmarks from tools/cats/make_street_cat.py. Elbows bend back,
// stifles forward. Solve each in the plane of travel, leaving paws horizontal.
inline Mat align_bone(Vec from, Vec to, Vec a, Vec b) {
    return translate_by(a)*glm::mat4_cast(glm::quat(glm::normalize(to-from),glm::normalize(b-a)))*translate_by(-from);
}
inline Vec knee(Vec a, Vec b, float upper, float lower, float bend) {
    const float d=std::max(.001f,glm::distance(a,b));
    const Vec axis=(b-a)/d;
    const Vec across=glm::normalize(glm::cross(axis,Vec(1,0,0)));
    const float along=std::clamp(.5f*(d+(upper*upper-lower*lower)/d),0.f,upper);
    return a+axis*along+across*(bend*std::sqrt(std::max(0.f,upper*upper-along*along)));
}

inline Skeleton pose(const Cat& c) {
    constexpr float tau=6.283185307f;
    const float t=c.clock+c.phase, cycle=c.step*tau;
    const float walk=std::max(c.stride,glm::smoothstep(.0f,.44f,c.speed));
    const float turning=(1-walk)*glm::smoothstep(.25f,3.8f,std::abs(c.turn_rate));
    const float sit=glm::smoothstep(0.f,1.f,c.sit);
    const float breath=.0024f*std::sin(t*3.47f);
    const float sway=.007f*walk*std::sin(cycle);
    const float bob=.005f*walk*std::cos(cycle*2.f);
    const Vec shoulder(0,.23f,-.145f),hip(0,.226f,.139f),skull(0,.306f,-.234f);
    Skeleton m;
    m[0]=translate_by(Vec(-sway,-.120f*sit-bob,.003f*sit))*pivot(hip,Vec(.44f*sit,0,sway*5));
    m[1]=translate_by(Vec(sway,bob+breath,.025f*sit))*pivot(shoulder,Vec(.26f*sit,-sway*5,-sway*6));

    // Hold each glance briefly. Offset ear swivels from head motion and from each other.
    const float look=(1-.64f*walk)*glm::smoothstep(.16f,.72f,std::sin(1.43f*t))*std::sin(.87f*t);
    const float sniff=(1-sit)*glm::smoothstep(.78f,1.f,std::cos(1.07f*t+.24f));
    const float yaw=.57f*look+.075f*std::sin(t*2.2f)+.087f*c.turn_rate;
    const float pitch=.055f*std::sin(t*2.5f)+.066f*sit-.24f*sniff-.063f*walk;
    const Vec head_delta(.65f*sway,.019f*sit-.026f*sniff+breath-.013f*walk+.26f*bob,
                         .063f*sit-.014f*walk-.015f*sniff);
    m[2]=translate_by(.55f*head_delta)*pivot(Vec(0,.255f,-.199f),Vec(.46f*pitch,.36f*yaw,0));
    m[3]=translate_by(head_delta)*pivot(skull,Vec(pitch,yaw,-.084f*look));
    for (int i=0;i<2;++i) {
        const float side=i?1.f:-1.f;
        const float twitch=glm::smoothstep(.958f,1.f,std::cos((1.77f+.28f*i)*t+side));
        m[4+i]=m[3]*pivot(Vec(side*.051f,.344f,-.235f),
            Vec(-.22f*twitch,-side*(.14f+.13f*std::sin(t*2.4f+side)+.5f*twitch),-side*.08f*twitch));
    }
    const float blink=glm::smoothstep(.006f,.095f,std::abs(std::remainder(t,3.83f)));
    const Vec socket(0,.313f,-.292f);
    m[6]=m[3]*translate_by(socket)*glm::scale(Mat(1),Vec(1,.056f+.944f*blink,1))*translate_by(-socket);

    for(int i=0;i<4;++i) {
        const bool rear=i>=2;
        const int base=7+3*i;
        const float side=(i&1)?1.f:-1.f;
        const float x=side*.046f;
        const Vec a0=(rear?hip:shoulder)+Vec(x,0,0);
        const Vec b0=rear?Vec(x,.14f,.084f):Vec(x,.143f,-.11f);
        const Vec foot(x,rear?.036f:.04f,rear?.133f:-.162f);
        const Vec h0=rear?Vec(x,.080f,.172f):foot;
        // A four-beat lateral walk. The planted foot moves one stride in
        // local space per cycle. The return curve matches velocity on contact.
        const float phase=glm::fract(c.step+(side>0?.5f:0.f)+(rear?.186f:0.f));
        const float u=glm::clamp((phase-.56f)/.44f,0.f,1.f);
        const float swing=std::sin(u*3.14159265f);
        const float ramp=phase-.28f-u*u*(3.f-2.f*u);
        Vec delta(-side*.006f*walk+.008f*side*swing*walk,
                  (.039f+.008f*float(rear))*swing*swing*walk,
                  .432f*ramp*walk+(rear?-.093f:.035f)*sit);
        const float pivot_phase=tau*(c.pivot_step+(side>0?.5f:0.f)+(rear?.5f:0.f));
        const float lift=std::max(0.f,std::sin(pivot_phase));
        delta.y+=.028f*turning*lift*lift;
        delta.x+=turning*(rear?1.f:-1.f)*.009f*c.turn_rate*std::cos(pivot_phase);
        const float roll=walk*swing*swing*(.39f-.59f*u);
        const Vec paw=foot+delta;
        const Vec a=point(m[rear?0:1],a0);
        const Vec h=rear ? paw+Vec(0,.044f-.030f*sit+.009f*swing*walk,.039f+.019f*sit) : paw;
        const Vec b=knee(a,h,glm::distance(a0,b0),glm::distance(b0,h0),rear?-1.f:1.f);
        m[base]=align_bone(a0,b0,a,b);
        m[base+1]=align_bone(b0,h0,b,h);
        m[base+2]=translate_by(delta)*pivot(foot,Vec(roll,0,0));
        if (rear) m[29+i-2]=align_bone(h0,foot,h,paw);
    }
    // Continuous chain, a loose question-mark tip held higher at rest.
    Vec origin(0,.259f,.18f);
    Vec at=point(m[0],origin);
    for (int i=0;i<10;++i) {
        const float u=(float(i)+.5f)/10.f;
        float elevation=.39f+1.53f*u-.90f*walk+.16f*std::sin(t*1.72f-3*u);
        const float flick=u*u*.49f*std::sin(3.43f*t-4*u);
        elevation=glm::mix(elevation,-.72f*(1.f-glm::smoothstep(.20f,.52f,u)),sit);
        const float sweep=.40f*std::sin(2.15f*t-3.1f*u)+flick+sit*3.12f*u;
        const Mat frame=glm::rotate(glm::rotate(Mat(1),sweep,Vec(0,1,0)),-elevation,Vec(1,0,0));
        m[19+i]=translate_by(at)*frame*translate_by(-origin);
        origin.z+=.034f;
        at=point(m[19+i],origin);
    }
    return m;
}
} // namespace vibe::street_cats
