#pragma once

#include "engine/cage_car.h"
#include "engine/car_impact_pulse.h"
#include "engine/vehicle_pose.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace vibe::cage_car {

// The last physics interval belongs to the car, not to the borrowed
// field entry. Preserve it across frames with zero steps and replace
// it before every step, including the last of a multi-step frame.
struct RaceMotion {
    PhysVehicleState before{};
    bool valid = false;

    void capture(const Car& car) {
        before.body = car.pose();
        for (int w = 0; w < 4; ++w) {
            before.wheel[w] = car.wheel(w).xf;
            before.rolling_scale[w] = car.rolling_scale(w);
        }
        valid = true;
    }
    void present(PhysVehicleState& current, float fraction, bool jumped) {
        if (jumped) valid = false;
        if (valid) vehicle_pose::interpolate(current, before, fraction);
    }
};

// Borrow the race cars for one frame. The player's world has the scene
// queries, each rival keeps its track grid, guardrails and input state.
// Accumulate the material contacts across all fixed ticks before drawing.
struct RaceField {
    // Locally simulated competitors use this owner in the vehicle list.
    static constexpr uint32_t local_owner=0x7ACE0000u;
    static constexpr size_t capacity=Car::kMaxGroup;
    struct Entry {
        const void* owner=nullptr;
        Car* car=nullptr;
        World* world=nullptr;
        RaceMotion* motion=nullptr;
        std::vector<car_skin::Dent> dents;
    };
    struct Impact {
        glm::vec3 point{},normal{},local_a{},local_b{};
        float strongest=0,slip=0,impulse=0,depth=0,closing=0;
        float delta_v=0;
        bool bang=false, debris=false, caution=false, severe=false;
    };
private:
    struct Contact {
        const void* a=nullptr;
        const void* b=nullptr;
        ImpactPulse pulse;
    } contact[capacity][capacity]{};
public:
    Entry entries[capacity];
    Impact impacts[capacity][capacity]{};
    size_t count=0;
    unsigned ticks=0, coupled=0;

    void begin(const void* player) {
        count=1;
        ticks=coupled=0;
        entries[0].owner=player;
        entries[0].dents.clear();
    }
    bool contains(const void* owner) const {
        for (size_t i=0;i<count;++i) if (entries[i].owner==owner) return true;
        return false;
    }
    bool add(const void* owner,Car& car,World& world,RaceMotion* motion=nullptr) {
        if (!owner || count>=capacity || contains(owner)) return false;
        for (size_t i=1;i<count;++i) if (entries[i].car==&car) return false;
        auto& e=entries[count];
        e.owner=owner; e.car=&car; e.world=&world; e.motion=motion; e.dents.clear();
        for (size_t i=0;i<count;++i) impacts[i][count]={};
        ++count;
        return true;
    }
    void step(float dt,Car& player,World& scene) {
        if (dt<=0 || !count) return;
        entries[0].car=&player;
        entries[0].world=&scene;
        ++ticks;
        // Only cars close enough to meet share a substep rate. Include
        // the swept distance and transitively join a queue of touching cars.
        size_t component[capacity];
        float radius[capacity]{};
        glm::vec3 speed[capacity];
        for (size_t i=0;i<count;++i) {
            const auto& c=*entries[i].car;
            if (entries[i].motion) entries[i].motion->capture(c);
            component[i]=i;
            speed[i]=c.velocity();
            for (const auto& p:c.params().nodes)
                radius[i]=std::max(radius[i],glm::dot(p,p));
            radius[i]=std::sqrt(radius[i])+.65f;
            for (size_t j=0;j<i;++j) {
                auto& event=contact[j][i];
                if (event.a!=entries[j].owner || event.b!=entries[i].owner)
                    event={entries[j].owner,entries[i].owner,{}};
                event.pulse.advance(dt);
                const auto d=c.com()-entries[j].car->com();
                const float reach=radius[i]+radius[j]+dt*glm::length(speed[i]-speed[j]);
                if (glm::dot(d,d)>reach*reach) continue;
                const size_t a=component[i],b=component[j];
                for (size_t k=0;k<=i;++k)
                    if (component[k]==std::max(a,b)) component[k]=std::min(a,b);
            }
        }
        for (size_t root=0;root<count;++root) if (component[root]==root) {
            Car* cars[capacity];
            World* worlds[capacity];
            size_t index[capacity],n=0;
            for (size_t i=root;i<count;++i) if (component[i]==root) {
                index[n]=i;
                cars[n]=entries[i].car;
                worlds[n++]=entries[i].world;
            }
            if (n==1) { cars[0]->step(dt,*worlds[0]); continue; }
            ++coupled;
            glm::vec3 centre[capacity],spin[capacity];
            for (size_t i=0;i<n;++i) {
                centre[i]=cars[i]->com();
                spin[i]=cars[i]->angular_velocity();
            }
            const auto stats=Car::step_group(dt,cars,worlds,n);
            for (size_t i=0;i<n;++i) {
                auto& e=entries[index[i]];
                for (const auto& dent:cars[i]->skin().fresh) car_skin::record(e.dents,dent);
                for (size_t j=i+1;j<n;++j) {
                    const auto& s=stats.edge[i][j];
                    auto& hit=impacts[index[i]][index[j]];
                    hit.depth=std::max(hit.depth,s.penetration);
                    hit.impulse+=s.impulse;
                    if (s.strongest<=0) continue;
                    const auto velocity=[&](size_t k) {
                        return speed[index[k]]+glm::cross(spin[k],s.point-centre[k]);
                    };
                    const float closing=glm::dot(velocity(i)-velocity(j),s.normal);
                    const auto event=contact[index[i]][index[j]].pulse.load(closing,s.transfer,
                        cars[i]->params().d.mass,cars[j]->params().d.mass);
                    hit.delta_v=std::max(hit.delta_v,event.delta_v);
                    hit.closing=std::max(hit.closing,event.closing);
                    hit.bang|=event.bang; hit.debris|=event.debris;
                    hit.caution|=event.caution; hit.severe|=event.severe;
                    if (s.strongest<=hit.strongest) continue;
                    hit.strongest=s.strongest;
                    hit.normal=s.normal; hit.point=s.point;
                    hit.local_a=s.skin_a; hit.local_b=s.skin_b;
                    hit.slip=s.slip;
                }
            }
        }
        entries[0].car=nullptr;
        entries[0].world=nullptr;
    }
};

} // namespace vibe::cage_car

// (who makes one: the level's race, RaceGameSys::prepare_race_field - engine/vk_engine/systems/race_game.h)
