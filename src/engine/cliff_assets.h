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
// The pieces come large, medium, the sea stack, small; each of the small ones has a quarter of a picture (four share one), the
// others one of their own. The stack stands free: its fine normal is told from the side its u stands for (rk_scan).
constexpr int kScanSmall = 4;
constexpr int kScanStacks = 1;
constexpr auto kScanStack = "scan_k1";
} // namespace vibe::rockf
