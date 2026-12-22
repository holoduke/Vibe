#pragma once
#include "sports_kit.h"
#include "fishing_rig.h"

namespace vibe::sports_pose {
template<class Draw>
inline void draw_fishing(const Kit& kit,const Gear& gear,const Gear& old,
                         const mat4& model,const mat4& prev,Draw& draw) {
    FishingRig now(gear),before(old);
    auto piece=[&](Kit::Part part,const mat4& a,const mat4& b){draw(part,model*a,prev*b);};
    for (auto part:{kit.cork,kit.reel}) piece(part,gear.hand[1],old.hand[1]);
    piece(kit.blank,FishingRig::span(now.handle,now.knob,.009f),
                    FishingRig::span(before.handle,before.knob,.009f));
    for (int i=0;i<4;++i) {
        float r=.013f-.0025f*i;
        piece(kit.blank,FishingRig::span(now.shaft[i],now.shaft[i+1],r),
                        FishingRig::span(before.shaft[i],before.shaft[i+1],r));
    }
    for (int i=0;i<3;++i)
        piece(kit.line,FishingRig::span(now.line[i],now.line[i+1],.0024f),
                       FishingRig::span(before.line[i],before.line[i+1],.0024f));
    for (auto part:{kit.float_tip,kit.float_base}) piece(part,now.bobber,before.bobber);
    if (now.caught)
        for (auto part:{kit.scales,kit.back}) piece(part,now.fish,before.caught?before.fish:now.fish);
}
} // namespace vibe::sports_pose
