#pragma once
#include "engine/car_runout.h"
#include "engine/wheel_history.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::cage_car {

// Bind each mount to the two neighbouring lower rails. The same
// interpolation reconstructs the mount on a car outside the solver.
struct Pickup {
    int a, b;
    float t;
};
inline Pickup pickup(const glm::vec3* rest,int stations,glm::vec3 wheel) {
    int s=0;
    while (s+2<stations && rest[4*(s+1)].z<=wheel.z) ++s;
    const int next=std::min(s+1,stations-1);
    const int side=wheel.x<0 ? 0:1;
    const float z0=rest[4*s].z, span=rest[4*next].z-z0;
    return {4*s+side,4*next+side,span>0 ? std::clamp((wheel.z-z0)/span,0.f,1.f):0.f};
}
inline float pickup_strain(glm::vec3 shear,float radius) {
    return glm::smoothstep(.38f,.84f,glm::length(shear)/std::max(.15f,radius));
}
inline glm::vec3 rail_shift(glm::vec3 offset,float damage) {
    const float fold=damage*std::min(.28f,.08f/std::max(.01f,glm::length(offset)));
    return (.25f+fold)*offset;
}

// Horizontal travel of a bent knuckle in the vehicle frame. The spring
// and damper carry vertical loading without an instantaneous height jump.
inline glm::vec3 hub_shift(glm::vec3 bend,float radius) {
    return glm::vec3(bend.x,0,bend.z)*(.30f*radius);
}

// Normalised damage at a single hub. Common motion of both pickups
// cancels before loading a spring, damper or steering joint.
struct Corner : WheelHistory {
    float spring=0,damper=0,tie=0,rim=0,brake=0;
    // Disc temperature in Celsius. Integrate the rotational work
    // actually removed by the brake, excluding rolling resistance. A locked
    // wheel heats the tread, not the stationary disc.
    float brake_factor() const { return 1.f-.48f*glm::smoothstep(410.f,710.f,disc); }
    float bind_torque(float load,float radius) const {
        // A collapsed upright can leave the disc rubbing even after a hose
        // fails. This torque always opposes rotation and is limited by load.
        return .15f*load*radius*glm::smoothstep(.42f,.98f,rim)*std::max(brake,lower);
    }
    // A folded arch bears harder on the shoulder in bump and as the tyre
    // turns across the opening. The contact unloads as the tyre collapses.
    float arch_torque(float contact,float load,float radius,float bump,float steer) const {
        if (contact<=0) return 0.f;
        const float pinch=std::clamp(contact*(1.f+.6f*std::clamp(bump,-1.f,1.f)+.5f*std::abs(steer)),0.f,1.f);
        return .14f*load*radius*pinch*pinch*(1.f-.7f*deflation());
    }
    static float spin_work(float inertia,float before,float after) {
        return .5f*inertia*std::max(0.f,before*before-after*after);
    }
    void brake_heat(float dt,float speed,float inertia,float before,float after,float share,float capacity) {
        const float work=spin_work(inertia,before,after)*std::clamp(share,0.f,1.f);
        const float cooling=dt*(.006f+.00054f*std::abs(speed));
        disc=std::clamp(24.f+(disc-24.f)*std::max(0.f,1.f-cooling)+work/std::max(1000.f,capacity),24.f,970.f);
    }
    float toe=0,toe_rate=0;
    bool seeded=false;
    void seed(const WheelHistory& history) {
        if (seeded) return;
        seeded=true;
        if (history.valid() && history.changed()) {
            // set_shape can already have folded this corner. A tyre
            // sample may predate the final crush or round a joint down.
            const WheelHistory from_body=*this;
            static_cast<WheelHistory&>(*this)=history;
            lower=std::max(lower,from_body.lower);
            upper=std::max(upper,from_body.upper);
            strut=std::max(strut,from_body.strut);
            rod=std::max(rod,from_body.rod);
            failures|=from_body.failures;
            tie=std::max(tie,rod);
            damper=std::max(damper,strut);
        }
    }

