#pragma once
// A ROW OF PEOPLE TO LOOK AT (people/cast_lineup.cpp; VIBE_TEST_LINEUP): the cast as the game draws it, side by side.
#include "npc/npc.h"

#include <vector>

namespace vibe {
// Adds the line-up's people to this frame's views (the last of all who add some: nobody else's number moves). `foot`, `yaw`:
// the player's.
void cast_lineup(int frame, glm::vec3 foot, float yaw, std::vector<npc::View>& views);
}  // namespace vibe
