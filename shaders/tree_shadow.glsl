#include "tree_shadow_grid.glsl"
layout(buffer_reference, std430, buffer_reference_align=4) readonly buffer TreeRead { uint val[]; };


// (height, pine, broadleaf, undergrowth). Interpolate contributions,
// never categorical IDs. The stamp is rebuilt from the live placement
// buffer, including missing trees and newly resident terrain tiles.
vec4 plant_stamp(vec3 pos,float distanceToEye) {
    if ((scene.tree_shadow_map.w&0x80000000u)==0u || distanceToEye<90.) return vec4(0.);
    vec2 uv=stamp_point(pos.xz,scene.tree_shadow_right,scene.tree_shadow_up,scene.tree_shadow_sun);
    ivec2 cell=ivec2(floor(uv));
    if (!stamp_contains(cell)||!stamp_contains(cell+1)) return vec4(0.);
    TreeRead src=TreeRead(scene.tree_shadow_map.xy);
    int bit=stamp_bit(cell/4);
    if ((src.val[STAMP_MASK+(bit>>5)]&(1u<<(bit&31)))==0u) return vec4(0.);
    vec2 f=fract(uv);
    vec4 result=vec4(0.);
    float range=uintBitsToFloat(scene.tree_shadow_map.z);
    float edge=min(min(uv.x,uv.y),float(STAMP_SIZE)-max(uv.x,uv.y));
    for (int j=0;j<=1;++j) for (int i=0;i<=1;++i) {
        uint word=src.val[stamp_index(cell+ivec2(i,j))];
        if (word==0u) continue;
        uint kind=word&3u;
        float h=float(word>>22u)/32.;
        float base=(float((word>>6u)&65535u)-16384.)*.125;
        float k=kind==3u?smoothstep(90.,220.,distanceToEye):
            max(smoothstep(range*.78,range,distanceToEye),1.-smoothstep(3.,10.,h/(distanceToEye*scene.viewport.w*2.)));
        k*=1.-smoothstep(max(h,2.)+2.,max(h,2.)+6.,abs(base-pos.y));
        k*=(i==0?1.-f.x:f.x)*(j==0?1.-f.y:f.y)*float((word>>2u)&15u)/15.;
        if (kind!=1u) k*=1.-.74*smoothstep(.15,.95,scene.season.w);
        result.x+=k*h;
        result[kind]+=k;
    }
    return result*smoothstep(1.,40.,edge);
}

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

// Still objects' far shadows (buildings, the power station, towers, landmarks, crags: far_object_shadow.comp),
// where the ground's own far ray to them (terrain_rm_sun.glsl, 700 - 900 m) fades. engine/tree_shadow.h obj_read_*.
float far_object_shadow(vec3 world_pos, float d) {
    float w = smoothstep(620.0, 780.0, d);
    if (w <= 0.0) return 0.0;
    vec3 pos = tree_light_position(world_pos, scene.tree_shadow_right, scene.tree_shadow_up, scene.tree_shadow_sun);
    float edge = max(abs(pos.x), abs(pos.y));
    w *= 1.0 - smoothstep(3200.0, 3550.0, edge);
    if (w <= 0.0) return 0.0;
    vec2 uv = obj_grid_xy(pos.xy);
    ivec2 cell = ivec2(floor(uv));
    TreeRead src = TreeRead(scene.tree_shadow_map.xy);
    int i = obj_grid_index(cell);
    vec2 f = fract(uv);
    float z = tree_grid_depth(pos.z + 0.6);
    return w * mix(mix(tree_shadow_tap(src.val[i], z), tree_shadow_tap(src.val[i+1], z), f.x),
                   mix(tree_shadow_tap(src.val[i+OBJ_SIZE], z), tree_shadow_tap(src.val[i+OBJ_SIZE+1], z), f.x), f.y);
}

// The crowns' part alone (the distant trees' shadow on the ground). See terrain_tree_shadow.
float terrain_crown_shadow(vec3 world_pos, float d2) {
    float rim = uintBitsToFloat(scene.tree_shadow_map.w&0x7fffffffu);
    // Terrain rays also fade with altitude. Looking straight down from a
    // plane must not leave a sunlit disc directly under the camera.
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
// The cached far sun shadow on the ground: the distant crowns and, past the ground's far ray, still objects.
// `crowns`: the trees' part alone (leaves hide the sky; a far building's shadow takes none: terrain_rm_main_light.glsl).
float terrain_tree_shadow(vec3 world_pos, out float crowns) {
    crowns = 0.0;
    if (all(equal(scene.tree_shadow_map.xy, uvec2(0)))) return 0.0;
    vec3 delta = world_pos - scene.camera_pos.xyz;
    float d2 = dot(delta, delta);
    crowns = terrain_crown_shadow(world_pos, d2);
    return max(crowns, min(1.0, far_object_shadow(world_pos, sqrt(d2)) * scene.rt_params.w));
}
float terrain_tree_shadow(vec3 world_pos) { float c; return terrain_tree_shadow(world_pos, c); }
