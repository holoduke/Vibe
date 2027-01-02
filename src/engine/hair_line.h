#pragma once
// WHERE A HAIRCUT BEGINS (2027-01-02, the owner on people: "making them photorealistic"). Over the forehead and the temples hairs come out of the skin one by
// one, few and short first. The cards of a haircut began there all at once with their full cover: the edge of a wig. How near every point of the hair
// is to that line is worked out as the mesh is read: the head is looked at from its middle, what the hair covers is filled in, and the line is where the
// bare face begins. It goes along as the length of the point's normal (1 + 4 x how near), as the mouth's depth does; people.glsl thins the hairs by it.
#include "engine/mesh.h"

#include <cstdint>
#include <vector>

namespace vibe::hair_line {
// `v`: a cooked haircut's points, `scale` model metres each. How many points lie near the line.
int mark(std::vector<Vertex>& v, const std::vector<uint32_t>& indices, float scale);
}
