#pragma once
#include "engine/seg_pack.h"

namespace vibe::rockf {
// The mesh and texture arrays must have the same ordering. Insert the
// headlands directly after cliffs in both, keeping the 512 bakes together.
constexpr auto kHeadlandKit = "assets/cliffs/headlands.rockf";
constexpr auto kHeadlandBake = "assets/cliffs/headlands_bake.bin";
inline bool headlands_available() {
    static const bool both = segpack::file_or_packed_exists(kHeadlandKit) &&
                             segpack::file_or_packed_exists(kHeadlandBake);
    return both;
}
} // namespace vibe::rockf
