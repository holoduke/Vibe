#pragma once
#include <algorithm>
#include <cmath>
#include <glm/vec3.hpp>

namespace vibe::garage {
inline constexpr char place[] = "south_garage";
enum class Phase { Away, Approach, Park, Service, Complete };

// The package origin is the centre of the painted bay. The one visit
// belongs to the local driver and cannot carry over to another vehicle.
struct Visit {
    const void* vehicle = nullptr;
    Phase phase = Phase::Away;
    float elapsed = 0.f;
    static constexpr float seconds = 4.f;

    bool step(const void* car, glm::vec3 local, float up, float axis, float speed, float pedal, float dt) {
        const float x=std::abs(local.x), z=std::abs(local.z);
        if (!car || x>24.f || z>4.5f || std::abs(local.y)>1.1f || up<.8f) {
            *this={};
            return false;
        }
        // Once clear of the doorway, let the driver follow the return
        // lane without prompting them to park again on the way out.
        if (x>=9.f && local.x*axis>0.f) { *this={}; return false; }
        if (vehicle!=car) { *this={}; vehicle=car; }
        if (phase==Phase::Complete && x<9.f && z<4.f) return false;
        if (x>2.6f || z>1.55f || std::abs(axis)<.9f) {
            phase=Phase::Approach;
            elapsed=0;
        } else if (speed>.35f || std::abs(pedal)>.075f) {
            phase=Phase::Park;
            elapsed=0;
        } else {
            phase=Phase::Service;
            elapsed+=std::clamp(dt,0.f,.1f);
            if (elapsed>=seconds) {
                phase=Phase::Complete;
                return true;
            }
        }
        return false;
    }

    const char* message() const {
        switch (phase) {
        case Phase::Approach: return "Line up inside the yellow bay";
        case Phase::Park: return "Stop and release the accelerator";
        case Phase::Service:
            if (elapsed<1.4f) return "Repairing engine and suspension";
            if (elapsed<2.6f) return "Fitting wheels and tyres";
            return "Restoring bodywork and glass";
        case Phase::Complete: return "Repairs complete. Drive straight out";
        default: return "";
        }
    }
};
} // namespace vibe::garage
