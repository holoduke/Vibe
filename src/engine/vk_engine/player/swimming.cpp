// THE PLAYER IN DEEP WATER (2026-12-26): the weapon away while he swims, and what his strokes do to the water - drops, a ring, a wet
// sound where the hand goes in. When he swims and how fast: game/swim.h, player.cpp. The strokes: anim/swim_pose.h, swim_layer.cpp.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/internal.h"
#include "anim/character_animator.h"
#include "engine/audio.h"
#include "engine/world_sound.h"

namespace vibe {

// Every frame, after the keys have chosen a weapon and before anything asks what is held.
void RestSys::swim_hands() {
    static bool put_away = false;
    const bool wet = (eng.player_swimming_ || eng.player_.swim_out.active) && !eng.fly_mode_;
    if (wet) {
        if (!eng.holstered_) { put_away = true; eng.holstered_ = true; }
        if (eng.body_reload_left_ > 0.0f) eng.body_reload_left_ = 0.0f;
        eng.flashlight_on_ = false;
    } else if (put_away) { put_away = false; eng.holstered_ = eng.inventory_.empty(); }
}

// (four places each: a man is wider than a ripple)
glm::vec2 RestSys::swim_surface(glm::vec3 eye, glm::vec3 fwd) const {
    const glm::vec3 r(-fwd.z, 0.0f, fwd.x);
    auto about = [&](float along) {
        float sum = 0.0f;
        for (const glm::vec2 k : { glm::vec2(-0.22f, 0.0f), glm::vec2(0.22f, 0.0f), glm::vec2(0.0f, 0.25f), glm::vec2(0.0f, -0.25f) }) {
            const glm::vec3 p = eye + fwd * (along + k.y) + r * k.x;
            sum += eng.sys<WaterSys>().water_surface_drawn(p.x, p.z);
        }
        return 0.25f * sum;
    };
    const float head = about(-0.15f), feet = about(-1.35f);
    return { head, glm::clamp((head - feet) / 1.2f, -0.6f, 0.6f) };
}

// One stroke of a swimmer drawn with `model`: the hand's place at the surface. `own`: the player himself (near his ears).
void RestSys::swim_stroke(const anim::CharacterAnimator& a, const glm::mat4& model, glm::vec3 velocity, bool own) {
    const anim::swim::State& s = a.swimming();
    if (s.beat.hand < 0 || s.under > 0.35f) return;
    const glm::vec3 lead = glm::vec3(velocity.x, 0.0f, velocity.z) * 0.05f;
    glm::vec3 at = s.beat.hand < 2 ? glm::vec3(model * glm::vec4(s.hand[s.beat.hand], 1.0f)) : 0.5f * (glm::vec3(model * glm::vec4(s.hand[0], 1.0f)) + glm::vec3(model * glm::vec4(s.hand[1], 1.0f)));
    at += lead;
    if (glm::distance(at, eng.player_.eye_position()) > 60.0f || !eng.sys<WaterSys>().water_at(at.x, at.z)) return;
    const bool crawl = s.beat.hand < 2;
    eng.sys<WaterSys>().swim_drops(at, velocity, crawl ? 1.0f : 0.35f);
    if (crawl) eng.sys<WaterSys>().swim_drops(glm::vec3(model * glm::vec4(s.foot[s.beat.hand], 1.0f)), velocity * 0.4f, 0.7f);      // (the feet's kick breaks the surface behind him)
    if (eng.audio_ && eng.world_sound_) {
        at.y = eng.sys<WaterSys>().water_surface_drawn(at.x, at.z);
        // (the splash's own recording, high and short for a hand - each one a little different)
        const float vary = 0.5f + 0.5f * std::sin(float(s.beats) * 2.399f + (crawl ? 0.0f : 1.0f));
        eng.world_sound_->play_effect(ClipID::Splash, at, (crawl ? 0.17f : 0.10f) * (own ? 1.0f : 1.3f) * (0.8f + 0.4f * vary), (crawl ? 1.45f : 1.15f) + 0.25f * vary, 0.0f, crawl ? 5200.0f : 2600.0f);
    }
}

}  // namespace vibe
