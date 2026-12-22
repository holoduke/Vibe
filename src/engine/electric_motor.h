#pragma once
#include "engine/electric_drive.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace vibe::electric_motor {

// One mono voice per audible EV. Only the mix thread touches oscillator state.
// Sound in space, Doppler, the driver's cabin filter and fades are WorldSound's.
class Voice {
public:
    static constexpr int rate = 48000;
    explicit Voice(bool trail) : trail_(trail) {}

    void drive(float rpm, float load, bool reverse) {
        rpm_.store(std::clamp(rpm,0.f,13000.f),std::memory_order_relaxed);
        pedal_.store(std::clamp(load,0.f,1.f),std::memory_order_relaxed);
        reverse_.store(reverse ? 1.f : 0.f,std::memory_order_relaxed);
    }

    std::size_t read(float* out, std::size_t frames) {
        const float rpm = rpm_.load(std::memory_order_relaxed);
        const float load = pedal_.load(std::memory_order_relaxed);
        const float reverse = reverse_.load(std::memory_order_relaxed);
        const float poles = trail_ ? 4.f : 6.f;
        const float base = trail_ ? 97.f : 139.f;
        for (std::size_t i=0; i<frames; ++i) {
            // Smooth game ticks over ~20 ms, even on a direction change.
            speed_ += .001f*(rpm-speed_);
            power_ += .001f*(load-power_);
            back_ += .001f*(reverse-back_);
            const float hz = speed_/60.f;
            const float rolling = std::clamp((hz-.3f)*.3f,0.f,1.f);
            const float slow = std::clamp(1.35f-hz*.04f,0.f,1.f);
            const float regen = electric_drive::regen(power_,speed_);
            // The inverter and reduction gear follow the rotor. Lift-off brings
            // up a higher winding tone. Storm has a deeper, stronger gear note.
            const float coil = advance(coil_,poles*hz);
            const float gear = advance(gear_,(trail_ ? 13.f : 17.f)*hz);
            // A band of broadband motor noise varies with the switching rate.
            // Modulate the gear note slightly to keep a sustained pitch soft.
            noise_ ^= noise_<<13;
            noise_ ^= noise_>>17;
            noise_ ^= noise_<<5;
            const float white = float(noise_>>8)*(1.f/8388608.f)-1.f;
            high_ += (.115f+.0017f*hz)*(white-high_);
            low_ += (trail_ ? .021f : .035f)*(white-low_);
            const float texture = high_-low_;
            const float drive = (.072f+.095f*power_)*sine(coil)
                              + (.028f+.05f*power_+regen*.35f)*sine(2.f*coil)
                              + ((trail_ ? .072f : .048f)*power_+.014f)*sine(gear+.065f*texture)
                              + (.022f*power_+regen*.12f)*sine(2.f*gear)
                              + (.16f*power_+.042f+regen*.33f)*texture;
            // Low-speed pedestrian sound. Two softly beating tones, with a
            // distinct pulsing fifth when backing up. Silent at a standstill.
            const float hum = advance(hum_,base+hz*2.7f);
            const float air = advance(air_,base*2.f+2.f+hz*5.45f);
            const float pulse = .5f+.5f*sine(advance(pulse_,1.25f));
            const float warning = .106f*sine(hum)+.059f*sine(air)
                                + .033f*sine(2.f*air+texture*.07f)
                                + back_*.17f*pulse*sine(3.f*hum);
            out[i] = rolling*(drive+slow*warning);
        }
        return frames;
    }

private:
    // Phases in turns. Parabolic sine approximation with a correction term.
    static float advance(float& phase, float hz) {
        phase += hz/rate;
        if (phase >= 1.f) phase -= 1.f;
        return phase;
    }
    static float sine(float phase) {
        const float x = 2.f*(phase-std::floor(phase+.5f));
        const float y = 4.f*x*(1.f-std::abs(x));
        return y*(.775f+.225f*std::abs(y));
    }

    const bool trail_;
    std::uint32_t noise_=0x85e2ca6bu;
    float low_=0, high_=0;
    std::atomic<float> rpm_{0}, pedal_{0}, reverse_{0};
    float speed_=0, power_=0, back_=0;
    float coil_=0, gear_=0, hum_=0, air_=0, pulse_=0;
};

} // namespace vibe::electric_motor
