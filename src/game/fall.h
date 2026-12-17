#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::game {

// Game tuning, in m/s and seconds. Use speeds before contact with the road,
// not a single solver impulse (the latter varies with the physics tick).
enum class FallOutcome : unsigned char { Walk, Brace, Limp, Aid };
enum class Landing : unsigned char { Front, Side, Back };

struct GetUp {
    float time = 0, duration = 0, limp = 0;
    Landing landing = Landing::Front;
    FallOutcome outcome = FallOutcome::Walk;
    bool active() const { return time < duration; }
    float progress() const { return active() ? time/duration : 1.f; }
    float low() const { return std::clamp((.88f-progress())/.52f,0.f,1.f); }
};

// One compact description for the entire return to walking. The host chooses
// the pose and limb once, regardless of how the local ragdoll bounced.
struct RecoveryCue {
    uint32_t seed=0;
    float elapsed=0;
    uint16_t serial=0;
    Landing face=Landing::Front;
    FallOutcome result=FallOutcome::Walk;
    bool right=false;

    GetUp motion() const {
        const float vary = float((seed>>16)&255u)/255.f;
        float duration = result==FallOutcome::Limp ? 2.85f : result==FallOutcome::Brace ? 2.1f : 1.55f;
        duration += .43f*vary + (face==Landing::Back ? .46f : face==Landing::Side ? .21f : 0.f);
        return {0,result==FallOutcome::Aid ? 0.f : duration,
                result==FallOutcome::Limp ? 10.f + 13.f*vary : 0.f,face,result};
    }
    bool active() const {
        if (!serial || face>Landing::Back || result>=FallOutcome::Aid || !(elapsed>=0)) return false;
        const auto rise=motion();
        return elapsed<rise.duration+rise.limp;
    }
};

struct Fall {
    float launch = 0, drop = 0, later_speed = 0, still = 0;
    unsigned seed = 0;

    static Fall begin(unsigned who, float speed) {
        unsigned h = (who ^ unsigned(speed*8.f))*0x9e3779b9u;
        h = (h ^ (h>>16))*0x85ebca6bu;
        return {speed,0,0,0,h^(h>>13)};
    }
    FallOutcome outcome() const {
        const float load = std::max(launch,later_speed*.87f) + std::max(0.f,drop-5.2f)*.82f;
        const float tolerance = float(seed&255u)/255.f;
        if (drop>7.6f || load>9.6f+tolerance) return FallOutcome::Aid;
        if (load>5.85f+tolerance) return FallOutcome::Limp;
        return load>4.6f+tolerance*.65f ? FallOutcome::Brace : FallOutcome::Walk;
    }
    bool sample(float dt, float age, float vertical, float speed, bool grounded, bool clear) {
        drop = std::max(drop,-vertical);
        if (age>.45f) later_speed=std::max(later_speed,speed);
        // No credit for time spent sliding, floating, pinned or under traffic.
        if (!grounded || !clear || speed>.55f) still = 0;
        else still += std::clamp(dt,0.f,.1f);
        const auto result=outcome();
        const float pause = result==FallOutcome::Limp ? 1.65f : result==FallOutcome::Brace ? .85f : .45f;
        return result!=FallOutcome::Aid && still>=pause + .5f*float((seed>>8)&255u)/255.f;
    }
    RecoveryCue cue(Landing face, float side, uint16_t serial) const {
        return {seed,0,serial,face,outcome(),side>0};
    }
    GetUp motion(Landing face) const { return cue(face,1,1).motion(); }
};
} // namespace vibe::game
