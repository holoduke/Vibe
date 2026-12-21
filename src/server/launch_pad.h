#pragma once

#include "game/launch_alarm.h"
#include "npc/npc.h"
#include "npc/pad_clearance.h"
#include <fstream>
#include <sstream>

namespace vibe::server {
// A standalone server has the nav files and their collision sidecars, but
// no renderer or flight simulation. Each rocket update refreshes the time
// to all-clear, which also lets the crew return if the sender disconnects.
struct LaunchPad {
    float remaining=0.f;
    void receive(npc::World& world,float stage,float seconds) {
        if (!std::isfinite(seconds) || seconds<0 || (stage!=1 && stage!=2)) return;
        if (stage==1 && seconds>10.f) return;
        remaining=std::max(0.f,launch_alarm::after_liftoff+(stage==1 ? seconds : -seconds));
        auto& pad=world.launch_pad();
        if (remaining<=0) { pad.active=false; return; }
        if (pad.active) return;
        for (const auto& [nav,origin]:world.source().sites) {
            if (!nav.ends_with("launch_site/site.nav")) continue;
            pad.begin(origin);
            std::ifstream file(nav.substr(0,nav.size()-3)+"col");
            for (std::string line;std::getline(file,line);) {
                std::istringstream input(line);
                std::string kind;
                glm::vec3 lo,hi;
                if (input>>kind && kind=="box" && input>>lo.x>>lo.y>>lo.z>>hi.x>>hi.y>>hi.z)
                    pad.block(origin+lo,origin+hi);
            }
            pad.start();
            break;
        }
    }
    void step(npc::World& world,float dt) {
        if (remaining>0 && (remaining-=dt)<=0) world.launch_pad().active=false;
    }
};
} // namespace vibe::server
