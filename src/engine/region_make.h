#pragma once
// HEIGHT TILES MADE FROM A SHAPE (2026-12-27; docs/systems/hosting-a-sector.md "Ground of your own"): what `vibe_sectors ground` does. A picture, or
// any function of metres east and south of a place's middle, becomes the files a place package names with `heights`: the fine
// tiles it reaches, joined where they meet, and their two coarser copies.

#include "engine/globe.h"

#include <functional>
#include <string>
#include <vector>

namespace vibe::region {

inline constexpr const char* kNoGround = "nothing in it: the ground stays as it is";      // (what make_ground says when no tile holds anything)

// `at`: the place's middle (home coordinates); the shape reaches `half` metres each way from (east, south) of it, and `height` says what is
// added there. Written into `folder`/ground, what was there is replaced. Returns the files, named from `folder` ("" and `error`: none).
std::vector<std::string> make_ground(const std::string& folder, glm::dvec2 at, glm::dvec2 shift, double half,
                                     const std::function<float(double east, double south)>& height, std::string* error = nullptr);
// The fine tiles of another folder (the game's own `cache/regions`, where its ground brush writes) within `reach` of the middle, the same way.
std::vector<std::string> take_ground(const std::string& folder, const std::string& from, glm::dvec2 at, double reach, std::string* error = nullptr);

}  // namespace vibe::region
