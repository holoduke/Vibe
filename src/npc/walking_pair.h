#pragma once
#include <glm/glm.hpp>
#include <cmath>
#include <cstdint>

namespace vibe::npc::social {

// Positive turns the right shoulder in and moves the hips to the left.
// Head-on pressure can still slow the walker without picking a side.
inline float player_shoulder(float current, float side, float pressure) {
    const float turn=std::copysign(glm::smoothstep(.04f,.32f,std::abs(side)),side);
    return glm::mix(current,turn,pressure);
}

struct WalkingLook {
    float turn = 0.f; // signed blend, positive is the walker's right
    float nod = 0.f;
};

// Both walkers derive the same timing from their IDs. One looks over,
// the other acknowledges it, then both watch their path for several steps.
inline WalkingLook walking_look(uint32_t self, uint32_t peer, double now,
                               glm::vec3 offset, float yaw, float peer_yaw) {
    if (self == peer || std::abs(offset.y) > .55f ||
        std::cos(peer_yaw-yaw) < .88f) return {};
    const glm::vec2 d(offset.x,offset.z), right(std::cos(yaw),std::sin(yaw));
    const float side = glm::dot(right,d);
    const float ahead = glm::dot(glm::vec2(right.y,-right.x),d);
    if (std::abs(side) < .68f || std::abs(side) > 1.8f || std::abs(ahead) > .95f) return {};

    const uint32_t key = (self < peer ? self : peer)*2654435761u ^
                         (self < peer ? peer : self)*2246822519u;
    const double period = 5.6 + double(key & 31u)*.06;
    const double phase = std::fmod(now + double((key >> 8) & 255u)*.047,2.*period);
    const bool answer = (self < peer) == (phase >= period);
    const float t = float(phase >= period ? phase-period : phase) - (answer ? .39f : 0.f);
    if (t <= 0.f || t >= 1.65f) return {};
    const float look = glm::smoothstep(0.f,.31f,t)*(1.f-glm::smoothstep(1.11f,1.65f,t));
    const float nod = answer ? .68f*glm::smoothstep(.42f,.60f,t)*
        (1.f-glm::smoothstep(.60f,.91f,t)) : 0.f;
    return {std::copysign(look,side),nod};
}

} // namespace vibe::npc::social
