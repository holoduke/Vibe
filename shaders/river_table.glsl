// Mirrored by engine/river_table.h. World shaders read this from the
// scene block, the distant planet reads the copy after the globe data.
#ifndef VIBE_RIVER_TABLE_GLSL
#define VIBE_RIVER_TABLE_GLSL
struct RiverTable {
    vec4 point[26]; // xz and metres along the course
    vec4 box[5];
    vec4 curvature[79];
};
#endif
