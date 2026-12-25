#pragma once
#include <algorithm>
#include <cmath>

namespace vibe::game {

enum class Traverse { None, Fall, Recover, Climb, Step, Slide };
struct TraversalPose {
    Traverse move = Traverse::None;
    float phase = 0.f;
    float weight = 0.f;
    bool mirror = false;
};

// Fixed tick state. Use final controller displacement after every floor
// provider has run. The animation never supplies collision or root travel.
struct Traversal {
    static constexpr float stride_length = 1.04f;
    static constexpr float slide_time = .94f, recovery_time = 1.30f;      // (recovery_time: from some seven metres; recovery_len is this landing's)
    float slide = 0, recovery = 0, step = 0, drop = 0, falling = 0;
    float recovery_len = recovery_time;      // how long this landing takes to get up from: by the height fallen
    float air = 0;                           // s off the ground: a stone's edge under a crouched man is not a new fall
    TraversalPose before;                    // the pose at the tick before: what is drawn lies between the two (pose(alpha))
    float climb = 0, cycle = 0, steep_time = 0, grade = 0;
    float tilt = 0;      // the ground's slope along the way, eased over a stride: + up, - down (rise over run)
    bool crouch_held = false, right = false, jumping = false;

    // A hill costs pace long before the hands are needed (2026-12-23): full speed to about 10 degrees, two thirds at 43,
    // a scramble a third. Down a steep bank the steps are held back a little.
    float uphill_speed() const {
        auto ease = [](float x) { x = std::clamp(x, 0.f, 1.f); return x*x*(3.f-2.f*x); };
        return (1.f - .36f*ease((tilt-.18f)/.75f) - .16f*ease((-tilt-.35f)/.60f)) * (1.f - .48f*climb);
    }
    bool bracing() const { return recovery > .36f; }

    // Called only for an accepted impulse. Keep the height gained on the
    // first jump, even through the apex. A late air jump can arrest a fall.
    void launch() {
        jumping = true;
        drop = std::min(drop, 0.f);
        falling = climb = grade = steep_time = 0.f;
    }

    // A predicted impact can be fast even on a level double jump. Leave
    // the regular jump pose in charge until there's a real drop.
    bool allow_landing_plan() const { return !jumping || falling > 0.f; }

    void begin(bool crouch, bool grounded, float forward, bool jump, float dt) {
        before = pose();
        if (!grounded || jump || recovery > 0) slide = 0;
        else if (crouch && !crouch_held && forward > 3.45f && climb < .1f && slide <= 0)
            slide = slide_time;
        crouch_held = crouch;
        slide = std::max(0.f, slide - dt);
        recovery = std::max(0.f, recovery - dt);
        step = std::max(0.f, step - dt);
    }

    void finish(bool grounded, float dy, float distance, float vy, float dt) {
        if (distance > 1.f || std::abs(dy) > std::max(2.f, std::abs(vy)*dt + .25f)) { *this = {}; return; }
        // Signed distance below takeoff, including the final floor correction.
        // vy precedes the impulse and can still be negative on a double jump.
        if (jumping) drop -= dy;
        else if (grounded || vy < -1.f) drop += std::max(0.f, -dy);
        else drop = 0.f;
        if (!grounded) {
            slide = step = 0;
            if ((air += dt) > .10f) recovery = 0;
            if (drop >= 2.4f && vy < -1.f) falling += dt;
            else falling = 0;
        } else {
            // (from 4.4 m: a storey and a half. Less is taken in the knees and the run goes on.)
            if (drop >= 4.4f && vy < -12.f) recovery = recovery_len = 1.06f + .48f * std::clamp((drop - 4.4f) / 5.f, 0.f, 1.f);
            jumping = false;
            drop = falling = air = 0;
            if (dy > .21f && dy <= .51f && distance > .001f && step <= 0 && !recovery && !slide) {
                step = .43f;
                right = !right;
            }
        }
        if (grounded && distance > .25f*dt && std::abs(dy) < .18f)
            tilt += (std::clamp(dy/distance, -1.2f, 1.2f) - tilt) * (distance/(stride_length+distance));
        else if (distance <= .25f*dt) tilt *= std::exp(-3.f*dt);
        // Sustained uphill movement only. Isolated risers never start a scramble.
        // A single steep patch on a runnable hill must not pull the body
        // down onto its hands. Measure the grade over roughly one stride,
        // by distance so running and sprinting read the same terrain.
        const bool rising = distance > .25f*dt && dy > 0 && dy < .18f &&
                            vy <= .5f && vy > -1.f && !slide && !recovery;
        if (rising) {
            const float sample = std::min(dy/distance, 2.f);
            // Seed below both thresholds to keep a real steep ascent responsive.
            if (grade == 0.f) grade = std::min(sample, .62f);
            grade += (sample-grade) * (distance/(stride_length+distance));
        } else grade = 0.f;
        const bool uphill = rising && grade > (steep_time > .075f ? .84f : .98f);      // (the hands from 44 degrees, let go under 40)
        steep_time = std::clamp(steep_time + (uphill ? dt : -2.f*dt), 0.f, .14f);
        const bool scrambling = steep_time > .075f && !falling && vy <= .5f;
        climb = std::clamp(climb + (scrambling ? 5.f : -7.f)*dt, 0.f, 1.f);
        if (climb > 0) cycle = std::fmod(cycle + std::min(distance/stride_length, 1.65f*dt), 1.f);
    }

    TraversalPose pose() const {
        if (recovery > 0) return {Traverse::Recover, 1.f-recovery/recovery_len, std::min(1.f,recovery/.42f)};
        if (falling > 0) return {Traverse::Fall, .5f-.5f*std::cos(1.9f*falling), std::min(1.f,falling/.16f)};
        if (slide > 0) return {Traverse::Slide, 1.f-slide/slide_time, std::min(1.f,slide/.17f)};
        if (climb > 0) return {Traverse::Climb, cycle, climb};
        if (step > 0) return {Traverse::Step, 1.f-step/.43f, std::min(1.f,step/.16f), right};
        return {};
    }
    // Between two ticks (2026-12-25; the owner: "fall over etc. i find it a bit jerky"): the world steps 120 times a second and the picture at its own
    // rate, so the phase moved by none, one or two ticks a frame while the body itself was drawn between them.
    TraversalPose pose(float alpha) const {
        TraversalPose p = pose();
        if (p.move != before.move || p.mirror != before.mirror) return p;
        float d = p.phase - before.phase;
        if (p.move == Traverse::Climb) d -= std::round(d);
        if (std::abs(d) > .25f) return p;
        const float k = 1.f - std::clamp(alpha, 0.f, 1.f);
        p.phase -= d*k;
        if (p.move == Traverse::Climb) p.phase -= std::floor(p.phase);
        p.weight += (before.weight - p.weight)*k;
        return p;
    }
};
} // namespace vibe::game
