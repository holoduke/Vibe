#include "tree_shadow_grid.glsl"
layout(buffer_reference, std430, buffer_reference_align=4) readonly buffer TreeRead { uint val[]; };

float tree_shadow_tap(uint packed, float receiver) {
    return float(packed >> 16) > receiver ? float(packed & 65535u) / 65535.0 : 0.0;
}
float tree_shadow_level(vec3 pos, bool outer) {
    vec2 uv = tree_grid_xy(pos.xy, outer);
    ivec2 cell = ivec2(floor(uv));
    int width = outer ? TREE_FAR : TREE_NEAR;
    if (any(lessThan(cell, ivec2(0))) || any(greaterThanEqual(cell, ivec2(width - 1)))) return 0.0;
    TreeRead src = TreeRead(scene.tree_shadow_map.xy);
    int i = tree_grid_index(cell, outer);
    vec2 f = fract(uv);
    float z = tree_grid_depth(pos.z + 0.35);
    // Compare before filtering so an empty cell never pulls the depth of a
    // valid neighbour behind the receiver. Hills above the crown stay lit.
    return mix(mix(tree_shadow_tap(src.val[i], z), tree_shadow_tap(src.val[i+1], z), f.x),
               mix(tree_shadow_tap(src.val[i+width], z), tree_shadow_tap(src.val[i+width+1], z), f.x), f.y);
}

float terrain_tree_shadow(vec3 world_pos) {
    if (all(equal(scene.tree_shadow_map.xy, uvec2(0)))) return 0.0;
    float rim = uintBitsToFloat(scene.tree_shadow_map.w);
    // Terrain rays also fade with altitude. Looking straight down from a
    // plane must not leave a sunlit disc directly under the camera.
    vec3 delta = world_pos - scene.camera_pos.xyz;
    float d2 = dot(delta, delta);
    if (d2 < 0.49 * rim * rim) return 0.0;
    // At low sun a crown can shade ground beyond the last visible tree.
    // Fade that fringe before the distant landscape, avoiding four reads
    // per pixel on terrain well outside the forest.
    float range = uintBitsToFloat(scene.tree_shadow_map.z);
    float extra = max(120.0, 50.0 / max(scene.tree_shadow_sun.y, 0.10));
    float d = sqrt(d2);
    if (d >= range + extra) return 0.0;
    float amount = rim > 0.0 ? smoothstep(0.70 * rim, 0.96 * rim, d) : 1.0;
    amount *= 1.0 - smoothstep(range, range + extra, d);
    vec3 pos = tree_light_position(world_pos, scene.tree_shadow_right, scene.tree_shadow_up, scene.tree_shadow_sun);
    float edge = max(abs(pos.x), abs(pos.y));
    if (edge >= 4020.0) return 0.0;
    float w = smoothstep(780.0, 920.0, edge);
    float a = w < 1.0 ? tree_shadow_level(pos, false) : 0.0;
    float b = w > 0.0 ? tree_shadow_level(pos, true) : 0.0;
    return min(1.0, mix(a, b, w) * amount * scene.rt_params.w);
}
