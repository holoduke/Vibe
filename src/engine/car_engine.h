#pragma once
// THE ENGINE'S HEALTH FROM THE DAMAGE (2026-12-05; the owner: "cars are breaking too quickly ... the engine goes off
// too quickly"). One pure function for vk_engine/car_damage.cpp car_engine_health and its tests (tests/test_recovery.cpp).
//
// What a blow does (engine/car_damage.cpp: the cage is pushed in by (closing speed - 2.5 m/s) x 0.04 m per m/s, over the
// car's toughness) for an idealised head-on hit. The table caps the initial fold at 0.5 m. Severe broad
// impacts above 20 m/s can use the remaining rail travel. Actual intrusion depends on the cage geometry.
//
//   closing      crush    before (2026-11-28)          now
//   20 km/h      0.12 m   88 %                          100 %
//   30 km/h      0.23 m   51 %, smoking                 100 % (the owner: "a 30 km/h front hit must leave it running")
//   40 km/h      0.35 m   16 %, smoking, 40 % power     79 %
//   45 km/h      0.40 m   9 %, barely running           56 %, smoking
//   48 km/h+     0.43 m+  dead                          ...
//   50 km/h      0.46 m   dead                          39 %, smoking
//   55 km/h      0.50 m   dead                          dead
//   60 km/h+     0.50 m   dead                          dead ("a heavy front hit of 60 km/h may stop it")
//
// Blows add up: two at 30 km/h in the same place crush the bay ~0.47 m - it runs (30 %), smoking. A jeep (toughness
// 1.4) keeps running at 60 km/h (0.40 m: 53 %); the truck (2.0) at 80 km/h (57 %).
#include <algorithm>
#include <cmath>

namespace vibe::car_engine {

constexpr float kDead = 0.08f;           // below this it has died (car_engine_power)
constexpr float kSmoke = 0.75f;          // below this the bonnet smokes (car_damage_tick)

inline float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// Metres of intrusion at the block and peak shell displacement (car_engine_damage.h).
inline float health(float bay, float any) {
    return std::clamp(1.0f - 0.60f * smooth(0.26f, 0.47f, bay) - 0.40f * smooth(0.45f, 0.50f, bay) - 0.20f * smooth(0.45f, 0.90f, any), 0.0f, 1.0f);
}
// Local component damage, derived from *relative* displacement of supports.
// A rigid shift of the shell must not rupture a radiator or break a shaft.
struct RunningGear {
    float differential[2]{};
    void axle_twist(int axle,float shear) {
        differential[axle]=std::max(differential[axle],smooth(.18f,.39f,shear));
    }
    float leak=0, coolant=1, heat=0, mounts=0, shaft=0, oil=1, oil_leak=0, gearbox=0;
    float coupling=0, bearing=0;
    void cradle(float side_shift,float stretch,float hose_pull) {
        // Relative motion across the bellhousing. Once the input shaft
        // pulls free, the engine can still run and rev in neutral.
        coupling=std::max(coupling,smooth(.105f,.245f,std::hypot(side_shift,std::max(0.f,stretch))));
        mounts=std::max(mounts,smooth(.12f,.31f,side_shift));
        leak=std::max(leak,smooth(.19f,.38f,hose_pull));
    }
    void strain(float radiator, float mount_shear, float tunnel, float pinch=0) {
        gearbox=std::max(gearbox,smooth(.16f,.34f,pinch));
        leak=std::max(leak,smooth(.24f,.44f,radiator));
        mounts=std::max(mounts,smooth(.13f,.40f,mount_shear));
        oil_leak=std::max(oil_leak,smooth(.26f,.48f,mount_shear));
        shaft=std::max(shaft,smooth(.17f,.43f,tunnel));
    }
    void step(float dt, bool running, float load, float speed) {
        if (dt<=0) return;
        oil=std::max(0.f,oil-dt*oil_leak*(running?.024f:.004f));
        coolant=std::max(0.f,coolant-dt*leak*(running?.037f:.009f));
        const float cooling=std::min(speed/25.f,1.f);
        const float empty=1-smooth(.05f,.60f,coolant);
        const float throttle=std::clamp(load,0.f,1.f);
        const float input=running ? (.008f+.023f*throttle)*empty : 0;
        heat=std::clamp(heat+dt*(input-(.018f+.015f*cooling)*coolant-(running?0.f:.012f)),0.f,1.f);
        // Bearing wear survives cooling. Pressure falls before the sump
        // is dry and a hot engine under load consumes the remaining film.
        if (running) bearing=std::min(1.f,bearing+dt*(.03f+.16f*throttle)*
            (1.f-smooth(.03f,.30f,oil))*(1.f+.65f*heat));
    }
    float transmission(int wheel) const {
        return (1-gearbox)*(1-coupling)*(wheel<2 ? 1.f:1-shaft)*(1-differential[wheel/2]);
    }
    float motor_power() const { return smooth(0.f,.18f,oil)*(1-.32f*mounts)*(1-bearing); }
    float power(float front_drive) const {
        // Only the rear axle depends on the longitudinal prop shaft.
        return motor_power()*(1-gearbox)*(1-coupling)*(1-shaft*(1-std::clamp(front_drive,0.f,1.f)));
    }
};
// The crush of one blow at a closing speed (m/s) - engine/car_damage.cpp's rule, here for the tests' table.
inline float crush_of(float closing, float toughness = 1.0f) { return closing <= 2.5f ? 0.0f : std::min(0.5f, (closing - 2.5f) * 0.04f / std::max(toughness, 0.1f)); }

}  // namespace vibe::car_engine
