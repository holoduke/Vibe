#pragma once
// What levels/city/code/strongbox.cpp asks of places/props.cpp: a gun's model laid with its right side on a pad (+X into the pad, -Z its barrel).
#include <glm/mat4x4.hpp>
namespace vibe { glm::mat4 weapon_pad_root(int slot); }      // slot 2 .. 4
