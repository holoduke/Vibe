#pragma once
// A HOSTED PLACE'S ROADS MADE INTO FILES (`vibe_sectors roads <place>`; engine/sector_roads.h): its roads file is read, the land under it,
// and out of it come roads.col, roads.ways (the game makes their model of it), the height tiles with the roads' ground in them (what the place had of its
// own under them: kept in roads_base/), the roads as claims in its .places file, and their lines in place.pkg. Made again at will.
#include <string>
#include <vector>

namespace vibe::sector_roads {
struct Made { int roads = 0, tiles = 0; float metres = 0.0f; size_t bytes = 0; std::vector<std::string> said; };
bool make(const std::string& folder, float water_level, Made& out, std::string* error = nullptr);
// The lie of the land there, to lay a road by: metres over the place's middle (without its roads), a row from west to east each, north first.
bool land_text(const std::string& folder, float water_level, double across, double step, std::string& out, std::string* error = nullptr);
// The roads' lines taken out of a manifest and of a .places file (what `make` put there).
std::string manifest_without(const std::string& pkg), places_without(const std::string& places);
}  // namespace vibe::sector_roads
