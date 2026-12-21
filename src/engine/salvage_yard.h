#pragma once
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <array>

namespace vibe::salvage {
inline constexpr char place[] = "westvale_salvage";
inline constexpr char road[] = "recycling/access";

// The truck passes the driveway on the recycling road and reverses east into the
// yard. Both receiving lanes share a clear apron under the roof of the press.
struct Layout {
    glm::vec3 top, gate, stand;
    std::array<glm::vec4, 2> bays;
    explicit Layout(glm::vec3 at)
        : top(at + glm::vec3(-60.66f,0,0)), gate(at + glm::vec3(-40,0,0)), stand(at + glm::vec3(-34,0,0)),
          bays{glm::vec4(at + glm::vec3(-17,0,-3.5f), -1.57079633f),
               glm::vec4(at + glm::vec3(-17,0, 3.5f), -1.57079633f)} {}
};
}
