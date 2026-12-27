// The one list of the engine's systems (engine/systems.h). In a .cpp of its own: a level's library (engine/level_code.h) has its
// own copy of every inline variable, and must ask the game for the number of a system, not count for itself.
#include "engine/systems.h"
#include <cstring>

namespace vibe::systems {
std::vector<Kind>& kinds() { static std::vector<Kind> k; return k; }

int add(Kind k) {
    std::vector<Kind>& all = kinds();
    for (size_t i = 0; i < all.size(); ++i) if (std::strcmp(all[i].name, k.name) == 0) return int(i);
    all.push_back(k);
    return int(all.size()) - 1;
}

void put(Kind k) { kinds()[size_t(add(k))] = k; }
} // namespace vibe::systems
