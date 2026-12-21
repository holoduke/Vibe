#pragma once
#include "npc/avoid.h"
#include "npc/pedestrian_cue.h"
#include <cstdint>

namespace vibe::npc::social {
// Short-term pedestrian decisions. The itinerary owns the destination.
// Steering remains responsible for collision and mesh constraints.
struct Traits { float patience, sociability, space; };
inline Traits traits(uint32_t id,uint8_t look) {
    uint32_t x=(id+1)*2654435761u+uint32_t(look)*2246822519u;
    x^=x>>16; x*=0x7feb352du; x^=x>>15;
    return {float(x&255)/255.f,float((x>>8)&255)/255.f,float((x>>16)&255)/255.f};
}
struct Encounter {
    int id=-1;
    float first=0, last=0;
    glm::vec2 at{};
};
struct Mind {
    Encounter recent[8];
    float activity_at[6]={-1e4f,-1e4f,-1e4f,-1e4f,-1e4f,-1e4f};
    Cue cue;
    float updated=-10.f;
    int pass_peer=-1, pass_side=0;
    float pass_until=-1.f, bump_until=-1.f;
    float remember(int id,glm::vec2 pos,float now) {
        auto* slot=&recent[0];
        for (auto& e:recent) {
            if (e.id==id) { slot=&e; break; }
            if (e.id<0 || e.last<slot->last) slot=&e;
        }
        if (slot->id!=id || now-slot->last>1.5f || glm::distance(pos,slot->at)>3.f)
            *slot={id,now,now,pos};
        slot->last=now;
        slot->at=pos;
        return now-slot->first;
    }
};

// Score leisure choices only when the previous task finishes. A recent
// visit is less attractive for several minutes. Availability is resolved
// by the existing spot reservations, in descending preference order.
inline float activity_score(const Mind& mind,Traits traits,int option,float now,float variety,
                            float social,float quiet) {
    const float novelty=std::clamp((now-mind.activity_at[option])/180.f,0.f,1.f);
    return .48f*novelty+.38f*variety+.32f*(social*traits.sociability+quiet*traits.space);
}

// Score responses from the same bounded neighbour list as the avoidance
// solver. A brief preference for the current plan ends when its peer leaves.
inline float decide(Mind& mind,Traits style,float now,glm::vec2 p,glm::vec2 wanted,
                    const AvoidNb* neighbours,int count) {
    Cue next;
    next.neighbours=uint8_t(count);
    const float speed=glm::length(wanted);
    const glm::vec2 f= wanted/std::max(speed,.01f), right(-f.y,f.x);
    // With several paths converging, yielding to a single neighbour
    // can stop the entire circle. Let the reciprocal solver share the work.
    int conflicts=0;
    for (int i=0;i<count;++i)
        if (avoid_sweep(p-neighbours[i].p,wanted-neighbours[i].v,.82f)<2.1f) ++conflicts;
    float pace=speed;
    next.score=.48f;
    for (int i=0;i<count;++i) {
        const auto& o=neighbours[i];
        const glm::vec2 d=o.p-p;
        const float forward=glm::dot(f,d), side=glm::dot(right,d);
        const float along=glm::dot(f,o.v), across=glm::dot(right,o.v);
        if (forward<-.8f || glm::dot(d,d)>10.24f) continue;
        const float known=o.player() ? 0.f : mind.remember(o.id,o.p,now);
        auto offer=[&](Intent plan,float score,float target) {
            if (mind.cue.peer==o.id && mind.cue.intent==plan && now-mind.updated<.45f) score+=.09f;
            if (score<=next.score) return;
            next.intent=plan;
            next.peer=int16_t(o.id);
            next.score=score;
            pace=std::clamp(target,0.f,speed);
        };
        const float distance=glm::length(d);
        const float closeness=std::clamp((1.45f-distance)/.65f,0.f,1.f);
        const auto relative=wanted-o.v;
        const float approach=glm::dot(relative,d);
        const float closing=approach/std::max(.05f,distance);
        const bool aligned=along>.4f && std::abs(across)<.32f;
        // A steady neighbour beside us leaves both arms free. For an
        // approaching shoulder, start turning a fraction of a stride early.
        // Keep anticipation below the town's actual contact threshold.
        if (std::abs(side)>.18f) {
            float pressure=closeness;
            if (aligned && closing<.25f)
                pressure=std::min(pressure,std::clamp((.88f-distance)/.20f,0.f,1.f));
            if (forward>0.f && closing>.5f) {
                const float t=std::min(.55f,approach/glm::dot(relative,relative));
                const glm::vec2 near_pass=d-t*relative;
                if (glm::dot(right,near_pass)*side>0.f) {
                    const float fit=std::clamp((1.24f-glm::length(near_pass))/.55f,0.f,1.f);
                    pressure=std::max(pressure,.68f*fit*(1.f-t/.55f));
                }
            }
            if (pressure>std::abs(next.shoulder)) next.shoulder=std::copysign(pressure,side);
        }
        // Relative approach prevents walkers going side by side from flinching.
        if (now>=mind.bump_until && glm::dot(d,d)<.76f*.76f && closing>.55f &&
            std::abs(side)>.08f && closing>std::abs(next.bump)*2.5f)
            next.bump=std::copysign(std::min(1.f,closing/2.5f),side);
        if (o.player()) {
            // A stationary player is not the head of a queue. Pass them
            // immediately. For a crossing from either side, make room to
            // walk behind them instead of racing them to the intersection.
            const float clearance=kPedestrianRadius+o.r+kPlayerSpace;
            if (forward>0.f && closing>0.f && avoid_sweep(-d,wanted-o.v,clearance)<2.1f) {
                if (std::abs(across)>.5f && std::abs(across)>.65f*std::abs(along)) {
                    const float clear=(clearance-side*std::copysign(1.f,across))/std::abs(across);
                    if (clear>0.f) {
                        const float gap=forward-.32f+std::min(0.f,along)*clear;
                        offer(Intent::Yield,1.35f+.1f*closeness,gap/clear);
                    }
                } else offer(Intent::Pass,1.f+.25f*closeness,speed);
            }
            continue;
        }
        if (forward>0.f && forward<1.6f && std::abs(side)<.43f && glm::length(o.v)<.28f &&
            speed<2.1f && speed>.05f && conflicts<=1 && known<1.6f) {
            const float gap=forward-.88f;
            next.queue=std::clamp(1.f-gap/.72f,0.f,1.f);
            offer(gap<.08f ? Intent::Wait : Intent::Follow,1.3f,
                  gap<.08f ? 0.f : std::max(0.f,along)+1.2f*gap);
        }
        // Let the faster walker ease off as they draw ahead. Matching
        // velocity alone leaves a permanent drift between different gaits.
        // Give a current companion room for a step without changing partners.
        const bool paired=mind.cue.intent==Intent::Together && mind.cue.peer==o.id && now-mind.updated<.45f;
        if (!conflicts && aligned && known>.9f && std::abs(forward)<(paired?.85f:.65f) &&
            std::abs(side)>.76f && std::abs(side)<(paired?1.68f:1.55f) &&
            std::abs(speed-along)<(paired?.30f:.24f)) {
            const float adjust=std::clamp(.55f*(along-speed)+.46f*forward,-.18f*speed,0.f);
            offer(Intent::Together,.42f+.22f*style.sociability,speed+adjust);
        }
        if (forward<=0.f) continue;
        const float urgency=std::clamp(1.f-forward/3.2f,0.f,1.f);
        if (aligned && std::abs(side)<.6f && along<speed) {
            const float gap=1.05f+.3f*style.space;
            offer(Intent::Follow,.50f+.24f*style.patience+.23f*urgency,along+.65f*(forward-gap));
            offer(Intent::Pass,.46f+.32f*(speed-along)+.09f*std::min(known,2.f),speed);
        } else if (avoid_sweep(-d,wanted-o.v,.78f)<2.1f) {
            offer(Intent::Pass,.58f+.23f*urgency,speed);
            if (conflicts==1 && side>0.f && across<-.45f)
                offer(Intent::Yield,.72f+.29f*urgency,speed*(.84f-.32f*urgency));
        }
    }
    if (next.bump!=0.f) mind.bump_until=now+.65f;
    if (now>mind.pass_until || next.peer!=mind.pass_peer || next.intent!=Intent::Pass)
        mind.pass_side=0;
    mind.cue=next;
    mind.updated=now;
    return conflicts>1 ? speed : pace;
}
}
