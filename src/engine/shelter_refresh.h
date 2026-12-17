#pragma once

#include <glm/glm.hpp>

namespace vibe::shelter {

constexpr int side = 256;
constexpr float texel = 0.5f;
constexpr int band = side / 4;
static_assert((side & (side - 1)) == 0 && band % 8 == 0);

struct Refresh {
    glm::ivec2 origin, shift;
    int first, rows, next;
    bool whole;
};

// Physical texels are tied to the world grid. Keep the four-frame clock
// in physical rows so a turn or a move cannot starve the same roof.
inline Refresh plan(glm::vec2 corner, glm::vec2 previous, bool reuse, int next) {
    const auto origin = glm::ivec2(glm::mod(corner / texel, glm::vec2(side)));
    const auto delta = (corner - previous) / texel;
    if (!reuse || glm::any(glm::greaterThanEqual(glm::abs(delta), glm::vec2(side))))
        return {origin, {side, side}, 0, side, 0, true};
    const bool moved = delta != glm::vec2(0);
    return {origin, glm::ivec2(delta), next, moved ? side : band, (next + band) % side, false};
}

} // namespace vibe::shelter
