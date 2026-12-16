#pragma once
#include <cmath>
#include <cstdint>

namespace vibe::npc::gallery {
constexpr uint8_t style = 21;
constexpr bool open(float hour) { return hour >= 9.f && hour < 18.f; }
// A repeating performance, offset per visitor. Audio and animation share
// one crossing of the cue even if the actor is drawn every few frames.
struct Beat { bool raised; uint32_t sequence; };
inline Beat beat(double seconds, uint32_t id) {
    const double period = 6.2 + .47 * (id%5);
    const double t = seconds + (id%13)*1.793;
    const double phase = std::fmod(t,period);
    return {phase>=1.55 && phase<4.75, uint32_t((t+period-3.35)/period)};
}
} // namespace vibe::npc::gallery
