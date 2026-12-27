#pragma once
#include <glm/glm.hpp>

namespace vibe {
class WorldSound;
namespace town_voice {
const char* text(int line);
// A negative beat time releases the street performance channel.
void performance(WorldSound* sound,glm::vec3 source,float seconds);
glm::vec2 mouth(int line,unsigned resident,float phase);
// The recorded line belongs to just one avatar, including people with no resident ID.
int encounter_line(int view);
// One ambient channel. Zero cancels the current line.
void update(WorldSound* sound,int line,glm::vec3 mouth,unsigned resident=0,int view=-1,bool woman=false);
}
}
