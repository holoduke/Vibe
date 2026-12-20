#pragma once
// WHICH MESH-PART RAY-TRACING STRUCTURES ARE COMPACTED (vk_engine/render/part_blas.cpp), as plain
// numbers: no Vulkan here. Tests: tests/test_part_blas_rule.cpp.
//
// The driver sizes a structure for the worst case before it is built; after the build it can say
// what the structure really needs, and a copy of that size can take its place. Asking costs a query
// and the copy a second structure for a few frames, so the small ones are left as built:
//   - asked: only a structure of kAskBytes or more as built;
//   - kept:  only a copy that gives back a quarter of the structure and at least kMinSavedBytes.
#include <cstdint>

namespace vibe::partblas {

constexpr uint64_t kAskBytes = 16u << 10;
constexpr uint64_t kMinSavedBytes = 8u << 10;

constexpr bool worth_asking(uint64_t as_built) { return as_built >= kAskBytes; }
// `compacted` 0: the driver gave no answer.
constexpr bool worth_copying(uint64_t as_built, uint64_t compacted) {
    return compacted > 0 && compacted < as_built && as_built - compacted >= kMinSavedBytes &&
           (as_built - compacted) * 4u >= as_built;
}

// The frames a compacted structure's original outlives the switch: the frames in flight may still
// trace a TLAS that refers to it, and the first TLAS built with the copy is built in the frame of the
// switch (the copy's address is in the TLAS's change signature). The rule destroy_mesh_parts uses for
// a part that left the list (frames in flight + 2), with room to spare.
constexpr uint64_t original_keep_frames(uint64_t frames_in_flight) { return frames_in_flight + 6u; }

}  // namespace vibe::partblas
