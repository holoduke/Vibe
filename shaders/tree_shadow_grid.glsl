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
float tree_grid_depth(float z) { return 32768.0 + z * 6.0; }
