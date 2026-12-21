#pragma once
#include "engine/volcano.h"
#include "../../shaders/bruna_relief.glsl"

namespace vibe::volcano::relief {
static_assert(brunaSurveySide==side && brunaFineX+1<=side);
// The survey remains the first block in binding 81. A duplicate row and
// column let hardware filtering cross the seam of the packed detail tile.
std::vector<uint8_t> field_for_upload();
} // namespace vibe::volcano::relief
