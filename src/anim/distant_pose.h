#pragma once
#include "anim/runtime.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>

namespace vibe::anim {
// One cache per animation set. Cache only the unmodified local sample, never
// a character's IK, world transform, body shape, expression or carried items.
class DistantPoseCache {
    struct Slot {
        std::mutex mutex;
        ClipId clip=kNoClip;
        int tick=-1;
        std::vector<Transform> pose;
    };
    std::array<Slot,64> slots_;
public:
    bool sample(const IAnimationRuntime& rt,EvalContext& context,ClipId clip,float t,
                std::vector<Transform>& pose) {
        const int tick=int(std::round(t*30.f));
        const float at=std::clamp(tick/30.f,0.f,std::max(0.f,rt.clip(clip).duration-.001f));
        auto& slot=slots_[(unsigned(clip)*37u+unsigned(tick))%slots_.size()];
        std::unique_lock lock(slot.mutex,std::try_to_lock);
        if (lock && slot.clip==clip && slot.tick==tick && slot.pose.size()==pose.size()) {
            pose=slot.pose;
            return true;
        }
        rt.sample(context,0,clip,at,pose);
        if (lock) {
            slot.pose=pose;
            slot.clip=clip;
            slot.tick=tick;
        }
        return false;
    }
};
}
