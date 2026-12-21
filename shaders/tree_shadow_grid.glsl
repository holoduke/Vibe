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
const int STAMP_SIZE=2048;
const float STAMP_STEP=3.5;
const int STAMP_MASK=STAMP_BASE+STAMP_SIZE*STAMP_SIZE;
int stamp_bit(ivec2 block) { return block.y*(STAMP_SIZE/4)+block.x; }
vec2 stamp_point(vec2 p,vec4 right,vec4 up,vec4 sun) {
    vec2 origin=right.xz*right.w+up.xz*up.w+sun.xz*sun.w;
    return p/STAMP_STEP-floor(origin/STAMP_STEP)+float(STAMP_SIZE/2)-.5;
}
int stamp_index(ivec2 p) { return STAMP_BASE+p.y*STAMP_SIZE+p.x; }
bool stamp_contains(ivec2 p) { return all(greaterThanEqual(p,ivec2(0))) && all(lessThan(p,ivec2(STAMP_SIZE))); }

float tree_grid_depth(float z) { return 32768.0 + z * 6.0; }
