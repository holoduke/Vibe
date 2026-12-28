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
} // namespace vibe::rockf
