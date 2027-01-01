// The player out past a corner, up over a car (game/peek.h): what stands between his eye and what he aims at, asked of the physics and the
// static colliders - one ray while nothing is in the way, a dozen while something is. VIBE_LOG_PEEK=1: each change.
#include "engine/vk_engine/systems/peek.h"

#include <cstdlib>

#include "engine/log.h"
#include "engine/physics_world.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/player_seat.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/rest.h"
#include "game/collision.h"

namespace vibe {

void PeekSys::tick(float dt, bool fires) {
    game::Player& p = eng.player_;
    const bool third = eng.sys<BodySys>().tps_active();
    const glm::vec2 v(p.velocity.x, p.velocity.z);
    const bool can = eng.state_ == State::Playing && eng.physics_ && !eng.fly_mode_ && eng.gun_in_hand() && p.on_ground && !p.vault.active && !eng.player_swimming_ &&
                     eng.jeep_ride_ < 0 && !eng.jeep_driving() && !eng.sys<RestSys>().player_seat().active && !eng.sys<RestSys>().sleep_busy();
    if (!can) { if (p.peek_side != 0.0f || p.peek_rise != 0.0f) { state.want = {}; state.step({}, dt); p.peek_side = state.side; p.peek_rise = state.rise; } else state.clear(); return; }
    game::peek::Want want;
    if ((eng.body_aim_ || fires) && glm::dot(v, v) < game::peek::kStill * game::peek::kStill) {
        // (from where he would be without it)
        const float side = p.peek_side, rise = p.peek_rise;
        p.peek_side = p.peek_rise = 0.0f;
        const glm::vec3 eye = p.eye_position(), fwd = p.forward(), right = p.right();
        p.peek_side = side; p.peek_rise = rise;
        game::peek::Ask q;
        q.first_person = !third;
        q.crouched = p.crouch_factor > 0.6f;
        q.up = (game::Player::kEyeOffsetStand - game::Player::kEyeOffsetCrawl) * p.crouch_factor;
        glm::vec3 at = eye + fwd * 40.0f;
        if (third && eng.tps_ && eng.tps_->on) at = eng.tps_->aim_point;
        q.dist = glm::distance(eye, at);
        const auto free_len = [&](glm::vec3 o, glm::vec3 d, float len) {
            float best = len;
            if (const PhysicsWorld::RayHit h = eng.physics_->raycast_shot(o, d, len); h.hit) best = h.distance;
            const size_t n = std::min(eng.tick_static_count_, eng.tick_aabbs_.size());
            for (size_t i = 0; i < n; ++i)
                if (float t; collision::segment_aabb(o, o + d * best, eng.tick_aabbs_[i].min, eng.tick_aabbs_[i].max, t) && t > 0.0f) best = t * best;
            return best;
        };
        glm::vec3 who;
        const bool someone = !third && eng.sys<InjurySys>().person_aim(eye, fwd, 4.0f, 0.05f, who);      // (in his own view: somebody right before him is no cover)
        if (!someone && q.dist > 0.6f) {
            constexpr float kLook = game::peek::kNear + game::peek::kPast + 0.2f;
            want = game::peek::choose(q, [&](float s, float u) {
                const glm::vec3 o = eye + right * s + glm::vec3(0.0f, u, 0.0f), d = third ? at - o : fwd;
                const float l = third ? glm::length(d) : 1e3f, len = std::min(l, kLook);
                const float f = free_len(o, third ? d / std::max(l, 1e-3f) : fwd, len);
                return f >= len - 1e-3f ? l : f;
            }, [&](float s) { return free_len(eye - glm::vec3(0.0f, 0.15f, 0.0f), right * (s > 0.0f ? 1.0f : -1.0f), 0.6f); });
        }
    }
    const game::peek::Want was = state.want;
    state.step(want, dt);
    p.peek_side = state.side; p.peek_rise = state.rise;
    if (static const bool lg = std::getenv("VIBE_LOG_PEEK") != nullptr; lg && (was.side != state.want.side || was.rise != state.want.rise))      // VIBE_LOG_PEEK=1: each time the player leans out past something or comes up over it
        log::infof("[peek] frame %llu: %.2f m aside, up %.2f (crouched %.2f)", static_cast<unsigned long long>(eng.frame_number_), double(state.want.side), double(state.want.rise), double(p.crouch_factor));
}

float PeekSys::view_roll() const { return 0.30f * game::peek::lean_of(eng.player_.peek_side); }

}  // namespace vibe
