#pragma once
#include "engine/physics_types.h"
#include <vector>

namespace vibe::northbank {
// Shared with tools/track/northbank_parking.py. Metres east and south
// of the timing line, measured at the barrier hinges.
constexpr float westGateX = -144.f;
constexpr float eastGateX = 85.f;
constexpr float gateZ = 47.f;
constexpr float parkingY = 0.052f;

void gate_boxes(glm::vec3 at, float reach, std::vector<PhysOrientedBox>& out);
} // namespace vibe::northbank
