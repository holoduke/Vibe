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

// THE TYRE AND THE WHEEL BETWEEN THE ROAD AND THE SPRING (2026-12-28, the owner: "improve physics, spring behavior"). A wheel here is a ray: its
// spring met the road's every edge at once, and the damper handed it to the body as a buzz of 8 to 25 a second. A real one stands on
// air and weighs 40 kg: it swings on its tyre some 11 times a second, follows a hill and a dip, and swallows what is quicker. `y`: how high
// the wheel's foot stands (world), `v` its speed; road, rate: the ground's height under it and how fast that changes as it rolls.
struct Rolling {
    static constexpr float hop=69.f, loss=.42f, give=.014f;      // rad/s, share of critical, m a tyre gives either way
    float y=0, v=0; bool set=false;
    void step(float road,float rate,float dt) {
        if (!set || std::abs(road-y)>.045f) { y=road; v=rate; set=true; return; }      // (a kerb, a landing: met as before)
        v=(v+dt*(hop*hop*(road-y)+2.f*loss*hop*rate))/(1.f+dt*(2.f*loss*hop+dt*hop*hop));
        y+=dt*v;
        if (std::abs(y-road)>give) { y=road+std::clamp(y-road,-give,give); v=rate; }
    }
};

// What a damper gives of its full resistance at a piston speed (m/s; below 0: compression). Slow movements - the body's own - have all of it;
// over a bump the valves open; from 1 m/s on (a kerb, a landing) it closes up again.
inline float valve_share(float rate) {
    const float a=std::abs(rate);
    return 1.f-(rate<0.f ? .50f:.26f)*glm::smoothstep(.05f,.28f,a)*(1.f-glm::smoothstep(.8f,2.0f,a));
}

struct Upright {
    Wishbone lower, upper, rack;
    float offset=0, camber=0, steer=0, lateral=0, stroke=0;
    float swing=0, swing_rate=0, drop=0;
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
        // A wheel with one failed ball joint hangs from the surviving
        // arm. The ground takes up the slack on compression. The upright
        // can swing under side load before it reaches the wheel well.
        const float free=glm::smoothstep(.76f,1.f,std::max(d.lower,d.upper));
        if (free>0 || swing!=0) {
            const float unloaded=1.f-glm::smoothstep(-.19f*radius,.17f*radius,travel);
            const float cant=d.fold_angle(1.f);
            const float hinge=-cant/(cant>0.f ? .84f:.98f);
            const float target=std::clamp(hinge*(.12f+.45f*unloaded)+
                free*.18f*std::clamp(force/(mass*18.f+1.f),-1.f,1.f),-.65f*free,.65f*free);
            swing_rate=(swing_rate+dt*155.f*(target-swing))/(1.f+dt*(6.5f+155.f*dt));
            swing=std::clamp(swing+dt*swing_rate,-.72f,.72f);
            // Drop shortens the measured spring on the next step. Applying
            // full slack instantly can then switch between hanging and
            // compressed every step, even with a stationary chassis.
            // The road picks the wheel up immediately. Let it fall back
            // toward the available slack over several suspension steps.
            const float slack=.36f*radius*free*unloaded;
            drop=slack<=drop ? slack : drop+(slack-drop)*dt/(.025f+dt);
            offset+=side*.28f*radius*std::sin(swing);
            camber+=side*swing;
        } else drop=0.f;
        stroke=travel;
        lateral=0;
    }
};

// Fade yaw assistance for a sustained, powered countersteer. A lifted
// throttle or steering back into the turn immediately restores it.
inline float drift_assist(float steer,float rear,float forward,float throttle,float rear_drive) {
    if (steer*rear>=0 || forward<5) return 1;
    // Let the driver balance a power slide. Restore damping if the
    // sideslip grows beyond the controllable part of the slide.
    const float catch_spin=glm::smoothstep(.38f,.76f,std::abs(rear)/forward);
    return 1-.66f*rear_drive*(1.f-catch_spin)*glm::smoothstep(.20f,.75f,throttle)*
        glm::smoothstep(.06f,.24f,std::abs(rear)/forward)*glm::smoothstep(.015f,.13f,std::abs(steer));
}
}
