#pragma once
// A LEVEL'S OWN CODE (docs/systems/places.md "The level", step 3). What a level does - its race, its storyline, its places'
// behaviour - is a library of its own beside its data: levels/city/city.dll, made from levels/city/code. The engine knows
// the parts such a level may have (vk_engine/systems/race_game.h ..) as systems whose functions do nothing; the library puts its own in
// their places (systems::stand_in, engine/systems.h) before the engine is made. Without the library the game runs, without them.
//
// The library calls the engine's functions as the engine's own files do. Which ones is found out by the build
// (tools/dev/level_exports.cpp): nobody keeps a list.
//
// It is compiled code with everything a program may do, so it is taken from ONE place only: the level's folder beside
// the game's exe. A level or a sector that came over the network brings data and logic files (engine/sector_logic.h), never this.
#include <cstdint>

namespace vibe::level_code {
// Loads the library of the level the game starts with (its level.txt: `code <file>`). main() calls it once, before the engine is made.
// false: the level has none, or it is of another build (the log says which).
bool load();
void* module();      // that library (an HMODULE), nullptr without one: what the code hot reload reads (engine/code_hot.h)
// A number of the engine's headers the build works out (engine_stamp.h): the game and the library must have the same one, or the
// one would read the other's variables in the wrong places.
uint64_t stamp();
} // namespace vibe::level_code
