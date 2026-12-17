#pragma once

#include "game/injury_motion.h"
#include "game/hit_site.h"

namespace vibe::game {
// Per world slot. Recovery runs on simulation time, including in vehicles.
struct NpcInjury {
    float quiet = 0;
    int hits = 0;
    int damage = 0, limb_damage = 0;
    bool needs_rescue() const { return damage == limb_damage && limb_damage >= 70; }
    unsigned identity = 0;

    InjuryMotion gait{};
    float last_x = 0.f, last_z = 0.f;
    bool tracking = false;

    uint16_t recovery_serial = 0;
    LandingPose landing{};
    bool active() const { return hits || gait.rise.duration>0.f; }
    bool matches(unsigned who) const { return active() && identity == who; }

    void stand(unsigned slot, unsigned look, const Fall& fall, Landing face, float side) {
        *this = {};
        follow(slot,look,fall.cue(face,side,1));
    }

    // Late observers can enter partway through either phase. The elapsed
    // time is based on the replica's render clock, including packet delay.
    void follow(unsigned slot, unsigned look, const RecoveryCue& cue) {
        if (!cue.active()) return;
        if (person(slot,look) && recovery_serial==cue.serial) {
            const float ahead=cue.elapsed-(gait.rise.duration+gait.rise.limp-quiet);
            if (ahead>.11f) tick(ahead);
            return;
        }
        *this = {};
        recovery_serial=cue.serial;
        gait.rise = cue.motion();
        if (!gait.rise.active()) return;
        identity = ((slot+1u)<<8) | look;
        quiet = gait.rise.duration + gait.rise.limp;
        gait.weight = gait.low = 1.f;
        gait.side = cue.right ? 1.f:-1.f;
        gait.site = WoundSite::Leg;
        gait.style = static_cast<unsigned char>((cue.seed>>24)&7);
        gait.build = .93f+.14f*float((cue.seed>>12)&255)/255.f;
        if (cue.elapsed>0) {
            gait.rise.time=std::min(cue.elapsed,gait.rise.duration);
            gait.low=gait.rise.low();
            quiet-=cue.elapsed;
            if (!gait.rise.active()) gait.weight=std::min(1.f,quiet/1.65f);
        }
    }

    bool person(unsigned slot, unsigned look) const { return matches(((slot+1u)<<8) | look); }
    float prone() const { return gait.low*gait.low*(3.f-2.f*gait.low); }

    void travel(float x, float z, float dt) {
        if (tracking) {
            const float dx = x-last_x, dz = z-last_z;
            const float distance = std::sqrt(dx*dx + dz*dz);
            if (distance < .25f + 6.f*dt) {
                gait.phase += distance / gait.stride();
                gait.phase -= std::floor(gait.phase);
            }
        }
        tracking = true;
        last_x = x;
        last_z = z;
    }

    void tick(float dt) {
        if (!active()) return;
        if ((quiet -= dt) <= 0.f) { *this = {}; return; }
        if (gait.rise.active()) {
            gait.rise.time += dt;
            gait.low = gait.rise.low();
            if (gait.rise.progress()>.36f) landing = {};
            if (gait.rise.active()) return;
            dt=gait.rise.time-gait.rise.duration;
            gait.rise.time=gait.rise.duration;
        }
        // Rise onto the good leg before returning to the normal walk.
        const float target = quiet > 1.65f ? 1.f : 0.f;
        gait.weight += std::clamp(target-gait.weight, -dt/1.65f, dt/.32f);
        const float down = hits >= 2 && quiet > 4.1f ? 1.f : 0.f;
        gait.low += std::clamp(down-gait.low, -dt/1.3f, dt/.86f);
        gait.breath += dt*(4.4f/gait.build);
    }

    bool fatal(unsigned who, bool uniformed, float height = 1.f, float lateral = 0.f, bodyhit::Site site = {}) {
        if (identity != who || gait.rise.duration>0.f) *this = {};
        if (site.zone == bodyhit::Zone::None) site = bodyhit::estimate(height,lateral);
        if (!hits) {
            // Stable across body-pool eviction, and shared by peers observing the same event.
            unsigned seed = who * 0x9e3779b9u;
            seed = (seed ^ (seed >> 16)) * 0x85ebca6bu;
            seed ^= seed >> 13;
            gait.style = static_cast<unsigned char>(seed & 7);
            gait.side = std::abs(lateral) < .035f ? (seed & 8 ? 1.f : -1.f) : (lateral > 0.f ? 1.f : -1.f);
            if (site.arm()) gait.style = 5; // guarded upper limb
            gait.site = site.leg() ? WoundSite::Leg :
                        site.zone == bodyhit::Zone::Abdomen ? WoundSite::Middle : WoundSite::Upper;
            gait.build = .91f + .18f*float((seed >> 4) & 255)/255.f;
            gait.phase = float((seed >> 12) & 255)/256.f;
            gait.breath = gait.phase*6.2831853f;
        }
        identity = who;
        quiet = 18.0f;
        if (site.side() && (!hits || (site.leg() && gait.site != WoundSite::Leg)))
            gait.side = float(site.side());
        if (site.leg()) gait.site = WoundSite::Leg;
        ++hits;
        const int loss = site.damage(uniformed);
        damage += loss;
        if (site.limb()) limb_damage += loss;
        return damage >= 100 && !needs_rescue();
    }
};
}
