#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"

// The grass placed on the GPU (tuft_place.comp: long tufts and turf), depth only, into the
// small plants' shadow maps (clutter_shadow.cpp). The same blade maths as the colour pass
// (tuft_cd.glsl), so a blade that lies down or leans in the wind casts the shadow of what is
// drawn. On the world pipeline layout: it reads the height map, the lawn's mask, the trail and
// the wind field.

layout(location = 0) in vec3 inPos;
layout(location = 2) in vec2 inUv;
layout(location = 3) in vec4 inPosScale;   // .xyz base, .w size (negative = placed on the GPU)
layout(location = 4) in vec4 inRotTint;    // .x turn (+ whole turns = lift)

#include "scene_ubo.glsl"

layout(push_constant) uniform PC {
    mat4 mvp;            // the light's view-projection
    mat4 model;          // [0] = the map's centre (xyz) and the radius it covers (w)
    mat4 prev_mvp;
    vec4 color;          // xy = wind direction (world x, z), z = wind strength 0..1
    vec4 emissive;       // the trail window
    vec4 tex_params;     // the mesh's shape (ScatterSet::kTuftShape / kTurfShape)
    vec4 grass_params;   // .z time, .w 1 = raymarched terrain (lift)
} pc;

layout(set = 0, binding = 17) uniform sampler2D u_heightmap_full;
layout(set = 0, binding = 13) uniform sampler2D u_grass_mask;
layout(set = 0, binding = 41) uniform sampler2D u_trail;
layout(set = 0, binding = 43) uniform sampler2D u_trail_h;
layout(set = 0, binding = 45) uniform sampler3D u_wind;

#include "tuft_cd.glsl"
#include "strand_place.glsl"
#include "rock_plants.glsl"

// Past what this map shows. The sun's two maps (model[1].x = 1): by the map's own square, seen from the sun - on the ground it reaches
// further along the sun's way than a circle round the eye, and a caster cut at that circle threw its whole shadow from one frame to the
// next (clutter_shadow.cpp in_box). The torch's and the lanterns': a circle. d: from the map's centre, in plan.
bool outside(vec3 base, vec2 d) {
    if (pc.model[1].x > 0.5) {
        vec2 c = abs((pc.mvp * vec4(base, 1.0)).xy);
        return max(c.x, c.y) > 1.0 + 2.8 / pc.model[0].w;      // (+ 2 m: the caster's own size)
    }
    return dot(d, d) > pc.model[0].w * pc.model[0].w;
}

