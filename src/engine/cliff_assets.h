#pragma once
#include "engine/seg_pack.h"

namespace vibe::rockf {
// THE CLIFF WALLS (2026-12-28): real cliffs, photo-scanned, cut and laid together into wall pieces
// (tools/rocks/scan_cliffs_compose.py, make_scan_cliffs.py). Three files that belong together:
//   the meshes (three levels, collision grid), like every other rock kit;
//   the small bake every formation has (normal, height, occlusion, tops: rock_bake.cpp);
//   the photographs: colour and fine normal, 2048 a piece (rock_scans.cpp, rock_breaker.glsl rk_scan).
// Until then three kits of computer-made walls stood here (cliffs, headlands, cutting).
constexpr auto kScanKit   = "assets/cliffs/scans.rockf";
constexpr auto kScanBake  = "assets/cliffs/scans_bake.bin";
constexpr auto kScanPhoto = "assets/cliffs/scans_photo.bin";
// (the small stones' picture, 4 x 4 of them, is the layer after the walls': tools/rocks/make_stones.py, shaders/stone_scan.glsl)
constexpr auto kStonePhoto = "assets/rocks/stones_photo.bin";
// The pieces come large, medium, the sea stack and the crags, small, broken rock; each of the last two kinds has a quarter of a picture (four share
// one), the others one of their own. Stack and crags go all round: their fine normal is told from the side its u stands for, the broken
// rock's as seen from above (rk_scan has these numbers too).
constexpr int kScanSmall = 4;
constexpr int kScanStacks = 3;                             // the sea stack, and the two crags that jut out over a cliff's edge
constexpr int kScanBlocks = 4;                             // a heap, one great block, a burst one, a worn one: scan_b1 .. b4
constexpr auto kScanStack = "scan_k1";
// THE BOULDERS, STACKS AND OUTCROPS (2026-12-31, tools/rocks/scan_boulders.py): photo-scanned blocks laid together, the first kit of all, so a piece's
// number is its place in that file. Its pictures lie behind the walls' own two (stones, mountain ground); the first kBoulderOwn pieces have one each,
// the others a quarter. rock_breaker.glsl has the two numbers too (tests/test_sea_cliffs.cpp).
constexpr auto kBoulderKit   = "assets/rocks/boulders.rockf";
constexpr auto kBoulderBake  = "assets/rocks/boulders_bake.bin";
constexpr auto kBoulderPhoto = "assets/rocks/boulders_photo.bin";
constexpr int  kBoulders = 32, kBoulderOwn = 8;
// THE BOULDERS SCATTERED OVER THE HOME LAND (world_props.cpp, the plants' pipeline: cube.frag's rock branch) are eight of them, by number; `flat`: laid
// wide and low (the bare rock in the turf). The order is the shader's too (rock_breaker.glsl kRkScattered).
struct Scattered { int piece; bool flat; };
constexpr Scattered kScattered[] = { { 0, false }, { 2, true }, { 15, false }, { 17, false }, { 13, true }, { 18, false }, { 3, false }, { 20, true } };
constexpr int kScatteredCount = int(sizeof(kScattered) / sizeof(kScattered[0]));
// (the breaker pattern alone, 1024: rock_bake.cpp)
constexpr auto kBreakerBake  = "assets/rocks/breaker_bake.bin";
// THE MOUNTAINS' WALLS (2026-12-31, tools/rocks/vary_cliffs.py): the walls above again, bent, ribbed, half of them turned over, their outlines ragged.
// They follow the kit in the kit's numbers and in the bake; each wears the photograph of the wall it was made from. The order is the shader's too
// (rock_breaker.glsl kRkVary).
constexpr auto kVaryKit  = "assets/cliffs/vary.rockf";
constexpr auto kVaryBake = "assets/cliffs/vary_bake.bin";
// (and the mountains' own steep ground: those walls seen from in front, one seamless picture, the layer after the small stones':
//  tools/rocks/mountain_face.py, shaders/mountain_face.glsl)
constexpr auto kFacePhoto = "assets/cliffs/face_photo.bin";
struct Vary { const char* name; int from; bool over; };      // from: the wall's number in the kit above; over: its mirror image
constexpr Vary kVary[] = {
    { "vary_l1a", 0, true }, { "vary_l1b", 0, false }, { "vary_l2a", 1, true }, { "vary_l2b", 1, false }, { "vary_l3a", 2, true }, { "vary_l3b", 2, false },
    { "vary_l4a", 3, true }, { "vary_l4b", 3, false }, { "vary_m1a", 4, true }, { "vary_m3a", 6, true }, { "vary_m4a", 7, true }, { "vary_m5a", 8, true },
};
constexpr int kVaryCount = int(sizeof(kVary) / sizeof(kVary[0]));
// ROCK THAT WAS CUT FOR A ROAD (2027-01-01, tools/rocks/cut_faces.py): steep, sheared faces with the halves of the holes they were blasted by, a ledge
// behind their crest; rock_cliffs.cpp cutting_block stands them along every road that was dug into a hill. They follow the mountains' walls in the kit's numbers and in the
// bake; two share a photograph, the second of them its mirror image (rock_breaker.glsl kRkCut has the number of faces). Their photographs are the
// last layers, after the boulders'.
constexpr auto kCutKit   = "assets/cliffs/cut.rockf";
constexpr auto kCutBake  = "assets/cliffs/cut_bake.bin";
constexpr auto kCutPhoto = "assets/cliffs/cut_photo.bin";
constexpr const char* kCut[] = { "cut_a1", "cut_a2", "cut_b1", "cut_b2", "cut_c1", "cut_c2" };
constexpr int kCutCount = int(sizeof(kCut) / sizeof(kCut[0])), kCutPhotos = kCutCount / 2;
} // namespace vibe::rockf
