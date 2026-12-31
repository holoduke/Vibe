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
} // namespace vibe::rockf
