#pragma once
#include <cmath>
#include <cstdint>

namespace vibe::npc::gallery {
constexpr uint8_t style = 21;
constexpr bool open(float hour) { return hour >= 9.f && hour < 18.f; }
// A repeating performance, offset per visitor. Audio and animation share
// one crossing of the cue even if the actor is drawn every few frames.
struct Beat { bool raised; uint32_t sequence; float lift; float glance; };
inline Beat beat(double seconds, uint32_t id) {
    const double period = 6.2 + .47 * (id%5);
    const double t = seconds + (id%13)*1.793;
    const double phase = std::fmod(t,period);
    auto ease = [](double x) {
        const double u = x < 0 ? 0 : x > 1 ? 1 : x;
        return float(u*u*(3.0-2.0*u));
    };
    float lift = ease((phase-.85)/1.15)*ease((5.38-phase)/1.05);
    float glance = float(std::sin(t*1.03+id%7))*(1.f-lift);
    return {lift > .015f, uint32_t((t+period-3.35)/period), lift, glance};
}
} // namespace vibe::npc::gallery
