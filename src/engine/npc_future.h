#pragma once
// AN NPC'S WAY AHEAD FOR ITS BODY (2026-12-11, agent "npcturn"; docs/ARCHITECTURE.md "Turning corners", the animation's
// half). The NPC world's walk-ahead slot (npc/walk_ahead.h) turned into the motion matcher's request (anim/future_path.h).
//
//   lag   World::walk_ahead's: how far the drawn view is behind the world's last step (0 .. kStep)
//   age   seconds between the step the slot was written at and that last step (a walker far off is stepped less often;
//         World::step_count() - 1 - WalkStop::step steps: the slot is written before the step's count goes up)
//   The samples' t = 0 is then (lag - age) seconds after the drawn moment.
// False (use anim::future_from_motion): no samples, or a slot older than kMaxAge - somebody who stopped following a plan.
// Header only: the engine (npc_world.cpp) and the unit tests (tests/anim/test_future.cpp) use the same code.
#include "anim/future_path.h"
#include "npc/walk_ahead.h"

#include <algorithm>
#include <cmath>

namespace vibe::npcfuture {

constexpr float kMaxAge = 0.8f;

// An in-place walk assumes a level floor. Check a short step on each
// side of the root before handing the feet back to the motion matcher.
// Also watch the drawn height on decks whose collision surface is coarse.
struct WalkSurface {
    glm::vec3 previous{};
    float delay=0.f;
    int settle=0;
    bool valid=false;

    template<class Floor>
    bool update(glm::vec3 feet, float yaw, float dt, Floor floor) {
        delay-=dt;
        if (delay>0.f) return settle>0;
        delay=.18f;
        const glm::vec2 step(.43f*std::sin(yaw),-.43f*std::cos(yaw));
        const auto rise=[&](glm::vec2 d) {
            const float h=floor(feet.x+d.x,feet.z+d.y)-feet.y;
            return std::abs(h)<.5f ? h : 0.f;
        };
        const float front=rise(step), back=rise(-step);
        bool uneven=std::abs(front-back)>.13f;
        const glm::vec2 delta(feet.x-previous.x,feet.z-previous.z);
        const float travel=glm::length(delta);
        if (!valid || travel>.45f) previous=feet;
        else if (travel>.16f) {
            const float height=std::abs(feet.y-previous.y);
            // A boardwalk can drop 10 cm at a single collision seam.
            // Accumulate smaller changes over most of a step.
            uneven|=height>.105f && height>.24f*travel && height<.45f;
            if (travel>.28f || height>.105f) previous=feet;
        }
        valid=true;
        // A short flat patch within a flight must not restart the loop.
        // Confirm the landing before the usual straight-walk timer starts.
        settle=uneven ? 3 : std::max(0,settle-1);
        return settle>0;
    }
};

inline anim::PathAhead path_of(const npc::WalkAhead& wa, const npc::WalkStop& ws) {
    anim::PathAhead p;
    p.n = std::min<int>(wa.n, std::min<int>(6, anim::kPathAheadMax));
    for (int i = 0; i < p.n; ++i) { p.t[i] = wa.t[i]; p.pos[i] = wa.pos[i]; p.dir[i] = wa.dir[i]; p.speed[i] = wa.speed[i]; }
    p.stop = ws.stop;
    p.stop_pos = ws.pos;
    p.stop_dir = ws.dir;
    p.stop_in = ws.stop ? ws.in : -1.0f;
    return p;
}

inline bool from_walk(const npc::WalkAhead& wa, const npc::WalkStop& ws, float lag, float age, const anim::MotionNow& now,
                      const float* horizons, anim::Future& out) {
    if (wa.n == 0 || age > kMaxAge || age < 0.0f) return false;
    out = anim::future_from_path(path_of(wa, ws), lag - age, now, horizons);
    return true;
}

}  // namespace vibe::npcfuture
