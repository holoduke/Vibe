#pragma once
// WHAT A TUNNEL IS BUILT OF (sector_tunnel_tube.cpp, sector_tunnel_portal.cpp): the outline of its tube, and the shapes its fittings are made
// of - bevelled blocks, pipes, turned things, letters - each written into the road's model (sector_roads_text.h Text).
#include "engine/road_wear.h"
#include "engine/sector_roads_text.h"
#include "engine/sector_tunnel.h"

#include <string_view>

namespace vibe::sector_roads::kit {

constexpr float kPi = 3.14159265f;

// The outline from the walkway's inner edge at the wall up to the crown, half of it: how far out from the road's edge, how high, its normal
// (out, up) into the tube, and how far along the outline it lies.
struct Rim { float out, up; glm::vec2 n; float along; };
std::vector<Rim> outline(float w, int arc);
inline glm::vec3 dir(const At& q, glm::vec2 n) { return glm::normalize(glm::vec3(q.out.x * n.x, n.y, q.out.y * n.x)); }
constexpr float kBay = 3.0f, kBright = 48.0f;      // m: a tunnel goes by bays of the road's own count; behind a portal its lamps stand twice as close
// A lamp's place on the vault: its middle (`off` from the vault, `on` along the road), z the way it shines, x along the road.
struct Frame; Frame lamp_at(const At& q, float on, float off);
inline float wall_top(float x) { return kPortalTop - std::max(std::abs(x) - kPortalHalf, 0.0f); }

// A place to build at: x to the right of who looks at it, y up, z towards him.
struct Frame {
    glm::vec3 o{0.0f}, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    glm::vec3 p(float a, float b, float c) const { return o + x * a + y * b + z * c; }
    glm::vec3 d(float a, float b, float c) const { return glm::normalize(x * a + y * b + z * c); }
    Frame at(float a, float b, float c) const { Frame f = *this; f.o = p(a, b, c); return f; }
};
inline Frame facing(glm::vec3 o, glm::vec3 n) { n = glm::normalize(n); return { o, glm::normalize(glm::cross(glm::vec3(0, 1, 0), n)), glm::vec3(0, 1, 0), n }; }

enum : unsigned { kFront = 1, kBack = 2, kLeft = 4, kRight = 8, kTop = 16, kUnder = 32, kAll = 63 };
void box(Text& T, const char* m, const Frame& F, float x0, float x1, float y0, float y1, float z0, float z1, unsigned sides = kAll);
// A slab that stands out of a wall (z0 the wall, z1 its face), its edges bevelled by `b`; `rough`: its face hewn (`seed` says how).
struct Corners { glm::vec2 a, b, c, d; };      // (a face's four corners, left below, right below, right above, left above)
void slab(Text& T, const char* m, const Frame& F, const Corners& q, float z0, float z1, float b, float rough = 0.0f, uint32_t seed = 0, glm::vec2 uv = glm::vec2(0.0f));
inline void slab(Text& T, const char* m, const Frame& F, float x0, float x1, float y0, float y1, float z0, float z1, float b) { slab(T, m, F, { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } }, z0, z1, b); }
void pipe(Text& T, const char* m, glm::vec3 a, glm::vec3 b, float r, int sides, bool ends = false);
// Turned round the frame's z axis: (radius, z) from one end to the other, the outside to the left of the way it runs.
void turned(Text& T, const char* m, const Frame& F, const std::vector<glm::vec2>& line, int sides);
void disc(Text& T, const char* m, const Frame& F, float r, float z, int sides);
void plate(Text& T, const char* m, const Frame& F, float x0, float x1, float y0, float y1, float z);
// Letters of strokes (A-Z 0-9 - . <- as `<` and `>`), `h` high, x their middle, y their foot; `deep`: they stand out so far.
void letters(Text& T, const char* m, const Frame& F, float x, float y, float h, std::string_view text, float weight, float z, float deep = 0.0f);
void running_man(Text& T, const char* m, const Frame& F, float x, float y, float h, float z, bool to_the_left);
inline float part(uint32_t a, uint32_t b) { return road_wear::part(road_wear::mix(a * 7919u + b), 0); }

void draw_portal(Text& T, const Where& at, float u, float f, const std::string& name, int metres, bool far_away);
}  // namespace vibe::sector_roads::kit
