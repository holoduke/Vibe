#pragma once
#include "npc/combat_ai.h"

namespace vibe::npc::combat {

// Shared by the host's officers for one update. Keep destinations distinct
// without asking for a path for every candidate. Only accepted legs are used.
struct OfficerRoutes {
    std::vector<glm::vec3> goals;
    struct Group { uint32_t player; unsigned count; };
    std::vector<Group> groups;
    int probes=0;
    void begin() { goals.clear(); groups.clear(); probes=12; }
    unsigned slot(uint32_t player) {
        for (auto& g:groups) if (g.player==player) return g.count++;
        groups.push_back({player,1});
        return 0;
    }
    bool available(glm::vec3 p) const {
        for (auto q:goals) if (glm::dot(p-q,p-q)<2.25f) return false;
        return true;
    }
};

struct OfficerMotion {
    enum class Mode { Advance, Guard };
    Mode mode=Mode::Guard;
    glm::vec3 goal{}, anchor{};
    float wait=0.f, remaining=0.f;
    unsigned leg=0;
    uint32_t focus=0;
    bool moving=false;

    void stop(float delay) { moving=false; wait=delay; remaining=0.f; }
    void blocked() { stop(.85f); }

    // Choreograph short runs in open areas. The normal state machine owns
    // authored cover, pursuit, search and returning to duty.
    template<class Walkable>
    void update(Order& order,const Sense& sense,bool at_cover,unsigned id,float dt,
                OfficerRoutes& routes,Walkable walkable,uint32_t player=0) {
        if (!sense.hostile || !order.fight) { *this={}; return; }
        if (!sense.sees || order.st!=State::Fire || at_cover || order.crouch) {
            stop(.2f+.07f*float(id%5));
            return;
        }
        if (focus!=player) { *this={}; focus=player; }
        const unsigned slot=routes.slot(player);
        const glm::vec3 delta=sense.target-sense.me;
        const glm::vec2 flat(delta.x,delta.z);
        const float distance=glm::length(flat);
        if (distance<1.f) { stop(.4f); return; }
        if (moving) {
            remaining-=dt;
            const auto d=goal-sense.me;
            if (d.x*d.x+d.z*d.z<.45f*.45f || remaining<=0.f ||
                glm::distance(anchor,sense.target)>4.f || !routes.available(goal)) {
                stop(.32f+.11f*float((id+leg)%6));
            }
        }
        if (!moving) {
            wait-=dt;
            if (wait>0.f || routes.probes<=0) return;
            // Each pair gets different beats. Vary the arc with player
            // position and alternate its direction on the next run.
            const unsigned beat=id+leg++;
            // Alternate the cast per player, keeping a role for two runs.
            // Close to the player everyone makes space to avoid overlapping.
            const bool advance=((slot+((leg-1)/2))&1u)==0;
            mode=distance>7.f && advance ? Mode::Advance : Mode::Guard;
            const glm::vec3 forward(flat.x/distance,0,flat.y/distance);
            const glm::vec3 side(-forward.z,0,forward.x);
            const float across=(beat&1u ? -1.f : 1.f)*(3.f+.55f*float((id+leg*3)%5));
            const float radial=mode==Mode::Advance ? std::min(distance-6.f,3.8f) :
                               std::clamp(distance-9.f,-2.5f,0.f);
            for (float scale:{1.f,-1.f,.55f}) {
                const auto p=sense.me+forward*radial+side*(across*scale);
                if (!routes.available(p) || routes.probes<=0) continue;
                --routes.probes;
                if (!walkable(sense.me,p)) continue;
                goal=p;
                anchor=sense.target;
                remaining=2.6f;
                moving=true;
                break;
            }
            if (!moving) { stop(.7f+.1f*float(id%5)); return; }
        }
        order.go=goal;
        order.move=true;
        order.speed=kRunV;
        routes.goals.push_back(goal);
    }
};
} // namespace vibe::npc::combat
