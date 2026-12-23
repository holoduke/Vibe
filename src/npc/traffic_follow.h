#pragma once

#include <algorithm>
#include <cmath>

namespace vibe::npc {

// Project a vehicle still outside our lane. The lateral and longitudinal
// overlaps must coincide. A vehicle crossing well ahead can clear the lane
// before we arrive, and a late merge can go behind us.
inline bool merging_ahead(float side, float across, float width, float gap, float lengths, float closing) {
    if (closing <= 0.f || side * across >= 0.f || std::abs(across) < .35f) return false;
    const float enter = (std::abs(side) - width) / std::abs(across);
    if (enter > 1.6f || closing * enter > gap + 2.f * lengths) return false;
    const float leave = (std::abs(side) + width) / std::abs(across);
    return closing * leave >= gap;
}

// Keep room to steer at a standstill. Blend into the driver's time gap
// without releasing several metres of space as the queue starts rolling.
inline float traffic_follow(float speed, float gap, float lead, float seconds, float parked, float rolling) {
    lead = std::max(0.f, lead);
    const float reserve = std::clamp(.35f * (speed - lead - 3.f), 0.f, 4.f);
    const float room = gap - reserve;
    const float desired = std::max(parked, rolling + seconds * lead);
    const float match = lead + .5f * (room - desired);
    // Both vehicles can brake at 2.4 m/s^2. Keep the same final gap
    // whether the leader brakes to a stop or is already stationary.
    const float stop = std::sqrt(std::max(0.f, lead * lead + 4.8f * (room - parked)));
    return std::clamp(match, 0.f, stop);
}

} // namespace vibe::npc
