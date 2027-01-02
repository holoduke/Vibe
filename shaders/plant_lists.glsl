// plant_lists.glsl - the small plants' packed lists (vk_engine/nature/plant_gpu.cpp; docs/systems/performance.md
// "The plants' packed list"). Included by plant_cull.comp and tuft_place.comp after their `cmd[]` buffer, and by
// plant_gpu.cpp for the numbers (the C++ side static_asserts them).
//
// The command buffer at binding 2 holds, as uints:
//   [0, PL_DRAWS * 5)                 one VkDrawIndexedIndirectCommand per (species, level) list (and the stone carpet's
//                                     distant lists after them): .instanceCount is the list's counter, .firstInstance
//                                     where its range of the packed list starts;
//   [PL_CAP0, PL_CAP0 + PL_DRAWS)     the room each list has in the packed list (written by the CPU with the template);
//   [PL_MISS0, PL_MISS0 + PL_DRAWS)   how many records did not fit this frame (0 from the template; read back by the
//                                     CPU, which then makes the list bigger - plant_gpu.cpp plant_lists_grow);
//   [PL_TILE0, PL_WORDS)              one bit a tile of the land round the eye: nothing on it can be seen (tuft_place.comp
//                                     "THE LAND IN TILES"; 0 from the template).
// A list's room was every plant of its species plus the GPU-placed room, at all three levels (about 100 MB); it is
// now sized from what the lists hold (and grown when one does not fit), so a writer must check it.
#ifndef PLANT_LISTS_GLSL
#define PLANT_LISTS_GLSL

#define PL_FLOOR_FIRST 49
#define PL_FLOOR_COUNT 7
#define PL_SCRAP_FIRST (PL_FLOOR_FIRST + PL_FLOOR_COUNT)
#define PL_SCRAP_COUNT 2
#define PL_REEF_FIRST (PL_SCRAP_FIRST + PL_SCRAP_COUNT)
#define PL_REEF_COUNT 14
#define PL_ROCK_FIRST (PL_REEF_FIRST + PL_REEF_COUNT)      // what hangs over the rock (engine/rock_plants.h)
#define PL_ROCK_COUNT 3
#define PL_DRAWS ((PL_ROCK_FIRST + PL_ROCK_COUNT) * 3 + 8)
#define PL_CAP0  (PL_DRAWS * 5)
#define PL_MISS0 (PL_DRAWS * 6)
#define PL_TILE0 (PL_DRAWS * 7)
#define PL_TILES 64          // (so many tiles a side, the eye in the middle one)
#define PL_TILE_M 8          // (metres)
#define PL_WORDS (PL_TILE0 + PL_TILES * PL_TILES / 32)

#ifndef __cplusplus
// After `slot = atomicAdd(cmd[b + 1u], 1u)` for the list whose command starts at uint b: true when the slot is past the
// list's room - the counter is given back and the miss counted (the CPU grows the list); the caller drops the record.
bool pl_full(uint b, uint slot) {
    uint draw = b / 5u;
    if (slot < cmd[PL_CAP0 + draw]) return false;
    atomicAdd(cmd[b + 1u], 0xFFFFFFFFu);
    atomicAdd(cmd[PL_MISS0 + draw], 1u);
    return true;
}
#endif

#endif
