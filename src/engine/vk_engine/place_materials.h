#pragma once
// A part of a place's kit gets its material by its name (places/place_materials.cpp): colour, texture, tile, glow; `base`: moved to its place.
// A group of a model file is named "<zone>.<material>"; a zone d<metres>_<name> is fine detail, drawn within that distance.
#include "game/level.h"

#include <glm/glm.hpp>

#include <string>

namespace vibe {
void dress_group(game::LevelMesh& m, const std::string& group, glm::vec3 base);      // the space base, the buses, gates, signals, stops (g_*, o_*, l_*)
void dress_group(game::LevelMesh& m, const std::string& group);
void power_dress(game::LevelMesh& m, const std::string& name, glm::vec3 base);       // the power station and the lines' towers (p_*)
void quarry_dress(game::LevelMesh& m, const std::string& name, glm::vec3 base);      // the yards, the race track, the tyre walls (q_*)
void track_piece_dress(game::LevelMesh& m, const std::string& mat);      // the race track's own materials (t_*), then the yards'
} // namespace vibe
