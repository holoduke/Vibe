#ifndef VIBE_WATER_TILES_GLSL
#define VIBE_WATER_TILES_GLSL
// water_tiles.glsl - the blocks of the picture that hold water (2026-12-26; vk_engine/water/terrain_water_pass.cpp THE
// BLOCKS). After scene_ubo.glsl. The hit pass marks the 64 x 64 block of every pixel it finds water at;
// terrain_raymarch.vert then draws the water pass over the marked blocks alone, not over the whole picture.
// A block holds the last frame it had water in, so nothing is cleared.
const int kWaterTile = 64;      // (16 cost the stream close up 0.25 ms: the pixels on the seams between triangles are shaded twice)
layout(buffer_reference, std430, buffer_reference_align = 16) buffer WaterTiles { uint tile[]; };
// scene.water_tiles: the buffer's address (xy), the picture's width | height << 16, this frame's number
ivec2 water_tiles_size() { return ivec2(int(scene.water_tiles.z & 0xffffu), int(scene.water_tiles.z >> 16)); }
int water_tiles_columns() { return (water_tiles_size().x + kWaterTile - 1) / kWaterTile; }
#endif
