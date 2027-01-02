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

// WHAT LIES INSIDE OUT ON THE CLOTH IS TURNED (2027-01-02). A made shirt's button strip and its chest pockets came out of the making with their outside inward,
// two or three millimetres up from the cloth: 50-odd garments. The inside of cloth is drawn behind everything (cube_skin.vert), so one saw the shirt between
// two little walls and no strip. On the trunk, front and back: a piece that looks at the body, with the cloth's outside close under it and no other
// outside over it, is turned round. How many triangles. The normals of it are kSewn long: cube_skin.vert draws it a little before the cloth it lies on.
constexpr float kSewn = 5.0f, kButton = 8.0f;      // (a button: before the strip it is on)
int turn_patches(std::vector<Vertex>& v, std::vector<uint32_t>& indices);

// BUTTONS LIE ON THE CLOTH (2027-01-02). A made shirt's button is an 8-sided dish of 22 triangles whose face was lost on the way - thinned away as part of the
// cloth - and its underside kept: what one saw was a white rim with cloth in it, and two out of five hung askew. Each is laid again: flat on the cloth under it,
// eleven millimetres across and two high, with the face in front, moving with that cloth. How many.
// `skin`: the same points' bones and weights.
int buttons(std::vector<Vertex>& v, std::vector<Vertex>& skin, std::vector<uint32_t>& indices);
}
