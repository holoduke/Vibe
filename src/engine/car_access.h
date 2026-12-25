#pragma once
#include <algorithm>
#include <cstdint>

namespace vibe::car_access {
enum class Mode { None, Open, Hackable, Locked, Moving, Unavailable, Passenger };
constexpr float kReach = 3.6f;
constexpr float kSeconds = 1.5f;

// A resident keeps the same lock as the car moves, parks, or gets a new render proxy.
// The view slot and paint/model byte are also known to the other players.
// (2026-12-25, the owner: "in some places i cannot find a car to drive in. they are all locked": seven in ten stand open now, two
//  want the glasses, one is shut - it was two, two and one in five.)
inline Mode civilian(uint32_t agent, uint8_t look) {
    uint32_t v = (agent << 8) | look;
    v ^= v >> 16; v *= 0x7feb352du; v ^= v >> 15; v *= 0x846ca68bu; v ^= v >> 16;
    return v % 10 == 0 ? Mode::Locked : v % 10 < 3 ? Mode::Hackable : Mode::Open;
}

struct Target {
    Mode mode = Mode::None;
    int fleet = -1, agent = -1;
    unsigned identity = 0;
    float distance = 1e6f;    // eye to the entry line, independent of the AR camera
    int parked = -1;          // a car in a place's bay (package_stream.cpp pkg_parked): nobody's until somebody gets in
    bool within() const { return distance < kReach; }
    bool same(const Target& b) const {
        return fleet == b.fleet && agent == b.agent && parked == b.parked && identity == b.identity && mode == b.mode;
    }
};

enum class Action { Idle, Begin, Complete };
struct Hold {
    Target pending{};
    float elapsed = 0;
    bool active() const { return pending.mode == Mode::Hackable; }
    float progress() const { return elapsed / kSeconds; }
    Action step(const Target& visible, bool pressed, bool held, float dt) {
        if (!held || !visible.within() || visible.mode != Mode::Hackable) {
            *this = {};
        } else if (pressed) {
            pending = visible;
            elapsed = 0;
            return Action::Begin;
        } else if (!pending.same(visible)) {
            *this = {};
        } else {
            elapsed += std::clamp(dt, 0.f, .1f);
            if (elapsed >= kSeconds) {
                *this = {};
                return Action::Complete;
            }
        }
        return Action::Idle;
    }
};

// One outstanding request per remote player. Allow a small difference in transit
// times for the two messages. A later attempt needs its own start.
struct RemoteHold {
    Target pending{};
    double since = 0;
    bool finish(const Target& target, double now) {
        const double age = now - since;
        const bool ok = pending.mode == Mode::Hackable && pending.same(target) &&
                        age >= kSeconds - .15 && age <= kSeconds + 2.0;
        *this = {};
        return ok;
    }
};
} // namespace vibe::car_access
