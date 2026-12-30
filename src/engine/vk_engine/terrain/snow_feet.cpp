// The snow round the feet (engine/snow_feet.h, engine/snow_depth.h): how deep it lies at a place, and what the legs of the people near by
// press out of it this frame. The legs come from the poses as they are drawn (people/people_caps.cpp), the marks go with the other bodies'
// to the tracks' picture (terrain/grass_trail.cpp).
#include "engine/vk_engine.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/gpu_particles.h"
#include "engine/highway.h"
#include "engine/snow_depth.h"

#include <cmath>
#include <unordered_map>

namespace vibe {

float GroundSys::snow_at(float x, float z, float ground) const {
    if (!eng.env_ || eng.env_->snow < 0.01f) return 0.0f;
    const float over = eng.rt_.water_enabled ? ground - eng.rt_.water_level : 1e3f;
    float d = snow_depth::lying(eng.env_->snow, x, z, over, highway::ready() ? highway::distance(x, z) : 1e9f);
    if (d > 0.0f && !eng.castle_road_.empty()) d *= glm::smoothstep(0.1f, 0.9f, eng.castle_road_.distance(x, z) - eng.castle_road_.half_width);
    return d;
}

// What is kept of somebody from frame to frame: his legs, and how high the snow clings to them (m over the sole).
struct Walker { snow_feet::Legs legs; uint64_t frame = 0; float deep = 0.0f, cling = 0.0f, spill[2]{}; };

// A leg on its way through deep snow throws some of it up before it: clods that roll off, and powder. By what it pushes aside, so a
// slow step spills little and a run throws it knee-high.
static void spill(const snow_feet::Legs& now, const snow_feet::Legs& was, Walker& w, float top, float dt) {
    for (int l = 0; l < 2; ++l) {
        const glm::vec3 a = now.j[l][1], d = a - was.j[l][1];
        const float in = top - (a.y - 0.09f), way = glm::length(glm::vec2(d.x, d.z));
        if (in < 0.05f || way > snow_feet::kJump) continue;
        w.spill[l] += way * std::min(in, 0.45f);
        if (w.spill[l] < 0.030f) continue;
        w.spill[l] = 0.0f;
        const glm::vec3 v = d / std::max(dt, 1e-3f);
        const float speed = glm::length(glm::vec2(v.x, v.z)), run = glm::smoothstep(1.5f, 7.0f, speed);
        const glm::vec3 fw = glm::vec3(v.x, 0.0f, v.z) / std::max(speed, 0.1f);
        gpup::Burst c; c.kind = gpup::Debris; c.count = uint32_t(2 + int(3 * run));
        c.pos = glm::vec3(a.x, top + 0.015f, a.z) + fw * 0.10f; c.pos_jit = glm::vec3(0.08f, 0.015f, 0.08f);
        c.vel = fw * (0.30f * speed) + glm::vec3(0.0f, 0.55f + 1.1f * run, 0.0f); c.vel_jit = 0.35f + 0.5f * run;
        c.size = 0.008f; c.size_jit = 0.6f; c.life = 1.6f; c.life_jit = 0.4f; c.color = glm::vec3(0.88f, 0.92f, 0.97f); c.floor_y = top;
        gpup::emit(c);
        if (run < 0.15f) continue;      // (walking slowly it only rolls off)
        gpup::Burst p; p.kind = gpup::Dust; p.count = uint32_t(2 + int(3 * run));
        p.pos = c.pos; p.pos_jit = glm::vec3(0.10f, 0.03f, 0.10f);
        p.vel = fw * (0.35f * speed) + glm::vec3(0.0f, 0.30f + 0.6f * run, 0.0f); p.vel_jit = 0.25f + 0.35f * run;
        p.size = 0.045f + 0.04f * run; p.size_jit = 0.5f; p.life = 0.6f + 0.5f * run; p.life_jit = 0.4f;
        p.color = glm::vec3(0.86f, 0.90f, 0.95f); p.opacity = 0.08f + 0.12f * run; p.floor_y = top - 0.05f;      // (many of them at one place: thin each)
        gpup::emit(p);
    }
}
static std::unordered_map<uint32_t, Walker> g_walkers;

float GroundSys::snow_on_legs(uint32_t who) const {
    const auto it = g_walkers.find(who);
    return it == g_walkers.end() ? 0.0f : it->second.cling;
}

void GroundSys::snow_feet_marks(std::vector<glm::vec4>& out, size_t most, float dt, const std::function<bool(float, float, float)>& hard) {
    auto& before = g_walkers;
    // what falls settles on people's hair and shoulders in half a minute, and is gone from them a minute after it stopped
    const float fall = eng.env_ && eng.env_->snow > 0.05f ? glm::clamp(eng.env_->snowfall * 1.5f, 0.0f, 1.0f) : 0.0f;
    snow_settled += (fall - snow_settled) * (1.0f - std::exp(-dt / (fall > snow_settled ? 25.0f : 40.0f)));
    if (!eng.env_ || eng.env_->snow < 0.05f) { before.clear(); return; }
    const auto snow = [&](float x, float z) {
        const float g = eng.sys<CarGroundSys>().people_ground(x, z), d = snow_at(x, z, g);
        return snow_feet::Snow{ g + d, d };
    };
    for (const snow_feet::Legs& l : legs) {
        if (out.size() + 16 > most) break;
        auto [it, fresh] = before.try_emplace(l.who, Walker{ l });
        Walker& w = it->second;
        const bool known = !fresh && w.frame + 4 > eng.frame_number_;
        std::vector<glm::vec4>& marks = scratch_marks;
        marks.clear();
        if (snow_feet::press(l, w.legs, known, snow, marks)) {
            const snow_feet::Legs was = w.legs;
            w.legs = l;
            const glm::vec3 a = 0.5f * (l.j[0][1] + l.j[1][1]);
            const float g = eng.sys<CarGroundSys>().people_ground(a.x, a.z);
            w.deep = marks.empty() || hard(a.x, a.z, g) ? 0.0f : snow_at(a.x, a.z, g);
            if (known && w.deep > 0.12f && gpup::on() && glm::distance(a, eng.current_frame_view_.eye_pos) < 30.0f && eng.env_->ws.melt < 0.15f) spill(l, was, w, g + w.deep, dt);
        }
        if (w.deep > 0.0f) out.insert(out.end(), marks.begin(), marks.end());
        w.frame = eng.frame_number_;
        w.cling += (w.deep - w.cling) * (1.0f - std::exp(-dt / (w.deep > w.cling ? 0.8f : 18.0f)));      // (on at the first steps, off again in half a minute)
    }
    if (before.size() > 200) std::erase_if(before, [&](const auto& b) { return b.second.frame + 600 < eng.frame_number_; });
}

}  // namespace vibe