    // A direct blow can bend the knuckle before the arch deforms. Integrate
    // normal work over a short impact in units of static wheel load times
    // radius. A parked squeeze and wheelspin alone cannot build up damage.
    glm::vec3 pulse{0}, bend{0};
    float severity=0;
    glm::vec3 before_hit{0};
    // Work transferred from a static contact close to the uncushioned
    // part of this wheel. Hits on the roof or opposite side do not load it.
    static float arch_work(glm::vec3 local,float radius,float work) {
        if (radius<=0 || work<=0) return 0.f;
        const glm::vec3 r=local/(radius*glm::vec3(.93f,1.34f,1.48f));
        return work*.24f*(1.f-glm::smoothstep(.35f,1.f,glm::length(r)));
    }
    float remaining=0;
    void end_strike() {
        remaining=0;
        pulse=glm::vec3(0);
    }
    void unload(float h) {
        if (remaining<=0) return;
        remaining-=h;
        if (remaining<=0) { end_strike(); return; }
        pulse*=std::max(0.f,1.f-14.f*h);
    }
    void strike(glm::vec3 inward,float work,float closing,float load,float radius) {
        if (work<=0 || closing<=2 || load<=0 || radius<=0) return;
        // All solver contacts within a blow share the same starting bend.
        // Only a quiet interval lets another impact load the weakened hub.
        if (remaining<=0) before_hit=bend;
        remaining=.14f;
        pulse+=inward*(work*glm::smoothstep(2.f,6.f,closing)/std::max(50.f,load*radius));
        // A fore-aft strike has to drive through the tread first. A side
        // blow goes directly through the sidewall and steering joint.
        const auto demand=pulse*glm::vec3(1.f,.72f,.80f);
        const float q=glm::length(demand);
        const float damage=glm::smoothstep(.32f,2.4f,q);
        if (damage<=0 || severity>=1.f) return;
        if (before_hit==glm::vec3(0)) {
            if (damage>severity) restore(demand*(damage/q));
            return;
        }
        // Yield a fraction of the remaining travel. An opposing strike can
        // weaken the joint but cannot straighten it or flip the wheel across
        // the arch. A crosswise strike can divert the original bend.
        const float base=glm::length(before_hit);
        const float added=(1.f-base)*damage;
        if (base+added<=severity) return;
        const auto axis=before_hit/base;
        auto dir=demand/q;
        dir-=axis*std::min(0.f,glm::dot(axis,dir));
        restore(glm::normalize(before_hit+added*dir)*(base+added));
    }
    void restore(glm::vec3 permanent) {
        const float length=glm::length(permanent);
        const float damage=std::min(1.f,length);
        if (damage<=severity) return;
        severity=damage;
        bend=length>1.f ? permanent/length:permanent;
        tie=std::max(tie,glm::smoothstep(.26f,.96f,damage));
        rim=std::max(rim,Runout::severity(damage));
        damper=std::max(damper,std::min(1.f,.48f*damage+.6f*std::abs(bend.y)));
        spring=std::max(spring,glm::smoothstep(.32f,.92f,std::abs(bend.y)));
        brake=std::max(brake,.72f*glm::smoothstep(.64f,1.f,damage));
        load_links(bend);
    }

    void strain(glm::vec3 displacement,float radius) {
        const auto d=glm::abs(displacement)/std::max(.15f,radius);
        const float side=std::sqrt(d.x*d.x+.55f*d.z*d.z);
        tie=std::max(tie,glm::smoothstep(.41f,.76f,side));
        damper=std::max(damper,glm::smoothstep(.34f,.78f,d.y+.32f*side));
        spring=std::max(spring,glm::smoothstep(.45f,.84f,d.y+.21f*side));
        rim=std::max(rim,glm::smoothstep(.50f,.82f,side));
        brake=std::max(brake,glm::smoothstep(.64f,.84f,side+.12f*d.y));
        load_links(displacement/std::max(.15f,radius));
    }

    // Separate travel limits at the ball joints, rack, damper and CV.
    // Side loads bend the steering arm, fore-aft loads pull a wishbone,
    // vertical intrusion buckles the strut. Broken links never heal on rebound.
    void load_links(glm::vec3 travel) {
        const auto d=glm::abs(travel);
        lower=std::max(lower,glm::smoothstep(.33f,.92f,d.z+.65f*d.x));
        upper=std::max(upper,glm::smoothstep(.39f,.94f,d.x+.44f*d.y));
        rod=std::max(rod,glm::smoothstep(.31f,.80f,d.x+.38f*d.z));
        strut=std::max(strut,glm::smoothstep(.41f,.91f,d.y+.27f*d.x));
        if (d.x+.60f*d.z>.84f || lower>=1) failures|=shaft;
        if (d.z+.72f*d.y+.50f*d.x>.89f || upper>=1) failures|=hose;
        tie=std::max(tie,rod);
        damper=std::max(damper,strut);
    }

