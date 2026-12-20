#pragma once
#include "game/traffic_step.h"
#include "game/fall.h"
#include "npc/hit_physics.h"
#include "npc/vehicle_space.h"

namespace vibe::hit {

// The traffic obstacle and its owner share a key. Only that obstacle is
// exempt during the rise. Neighbouring bodies still occupy their space.
constexpr uint32_t fallen_key(uint32_t slot) { return npc::vs_key(npc::VSys::People,300000u+slot); }
inline bool can_stand(const npc::VehicleSpace* space,uint32_t slot,glm::vec3 feet,float yaw) {
    return !space || space->free(npc::vs_box(fallen_key(slot),feet,yaw,.30f,.24f),.12f);
}

// A fall is a physical outcome. Police respond to the severity of the
// impact, independent of how easily a recovering pedestrian loses balance.
enum class RoadResponse { None, Scene, Hurt, Fatal, Officer };
inline RoadResponse road_response(float closing, float approach, bool fatal, bool player, bool officer = false) {
    if (!std::isfinite(closing) || !std::isfinite(approach) || closing<=0.f) return RoadResponse::None;
    if (!fatal && (closing<kThrowSpeed || approach<kKnockSpeed)) {
        // A real knockdown of an officer is reported even below the throw threshold.
        if (player && officer && closing>=kKnockSpeed && approach>=kKnockSpeed) return RoadResponse::Officer;
        return RoadResponse::None;
    }
    if (!player) return RoadResponse::Scene;
    return fatal ? RoadResponse::Fatal : RoadResponse::Hurt;
}

// Keep the contact normal even when the pedestrian alone closes the gap.
// Only the vehicle's inward speed counts towards the driver's contribution.
inline glm::vec3 panel_velocity(glm::vec3 normal,glm::vec3 velocity) {
    return normal*std::max(.001f,glm::dot(velocity,normal));
}

// Lower the contact height and knockdown speed while weight is still on
// the floor or on one knee. Keep damage tied to actual closing speed.
struct Balance {
    float height=1.82f, knock=kKnockSpeed;
};
inline Balance balance(const game::RecoveryCue& cue) {
    if (!cue.active()) return {};
    const auto motion=cue.motion();
    const float t=std::min(cue.elapsed/motion.duration,1.f);
    auto smooth=[](float x) {
        x=std::clamp(x,0.f,1.f);
        return x*x*(3.f-2.f*x);
    };
    const float load=smooth((t-.35f)/.65f);
    const float sore=cue.result==game::FallOutcome::Limp ?
        smooth((motion.duration+motion.limp-cue.elapsed)/1.65f):0.f;
    const float height=.43f+.47f*smooth(t/.36f)+.92f*smooth((t-.32f)/.58f);
    return {height,glm::mix(1.65f,kKnockSpeed-.76f*sore,load)};
}

inline game::RecoveryCue after_fall(const game::RecoveryCue& prior,game::RecoveryCue next) {
    if (!prior.active() || next.result==game::FallOutcome::Aid) return next;
    if (prior.result==game::FallOutcome::Limp) {
        // A second impact cannot cure the previous limp or switch legs.
        next.result=game::FallOutcome::Limp;
        next.right=prior.right;
        next.seed=prior.seed;
    } else if (next.result==game::FallOutcome::Walk) {
        next.result=game::FallOutcome::Brace;
    }
    return next;
}

// Local X is right and Y is forward. Sweep a person's footprint against
// the four sides and round corners, rather than looking one frame's travel
// in all directions. A fast parallel pass can be close without touching.
struct PedestrianContact {
    float time=-1, closing=0, depth=0;
    glm::vec2 point{0}, normal{0};
};
inline PedestrianContact pedestrian_sweep(glm::vec2 p,glm::vec2 closing,glm::vec2 half,float horizon) {
    constexpr float r=.25f;
    PedestrianContact best;
    const auto closest=glm::clamp(p,-half,half);
    const auto d=p-closest;
    const float d2=glm::dot(d,d);
    if (d2<=r*r) {
        const float gap=std::sqrt(d2);
        auto n=gap>1.e-5f ? d/gap:glm::vec2(0);
        auto surface=closest;
        float depth=r-gap;
        if (gap<=1.e-5f) {
            const auto inside=half-glm::abs(p);
            const int axis=inside.x<inside.y ? 0:1;
            n[axis]=p[axis]<0 ? -1.f:1.f;
            surface[axis]=n[axis]*half[axis];
            depth+=inside[axis];
        }
        return {0.f,glm::dot(closing,n),depth,surface,n};
    }
    const float vv=glm::dot(closing,closing);
    if (vv<.0004f || glm::dot(d,closing)<=0 || d2>(r+horizon*std::sqrt(vv))*(r+horizon*std::sqrt(vv))) return best;
    auto accept=[&](float t,glm::vec2 q,glm::vec2 n) {
        if (t>=0 && t<=horizon && (best.time<0 || t<best.time))
            best={t,glm::dot(closing,n),0,q,n};
    };
    for (int k=0;k<2;++k) if (std::abs(closing[k])>.0001f) {
        glm::vec2 n(0); n[k]=std::copysign(1.f,closing[k]);
        const float t=(p[k]-n[k]*(half[k]+r))/closing[k];
        const auto q=p-closing*t-n*r;
        if (std::abs(q[1-k])<=half[1-k]) accept(t,q,n);
    }
    for (float x:{-half.x,half.x}) for (float y:{-half.y,half.y}) {
        const glm::vec2 q(x,y), a=p-q;
        const float b=glm::dot(a,closing);
        const float disc=b*b-vv*(glm::dot(a,a)-r*r);
        if (b<=0 || disc<=0) continue;
        const float t=(b-std::sqrt(disc))/vv;
        const auto dir=a-closing*t;
        if (dir.x*x>=0 && dir.y*y>=0 && glm::dot(dir,dir)>1.e-8f) accept(t,q,glm::normalize(dir));
    }
    return best;
}

inline uint32_t reaction_seed(uint32_t id) {
    uint32_t h=(id+1)*0x9e3779b9u;
    h=(h^(h>>16))*0x85ebca6bu;
    return h^(h>>13);
}

// A warning requires both a predicted collision and time to react.
// Facing away reduces the available time, even at the same distance.
inline float reaction_window(uint32_t who,float facing,float speed) {
    const uint32_t h=reaction_seed(who);
    const float notice=.96f+.38f*float(h&255u)/255.f;
    // Tyre and engine noise give some warning even when looking away.
    const float sound=std::clamp((speed-3.f)/13.f,0.f,1.f);
    return notice*std::clamp(.78f+.36f*facing,.34f,1.f)*std::clamp(speed/4.f,.38f,1.f)
         + .20f*sound*std::clamp(.5f-.5f*facing,0.f,1.f);
}
inline game::TrafficStep avoidance(uint32_t who,glm::vec2 outward,glm::vec2 tangent,
        float lateral,float width,float speed,bool touched,float contact_time=-1.f) {
    const uint32_t h=reaction_seed(who);
    game::TrafficStep result;
    result.style=uint8_t((h>>8)%6);
    result.side=std::abs(lateral)>.09f ? std::copysign(1.f,lateral):((h&1u) ? 1.f:-1.f);
    result.outward=outward;
    result.struck=touched;
    const float variation=float((h>>16)&255u)/255.f;
    const float hurry=std::clamp(speed/5.f,0.f,1.f);
    const float away=touched ? .68f+.42f*variation:.12f+.21f*variation;
    result.exit=glm::normalize(tangent*result.side+outward*away);
    result.push=touched ? std::min(speed,3.8f)*.93f:0;
    result.pace=1.38f+variation*.86f+hurry*(touched ? 1.95f:2.68f);
    result.distance=std::clamp((width-std::abs(lateral)+.48f+variation*.48f)*std::sqrt(1+away*away),.55f,3.1f);
    if (!touched && contact_time>=0.f) {
        // Leave time for the 10 Hz pedestrian step and acceleration. A short
        // warning compresses the wind-up instead of delaying the first step.
        const float slack=contact_time-result.distance/result.pace-.18f;
        result.urgency=std::clamp(1.f-2.4f*slack,0.f,1.f);
        result.prepare=std::clamp(slack*.52f,.018f,.14f+.065f*variation);
        result.pace+=.65f*result.urgency;
        result.alternate=glm::normalize(-tangent*result.side+outward*away);
        result.alternate_distance=std::clamp((width+std::abs(lateral)+.48f+variation*.48f)*std::sqrt(1+away*away),.55f,4.2f);
    }
    result.duration=std::max(result.prepare+result.distance/result.pace+.36f,contact_time+.22f);
    return result;
}
} // namespace vibe::hit
