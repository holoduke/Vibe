#pragma once
// OLD ROCK ON THE FLATS BESIDE A STEEP FACE (rock_cliffs.cpp make_cell rule 9; rock_flats.cpp). The owner: "the flat parts near
// steep rock formations - down and up - put pieces of photorealistic rock, blended nicely". The walls' own broken rock lies on slopes;
// level ground at a wall's foot and over its crest was bare turf right up to the rock.
#include "engine/land_lie.h"
#include "engine/vk_engine/rock_formations.h"

#include <glm/glm.hpp>

#include <vector>

namespace vibe::rockf {

// A cell's ground: G x G heights every `grid` metres from (x0, z0), `margin` samples outside the cell on each side.
struct FlatsGround { const float* h = nullptr; int G = 0; float grid = 2.0f, x0 = 0.0f, z0 = 0.0f; int margin = 0; };
// How far a point lies from the nearest steep face, and how high that face stands there.
struct FlatsNear { std::vector<float> off, level; };
// `faces`: the steep ground's own points. `walls`: rock standing in and round the cell.
FlatsNear flats_near(const FlatsGround& g, const std::vector<glm::vec3>& faces, const std::vector<const Inst*>& walls);
// The same by the lie of the land alone (engine/land_lie.h): where loose rock gathers at a slope's foot, and on a sharp crest. True: somewhere here.
bool flats_by_land(const FlatsGround& g, const land_lie::Map& land, FlatsNear& near_face);
// Adds what lies there to `out` (at most `most`). `gentle`: tan of the slope up to which the ground counts as flat.
void flats_lay(const Env& env, const FlatsGround& g, const FlatsNear& near_face, const std::vector<const Inst*>& walls, float gentle, int most, std::vector<Inst>& out);

} // namespace vibe::rockf
