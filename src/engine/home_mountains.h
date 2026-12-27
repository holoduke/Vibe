#pragma once
#include <cstdint>
#include <vector>

// Home's mountains as one small picture, for the planet seen from high up (shaders/compose_planet.glsl home_mountains): the
// long range (engine/range.h) and Mount Bruna (engine/volcano.h) are no part of the world formula, and the far field knows
// only that: above 40 km the snowy wall behind the coast was gone.
namespace vibe::home_mountains {
inline constexpr int   width = 2048, depth = 384;                    // points along (south) and across (east)
inline constexpr float cell = 64.0f, north = -65536.0f, west = -23552.0f;      // home x, z of its first corner (m)
inline constexpr float top = 1300.0f, steepest = 2.0f;               // R = 255: this high (m); B, A: rise over run up to this
struct Point { float height = 0, snow = 0; };
Point at(double hx, double hz);                                      // over the plain (m); 0..1 of the ground white in summer
// RGBA8, `width` x `depth`: R height, G summer snow, B A the slope to the south and to the east, .5 level.
std::vector<uint8_t> picture();
}  // namespace vibe::home_mountains
