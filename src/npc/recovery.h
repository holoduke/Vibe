#pragma once
#include <glm/glm.hpp>

#include <array>
#include <cmath>

namespace vibe::npc::recovery {

// The steering code measures two metres at a time. This longer observation
// survives route changes and cars shuffling back and forth in the same gap.
// Clocks are transient. A newly loaded scene gets time to settle.
struct Progress {
    glm::vec2 anchor{};
    float elapsed = 0.f;
    float unseen = 0.f;

    void sample(glm::vec3 position, float dt, bool active) {
        const glm::vec2 at(position.x,position.z);
        const auto delta = at-anchor;
        if (!active || elapsed==0.f || glm::dot(delta,delta)>100.f) {
            anchor=at;
            elapsed=unseen=0.f;
        }
        if (active && dt>0.f) elapsed+=dt;
    }

    bool quiet(float dt, bool safe) {
        unseen=safe ? unseen+dt : 0.f;
        return unseen>=10.f;
    }
};

// One intervention per neighbourhood. Give the vehicles behind it time to
// pull away. Both traffic simulations use the same fixed-step clock.
struct RoadRecovery {
    struct Spot { glm::vec3 at{}; int until=0; };
    std::array<Spot,32> recent{};

    bool claim(glm::vec3 at, int step) {
        Spot* available=nullptr;
        for (auto& s:recent) {
            if (s.until<=step) { available=&s; continue; }
            const auto delta=s.at-at;
            if (glm::dot(delta,delta)<40.f*40.f) return false;
        }
        if (!available) return false;
        *available={at,step+150}; // 15 seconds at 10 Hz
        return true;
    }
};

inline bool stranded(float seconds, float speed, bool queued, bool rule) {
    return !rule && std::abs(speed)<.35f && seconds>=(queued ? 210.f : 105.f);
}

// A blocked call cannot reserve an ambulance indefinitely. Give moving
// patients and the crew time to converge after the vehicle pulls over.
inline bool lost_contact(float walking, float distance, float height_error) {
    return (walking>4.f && std::abs(height_error)>3.f) ||
           (walking>10.f && distance>160.f) || walking>150.f;
}

inline bool retire_body(float age, float distance, float unseen, bool reserved, bool inaccessible) {
    if (reserved || distance<35.f || unseen<10.f) return false;
    return age>=(inaccessible ? 45.f : distance>95.f ? 120.f : 240.f);
}

} // namespace vibe::npc::recovery
