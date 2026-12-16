#pragma once
#include <glm/glm.hpp>

namespace vibe::npc {

constexpr float kTruckRecoverySeconds = 300.0f;

// Keep the clock through replans and short reversals. The caller excludes
// scheduled stops, work at the destination and vehicles taken by players.
struct TruckRecovery {
    glm::vec2 anchor{0.0f};
    float elapsed = 0.0f;

    bool due(glm::vec2 position, float dt, bool attempting_trip) {
        if (!attempting_trip || glm::distance(position, anchor) > 2.0f) elapsed = 0.0f;
        if (elapsed == 0.0f) anchor = position;
        if (attempting_trip) elapsed += dt;
        return elapsed >= kTruckRecoverySeconds;
    }
};

inline bool truck_wreck_due(float stopped_before_abandonment, float abandoned) {
    return abandoned > 0.0f && stopped_before_abandonment + abandoned >= kTruckRecoverySeconds;
}

} // namespace vibe::npc
