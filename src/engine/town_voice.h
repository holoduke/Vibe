#pragma once
#include <glm/glm.hpp>

namespace vibe {
class WorldSound;
namespace town_voice {
const char* text(int line);
glm::vec2 mouth(int line,unsigned resident,float phase);
// One ambient channel. Zero cancels the current line.
void update(WorldSound* sound,int line,glm::vec3 mouth,unsigned resident=0);
}
}
