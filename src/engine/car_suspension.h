#pragma once
#include "engine/wheel_history.h"
#include <glm/glm.hpp>

namespace vibe::cage_car {
// Independent unequal-length arms in the wheel plane. Each ball joint
// follows its own arc and has a compliant bushing at the inner pivot.
// Integrate the bushing deflections relative to the moving chassis.
struct Wishbone {
    float deflection=0, rate=0;
    float step(float h,float span,float rise,float travel,float force,float mass,float damage) {
        const float reach=std::sqrt(std::max(.0001f,span*span-rise*rise));
        const float y=std::clamp(rise+travel,-.92f*span,.92f*span);
        const float arc=std::sqrt(span*span-y*y)-reach;
        const float intact=1-damage;
        // A failed arm only meets its travel stop. The other links
        // continue to carry the hub until it comes off.
        const float k=410000.f*intact*intact+12000.f;
        const float c=1.35f*std::sqrt(mass*k);
        rate=(mass*rate+h*(force-k*deflection))/(mass+h*(c+h*k));
        const float bound=.02f+damage*.30f*span;
        deflection+=h*rate;
        if (std::abs(deflection)>bound) {
            deflection=std::clamp(deflection,-bound,bound);
            rate=0;
        }
        return intact*arc+deflection-damage*span*.14f;
    }
};

struct Upright {
    Wishbone lower, upper, rack;
    float offset=0, camber=0, steer=0, lateral=0, stroke=0;
    void step(float dt,float travel,float side,float radius,float mass,const WheelHistory& d) {
        const float span=std::clamp(1.34f*radius,.29f,.74f);
        const float knuckle=std::max(.22f,.88f*radius);
        const float joint_mass=std::clamp(.36f*mass,3.f,90.f);
        const float force=side*lateral;
        // Resolve the patch's moment about the knuckle centre at the
        // upper and lower ball joints. Positive x here is outboard.
        const float ratio=radius/knuckle;
        const float a=lower.step(dt,span,-.07f*span,travel,force*(.5f+ratio),joint_mass,d.lower);
        const float b=upper.step(dt,.79f*span,.055f*span,travel,force*(.5f-ratio),joint_mass,d.upper);
        offset=std::clamp(side*(a+b)*.5f,-.254f,.254f);
        camber=side*std::clamp(std::atan2(b-a,knuckle),-.45f,.45f);
        const float rod=rack.step(dt,.94f*span,-.015f*span,travel,.12f*force,.4f*joint_mass,d.rod);
        steer=side*(1-d.rod)*std::clamp((rod-.5f*(a+b))*.50f/span,-.08f,.08f);
        stroke=travel;
        lateral=0;
    }
};

// Fade yaw assistance for a sustained, powered countersteer. A lifted
// throttle or steering back into the turn immediately restores it.
inline float drift_assist(float steer,float rear,float forward,float throttle,float rear_drive) {
    if (steer*rear>=0 || forward<5) return 1;
    return 1-.66f*rear_drive*glm::smoothstep(.20f,.75f,throttle)*
        glm::smoothstep(.06f,.24f,std::abs(rear)/forward)*glm::smoothstep(.015f,.13f,std::abs(steer));
}
}
