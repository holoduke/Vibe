#pragma once
// A STRUCK CAR'S TILT ON THE WIRE (2026-12-14, crashes round 6; protocol 61, net::Event::CarTilt). The machine whose cage struck
// an NPC car steps its tilt (engine/car_tilt.h); the others are told it ten times a second until it settles and once when it
// comes to lie - to = the car's view number, a = pitch, roll (rad), lying (1 / 0), b = their rates (rad/s). A receiver steps
// it on between. Pure (tests/test_crash6.cpp: the round trip).
#include "engine/car_tilt.h"

#include <algorithm>
#include <cmath>

namespace vibe::car_tilt_net {

inline void pack(const car_tilt::State& s, float a[3], float b[3]) {
    a[0] = s.pitch; a[1] = s.roll; a[2] = s.lying ? 1.0f : 0.0f;
    b[0] = s.wp; b[1] = s.wr; b[2] = 0.0f;
}
// False: not a tilt an honest game sends (the receiver keeps what it has).
inline bool unpack(const float a[3], const float b[3], car_tilt::State& s) {
    for (int i = 0; i < 2; ++i) if (!std::isfinite(a[i]) || !std::isfinite(b[i])) return false;
    if (std::abs(a[0]) > 1.0f || std::abs(a[1]) > 3.2f || std::abs(b[0]) > 40.0f || std::abs(b[1]) > 40.0f) return false;
    s.pitch = a[0]; s.roll = a[1]; s.lying = a[2] > 0.5f; s.wp = b[0]; s.wr = b[1];
    return true;
}

}  // namespace vibe::car_tilt_net
