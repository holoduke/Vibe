#pragma once
// THE EDGES OF CLOTH RUN STRAIGHT (2027-01-02, the owner on people: "making them photorealistic"). The garments come thinned out: a button strip, a collar's
// edge, a hem is a row of points a centimetre or two apart, each two or three millimetres beside the line - close by a zigzag that no sewing
// machine makes. Here every line along which cloth turns sharply or ends is evened out along itself, as the mesh is read: no point goes further
// than a few millimetres, where lines meet or turn a corner they stay, and a triangle that would turn over keeps its points.
#include "engine/mesh.h"

#include <cstdint>
#include <vector>

namespace vibe::cloth_lines {
// `v`: a cooked person's points, metres (uv.x = 4 x region + u; only the garments' regions are touched). How many places moved.
int straighten(std::vector<Vertex>& v, const std::vector<uint32_t>& indices);
}
