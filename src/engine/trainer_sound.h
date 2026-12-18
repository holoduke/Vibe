#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include "aircraft_types.h"

namespace vibe {

// One instance per aircraft, owned by the audio callback. All the layers
// share one crank clock, including through a camera change and shutdown.
struct TrainerSound {
    struct View {
        float speed = 0;      // airspeed, m/s
        float aim = 0;        // +1 ahead of the prop, -1 behind the exhaust
        bool cockpit = false;
    };

    float rpm = 0;
    explicit TrainerSound(uint32_t seed = 0) : noise_(seed * 2654435761u + 71u) {}

    void render(float* out, size_t frames, float throttle, float sample_rate) {
        render(out, frames, throttle, sample_rate, {});
    }

    void render(float* out, size_t frames, float throttle, float sample_rate, View view) {
        const float target = aircraft::trainer_rpm(throttle);
        const float power = std::clamp(throttle, 0.f, 1.f);
        const float speed = std::clamp(view.speed / 65.f, 0.f, 1.4f);
        const float aim = std::clamp(view.aim, -1.f, 1.f);
        const auto follow = [sample_rate](float rate) { return 1.f - std::exp(-rate / sample_rate); };
        const float shaft = follow(aircraft::trainer_response(target > 0));
        const float control = follow(26), camera = follow(45);
        const float blowdown = follow(455), edge = follow(7300), tap = follow(1800);
        const float dc = follow(290), body = follow(2220), intake = follow(6500);
        const float wind = follow(1520), gust = follow(40), hiss = follow(17800);
        // Low resonance of the engine and its mounting. Each firing kicks
        // the mode once, leaving room between the individual beats at idle.
        const float angle = 6.2831853f * 147.f / sample_rate;
        const float decay = std::exp(-150.f / sample_rate);
        const float c = decay * std::cos(angle), s = decay * std::sin(angle);
        const float tick = 7.f / (120.f * sample_rate);
        const int length = std::clamp(int(sample_rate * .00255f + .5f), 1, kPipe);
        if (head_ >= length) head_ = 0;

        for (size_t i = 0; i < frames; ++i) {
            rpm += shaft * (target - rpm);
            load_ += control * (power - load_);
            flow_ += control * (speed - flow_);
            inside_ += camera * (float(view.cockpit) - inside_);
            aim_ += camera * (aim - aim_);

            // Four-stroke radial. A cycle lasts two revolutions. Small
            // differences in exhaust pressure and ignition timing repeat in
            // firing order. Combustion becomes less even at low manifold pressure.
            const float n = rpm / aircraft::kTrainerMaxRpm;
            const float spinning = std::min(rpm / 500.f, 1.f);
            // A heavy prop smooths individual torque impulses but cannot
            // completely hide hunting at idle. Leave the tachometer on mean rpm.
            crank_ += rpm * tick * (1.f + hunt_ * (.008f + .065f * (1.f-load_)*(1.f-load_)));
            if (crank_ >= next_) {
                if (firing_ == 7) {
                    firing_ = 0;
                    crank_ -= 7.f;
                }
                constexpr float charge[7] = {1.f, .86f, 1.07f, .94f, 1.03f, .81f, 1.1f};
                const float rough = 1.f - .56f * load_;
                hunt_ += .18f * (random() - hunt_);
                const float strength = charge[firing_] * (1.f + .46f * rough * random() + .25f * hunt_);
                if (target > 0 && rpm > 175.f) {
                    const float ignition = strength * (.58f + .42f * load_);
                    mount_ += strength * (.36f - .25f * load_);
                    pressure_ += ignition;
                    attack_ += ignition;
                }
                valve_ += strength;
                next_ = float(++firing_) + rough * (.063f * random() + .11f * hunt_);
            }
            pressure_ -= blowdown * pressure_;
            attack_ -= edge * attack_;
            valve_ -= tap * valve_;

            // Exhaust valve opening, hot gas noise, and the damped return
            // wave in the short collector. The DC blocker removes the mean
            // pressure of the irregular pulse train.
            const float gas = random(), air = random();
            const float x = c * mount_ - s * thump_;
            thump_ = c * thump_ + s * mount_;
            mount_ = x;
            const float pulse = pressure_ - attack_ + .31f * gas * pressure_ + thump_;
            mean_ += dc * (pulse - mean_);
            return_ += intake * (pipe_[head_] - return_);
            const float bark = pulse - mean_ + .49f * return_;
            pipe_[head_] = bark;
            if (++head_ == length) head_ = 0;
            block_ += body * (bark - block_);
            clack_ += intake * (gas * valve_ - clack_);

            // Each blade produces a pressure lobe followed by a turbulent
            // wake. The unequal blades add a once-per-revolution vibration.
            const float rev = crank_ * (2.f / 7.f);
            const float shaftWave = wave(rev);
            const float blade = wave(rev * 2.f);
            const float chop = blade * (.58f + .42f * blade * blade + .065f * shaftWave);
            gust_ += gust * (air - gust_);
            wind_ += wind * (air - wind_);
            hiss_ += hiss * (air - hiss_);
            const float wash = (wind_ + .19f * hiss_) * (1.f + .77f * chop);
            const float prop = n * (.53f + .47f * load_) * (.19f * chop + .55f * wash);
            const float slipstream = flow_ * (.4f + .6f * flow_) *
                ((wind_ - gust_) * (1.f + 5.f * gust_) + .068f * (hiss_ - wind_));

            // The prop disk projects forward. Standing aft exposes more of
            // the collector. The open cockpit carries structure-borne bass,
            // tappet noise and buffeting at the windscreen, even at idle.
            const float outside = (.91f - .34f * aim_) * bark + (.98f + .48f * aim_) * prop
                                + .14f * clack_ + .18f * slipstream;
            const float cockpit = .33f * bark + .72f * block_ + .5f * prop
                                + .48f * clack_ + .071f * shaftWave + .71f * slipstream;
            const float mix = outside + inside_ * (cockpit - outside);
            out[i] = spinning * .235f * mix / (1.f + .29f * std::abs(mix));
        }
    }

private:
    // A continuous parabolic approximation of a sine in cycles. The pressure
    // and wake layers need no trigonometry or table lookups per sample.
    static float wave(float phase) {
        const float x = phase - std::floor(phase + .5f);
        return 8.f * x * (1.f - 2.f * std::abs(x));
    }
    float random() {
        noise_ = noise_ * 1664525u + 1013904223u;
        return float(noise_ >> 8) * (1.f / 8388608.f) - 1.f;
    }
    static constexpr int kPipe = 256;
    uint32_t noise_;
    int firing_ = 0, head_ = 0;
    float crank_ = 0, next_ = 0, load_ = 0, flow_ = 0, aim_ = 0, inside_ = 0;
    float pressure_ = 0, attack_ = 0, valve_ = 0, clack_ = 0;
    float hunt_ = 0, mount_ = 0, thump_ = 0;
    float mean_ = 0, return_ = 0, block_ = 0, pipe_[kPipe]{};
    float gust_ = 0, wind_ = 0, hiss_ = 0;
};
} // namespace vibe
