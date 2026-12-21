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
    // Heat is excess temperature. A hot engine pulls torque before the
    // head suffers permanent damage. Only return irreversible health loss
    // to the car so lifting off can still save a partly drained system.
    float step(float dt, bool running, float load, float speed, float health=1.f, float driven_revs=0.f) {
        if (dt<=0) return health;
        running=running && health>=kDead;
        const float throttle=running ? std::clamp(load,0.f,1.f):0.f;
        const float oil0=oil, coolant0=coolant, heat0=heat;
        oil=std::max(0.f,oil-dt*oil_leak*(running ? .016f+.008f*throttle:.004f));
        const float drain=leak*(running ? .022f+.015f*throttle:.009f);
        coolant=std::max(0.f,coolant-dt*drain);
        // Integrate the remaining cooling capacity only until the
        // radiator empties. This also handles a long parked save interval.
        const float wet_time=drain>0 ? std::min(dt,coolant0/drain):dt;
        const float capacity=wet_time*(coolant0+coolant)*.5f;
        const float air=std::clamp(std::abs(speed)/25.f,0.f,1.f);
        const float empty=1-smooth(.05f,.60f,.5f*(coolant0+coolant));
        // Closed-throttle overrun cuts combustion heat as the wheels
        // drive the engine above idle. Keep some heat from friction.
        const float overrun=smooth(.18f,.35f,driven_revs)*smooth(3.f,10.f,std::abs(speed))*
                            (1.f-smooth(.02f,.12f,throttle));
        const float input=running ? (.006f-.004f*overrun+.025f*throttle)*empty:-.012f;
        heat=std::clamp(heat+dt*input-(.018f+.030f*air)*capacity,0.f,1.f);
        if (running) {
            const float hot=.5f*(heat0+heat);
            health-=dt*(.012f+.040f*throttle)*smooth(.68f,.96f,hot);
            // A starved bearing keeps its wear even after the engine cools.
            bearing=std::min(1.f,bearing+dt*(.03f+.16f*throttle)*
                (1.f-smooth(.03f,.30f,.5f*(oil0+oil)))*(1.f+.65f*hot));
        }
        // A parked sump can drain, but an engine at rest cannot seize.
        if (bearing>=1.f || (running && (heat>=1.f || oil<=0))) return 0.f;
        return std::max(0.f,health);
    }
    struct Alert { const char* label=nullptr; bool urgent=false; };
    Alert alert() const {
        if (oil<.30f) return {"LOW OIL PRESSURE",true};
        if (heat>=.68f) return {"OVERHEATING",true};
        if (heat>=.30f) return {"ENGINE HOT",false};
        if (oil_leak>.02f) return {"OIL LEAK",false};
        if (coolant<.30f) return {"LOW COOLANT",false};
        if (leak>.02f) return {"COOLANT LEAK",false};
        return {};
    }
    float repair_need() const {
        return std::max({leak,oil_leak,1-coolant,1-oil,bearing,coupling,mounts,shaft,gearbox,
                         differential[0],differential[1]});
    }
    float transmission(int wheel) const {
        return (1-gearbox)*(1-coupling)*(wheel<2 ? 1.f:1-shaft)*(1-differential[wheel/2]);
    }
    float motor_power() const {
        return smooth(0.f,.18f,oil)*(1-.32f*mounts)*(1-bearing)*(1-.55f*smooth(.30f,.95f,heat));
    }
    float power(float front_drive) const {
        // Only the rear axle depends on the longitudinal prop shaft.
        return motor_power()*(1-gearbox)*(1-coupling)*(1-shaft*(1-std::clamp(front_drive,0.f,1.f)));
    }
};
// The crush of one blow at a closing speed (m/s) - engine/car_damage.cpp's rule, here for the tests' table.
inline float crush_of(float closing, float toughness = 1.0f) { return closing <= 2.5f ? 0.0f : std::min(0.5f, (closing - 2.5f) * 0.04f / std::max(toughness, 0.1f)); }

}  // namespace vibe::car_engine
