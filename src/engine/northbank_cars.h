#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace vibe::northbank {
// Garage numbers are independent of grid slots. The two special entries
// can take the player's place on a six-car grid without retiring any GT.
constexpr int formula_bay=7, coupe_bay=8;
constexpr float formula_redline = 12000.f;
inline bool is_formula(std::string_view path) {
    return path.substr(path.find_last_of("/\\")+1) == "apex8";
}
inline bool special(int bay) { return bay==formula_bay || bay==coupe_bay; }
inline glm::vec2 garage(int bay) {
    if (special(bay)) return {-44.f+12.f*(bay-formula_bay),28.6f};
    return {-87.f+12.f*(bay<4 ? bay:bay+2),24.f};
}
inline std::string sound_set(const std::string& path) {
    auto kind=path.substr(path.find_last_of("/\\")+1);
    if (kind=="comet27") kind="muscle";
    return "assets/sounds/engines/"+kind+".txt";
}

// On an open wheeler the tyre shoulders carry a side hit before the nose
// or sidepod. The wheels are separate meshes, absent from the body scan.
// Include the shoulder band, leaving the contact patch to the suspension.
inline void tyre_shoulders(std::string_view path, std::vector<glm::vec3>& points,
                           const glm::vec3* wheel, float radius) {
    if (!is_formula(path)) return;
    for (int i=0;i<4;++i) {
        const float side=i%2 ? 1.f:-1.f;
        const float half=i<2 ? .155f:.1875f;
        for (float height:{-.65f,.65f})
            points.push_back(wheel[i]+glm::vec3(side*half,height*radius,0));
    }
}

template<class Tune> void race_tune(Tune& t,bool open) {
    t.mass=open ? 825.f:1325.f;
    t.com_height=open ? .285f:.385f;
    t.front_weight=open ? .455f:.515f;
    t.front_drive=0.f;
    t.rear_engine=open;
    if (open) t.gears={3.08f,2.38f,1.92f,1.60f,1.36f,1.16f,1.00f};
    else t.gears={2.91f,2.13f,1.67f,1.36f,1.14f,.96f};
    t.engine_torque=open ? 450.f:605.f;
    t.engine_max_rpm=open ? formula_redline:8100.f;
    t.engine_idle_rpm=open ? 1950.f:1250.f;
    t.engine_inertia=open ? .115f:.17f;
    t.torque_peak=open ? .73f:.64f;
    // Keep the seven gears' road speeds with the higher-revving V12.
    t.final_drive=open ? 4.54f:3.58f;
    t.shift_time=open ? .054f:.085f;
    t.shift_up_full=open ? .98f:.956f; t.shift_up_easy=.52f;
    t.shift_down_full=.56f; t.shift_down_easy=.26f;
    t.engine_loudness=1.f;
    t.suspension_rest=.17f;
    t.suspension_travel_up=.060f; t.suspension_travel_down=.07f;
    t.suspension_hz=open ? 3.75f:3.12f;
    t.suspension_damping=.69f;
    t.antiroll=open ? 12400.f:14500.f;
    t.max_steer=open ? .405f:.475f;
    t.grip=open ? 1.63f:1.48f;
    t.brake_torque=open ? 3800.f:4700.f;
    t.handbrake_torque=5500.f;
    t.wheel_mass=open ? 14.f:18.f;
    t.downforce=open ? 3.3f:2.4f;
    t.drag=open ? .63f:.56f;
}
} // namespace vibe::northbank
