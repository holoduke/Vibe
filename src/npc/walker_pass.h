#pragma once

#include "npc/vehicle_space.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <span>

namespace vibe::npc {

// A lane-relative target for the existing wheelbase steering. Distances are
// measured along the road, so slowing down also slows the change of heading.
struct WalkerPass {
    static constexpr float shift_rate = 1.65f;

    struct Aim {
        float shift = 0.f;
        float speed = 1e9f;
        int clear = -1;    // only this walker is already clear of the car's flank
        bool steering = false;
    };

    // Both slope and curvature reach zero at each end of the lane change.
    static float ease(float t) {
        t = std::clamp(t, 0.f, 1.f);
        return t*t*t * (10.f + t * (6.f*t - 15.f));
    }

    // Keep straight alongside the person until the rear bumper is past.
    float line(float ahead, float half_length) const {
        return offset * ease((ahead + half_length + 23.f) / 21.f)
                      * ease((start - ahead) / (start - 7.f));
    }

    // Lane returns the centre and direction of our lane at a distance ahead.
    template<class Lane>
    Aim step(const VehicleSpace& space, const VBox& me, std::span<const glm::vec3> feet,
             float dt, float look, Lane lane, const std::function<bool(glm::vec3, float)>& solid) {
        const auto xz = [](glm::vec3 p) { return glm::vec2(p.x, p.z); };
        if (!active() && std::none_of(feet.begin(), feet.end(), [&](glm::vec3 p) {
            const auto v = xz(p) - me.c;
            return glm::dot(v,v) < 55.f * 55.f;
        })) {
            if (index >= 0) reset();
            return {};
        }
        glm::vec3 origin;
        glm::vec2 forward;
        if (!lane(0.f, origin, forward)) { reset(); return {}; }
        const glm::vec2 right(-forward.y, forward.x);
        const float lateral = glm::dot(me.c - xz(origin), right);

        if (!active()) {
            // Confirm the same spot over several steps. A crossing player keeps
            // the normal stop rule even though player boxes carry zero velocity.
            int nearest = -1;
            float distance = 52.f, side = 0.f;
            for (int i = 0; i < int(feet.size()); ++i) {
                const glm::vec2 rel = xz(feet[i]) - xz(origin);
                const float along = glm::dot(rel, forward);
                if (along < 12.f || along >= distance || std::abs(glm::dot(rel, right)) > 6.f) continue;
                glm::vec3 p;
                glm::vec2 d;
                if (!lane(along, p, d) || std::abs(feet[i].y - p.y) > 1.5f || glm::dot(d, forward) < .985f) continue;
                const float l = glm::dot(xz(feet[i] - p), glm::vec2(-d.y, d.x));
                if (std::abs(l) > me.hw + .7f) continue;
                nearest = i;
                distance = along;
                side = l;
            }
            if (nearest < 0) { reset(); return {}; }
            if (nearest != index || glm::distance(anchor, feet[nearest]) > .12f) {
                reset();
                index = nearest;
                anchor = feet[index];
                return {};
            }
            still += dt;
            if (still < .6f || distance > 37.f || distance < 16.f || std::abs(lateral) > .45f) return {};
            if ((check -= dt) > 0.f) return wait_for_gap(distance);
            const float room = me.hw / kVsBodyW + 1.5f;
            // Prefer the road centre. Only use the right if there is enough
            // room within the paved shoulder for the whole car.
            offset = side + room <= 1.05f ? side + room : side - room;
            start = std::min(distance, 31.f);
        }

        const float ahead = glm::dot(xz(anchor) - xz(origin), forward);
        if (ahead < -me.hl - 23.f || ahead > 40.f) { reset(); return {}; }
        const bool same = index < int(feet.size()) && glm::distance(feet[index], anchor) <= .18f;
        if (!same && ahead > 12.f) { reset(); return {}; }
        // Check the outbound arc and the return together before steering out.
        // Recheck the gap until alongside. Never change sides mid-pass.
        if (ahead > 12.f && (check -= dt) <= 0.f) {
            check = .4f;
            VBox body = me;
            body.hw = me.hw / kVsBodyW + .35f;
            body.hl = me.hl / kVsBodyL + .25f;
            bool road = true;
            const auto route = [&](float ds, glm::vec2& pos, float& yaw) {
                glm::vec3 p;
                glm::vec2 d;
                if (!lane(ds, p, d) || glm::dot(d, forward) < .975f) { road = false; return false; }
                pos = xz(p) + glm::vec2(-d.y, d.x) * line(ahead - ds, me.hl);
                yaw = std::atan2(d.x, -d.y);
                if (solid && solid({pos.x, p.y, pos.y}, body.hw)) { road = false; return false; }
                return true;
            };
            const auto behind = [&](const VBox& b) {
                return glm::dot(b.c - me.c, forward) < -me.hl - b.hl &&
                       std::abs(glm::dot(b.c - xz(origin), right)) < me.hw &&
                       glm::dot(b.vel, forward) > 0.f;
            };
            if (std::abs(offset) > 3.55f || space.sweep(body, route, ahead + me.hl + 23.f, 2.f, 7.f, behind).hit || !road) {
                offset = 0.f;
                return wait_for_gap(ahead);
            }
        }
        const float separation = (glm::dot(xz(anchor) - me.c, right)) * (offset < 0.f ? 1.f : -1.f);
        Aim aim;
        aim.steering = true;
        // Look partway into the approach. Start the return only when the
        // actual rear has cleared, even if the driver is looking far ahead.
        aim.shift = line(ahead > 7.f ? std::max(7.f, ahead - .65f * look) : ahead, me.hl);
        aim.speed = std::sqrt(9.f + 4.8f * std::max(0.f, std::abs(ahead) - me.hl - 3.f));
        if (same && separation > me.hw / kVsBodyW + .95f) aim.clear = index;
        return aim;
    }

    bool active() const { return offset != 0.f; }
    void reset() { *this = {}; }

private:
    // Leave room to pull out once the opposing lane clears.
    static Aim wait_for_gap(float distance) {
        return {0.f, std::sqrt(4.8f * std::max(0.f, distance - 19.f))};
    }

    glm::vec3 anchor{0.f};
    int index = -1;
    float still = 0.f, check = 0.f, offset = 0.f, start = 31.f;
};

} // namespace vibe::npc
