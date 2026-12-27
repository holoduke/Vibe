#pragma once
// A HOSTED SECTOR LOOKED OVER BEFORE IT IS LET IN (2026-12-27; docs/systems/places.md "Sectors"): what came from somebody's server is
// data, and data can be wrong or meant ill. The game asks this of every hosted place before it joins the level, and
// `vibe_sectors check <folder>` tells its maker the same beforehand.
//
// What it holds a place to: its manifest parses and bears the id the register gave; its ground is one place of that id, which
// stands in the registered sector and reshapes the land only round itself; its files are where it says, within the limits;
// its logic parses (a mistake there is said, and costs the logic only).

#include "engine/sector_register.h"

#include <string>
#include <vector>

namespace vibe::sector_check {

constexpr float  kGroundMost = 1500.0f;            // how far from its middle a place may reshape the land (m)
constexpr size_t kHeightsMost = 64;                // height tiles of its own ground (about 40 cover the whole circle)
constexpr size_t kPlotsMost = 4000, kColBytesMost = 16u << 20;

// False: it stays out, `problems` says why. True with `problems`: it comes in, and those are for its maker.
bool folder(const std::string& root, const std::string& id, sector::Id sector, std::vector<std::string>& problems);

}  // namespace vibe::sector_check
