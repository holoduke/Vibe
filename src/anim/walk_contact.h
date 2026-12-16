#pragma once
#include <algorithm>
#include <cmath>

namespace vibe::anim {
// Animation only. On steep ground the mover can lose its walkable flag
// while still touching the surface. Measure under the collision footprint,
// independent of the smoothed camera and the drawn body's rearward offset.
struct WalkContact {
    float gap = 0.f;
    bool released = false, supported = false, missing = false;

    template<class Height>
    bool grounded(bool contact, bool jump, float vy, float dt, float feet,
                  float radius, Height height) {
        if (contact) { *this = {}; supported=true; return true; }
        // Keep a real flight until physical touchdown. A nearby landing
        // surface must not pull the feet out of a jump on the way down.
        if (released || (jump && vy > 1.f)) { released = true; return false; }
        bool valid=false;
        auto near = [&](float x, float z) {
            float dy = feet - height(x,z);
            valid |= std::isfinite(dy);
            return dy >= -.18f && dy <= .50f;
        };
        // A diagonal edge can support the capsule without crossing either axis.
        const float d = radius * .70710678f;
        if (near(0,0) || near(radius,0) || near(-radius,0) ||
            near(0,radius) || near(0,-radius) ||
            near(d,d) || near(d,-d) || near(-d,d) || near(-d,-d)) {
            supported=true; missing=false;
            gap = 0.f;
            return true;
        }
        if (!valid) {
            if (supported && !missing && !jump && vy > -2.f) { missing=true; return true; }
            released=true;
            return false;
        }
        missing=false;
        // Bridge narrow seams. A fast descent or sustained lack of support
        // hands control back to the existing airborne pose selector.
        gap += std::max(dt,0.f);
        released = vy < -4.f || gap >= .075f;
        return !released;
    }
};

}  // namespace vibe::anim
