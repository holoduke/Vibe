// Two sun-space squares packed consecutively. See engine/tree_shadow.h.
// A projected crown stores light depth and coverage. Higher depth is
// nearer the sun. The empty value (zero) can never pass the depth test.
const int TREE_NEAR = 1280, TREE_FAR = 1536;
const float TREE_NEAR_STEP = 1.5, TREE_FAR_STEP = 5.25;
// The third square after them: still objects' far shadows (engine/tree_shadow.h obj_*, far_object_shadow.comp).
const int OBJ_SIZE = 2048;
const float OBJ_STEP = 3.5;
const int OBJ_OFFSET = TREE_NEAR * TREE_NEAR + TREE_FAR * TREE_FAR;

vec3 tree_light_position(vec3 p, vec4 right, vec4 up, vec4 sun) {
    return vec3(dot(p, right.xyz), dot(p, up.xyz), dot(p, sun.xyz)) - vec3(right.w, up.w, sun.w);
}
vec2 tree_grid_xy(vec2 p, bool outer) {
    return p / (outer ? TREE_FAR_STEP : TREE_NEAR_STEP) + (0.5 * float(outer ? TREE_FAR : TREE_NEAR) - 0.5);
}
int tree_grid_index(ivec2 cell, bool outer) {
    return (outer ? TREE_NEAR * TREE_NEAR + cell.y * TREE_FAR : cell.y * TREE_NEAR) + cell.x;
}
vec2 obj_grid_xy(vec2 p) { return p / OBJ_STEP + (0.5 * float(OBJ_SIZE) - 0.5); }
int obj_grid_index(ivec2 cell) { return OBJ_OFFSET + cell.y * OBJ_SIZE + cell.x; }

// World-aligned relief for plants too small to draw. Tile centres stay
// fixed across sun turns and camera motion. The cached light basis carries
// its own snapped origin, so the reader never follows a newer camera.
const int STAMP_BASE=OBJ_OFFSET+OBJ_SIZE*OBJ_SIZE;
#include "plant_coverage.glsl"
const float STAMP_STEP=3.5;
const int STAMP_MASK=STAMP_BASE+STAMP_SIZE*STAMP_SIZE;
vec2 stamp_point(vec2 p,vec4 right,vec4 up,vec4 sun) {
    vec2 origin=right.xz*right.w+up.xz*up.w+sun.xz*sun.w;
    return p/STAMP_STEP-floor(origin/STAMP_STEP)+float(STAMP_SIZE/2)-.5;
}
int stamp_index(ivec2 p) { return STAMP_BASE+p.y*STAMP_SIZE+p.x; }

// WHERE A PLANT'S TRACED SHADOW HANDS OVER TO THIS GRID (2026-12-24, the owner: shadows of trees "popping in" a few hundred
// metres off). The ray scene drops what is under 3.5 m from 0.81 x 430 m on and the rest toward its own rim (vegetation.cpp
// collect_veg_rt_instances), so each plant enters the grid at ITS border, not all of them at the rim: young trees and
// bushes had no shadow at all between 430 m and there, and bushes none beyond.
const float TREE_SHORT_H = 3.5, TREE_SHORT_RIM = 430.0;
float tree_grid_rim(float rim, bool low) { return low ? min(rim, TREE_SHORT_RIM) : rim; }
float tree_grid_takes(float rim, float d) { return rim > 0.0 ? smoothstep(0.70 * rim, 0.96 * rim, d) : 1.0; }

float tree_grid_depth(float z) { return 32768.0 + z * 6.0; }
