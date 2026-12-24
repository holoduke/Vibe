#pragma once

#include "game/hit_site.h"
#include <glm/glm.hpp>
#include <array>

namespace vibe::bodyhit {

// Both the sweep and the visible mark use the centre of the head volume.
// The head's local +Z axis points backwards and includes the model scale.
inline glm::vec3 head_center(glm::vec3 left_eye, glm::vec3 right_eye, glm::vec3 back) {
    return (left_eye+right_eye)*.5f + back*.074f;
}

// Keep the projection on the shot line, even for an off-centre hit.
// All inputs are in model metres and direction is a unit vector.
inline glm::vec3 wound_center(glm::vec3 hit, glm::vec3 direction, glm::vec3 centre, Site site) {
    const float depth = glm::dot(centre-hit,direction);
    return hit + direction*std::clamp(depth,.018f,site.limb() ? .085f : .155f);
}

// The visible pose distinguishes hands and feet. The solver groups
// them with the adjacent forearm or shin (ragdoll.cpp kParts).
inline int rag_part(Zone z) {
    constexpr int parts[]={-1,2,1,0,3,4,5,6,5,6,7,8,9,10,9,10};
    return unsigned(z)<std::size(parts) ? parts[unsigned(z)] : -1;
}

struct Capsule {
    glm::vec3 a{}, b{};
    float radius = 0.f;
    float fraction(glm::vec3 from, glm::vec3 to) const {
        // Sweep to the FIRST contact, including end caps, axial shots,
        // zero-length bones and a segment starting inside the volume.
        const glm::vec3 v = to-from, x = from-a, axis = b-a;
        const float h2 = glm::dot(axis,axis), v2 = glm::dot(v,v), rr = radius*radius;
        const float inv = h2 > 1e-9f ? 1.f/h2 : 0.f;
        const float h = glm::dot(x,axis)*inv, slope = glm::dot(v,axis)*inv;
        const glm::vec3 offset = x - axis*std::clamp(h,0.f,1.f);
        if (glm::dot(offset,offset) <= rr) return 0.f;
        if (v2 < 1e-10f) return 2.f;
        auto entry = [&](glm::vec3 o, glm::vec3 d, float len2) {
            const float m = glm::dot(o,d);
            if (len2 < 1e-10f || m >= 0.f) return 2.f;
            const glm::vec3 closest = o - d*(m/len2);
            const float rem = rr-glm::dot(closest,closest);
            if (rem < 0.f) return 2.f;
            const float t = -m/len2 - std::sqrt(rem/len2);
            return t >= 0.f && t <= 1.f ? t : 2.f;
        };
        float t = entry(x,v,v2);
        if (inv == 0.f) return t;
        t = std::min(t,entry(x-axis,v,v2));
        const glm::vec3 across = v-axis*slope;
        const float tube = entry(x-axis*h,across,glm::dot(across,across));
        const float along = h+tube*slope;
        return along >= 0.f && along <= 1.f ? std::min(t,tube) : t;
    }
};

struct Side {
    glm::vec3 shoulder{}, elbow{}, wrist{}, fingers{}, hip{}, knee{}, ankle{}, toe{};
};
struct Pose {
    glm::vec3 head{}, crown{}, neck{}, pelvis{};
    Side left{}, right{};
    float width = 1.f;
};

struct Contact {
    float fraction = 2.f;
    Zone zone = Zone::None;
};

struct Shape {
    std::array<Capsule,16> parts{};
    void build(const Pose& p) {
        auto add = [&](Zone z, glm::vec3 a, glm::vec3 b, float r) {
            parts[int(z)] = {a,b,r*p.width};
        };
        add(Zone::Head,p.head,p.crown,.109f);
        const auto middle = glm::mix(p.pelvis,p.neck,.44f);
        add(Zone::Chest,middle,p.neck,.155f);
        add(Zone::Abdomen,p.pelvis,middle,.138f);
        for (int i=0; i<2; ++i) {
            const auto& s = i ? p.right : p.left;
            add(i ? Zone::RightArm : Zone::LeftArm, s.shoulder,s.elbow,.064f);
            add(i ? Zone::RightForearm : Zone::LeftForearm,s.elbow,s.wrist,.049f);
            add(i ? Zone::RightHand : Zone::LeftHand,s.wrist,s.fingers,.049f);
            add(i ? Zone::RightThigh : Zone::LeftThigh,s.hip,s.knee,.091f);
            add(i ? Zone::RightShin : Zone::LeftShin,s.knee,s.ankle,.062f);
            add(i ? Zone::RightFoot : Zone::LeftFoot,s.ankle,s.toe,.064f);
        }
    }
    Contact trace(glm::vec3 from, glm::vec3 to) const {
        Contact best;
        for (int i=1; i<int(parts.size()); ++i) {
            const Capsule& c = parts[i];
            if (c.radius <= 0.f) continue;
            const float t = c.fraction(from,to);
            if (t < best.fraction) best = {t,Zone(i)};
        }
        return best;
    }
    // A point well inside the part a ray passes within `pad` metres of (its hair, its sleeve): where a shot aimed there goes.
    // `t` is the ray's fraction at the contact; false: nothing that close.
    bool aim(glm::vec3 from, glm::vec3 to, float pad, glm::vec3& at, float& t) const {
        const Contact exact = trace(from,to);
        if (exact.zone != Zone::None) { t = exact.fraction; at = glm::mix(from,to,t); return true; }
        if (pad <= 0.f) return false;
        Shape wide = *this;
        for (Capsule& c : wide.parts) if (c.radius > 0.f) c.radius += pad;
        const Contact close = wide.trace(from,to);
        if (close.zone == Zone::None) return false;
        // the ray's closest approach to the part's axis, drawn in to two thirds of its radius
        const Capsule& c = parts[int(close.zone)];
        const glm::vec3 dir = glm::normalize(to-from), axis = c.b-c.a;
        float best = 1e9f;
        for (int i=0; i<=16; ++i) {
            const glm::vec3 q = c.a + axis*(float(i)/16.f);
            const glm::vec3 r = from + dir*std::max(glm::dot(q-from,dir),0.f);
            const float d = glm::distance(q,r);
            if (d < best) { best = d; at = q + (r-q)*(d > 1e-5f ? std::min(1.f,.66f*c.radius/d) : 0.f); }
        }
        t = close.fraction;
        return true;
    }
    // The capsules are in the latest rendered pose. Test the bolt in the
    // runner's translating frame as well, without enlarging any body part.
    Contact traceMoving(glm::vec3 from, glm::vec3 to, glm::vec3 motion) const {
        const auto visible = trace(from,to);
        const float distance2=glm::dot(motion,motion);
        // A newly streamed or teleported actor has no continuous path.
        if (visible.fraction<=1.f || !(distance2>1e-6f && distance2<.64f)) return visible;
        return trace(from+motion,to);
    }
    // A view beyond the animation pool still has separate limbs. The origin
    // of a seated NPC is the seat surface. A crawler extends behind the hips.
    void fallback(glm::vec3 origin, float yaw, bool seated, float low, float crouch = 0.f) {
        const glm::vec3 right(std::cos(yaw),0,std::sin(yaw)), front(right.z,0,-right.x);
        auto at = [&](float x,float y,float z,float down,float forward) {
            if (seated) {
                if (y < .9f) { z += .44f; y = std::min(y,.47f)-.48f; }
                else y -= .89f;
            } else {
                y = glm::mix(y*(1.f-.46f*crouch),down,low);
                z = glm::mix(z,forward,low);
            }
            return origin + right*x + glm::vec3(0,y,0) + front*z;
        };
        Pose p;
        p.head = at(0,1.61f,.03f,.42f,.66f);
        p.crown = at(0,1.69f,.03f,.45f,.73f);
        p.neck = at(0,1.41f,0,.37f,.47f);
        p.pelvis = at(0,.95f,0,.26f,0);
        for (int i=0;i<2;++i) {
            Side& s = i ? p.right : p.left;
            const float sign = i ? 1.f : -1.f;
            s.shoulder = at(sign*.19f,1.41f,0,.34f,.45f);
            s.elbow = at(sign*.24f,1.12f,0,.17f,.49f);
            s.wrist = at(sign*.25f,.89f,.06f,.07f,.69f);
            s.fingers = at(sign*.25f,.79f,.09f,.05f,.79f);
            s.hip = at(sign*.10f,.93f,0,.24f,0);
            s.knee = at(sign*.115f,.51f,.02f,.11f,-.41f);
            s.ankle = at(sign*.13f,.095f,0,.08f,-.80f);
            s.toe = at(sign*.13f,.055f,.17f,.06f,-.93f);
        }
        build(p);
    }
};
} // namespace vibe::bodyhit
