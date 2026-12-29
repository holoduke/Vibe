// macOS only, in the game's own target: tells engine/level_code.cpp where the city's code begins (city.dll on Windows).
#include <cstdint>

extern "C" int vibe_level_code(uint64_t game);
namespace vibe::level_code { extern int (*mac_city_code)(uint64_t); }
static const bool told = (vibe::level_code::mac_city_code = &vibe_level_code, true);
