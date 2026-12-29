// CARS PUT WHERE A FILM WANTS THEM (2026-12-29; the owner: "Add more crash scenes ... quick action shots"). The crashes are the
// game's own - the cage, the glass, the loose wheels, the breakable things by the road - and here a car is only set on its way:
//   VIBE_FILM_CARS="<car>:<x>,<z>,<heading>;..."             the players' car of that number stands there (heading: degrees, 0 north, 90 east)
//   VIBE_FILM_THROW="<frame>:<x>,<z>,<heading>,<km/h>[,<m>[,<slide>[,<roll>[,<lift>]]]];..."
//       at that frame the driven car, as new, is set down there and driven that way at that speed for <m> metres (12), its nose
//       <slide> degrees off its way; then it is let go, with <roll> m/s up under its left side (over to its right; less than 0: to its left)
//       and <lift> m/s up under the whole of it.
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/physics_world.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/state/car_damage.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/terrain.h"
#include "engine/log.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace vibe {

bool film_car_at(int car, float& x, float& z, float& yaw) {
    static const char* env = std::getenv("VIBE_FILM_CARS");      // VIBE_FILM_CARS="<car>:<x>,<z>,<heading>;...": a film's cars, each where the scene wants it (degrees, 0 north, 90 east)
    for (const char* c = env; c && *c;) {
        int i = -1; float px = 0.0f, pz = 0.0f, deg = 0.0f;
        if (std::sscanf(c, "%d:%f,%f,%f", &i, &px, &pz, &deg) == 4 && i == car) { x = px; z = pz; yaw = -glm::radians(deg); return true; }
        c = std::strchr(c, ';'); if (c) ++c;
    }
    return false;
}

void VulkanEngine::Sys<CarCrashSysTag>::film_throw(JeepState& me) {
    static const char* env = std::getenv("VIBE_FILM_THROW");      // VIBE_FILM_THROW="<frame>:<x>,<z>,<heading>,<km/h>[,<m>[,<slide>[,<roll>[,<lift>]]]];...": the driven car set down there as new and driven that way for so many metres, then let go (a film's crash)
    if (!env) return;
    struct Throw { int frame = 0; float x = 0, z = 0, deg = 0, kmh = 0, run = 12.0f, slide = 0, roll = 0, lift = 0; };
    static std::vector<Throw> all = [] {
        std::vector<Throw> v;
        for (const char* c = env; c && *c;) {
            Throw t;
            if (std::sscanf(c, "%d:%f,%f,%f,%f,%f,%f,%f,%f", &t.frame, &t.x, &t.z, &t.deg, &t.kmh, &t.run, &t.slide, &t.roll, &t.lift) >= 5) v.push_back(t);
            c = std::strchr(c, ';'); if (c) ++c;
        }
        return v;
    }();
    static size_t next = 0;
    static bool on = false;
    static Throw t;
    if (next < all.size() && int(eng.frame_number_) >= all[next].frame) {
        t = all[next++]; on = true;
        car_damage_reset(me);
        if (eng.cdmg_) {
            if (auto* C = eng.cdmg_->car(me, false); C && C->model) {
                std::vector<float> rest; for (const auto& b : C->model->cage.beams) rest.push_back(b.rest);
                eng.physics_->vehicle_set_cage_shape(rest, C->model->cage.rest);
            }
            eng.cdmg_->blow_skip = 3;
        }
        for (int w = 0; w < 4; ++w) eng.physics_->vehicle_wheel_off(w, false);
        eng.physics_->vehicle_teleport(glm::vec3(t.x, world_ground_height(t.x, t.z, eng.rt_.water_level, 9) + 0.45f, t.z), -glm::radians(t.deg + t.slide));
        eng.physics_->vehicle_state(me.st);
        me.body_prev = me.st.body; me.patch_valid = false; me.patch_centre = glm::vec2(1e9f); me.obst_centre = glm::vec2(1e9f);
        log::infof("[film] frame %d: the car (%s) thrown from (%.1f, %.1f), heading %.0f, %.0f km/h", int(eng.frame_number_), me.dir.c_str(), double(t.x), double(t.z), double(t.deg), double(t.kmh));
    }
    if (!on) return;
    const float a = glm::radians(t.deg);
    const glm::vec3 way(std::sin(a), 0.0f, -std::cos(a)), v(me.st.velocity.x, 0.0f, me.st.velocity.z);
    if (glm::dot(glm::vec3(me.st.body[3]) - glm::vec3(t.x, 0.0f, t.z), way) < t.run) {
        eng.physics_->vehicle_push((way * (t.kmh / 3.6f) - v) * me.tune.mass);
        return;
    }
    on = false;
    if (t.roll == 0.0f && t.lift == 0.0f) return;
    float hw, z0, z1; me.body_box(hw, z0, z1);
    const glm::vec3 side = glm::vec3(me.st.body[0]) * (t.roll > 0.0f ? -hw : hw);
    const glm::vec3 mid(me.st.body * glm::vec4(0.0f, 0.4f, 0.5f * (z0 + z1), 1.0f));
    eng.physics_->vehicle_impulse(glm::vec3(0.0f, me.tune.mass * std::abs(t.roll), 0.0f), mid + side);
    eng.physics_->vehicle_push(glm::vec3(0.0f, me.tune.mass * t.lift, 0.0f));
    eng.cdmg_->blow_skip = 3;
}

}  // namespace vibe
