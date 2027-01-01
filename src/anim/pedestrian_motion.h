#pragma once
#include "anim/types.h"
#include <algorithm>
#include <cmath>

namespace vibe::anim {

// Signed ankle separation in model space. Mirroring the walk exchanges
// the feet. The derivative distinguishes the two halves of a stride.
struct WalkCycle {
    static constexpr int count=192;
    int clip=-1;
    float duration=0;
    glm::vec2 feet[count]{}; // right minus left, fore/aft and height
    glm::vec2 sway[count]{}; // how far each step swings the root aside (+ right, m) and round (+ right, rad): motion_db.h StepSway
    float wide=0;            // how far apart the feet come down, m

    glm::vec2 sway_at(float time) const {
        const float u=std::max(0.f,time/std::max(duration,1e-3f))*count;
        const int i=int(u);
        return glm::mix(sway[i%count],sway[(i+1)%count],u-float(i));
    }

    float entry(glm::vec2 previous, float velocity, bool mirror, float rate, float dt) const {
        const float side=mirror ? -1.f : 1.f;
        float best=1e9f;
        int index=0;
        for (int i=0;i<count;++i) {
            const auto delta=side*feet[i]-previous;
            const float tangent=feet[(i+1)%count].x-feet[(i+count-1)%count].x;
            const float speed=side*tangent*(.5f*count*rate/duration);
            const float error=std::clamp(speed-velocity,-5.f,5.f);
            const float score=delta.x*delta.x+3.f*delta.y*delta.y+.0025f*error*error;
            if (score<best) { best=score; index=i; }
        }
        // The match describes the last displayed frame. Advance one tick.
        return std::fmod(index*(duration/count)+rate*dt,duration);
    }
};

// The unarmed walking pose lifts the eyes more than the running pose.
// Cross the gait boundary on actual speed, including interrupted starts.
inline float pedestrian_pitch(float speed, float upright=.26f) {
    const float walk=upright*(.56f+.44f*std::clamp(speed/1.35f,0.f,1.f));
    return glm::mix(walk,.12f,glm::smoothstep(1.45f,3.15f,speed));
}

// Short, interruptible movements laid over either source of walking.
// The simulation controls speed. These curves never translate the root.
struct PedestrianMotion {
    enum class Pace { Rest, Walk, Run };
    enum class Move { None, Start, Push, Check, Stop };
    Pace pace=Pace::Rest;
    Move move=Move::None;
    float speed=-1.f, age=0.f, side=0.f;
    bool anticipated=false;
    glm::vec3 body{}, body_v{}; // compression (m), weight transfer (m), chest pitch (rad)
    glm::vec3 arms{}, arms_v{}; // elbow bend, opposing swing, opening (rad)

    void update(float current, float stop_in, float support, float dt) {
        if (speed<0.f) {
            speed=current;
            pace=speed>2.25f ? Pace::Run : speed>.2f ? Pace::Walk : Pace::Rest;
            return;
        }
        if (dt<=0.f) return;
        speed+=(current-speed)*(1.f-std::exp(-dt/.048f));
        const auto next=speed>(pace==Pace::Run ? 1.87f : 2.32f) ? Pace::Run :
            speed>(pace==Pace::Rest ? .36f : .12f) ? Pace::Walk : Pace::Rest;
        const bool arriving=stop_in>=0.f && stop_in<.62f && pace==Pace::Walk;
        if (stop_in<0.f || stop_in>.8f) anticipated=false;
        Move start=Move::None;
        if (next!=pace) {
            if (next==Pace::Run) start=Move::Push;
            else if (next==Pace::Rest) {
                if (move!=Move::Stop && !anticipated) start=Move::Stop;
            } else start=pace==Pace::Run ? Move::Check : Move::Start;
            pace=next;
        } else if (arriving && !anticipated && speed>.22f) {
            start=Move::Stop;
            anticipated=true;
        }
        if (start!=Move::None) {
            // Keep the current offsets and their velocities on a reversal.
            move=start;
            side=support;
            age=0.f;
        }
        if (move==Move::None) return;
        age+=dt;
        const auto pulse=[&](float begin,float peak,float end) {
            return glm::smoothstep(begin,peak,age)*(1.f-glm::smoothstep(peak,end,age));
        };
        glm::vec3 trunk{},hands{};
        switch (move) {
        case Move::Start: {
            // Load one leg, then open the stride and let the other arm lead.
            // (over the 1.15 s a start takes: npc/walk_path.h setting_off; half of it before)
            const float load=pulse(0,.13f,.46f), step=pulse(.06f,.36f,1.05f);
            trunk={.023f*load,side*.025f*load,-.105f*step};
            hands={.10f*step,.145f*step,.052f*load};
            break;
        }
        case Move::Push: {
            // A deeper push off the ground. Elbows fold into the run.
            const float drive=pulse(0,.15f,.52f), fold=pulse(.035f,.19f,.6f);
            trunk={.026f*pulse(0,.075f,.25f),side*.014f*drive,-.096f*drive};
            hands={.26f*fold,.16f*drive,.035f*fold};
            break;
        }
        case Move::Check: {
            // Check the forward momentum and open the arms for balance.
            const float catch_step=pulse(0,.12f,.4f), release=pulse(.1f,.26f,.64f);
            trunk={.026f*catch_step,side*.018f*catch_step,.072f*catch_step-.034f*release};
            hands={.13f*catch_step,-.12f*release,.095f*release};
            break;
        }
        case Move::Stop: {
            // Brace on the final step, then settle over the leading heel.
            const float brace=pulse(0,.22f,.60f), settle=pulse(.30f,.62f,1.15f);
            trunk={.023f*settle,side*.022f*settle,.044f*brace-.066f*settle};
            hands={.14f*brace,-.12f*brace,.070f*settle};
            break;
        }
        default: break;
        }
        spring_to(body,body_v,trunk,.04f,dt);
        spring_to(arms,arms_v,hands,.052f,dt);
        if (age>1.3f) {
            move=Move::None;
            body=body_v=arms=arms_v={};
        }
    }
};

}  // namespace vibe::anim
