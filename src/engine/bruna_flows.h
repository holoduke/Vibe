#pragma once

#include "engine/volcano.h"

namespace vibe::volcano::cold {
// Zero outside the old flows, increasing from their margins to their cores.
float cover(float px, float pz);

// For binding 82. The original crust bytes retain the survey's raw runoff.
std::vector<uint8_t> crust_for_upload();
} // namespace vibe::volcano::cold