void main() {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vec3  base = inPosScale.xyz;
    // What hangs over the rock: as scatter.vert bends it, without the wind, past 40 m a shadow under the map's texels.
    if (rp_part(inUv.x)) {
        vec2 dd = base.xz - pc.model[0].xz;
        if (outside(base, dd)) return;
        vec3 n = vec3(0.0, 1.0, 0.0);
        gl_Position = pc.mvp * vec4(rp_bend(inPos, n, base, inPosScale.w, inRotTint.x, inRotTint.y, inRotTint.z, 0.0, 0.0), 1.0);
        return;
    }
    // Only what the placement made: hand-placed tufts are in the CPU cells' pass.
    // Small debris (parts 20..27: scatter_debris_meshes.inl, placed by tuft_place.comp): lying flat,
    // turned about the vertical - its small shadow in the near map (clutter_shadow.cpp, layer 1).
    // THE STONE CARPET (part 40, 2026-12-13): tilted onto the slope and sunk as scatter.vert draws it
    if (inPosScale.w < 0.0 && int(inUv.x + 0.5) == 40) {
        vec2 dd = base.xz - pc.model[0].xz;
        if (outside(base, dd)) return;
        if (-inPosScale.w < pc.model[0].w * 0.0017) return;      // (under 2.5 texels of this map: 2 cm in the near one, 8 cm in the 64 m one)
        float q = inRotTint.y;
        vec2  oe = vec2(floor(q / 2048.0), mod(q, 2048.0)) / 2047.0 * 2.0 - 1.0;
        vec3  up = normalize(vec3(oe.x, max(1.0 - abs(oe.x) - abs(oe.y), 0.05), oe.y));
        float bury = stone_bury(inRotTint.w, inRotTint.x, distance(base, scene.camera_pos.xyz));
        vec3  lp = inPos, build = stone_build(base.xz);
        if (stone_snowed_in(inUv.y, build.y, -inPosScale.w, bury, scene_snow())) return;
        lp.y += inUv.y * (1.0 - 2.0 * bury);
        lp *= build;
        float c = cos(inRotTint.x), s = sin(inRotTint.x);
        vec3  gt = normalize(cross(up, vec3(0.0, 0.0, 1.0)));
        vec3  w = mat3(gt, up, cross(gt, up)) * (vec3(c * lp.x - s * lp.z, lp.y, s * lp.x + c * lp.z) * -inPosScale.w) + base;
        if (pc.grass_params.w > 0.5) w.y += max(floor(inRotTint.x / 6.2831853), 0.0) * 0.004 * (1.0 - smoothstep(10.0, 26.0, distance(base, scene.camera_pos.xyz)));
        gl_Position = pc.mvp * vec4(w, 1.0);
        return;
    }
    if (inPosScale.w < 0.0 && int(inUv.x + 0.5) >= 20) {
        vec2 dd = base.xz - pc.model[0].xz;
        if (outside(base, dd)) return;
        float c = cos(inRotTint.x), s = sin(inRotTint.x);
        vec3 lp = inPos, ln = vec3(0.0, 1.0, 0.0);
        if (loose_leaf(inUv.x)) leaf_shape(lp, ln, base.xz, distance(base, scene.camera_pos.xyz) < 14.0 ? leaf_gust(base.xz, pc.color.xyz, pc.grass_params.z) : 0.0, pc.grass_params.z);
        lp *= -inPosScale.w;
        vec3 w = base + vec3(c * lp.x - s * lp.z, lp.y, s * lp.x + c * lp.z);
        if (packed_ground_part(inUv.x)) {
            vec3 up = strand_up(inRotTint.zw);
            w = base + strand_frame(up) * (w - base) + up * kStrandLift;
        }
        if (pc.grass_params.w > 0.5) w.y += floor(inRotTint.x / 6.2831853) * 0.004 * (1.0 - smoothstep(10.0, 26.0, distance(base, scene.camera_pos.xyz)));
        gl_Position = pc.mvp * vec4(w, 1.0);
        return;
    }
    // THE WILD FLORA (2026-12-13; parts 0..7 placed by tuft_place.comp flora_place): turned about the vertical, shrunk by its dissolve -
    // no sway in the shadow (a few centimetres; the colour pass sways it).
    if (inPosScale.w < 0.0 && int(inUv.x + 0.5) < 8) {
        vec2 dd = base.xz - pc.model[0].xz;
        if (outside(base, dd)) return;
        float sz = -inPosScale.w * (255.0 - floor(inRotTint.y)) / 255.0;
        if (sz < pc.model[0].w * 0.002) return;
        float c = cos(inRotTint.x), s = sin(inRotTint.x);
        vec3 lp = inPos * sz;
        vec3 w = base + vec3(c * lp.x - s * lp.z, lp.y, s * lp.x + c * lp.z);
        if (pc.grass_params.w > 0.5) w.y += floor(inRotTint.x / 6.2831853) * 0.004 * (1.0 - smoothstep(10.0, 26.0, distance(base, scene.camera_pos.xyz)));
        gl_Position = pc.mvp * vec4(w, 1.0);
        return;
    }
    // (12: a heather sprig - the heath's cushions shade the ground; its plume grass is a haze of hairs and casts none)
    if (inPosScale.w >= 0.0 || (int(inUv.x + 0.5) != 8 && int(inUv.x + 0.5) != 10 && int(inUv.x + 0.5) != 12)) return;
    float size = -inPosScale.w;
    vec2  d = base.xz - pc.model[0].xz;
    if (outside(base, d) || size < 0.05) return;
    float dist = distance(base, scene.camera_pos.xyz);
    float rot  = inRotTint.x;
    if (pc.grass_params.w > 0.5)
        base.y += floor(rot / 6.2831853) * 0.004 * (1.0 - smoothstep(10.0, 26.0, dist));
    float sway = clamp(fract(inUv.y * 32.0) / 0.98, 0.0, 1.0) * (int(inUv.x + 0.5) == 12 ? 0.5 : 1.0);      // (as scatter.vert)
    vec3  n = vec3(0.0, 1.0, 0.0);
    bool  gone;
    vec3  world = tuft_cd(inPos, n, base, size, rot, sway, floor(inUv.y * 32.0), dist,
                          false, pc.tex_params.x < 0.5, gone);
    if (gone) return;
    gl_Position = pc.mvp * vec4(world, 1.0);
}
