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
    static constexpr float slide_time = .94f, recovery_time = 1.55f;
    float slide = 0, recovery = 0, step = 0, drop = 0, falling = 0;
    float climb = 0, cycle = 0, steep_time = 0, grade = 0;
    bool crouch_held = false, right = false;

    float uphill_speed() const { return 1.f - .67f * climb; }
    bool bracing() const { return recovery > .27f; }

    void begin(bool crouch, bool grounded, float forward, bool jump, float dt) {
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
        if (!grounded) {
            slide = step = recovery = 0;
            if (vy > 0.f) drop = falling = 0;
            else if (vy < -1.f) {
                drop += std::max(0.f, -dy);
                if (drop >= 2.4f) falling += dt;
            } else drop = falling = 0;
        } else {
            if (drop + std::max(0.f,-dy) >= 3.2f && vy < -10.f) recovery = recovery_time;
            drop = falling = 0;
            if (dy > .21f && dy <= .51f && distance > .001f && step <= 0 && !recovery && !slide) {
                step = .43f;
                right = !right;
            }
        }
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
        const bool uphill = rising && grade > (steep_time > .075f ? .69f : .82f);
        steep_time = std::clamp(steep_time + (uphill ? dt : -2.f*dt), 0.f, .14f);
        const bool scrambling = steep_time > .075f && !falling && vy <= .5f;
        climb = std::clamp(climb + (scrambling ? 5.f : -7.f)*dt, 0.f, 1.f);
        if (climb > 0) cycle = std::fmod(cycle + std::min(distance/stride_length, 1.65f*dt), 1.f);
    }

    TraversalPose pose() const {
        if (recovery > 0) return {Traverse::Recover, 1.f-recovery/recovery_time, std::min(1.f,recovery/.24f)};
        if (falling > 0) return {Traverse::Fall, std::fmod(falling*.5f,1.f), std::min(1.f,falling/.16f)};
        if (slide > 0) return {Traverse::Slide, 1.f-slide/slide_time, std::min(1.f,slide/.17f)};
        if (climb > 0) return {Traverse::Climb, cycle, climb};
        if (step > 0) return {Traverse::Step, 1.f-step/.43f, std::min(1.f,step/.16f), right};
        return {};
    }
};
} // namespace vibe::game
