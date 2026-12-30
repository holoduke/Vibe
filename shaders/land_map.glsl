// land_map.glsl - the land's heights every 16 m, 4 km each way of the eye, made on a low-priority thread
// (vk_engine/water/water_mirror.cpp mirror_land_poll). Read by the water's mirrored rays (water_mirror.glsl) and by the hills' own sun
// shadow (terrain_rm_shading_helpers.glsl calcShadow). scene.water_mirror: y over 1.5 = they are there; zw = the corner.
layout(set = 0, binding = 90) uniform sampler2D u_mirror_land;      // metres
const float kMirrorLandN = 512.0, kMirrorLandStep = 16.0;
float wm_land(vec2 p) {
    vec2 uv = ((p - scene.water_mirror.zw) / kMirrorLandStep + 0.5) / kMirrorLandN;
    return scene.water_mirror.y > 1.5 && all(greaterThan(uv, vec2(0.002))) && all(lessThan(uv, vec2(0.998))) ? textureLod(u_mirror_land, uv, 0.0).r : -1e9;
}
