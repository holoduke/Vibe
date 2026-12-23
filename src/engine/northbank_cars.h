#pragma once
#include "engine/car_paint.h"
#include "npc/car_kinds.h"
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace vibe::northbank {
// Bay IDs stay with the parked vehicle, even when the grid is reordered.
constexpr int course_bay=6, formula_bay=7, coupe_bay=8, apron_bay=9;
struct Entry {
    bool formula;
    int number;
    glm::vec3 paint, stripe;
    glm::vec2 parking;
    bool nose_out=false;
    const char* model() const { return formula ? "assets/apex8" : "assets/comet27"; }
};
inline const Entry entries[] = {
    // Comet GTs on the apron, followed by race control in yellow.
    {false,12,{.81f,.82f,.83f},   {.035f,.25f,.94f}, {-87,24}},
    {false,24,{.025f,.14f,.72f},  {.12f,.93f,1.f},  {-75,24}},
    {false,36,{.81f,.028f,.014f}, {.99f,.85f,.68f}, {-63,24}},
    {false,45,{.98f,.57f,.017f},  {.79f,.04f,.012f},{-51,24}},
    {false,56,{.012f,.45f,.34f},  {.96f,.72f,.08f}, {-15,24}},
    {false,69,{.31f,.06f,.56f},   {1.f,.17f,.51f},  { -3,24}},
    {false,99,{1.f,.92f,.025f},   {.015f,.02f,.03f},{  9,24}},
    // The works cars in 06 and 07, then the remaining Apex single-seaters.
    {true,  8,{.008f,.63f,.50f},  {.71f,.98f,.012f},{-44,28.6f},true},
    {false,27,{.87f,.91f,.96f},   {1.f,.115f,.008f},{-32,28.6f},true},
    {true,  4,{.94f,.19f,.018f},  {.05f,.82f,1.f},  {-39,24}},
    {true,  2,{.09f,.18f,.86f},   {1.f,.66f,.02f},  {-78,30},true},
    {true,  3,{.75f,.025f,.05f},  {1.f,.91f,.7f},   {-66,30},true},
    {true,  5,{.85f,.89f,.96f},   {1.f,.06f,.22f},  {-54,30},true},
    {true,  6,{.14f,.035f,.32f},  {.16f,.92f,.98f}, {-18,30},true}
};
constexpr int bay_count=int(std::size(entries));
inline bool entrant(int bay) { return bay>=0 && bay<bay_count && bay!=course_bay; }
inline int body_finish(int bay) {
    if (bay==0) return car_paint::satin;
    if (bay>=1 && bay<=course_bay && bay!=2) return car_paint::metallic;
    return car_paint::solid;
}
inline glm::vec2 garage(int bay) { return entries[bay].parking; }
inline float garage_yaw(int bay) { return entries[bay].nose_out ? 0.f:1.57079633f; }

// Six starters and one dedicated course car. Keep the two works entries
// in slot three and retain the original GT slots for the other choices.
inline std::array<int,7> field(int bay) {
    if (entrant(bay) && entries[bay].formula)
        return {10,11,formula_bay,apron_bay,12,13,course_bay};
    return {0,1,bay==coupe_bay ? coupe_bay:2,3,4,5,course_bay};
}
constexpr float formula_redline = 12000.f;
constexpr float gt_redline = 8100.f;
inline bool is_formula(std::string_view path) {
    return path.substr(path.find_last_of("/\\")+1) == "apex8";
}
inline std::string sound_set(const std::string& path) {
    auto kind=path.substr(path.find_last_of("/\\")+1);
    // The five road variants share their base engines and live scripts.
    if (const int model=npc::road_model(kind); model>=0)
        kind=npc::kCarKind[npc::car_wire_kind(model)].dir;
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
    t.engine_max_rpm=open ? formula_redline:gt_redline;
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
