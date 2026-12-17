// Two sun-space squares packed consecutively. See engine/tree_shadow.h.
// A projected crown stores light depth and coverage. Higher depth is
// nearer the sun. The empty value (zero) can never pass the depth test.
const int TREE_NEAR = 1280, TREE_FAR = 1536;
const float TREE_NEAR_STEP = 1.5, TREE_FAR_STEP = 5.25;

vec3 tree_light_position(vec3 p, vec4 right, vec4 up, vec4 sun) {
    return vec3(dot(p, right.xyz), dot(p, up.xyz), dot(p, sun.xyz)) - vec3(right.w, up.w, sun.w);
}
vec2 tree_grid_xy(vec2 p, bool outer) {
    return p / (outer ? TREE_FAR_STEP : TREE_NEAR_STEP) + (0.5 * float(outer ? TREE_FAR : TREE_NEAR) - 0.5);
}
int tree_grid_index(ivec2 cell, bool outer) {
    return (outer ? TREE_NEAR * TREE_NEAR + cell.y * TREE_FAR : cell.y * TREE_NEAR) + cell.x;
}
float tree_grid_depth(float z) { return 32768.0 + z * 6.0; }
