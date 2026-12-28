// THE CITY'S OWN CODE (engine/level_code.h): the library levels/city/city.dll. Everything the city does that no other place on the
// planet does lives in this folder; the engine knows it only by the systems named below, whose functions do nothing without it.
//
// A part of the engine becomes the city's in three steps:
//   1. src/engine/vk_engine/systems/<part>.h: the functions the engine calls become `virtual .. {}` (what it gives without a city)
//   2. levels/city/code/<part>.h: a system that inherits from it, with the variables and the functions only it uses
//   3. one line here
#include "engine/level_code.h"
#include "engine/systems.h"
#include "engine_stamp.h"
#include "race_game_city.h"
#include "story_city.h"

extern "C" __declspec(dllexport) int vibe_level_code(uint64_t game) {
    using namespace vibe;
    if (game != VIBE_ENGINE_STAMP) return 0;
    int n = 0;
    systems::stand_in<RaceGameSys, RaceGameCity>(); ++n;      // the race track: its race, crew, pit and what stands along it
    systems::stand_in<StorySys, StoryCity>(); ++n;            // the storyline: its scenes, their actors, camera, light and sound
    return n;
}
