#pragma once
#include <glm/glm.hpp>
#include <cmath>
#include <cstdint>

namespace vibe::game::support {
struct Report {
    uint32_t player=0;
    glm::vec2 last{};
    bool active=false;
};

// Each pair flies straight through the search area, then banks away.
// The next pass crosses the previous one from another direction.
inline glm::vec2 heading(unsigned pass) {
    const float a=.64f+2.39996323f*float(pass%32);
    return {std::cos(a),std::sin(a)};
}
inline bool can_spot(glm::vec3 eye, glm::vec3 forward, glm::vec3 person) {
    const auto d=person-eye;
    return d.y<0.f && glm::dot(d,d)<385.f*385.f && glm::dot(d,forward)>-32.f;
}
inline bool follow(const Report& report, uint32_t player, glm::vec2 pos, glm::vec2 course, float age) {
    return report.active && report.player==player && age<24.f && glm::dot(report.last-pos,course)>-230.f;
}
} // namespace vibe::game::support

namespace vibe {
game::support::Report wanted_air_report();
}
