#pragma once
// WHAT STANDS ROUND A TUNNEL'S PORTAL (the owner, 2026-12-28: "make the entrance and environment where tunnel is nicer. With rocks and
// foliage"): outcrops that hold the wall's wings and look over its coping, boulders at their feet and along the road before it, and between them
// what grows in the mountains - juniper, dwarf pine, gorse, rowan, young spruces and birches. A rule for the road maker (`vibe_sectors link`),
// written into the sector as DATA: `rock` and `plant` lines of its sidecar, which any hosted place may have of its own (docs/systems/
// hosting-a-sector.md). The turf and the flowers are the land's own.
#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vibe::sector_scenery {
struct Rock { std::string piece; glm::dvec3 p{0.0}; float yaw = 0.0f, tilt = 0.0f, size = 1.0f; };      // (a piece of assets/rocks/: rock_formations.h Inst)
struct Plant { std::string kind; glm::dvec3 p{0.0}; float height = 1.0f; };                              // (garden.h: a `plant`, wild kinds as well)
struct Scene { std::vector<Rock> rocks; std::vector<Plant> plants; };

struct Site {
    std::function<double(double, double)> ground;      // the land as it is made, with the road's ground in it
    std::function<float(double, double)>  road;        // metres outside the nearest road's edge (big: none near)
};
// `foot`: the middle of the road under the portal; `out`: the way out of the mountain; `opening`: half the road's width there.
void portal(const Site& site, const glm::dvec3& foot, glm::dvec2 out, float opening, uint32_t seed, Scene& scene);

// The half width of a piece at size 1 (m), as a circle to keep clear by; 0: no such piece.
float footprint(const std::string& piece);
// The sidecar's lines; `own`: the maker's frame -> the place's.
std::string lines(const Scene& s, const std::function<glm::dvec3(const glm::dvec3&)>& own);
}  // namespace vibe::sector_scenery
