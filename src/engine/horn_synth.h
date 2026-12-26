#pragma once
// CAR HORNS, made here (no recording): three seconds that loop, three kinds (vehicles/car_horn.cpp plays them).
//
//   Small   a small car's pair of disc horns: 420 and 500 Hz (nearly a minor third apart), bright and thin.
//   Large   a saloon's or a van's trumpet pair: 340 and 425 Hz, fuller.
//   Truck   a lorry's or a bus's air horn: 185, 233 and 311 Hz, slow and heavy.
//
// A horn is a steel diaphragm that strikes its core once a cycle: a hard, narrow pulse with every overtone,
// strongest at the disc's own 2 - 3.5 kHz. So: each note is a sum of all its overtones under 9 kHz with an
// envelope that falls slowly and has a hump there; the two notes are never quite in tune and beat; a soft clip
// is the body work humming along; what comes back off the road 4 ms later makes it stand outdoors.
// Distance, the air, Doppler, echo and the start and stop of a tap are the spatialiser's (sound_space.h).
// THE LOOP IS EXACT: every note holds a whole number of cycles in the three seconds, and the road's echo is run
// over the loop twice.
#include "engine/siren_synth.h"

namespace vibe::carhorn {

constexpr int   kRate = siren::kRate;
constexpr float kSeconds = 3.0f;
enum class Kind { Small, Large, Truck };
constexpr int kKinds = 3;

inline std::vector<int16_t> make(Kind k) {
    struct Note { double hz, level; };
    static constexpr Note kSmall[3] = { { 420.0, 1.0 }, { 501.0, 0.9 }, { 0.0, 0.0 } };
    static constexpr Note kLarge[3] = { { 340.0, 1.0 }, { 426.0, 0.9 }, { 0.0, 0.0 } };
    static constexpr Note kTruck[3] = { { 185.0, 1.0 }, { 233.0, 0.85 }, { 311.0, 0.7 } };
    const Note* notes = k == Kind::Small ? kSmall : k == Kind::Large ? kLarge : kTruck;
    const double hump = k == Kind::Small ? 2900.0 : k == Kind::Large ? 2300.0 : 1100.0;
    const double tilt = k == Kind::Truck ? 0.75 : 0.55;                  // (how fast the overtones fall: 1/h^tilt)
    const int n = int(kSeconds * float(kRate));
    std::vector<double> dry(size_t(n), 0.0);
    for (int i = 0; i < 3; ++i) {
        if (notes[i].level <= 0.0) continue;
        const double f = std::round(notes[i].hz * kSeconds) / kSeconds;      // (whole cycles)
        for (int h = 1; double(h) * f < 9000.0; ++h) {
            const double hz = double(h) * f, o = std::log2(hz / hump);
            const double a = notes[i].level * std::pow(double(h), -tilt) * (0.35 + 1.3 * std::exp(-o * o * 1.6)) * (1.0 - hz / 9000.0);
            // (each overtone by a turning vector: no sine call a sample)
            const double w = 6.283185307179586 * hz / double(kRate), ph = 1.7 * double(h * h) + double(i);
            double x = std::cos(ph), y = std::sin(ph);
            const double c = std::cos(w), s = std::sin(w);
            for (int t = 0; t < n; ++t) { dry[size_t(t)] += a * y; const double nx = x * c - y * s; y = x * s + y * c; x = nx; }
        }
    }
    double top = 1e-9;
    for (double v : dry) top = std::max(top, std::abs(v));
    std::vector<double> out(static_cast<size_t>(n), 0.0);
    const int late = int(0.0041 * kRate);
    for (int t = 0; t < n; ++t) out[size_t(t)] = std::tanh(dry[size_t(t)] / top * 2.2);
    std::vector<double> wet(static_cast<size_t>(n), 0.0);
    double peak = 1e-9;
    for (int t = 0; t < n; ++t) { wet[size_t(t)] = out[size_t(t)] + 0.28 * out[size_t((t - late + n) % n)]; peak = std::max(peak, std::abs(wet[size_t(t)])); }
    std::vector<int16_t> pcm(static_cast<size_t>(n));
    for (int t = 0; t < n; ++t) pcm[size_t(t)] = int16_t(std::lround(wet[size_t(t)] / peak * 28000.0));
    return pcm;
}
inline const char* path(Kind k) {
    return k == Kind::Small ? "assets/sounds/horn_small.wav" : k == Kind::Large ? "assets/sounds/horn_large.wav" : "assets/sounds/horn_truck.wav";
}

}  // namespace vibe::carhorn