    void hydraulics(float dt,float pedal) {
        if (failures & hose) fluid=std::max(0.f,fluid-dt*(.08f+.76f*pedal));
    }

    // The remaining damper capacity decays with work at the hard stop.
    // Scale the energy budget by the weight and travel of this corner.
    void bottom_out(float work,float nominal_load,float travel,float radius) {
        if (work<=0) return;
        const float budget=std::max(50.f,nominal_load*(travel+.4f*radius));
        strut=1.f-(1.f-strut)*std::exp(-work/budget);
    }

    // Heat is generated by dissipated slip work, never by wheel rpm alone.
    // More rubber on a high-load tyre gives it greater thermal capacity.
    void advance(float dt,float work,float nominal_load,float speed,bool punctured,float inflation=1.f,
                 float lean=0,float load_ratio=0,float rub_work=0) {
        const float per_load=std::clamp(work/std::max(500.f,nominal_load),0.f,80.f*dt);
        const float flex=std::min(70.f,std::abs(speed))*std::clamp(load_ratio,0.f,2.f)*dt;
        // Arch friction heats the outer band. Its work follows wheel spin
        // even in the air, and is zero for a locked wheel sliding on the road.
        const float abrasion=std::max(0.f,rub_work)/std::max(500.f,nominal_load);
        const float rubbing=.65f*abrasion;
        const float heat=.29f*per_load+.013f*flex;
        const float bias=std::clamp(lean*6.f,-.62f,.62f);
        const float crown=std::clamp((pressure-1.f)*.95f,-.28f,.22f);
        const float diffusion=std::min(1.f,dt*.095f);
        inner=std::clamp(inner*(1-diffusion)+heat*(bias-crown)-rubbing,-60.f,60.f);
        outer=std::clamp(outer*(1-diffusion)-heat*(bias+crown)+2.f*rubbing,-60.f,60.f);
        const float transfer=(tread-carcass)*.027f*dt;
        carcass=std::clamp(carcass+.45f*transfer+.004f*flex-(carcass-24)*.003f*dt,24.f,235.f);
        tread=std::clamp(tread+heat+rubbing-transfer-(tread-24.f)*dt*(.009f+.00055f*std::abs(speed)),24.f,235.f);
        const float peak=std::max({band(0),band(1),band(2)});
        wear=std::min(1.f,wear+per_load*(.000065f+.00016f*glm::smoothstep(95.f,175.f,peak))
            +flex*(.000003f+.000017f*std::abs(bias))+.016f*abrasion);
        // The surface owner clears a puncture when a wheel is repaired.
        // Only a failure generated by the tyre itself needs a local latch.
        if (wear>=1.f || rim>.95f || (wear>.78f && tread>199.f && std::abs(speed)>18.f))
            failures|=burst;
        const float target=(punctured || (failures & burst)) ? 0.f :
            std::min(1.2f,inflation+.18f*glm::smoothstep(32.f,112.f,.7f*carcass+.3f*tread));
        pressure+=std::clamp(target-pressure,-5.72f*dt,.25f*dt);
    }
    float traction() const {
        const float warm=glm::smoothstep(50.f,80.f,tread);
        const float fade=glm::smoothstep(100.f,185.f,.55f*tread+.45f*std::max({band(0),band(1),band(2)}));
        const float rubber=1.f+.035f*warm-.31f*fade-.23f*glm::smoothstep(.05f,1.f,wear);
        return rubber*(1.f-.36f*std::max(0.f,1.f-pressure)-.19f*deflation()-.085f*std::max(0.f,pressure-1.f));
    }
    // A disconnected tie rod allows the knuckle to trail the local
    // direction of motion. Clamp both the stop and the speed of rotation.
    void caster(float dt,float lateral,float forward) {
        if (tie==0) return;
        const float target=std::clamp(std::atan2(lateral,std::abs(forward)+1.f),-.56f,.56f)*tie;
        toe_rate+=dt*(88.f*(target-toe)-13.f*toe_rate);
        toe=std::clamp(toe+dt*toe_rate,-.56f,.56f);
    }
};
}
