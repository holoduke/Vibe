// THE ROCKS' PICTURES (vk_engine/nature/rock_bake.cpp, rock_scans.cpp; which piece wears which: engine/rock_pictures.h). Each is a texture of its own, so that
// each can keep only the levels the nearest rock that wears it needs (vk_engine/core/tex_stream_gpu.cpp) - until 2027-01-01 they were four array textures,
// whole in video memory wherever one was: 470 MB.
//   u_rock_bake  a piece's bake: layer 0 (normal x, normal z), 1 (normal y, height), 2 (occlusion, the ground's weight on tops)
//   u_scan_col   a scanned piece's photograph, u_scan_nrm its fine normal
// The index may differ from pixel to pixel (boulders of several kinds in one draw): nonuniformEXT.
// Needs before it: ground_fx.glsl; the file that is compiled: GL_EXT_nonuniform_qualifier.
#ifndef ROCK_PICTURES_GLSL
#define ROCK_PICTURES_GLSL
layout(set = 0, binding = 76) uniform sampler2DArray u_rock_bake[160];      // (rock_pictures.h kPieceSlots)
layout(set = 0, binding = 85) uniform sampler2D u_scan_col[40];             // (kPhotoSlots)
layout(set = 0, binding = 86) uniform sampler2D u_scan_nrm[40];
// The small stones' picture (4 x 4 stones); the mountains' ground is the one after it, the boulders' follow.
int rp_stones() { return int(gfx.scan.z + ceil((gfx.scan.y - gfx.scan.z) * 0.25 - 0.01) + 0.5); }
#endif
