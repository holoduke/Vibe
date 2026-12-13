#pragma once
// THE LIFT'S HUM (2026-12-13, "tower2"; vk_engine/places/tower.cpp plays it while a car "rides"). Made while it plays (a
// stream of the world's sound, world_sound.h stream_start): the motor's hum - a low fundamental and its harmonics,
// slowly beating - and the air in the shaft, a band of noise that rises with the car's speed. `speed` (0 .. 1) is set
// by the game every frame (the ride's start and stop ease it); the samples follow it smoothly. No allocation, no lock:
// read() runs on the audio thread. tests/test_tower.cpp listens to it.
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace vibe {

struct LiftHum {
    static constexpr int kRate = 44100;
    std::atomic<float> speed{ 0.0f };
    std::atomic<float> rms{ 0.0f };      // (what it made in the last block: tests and logs)

    size_t read(float* out, size_t frames) {
        constexpr float kPi = 3.14159265f, sr = float(kRate);
        const float target = speed.load(std::memory_order_relaxed);
        const float k = 1.0f - std::exp(-1.0f / (0.25f * sr));            // (the speed eased over a quarter second)
        const float lp = 1.0f - std::exp(-2.0f * kPi * 700.0f / sr);      // the air: noise between ~250 and ~700 Hz
        const float hp = 1.0f - std::exp(-2.0f * kPi * 250.0f / sr);
        double sum = 0.0;
        for (size_t i = 0; i < frames; ++i) {
            sp_ += (target - sp_) * k;
            // the motor: 50 Hz rising to 58 Hz with the speed, its 2nd and 3rd harmonics, a slow beat
            const float f0 = 50.0f + 8.0f * sp_;
            ph_ += f0 / sr; if (ph_ >= 1.0f) ph_ -= 1.0f;
            beat_ += 0.7f / sr; if (beat_ >= 1.0f) beat_ -= 1.0f;
            const float a = 2.0f * kPi * ph_;
            const float motor = (0.55f * std::sin(a) + 0.30f * std::sin(2.0f * a) + 0.12f * std::sin(3.0f * a)) *
                                (0.85f + 0.15f * std::sin(2.0f * kPi * beat_));
            // the air
            seed_ = seed_ * 1664525u + 1013904223u;
            const float w = float(int32_t(seed_ >> 8) - (1 << 23)) / float(1 << 23);
            low_ += (w - low_) * lp;
            band_ += (low_ - band_) * hp;
            const float air = (low_ - band_) * 2.2f;
            const float s = (0.10f + 0.20f * sp_) * motor + 0.22f * sp_ * sp_ * air;
            out[i] = s;
            sum += double(s) * double(s);
        }
        if (frames) rms.store(float(std::sqrt(sum / double(frames))), std::memory_order_relaxed);
        return frames;
    }

private:
    float sp_ = 0.0f, ph_ = 0.0f, beat_ = 0.0f, low_ = 0.0f, band_ = 0.0f;
    uint32_t seed_ = 0x1234567u;
};

}  // namespace vibe
