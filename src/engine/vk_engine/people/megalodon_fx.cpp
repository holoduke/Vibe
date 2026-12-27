// WHAT THE MEGALODON DOES TO THE WORLD ROUND IT (2026-12-25; the animal: npc/shark.h kind 2; its body: people/sharks.cpp).
// Called once a frame for the one that is there, on every machine of a session from what that machine sees of it - its
// place, its mood, its jaws - so nothing here goes over the wire:
//   THE FIN     a metre and a half of it over the water: a wake either side, foam where it cuts.
//   THE BREACH  the sea bursts where the head comes out, water pours off it while it hangs in the air, and where it falls
//               the sea is thrown up its whole length; waves run out; the view shakes by how near one is.
//   THE SOUND   a low dread that grows as it comes near, the strike's rush, the crash, the swimmer's own heart (faster the
//               nearer it is). engine/mega_synth.h makes them; missing files are written to assets/sounds on first use.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/audio.h"
#include "engine/cam_shake.h"
#include "engine/gpu_particles.h"
#include "engine/log.h"
#include "engine/mega_synth.h"
#include "engine/world_sound.h"
#include "npc/shark.h"

#include <cstdlib>
#include <filesystem>

namespace vibe {
namespace {
namespace sk = npc::shark;
struct Fx {
    uint32_t id = 0;
    sk::Mood was = sk::Mood::Cruise;
    bool above = false, out = false, clips_tried = false, clips = false;
    float jaw = 0.0f, wake_t = 0.0f, heart_t = 0.0f, near_ = 0.0f, acc[4] = {};
    glm::vec3 pos{0.0f}, vel{0.0f};
    uint32_t dread = 0;
};
Fx& FX() { static Fx f; return f; }

void spray(gpup::Kind kind, uint32_t n, glm::vec3 at, glm::vec3 jit, glm::vec3 vel, float spread, float size, float life, float dense, float sea) {
    if (!n) return;
    gpup::Burst b; b.kind = kind; b.count = n; b.pos = at; b.pos_jit = jit; b.vel = vel; b.vel_jit = spread; b.size = size; b.size_jit = 0.6f;
    b.life = life; b.life_jit = 0.35f; b.color = glm::vec3(0.86f, 0.92f, 0.95f); b.opacity = dense; b.floor_y = sea - 0.05f;
    gpup::emit(b);
}
}  // namespace

// `s` null: there is none (the sound fades and stops).
void SharksSys::megalodon_fx(const npc::shark::Shark* s, float dt) {
    Fx& F = FX();
    if (!s) {
        F.near_ = std::max(0.0f, F.near_ - dt * 0.4f);
        if (F.dread && eng.world_sound_) { if (F.near_ <= 0.0f) { eng.world_sound_->source_stop(F.dread); F.dread = 0; } else eng.world_sound_->source_update(F.dread, F.pos, {}, F.near_, 1.0f); }
        F.id = 0;
        return;
    }
    const float sc = sk::scale_of(*s), sea = s->top;
    const bool fresh = F.id != s->id;
    if (fresh) { F.id = s->id; F.was = s->mood; F.jaw = s->jaw; F.pos = s->pos; F.vel = {}; F.above = F.out = false; }
    if (dt > 1e-4f) F.vel += ((s->pos - F.pos) / dt - F.vel) * std::min(1.0f, dt * 12.0f);
    F.pos = s->pos;
    const glm::vec3 eye = eng.player_.eye_position(), f = sk::fwd3(*s), nose = s->pos + f * sk::kOriginBack * sc;
    const glm::vec2 h = sk::fwd2(s->yaw);
    const glm::vec3 fw(h.x, 0.0f, h.y), right(-h.y, 0.0f, h.x);
    const float d = glm::distance(eye, s->pos);
    const bool lives = sk::alive(*s), under = eye.y < sea + 0.05f;

    // ---- the files
    if (eng.audio_ && !F.clips_tried) {
        F.clips_tried = true; F.clips = true;
        struct C { ClipID id; const char* name; std::vector<int16_t> (*make)(); };
        for (const C& c : { C{ ClipID::MegaDread, "mega_dread", mega_synth::dread }, C{ ClipID::MegaRush, "mega_rush", mega_synth::rush },
                            C{ ClipID::MegaCrash, "mega_crash", mega_synth::crash }, C{ ClipID::MegaHeart, "mega_heart", mega_synth::heart } }) {
            const std::string path = std::string("assets/sounds/") + c.name + ".wav";
            std::error_code ec;
            if (!std::filesystem::exists(path, ec)) river_synth::write_wav(path, c.make());
            if (std::filesystem::exists(path, ec)) eng.audio_->load_clip(c.id, path); else F.clips = false;
        }
    }
    const bool sound = F.clips && eng.audio_ && eng.world_sound_;

    // ---- the fin through the water
    const glm::vec3 fin = s->pos - fw * (0.62f * sc) + glm::vec3(0.0f, sk::kind(s->kind).fin_top * sc * std::cos(s->roll), 0.0f);
    const float fin_out = fin.y - sea;
    if (lives && s->mood != sk::Mood::Breach && fin_out > 0.05f) {
        const float k = std::clamp(s->speed / 6.0f, 0.2f, 1.0f), w = std::clamp(fin_out / 1.5f, 0.0f, 1.0f);
        F.wake_t -= dt;
        if (F.wake_t <= 0.0f) { F.wake_t = 0.55f; eng.sys<WaterSys>().add_water_ripple(fin.x, fin.z, 0.050f * w); }
        const glm::vec3 at(fin.x, sea + 0.04f, fin.z);
        for (int i = 0; i < 2; ++i) {
            const float side = i ? 1.0f : -1.0f;
            spray(gpup::Spray, gpup::take_rate(F.acc[i], 900.0f * k * w, dt), at + fw * 0.7f, glm::vec3(0.12f, 0.03f, 0.12f) + glm::abs(fw) * 0.6f,
                  fw * (s->speed * 0.55f) + right * (side * (0.8f + 1.4f * k)) + glm::vec3(0.0f, 0.8f + 0.9f * k, 0.0f), 0.5f, 0.012f, 0.8f, 0.8f, sea);
        }
    }

    // ---- out of the water, and back into it
    const bool flying = s->mood == sk::Mood::Breach;
    if (flying && !F.out && nose.y > sea) {
        F.out = true;
        const glm::vec3 at = nose - f * std::min((nose.y - sea) / std::max(f.y, 0.3f), 6.0f);
        const glm::vec3 p(at.x, sea, at.z);
        eng.sys<WaterSys>().spawn_water_splash(p, 14.0f);
        spray(gpup::Spray, 9000, p, { 1.8f, 0.2f, 1.8f }, { h.x * 2.0f, 8.0f, h.y * 2.0f }, 5.5f, 0.028f, 3.0f, 0.95f, sea);
        spray(gpup::Spray, 2200, p, { 2.4f, 0.3f, 2.4f }, { 0.0f, 4.5f, 0.0f }, 3.5f, 0.09f, 2.2f, 0.45f, sea);
        eng.view_shake_add(cam_shake::trauma_of_blast(0.7f, d), eye - p, "the megalodon breaks the surface");
        if (sound) eng.world_sound_->play_at(ClipID::MegaCrash, p, 1.2f, 0.03f, 0.0f);
        log::infof("[sharks] the megalodon breaches at (%.0f, %.0f), %.0f m off", p.x, p.z, d);
    }
    if (F.out && s->pos.y > sea - 2.0f) {      // the water pours off it
        for (int i = 0; i < 5; ++i) {
            const glm::vec3 at = s->pos + f * ((1.1f - 0.55f * float(i)) * sc);
            if (at.y < sea + 0.3f) continue;
            spray(gpup::Spray, gpup::take_rate(F.acc[2], 2600.0f, dt), at - glm::vec3(0.0f, 0.5f, 0.0f), { 1.0f, 0.8f, 1.0f }, F.vel * 0.65f, 1.3f, 0.022f, 2.6f, 0.9f, sea);
        }
    }
    if (s->pos.y > sea + 2.5f) F.above = true;
    if (F.above && F.vel.y < 0.0f && s->pos.y < sea + 1.6f) {
        F.above = false;
        for (int i = 0; i < 4; ++i) {          // its whole length comes down
            glm::vec3 p = s->pos + f * ((1.0f - 0.75f * float(i)) * sc); p.y = sea;
            if (i % 2 == 0) eng.sys<WaterSys>().spawn_water_splash(p, 16.0f);
            for (float side : { -1.0f, 1.0f })
                spray(gpup::Spray, 3600, p + right * (side * 1.5f), glm::vec3(0.8f, 0.2f, 0.8f) + glm::abs(fw) * 1.6f, right * (side * 5.5f) + glm::vec3(0.0f, 7.5f, 0.0f), 4.0f, 0.030f, 3.2f, 0.95f, sea);
            spray(gpup::Spray, 1100, p, { 2.6f, 0.3f, 2.6f }, { 0.0f, 5.0f, 0.0f }, 3.5f, 0.10f, 2.6f, 0.45f, sea);
            eng.sys<WaterSys>().add_water_ripple(p.x, p.z, 0.16f);
        }
        eng.view_shake_add(cam_shake::trauma_of_blast(1.1f, d), eye - s->pos, "the megalodon falls back");
        if (sound) eng.world_sound_->play_at(ClipID::MegaCrash, glm::vec3(s->pos.x, sea, s->pos.z), 2.6f, 0.03f, 0.0f);
    }
    if (!flying && s->pos.y < sea - 3.0f) F.out = F.above = false;

    // ---- the strike: water rushing ahead of it
    if (s->mood == sk::Mood::Attack && F.was != sk::Mood::Attack && sound) eng.world_sound_->play_at(ClipID::MegaRush, s->pos, 2.2f, 0.02f, 0.0f);
    // (something that size goes by: the water shoves)
    if (under && lives && d < 26.0f && s->speed > 1.5f)
        cam_shake::hold(eng.view_shake_, cam_shake::trauma_of_rumble(0.05f * std::min(s->speed / 6.0f, 2.0f) * (1.0f - d / 26.0f)));
    if (under && s->mood == sk::Mood::Attack && nose.y < sea)
        spray(gpup::Bubble, gpup::take_rate(F.acc[3], 260.0f, dt), nose, { 0.9f, 0.9f, 0.9f }, F.vel * 0.3f, 0.8f, 0.03f, 3.0f, 0.8f, sea);

    // ---- what one hears
    const float want = lives && d < 140.0f ? std::pow(1.0f - d / 140.0f, 1.6f) * (under ? 1.0f : 0.55f) * (s->mood == sk::Mood::Stalk ? 0.35f : 1.0f) : 0.0f;
    F.near_ += (want - F.near_) * std::min(1.0f, dt * 0.8f);
    if (sound) {
        if (!F.dread && F.near_ > 0.01f) F.dread = eng.world_sound_->source_start(ClipID::MegaDread, { 45.0f, 9000.0f, 220.0f }, true, 0.0f);
        if (F.dread) eng.world_sound_->source_update(F.dread, s->pos, F.vel * 0.3f, 1.5f * F.near_, 1.0f + 0.12f * F.near_);
        const bool swims = eng.player_swimming_ || under;
        F.heart_t -= dt;
        if (swims && lives && d < 75.0f && F.heart_t <= 0.0f) {
            const float fear = s->mood == sk::Mood::Stalk || s->mood == sk::Mood::Attack ? 1.0f : 1.0f - d / 75.0f;
            F.heart_t = glm::mix(1.0f, 0.46f, fear);
            eng.audio_->play_local(ClipID::MegaHeart, 0.25f + 0.55f * fear);
        }
    }
    F.was = s->mood; F.jaw = s->jaw;
}
}  // namespace vibe
