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

// A POINT THAT LOOKS THE WRONG WAY (2027-01-02): thinning left points whose normal goes against every triangle round them (3696 in 165
// bodies). Lit from the wrong side, and worse: cube_skin.vert takes them for the cloth's inside and lets the skin win there - a hole in
// the strap of a tank top. Such a point gets its triangles' own direction; the normal's length stays. Returns how many.
int stray_normals(std::vector<Vertex>& v, const std::vector<uint32_t>& indices);

// CLOTH THAT LIES ON CLOTH IS DRAWN ON IT (2027-01-02). A rolled-up sleeve's band, a cargo pocket's upper edge lie exactly on the cloth under them, to half a
// millimetre, and the two came through each other in turns: the band of a rolled sleeve looked torn. A piece of up to 450 cm2, most of it with other cloth
// of the same way round close under it: its normals are kSewn long too. Its edge was folded back under it, half of that missing and the fold crooked - black slits
// and notches all along it: what lies folded under goes, the edge runs in a line down on that cloth, and the whole piece goes with the bones of the cloth under it (with the elbow bent the two slid through each other). Where
// it is sewn to another piece point for point it stays. One that lies there inside out is turned. `skin`: the same points' bones and weights. How many points.
int lay_over(std::vector<Vertex>& v, std::vector<Vertex>& skin, std::vector<uint32_t>& indices);

// A TANK TOP'S EDGING IS OF ITS OWN CLOTH (2027-01-02). The three strips sewn round its neck and arms had a picture of their own, white whatever the top's colour and
// with specks in its relief: ten people's. They show the ribbed cloth of its front instead (a place of mh_wardrobe_c.png). How many points.
int edging(std::vector<Vertex>& v, const std::vector<uint32_t>& indices);

// PLEATS ARE IRONED OUT (2027-01-02). Made cloth bunches up over an elbow or a cuff and folds double over itself; thinned out such a pleat is a dozen triangles,
// half a centimetre to one and a half wide, that look at the body - a tear with sharp edges. Where cloth goes on all round such a place (no hem, no collar,
// no lining, no garment of two walls) the points there are evened out until nothing is folded under. How many points moved.
int iron(std::vector<Vertex>& v, const std::vector<uint32_t>& indices);

// BUTTONS LIE ON THE CLOTH (2027-01-02). A made shirt's button is an 8-sided dish of 22 triangles whose face was lost on the way - thinned away as part of the
// cloth - and its underside kept: what one saw was a white rim with cloth in it, and two out of five hung askew. Each is laid again: flat on the cloth under it,
// eleven millimetres across and two high, with the face in front, moving with that cloth. How many.
// `skin`: the same points' bones and weights.
int buttons(std::vector<Vertex>& v, std::vector<Vertex>& skin, std::vector<uint32_t>& indices);
}
