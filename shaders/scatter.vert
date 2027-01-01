#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"

// Ground clutter (AAA Phase 3): instanced lumpy-rock mesh. Same
// instancing + shadow-sampling pattern as grass.vert; distance fade
// collapses far instances so the rasteriser drops them.

layout(location = 0) in vec3 inPos;        // rock-local, unit-ish radius
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(location = 3) in vec4 inPosScale;   // .xyz base world, .w scale
layout(location = 4) in vec4 inRotTint;    // .x rotY, .yzw tint

#include "scene_ubo.glsl"
#include "bruna_lake.glsl"
#include "strand_place.glsl"

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;          // plants: xy = wind direction (world x, z), z = wind strength 0..1
    vec4 emissive;       // plants: the trail window - xy = world x, z of its corner, z = 1 / its side (m), w = 1 when there is one
    vec4 tex_params;
    vec4 grass_params;   // .x = max draw distance (m)
} pc;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vColor;
layout(location = 2) out vec3 vWorldPos;
layout(location = 3) out float vSunShadow;
layout(location = 4) out float vCullKill;
layout(location = 5) out float vDistToCam;
layout(location = 6) out vec4 vPrevClip;
layout(location = 7) out vec2 vUv;
layout(location = 8) out vec3 vObj;            // rock: object-space hull point
layout(location = 9) flat out vec4 vInst;      // rock: base xyz, scale
layout(location = 10) flat out vec2 vRotSeed;  // rock: rotY, shape seed
layout(location = 11) out vec3 vStoneN;        // rock: local surface normal, loose stone: support direction
layout(location = 12) flat out float vDry;     // GPU-placed grass: how dry it is by its altitude (scene_ubo.glsl grass_alt_dry), 0..1
layout(location = 13) flat out vec4 vGround;  // GPU-placed and hand-placed grass blades: the ground's albedo under the clump (rgb, grass_ground.glsl) and how dead its grass is (a)

layout(set = 0, binding = 6) uniform sampler2D u_terrain_shadow;
layout(set = 0, binding = 7) uniform sampler2DShadow u_sun_shadow_map;
layout(set = 0, binding = 17) uniform sampler2D u_heightmap_full;      // the home tile's heights (m), 2048 m square
layout(set = 0, binding = 13) uniform sampler2D u_grass_mask;          // the lawn: r = grass, g = slope
#include "climate_read.glsl"
#include "dry_ground.glsl"
#include "grass_ground.glsl"      // the ground's colour under a clump (getMaterial's twin): the blades take its hue, dead on brown ground
layout(set = 0, binding = 41) uniform sampler2D u_trail;               // where people and cars have just been (grass_trail.cpp)
layout(set = 0, binding = 43) uniform sampler2D u_trail_h;             // ... and between which heights they stood
layout(set = 0, binding = 45) uniform sampler3D u_wind;                // the wind field round the camera (wind_fluid.cpp)

// Grass tufts: their own model (the reference game's foliage vertex shader).
#include "tuft_cd.glsl"
// The sea's life (parts 31..35): weed in the waves, fish, gulls, rafts (sea_life.glsl).
layout(set = 0, binding = 52) uniform sampler2DArray u_ww_disp;        // the wind sea's four FFT cascades' displacement (water_sim.cpp; xyz, y = height)
#include "sea_life.glsl"
// What hangs over the rock (parts 15 and 78: rock_plants.glsl).
#include "rock_plants.glsl"
// A KELP RAFT (part 35) rides the water: the sea's level, the wind sea's cascades at the vertex (the
// same pictures the drawn sea is made of - water_grid.vert) and the swell at the eye (water_swell.x;
// its waves are 120 - 400 m long, so within a raft's reach of the eye it is nearly the same).
vec3 sl_raft(vec3 lp, vec3 base, float scale, float rot) {
    float c = cos(rot), s = sin(rot);
    vec3  w = vec3(c * lp.x - s * lp.z, lp.y, s * lp.x + c * lp.z) * scale + base;
    float h = 0.0;
    if (scene.water_fft.x > 0.5 && scene.water_fft.y > 0.5)
        for (int i = 0; i < 4; ++i) h += textureLod(u_ww_disp, vec3(w.xz / scene.water_fft_L[i], float(i)), 0.0).y;
    w.y = sl_sea_level() + h + scene.water_swell.x + lp.y * scale - 0.04;
    return w;
}

void main() {
    vDry = 0.0;
    vGround = vec4(0.0);
    // Leaf blades (part 3) pack sway base + along-leaf coordinate in uv.y.
    float plant_sway = inUv.y;
    // (11 .. 13: the heath - a plume stalk, a heather sprig (woody: it moves half as much), a plume grass's leaf; 14: a meadow's stalk with its spike of flowers)
    bool  heath_part = int(inUv.x + 0.5) >= 11 && int(inUv.x + 0.5) <= 14;
    if (int(inUv.x + 0.5) == 8 || int(inUv.x + 0.5) == 10 || int(inUv.x + 0.5) == 15 || heath_part) plant_sway = fract(inUv.y * 32.0) / 0.98 * (int(inUv.x + 0.5) == 12 ? 0.5 : 1.0);        // grass blade: free tip
    else if (int(inUv.x + 0.5) >= 3) plant_sway = floor(inUv.y * 32.0) / 32.0 + 0.25 * fract(inUv.y * 32.0) / 0.98;
    // (76, 77: a photographed leaf or flower - its uv is all picture, it sways by its height: engine/scatter_photo_meshes.inl photo_sway)
    if (int(inUv.x + 0.5) == 76 || int(inUv.x + 0.5) == 77) plant_sway = clamp(inPos.y * 2.2, 0.0, 1.0);
    vec3  base  = inPosScale.xyz;
    float scale = inPosScale.w;
    float rot   = inRotTint.x;
    vec3  tint  = inRotTint.yzw;
    // (three builds: scatter.frag. A build's own kind is known when it is compiled; what is not in it falls away.)
    // Grass tufts. Those placed on the GPU (tuft_place.comp) come with a negative size - they
    // are already faded by the placement - and with their dissolve packed into the red.
#ifdef VIBE_BLADES
    const bool tuft = true;         // (parts 8 = a blade, 10 = a flowering stalk, 11 .. 14; 9 is the water lily's pad)
#else
    const bool tuft = false;
#endif
    bool  placed = tuft && scale < 0.0;
    // Small debris (species 19..26, parts 20..27: scatter_debris_meshes.inl, placed by tuft_place.comp):
    // always GPU-placed (no fade of its own), its colour plain, laid flat on the ground below.
#if defined(VIBE_BLADES) || defined(VIBE_STONES)
    const bool debris = false, sea = false;
    const int  sea_part = 0;
#else
    bool debris = packed_ground_part(inUv.x);
    int  sea_part = int(inUv.x + 0.5);
    bool sea = (sea_part >= 31 && sea_part <= 35) || (sea_part >= 61 && sea_part <= 74);      // (61..74: the reef, 2026-12-25)
#endif
    if (debris) { placed = true; scale = abs(scale); tint.r = tint.r / 0.99; }
    // The sea's life (parts 31..35, sea_life.glsl): always GPU-placed, no fade of its own.
    if (sea) { placed = true; scale = abs(scale); }
    // THE STONE CARPET (part 40: engine/stone_carpet.h, placed by tuft_place.comp carpet_place): always GPU-placed, its own
    // transform below (tilted onto the slope, sunk by its share), its colour a factor round the ground's tone (scatter.frag).
#ifdef VIBE_STONES
    const bool carpet = true;
#else
    const bool carpet = false;
#endif
    if (carpet) { placed = true; scale = abs(scale); }
    // WHAT HANGS OVER THE ROCK (engine/rock_plants.h): placed on the CPU, its record the edge it hangs at; its colour the grass's or its photo's.
#ifdef VIBE_STONES
    const bool hang = false;
#else
    bool hang = rp_part(inUv.x);
#endif
    if (hang) tint = mix(vec3(0.085, 0.190, 0.042), vec3(0.185, 0.285, 0.068), inRotTint.w);
    // THE WILD FLORA (2026-12-13; tuft_place.comp flora_place): the flowers, ferns, shrubs it places in the lists of the hand-placed
    // plants come with a negative size and their dissolve packed into the red (as the tufts'); they shrink by it.
    bool  flora = !tuft && !debris && !sea && !carpet && scale < 0.0;
    float flora_fade = 1.0;
    if (flora) { placed = true; scale = abs(scale); flora_fade = (255.0 - floor(tint.r)) / 255.0; tint.r = fract(tint.r) / 0.99; tint.g = tint.g / 0.99; }
    float dissolve = 1.0;
    if (tuft && placed && tint.b>=4.0) {
        scale=abs(scale);
        tint=mix(vec3(.067,.153,.030),vec3(.157,.343,.073),fract(tint.b));
        dissolve=3.0; // keep the cut grass colour independent of the buried terrain
    } else if (tuft) {
        scale = abs(scale);
        float fb = floor(tint.r);
        if (fb > 0.0 || placed) { dissolve = (255.0 - fb) / 255.0; tint.r = fract(tint.r) / 0.99; }
        // (blue + 2: the colour is the plant's own - the heath's kinds and the russet grass in it, tuft_place.comp;
        //  it rides on to scatter.frag as dissolve + 2)
        if (placed && tint.b > 1.5) { tint.b -= 2.0; dissolve += 2.0; }
        // GRASS BY ALTITUDE (2026-12-06; scene_ubo.glsl grass_alt_dry): the placement sends where the snow starts on
        // the clump's own ground (its slow noise, its aspect) in the green's whole part, in metres over 40 - the
        // clump is as dry as the ground under it is drawn (getMaterial), one value for all its blades.
        float kept = 0.0;
        if (placed) {
            float lq = floor(tint.g);
            kept = floor(lq / 200.0) / 3.0;      // (kept ground: engine/kept_ground.h)
            lq   = mod(lq, 200.0);
            tint.g = fract(tint.g) / 0.99;
            if (lq > 0.5) vDry = grass_alt_dry(base.xz, green_height(base.y, base.xz), lq + 40.0);
        }
        // THE GROUND'S COLOUR UNDER THE CLUMP (2026-12-11; grass_ground.glsl): a blade (8, 10, 13) whose colour is not
        // its own takes this hue and turns straw where the ground is brown (scatter.frag) - so the grass near by has
        // the patches the ground shows from afar. Once per clump (flat): the same at every vertex.
        if (dissolve < 1.5) {
            float dry = rm_dry(base.xz);
            vDry = max(vDry, smoothstep(0.22, 0.46, dry));
            vec3 g = grass_ground_colour(base, distance(base, scene.camera_pos.xyz), vDry, dry);
            // (beside roads and between buildings it is mown and seldom dead: as its floor, terrain_rm_main_light.glsl g_rm_tidy)
            vGround = vec4(mix(g, vec3(0.055, 0.098, 0.036), 0.60 * kept), grass_ground_dead(g) * (1.0 - 0.70 * kept));
            // (dry country: straw, blade by blade, and paler than green grass - vDry over 1: scatter.frag)
            if (dry > 0.2) {
                float k = smoothstep(0.26, 0.52, dry + 0.26 * dry_patches(base.xz));
                vGround.a = max(vGround.a, k); vDry += k;
            }
        }
    }

    // Water lilies (the only plants that float: their base is AT the water level - scatter.cpp,
    // river_plants.h) part round a player wading or swimming through them: the reference game's
    // swamp rule - within a radius that grows with how deep the body is in the water, pushed away
    // by (1 - d / R)^3 x that depth.
    if (abs(base.y - scene.water_params.y) < 0.01 ||
        (abs(base.y - scene.water_params.y - brunaLakeRise) < .01 && scene.globe_info.x < .5 && brunaLakeZone(base.xz))) {
        // (the player's BODY - scene.water_body, its middle 0.9 m over the feet -, not the camera:
        //  in third person or from a car the camera is elsewhere)
        float body = clamp(base.y - (scene.water_body.y - 0.9), 0.0, 1.5);      // (how deep the player stands in the water)
        vec2 dv = base.xz - scene.water_body.xz;
        float dd = length(dv);
        float R = 0.9 + 1.3 * body;
        if (body > 0.03 && dd < R) {
            float k = pow(1.0 - dd / R, 3.0) * min(body, 1.5);
            base.xz += (dd > 1e-3 ? dv / dd : vec2(1.0, 0.0)) * (k * R * 0.8);
        }
    }
    float dist = distance(base, scene.camera_pos.xyz);
    // Plants on raymarched terrain: rise with its close-range ground
    // relief (whole turns of `rot` = lift in 4 mm steps, scatter.cpp),
    // faded over the same 10 - 26 m as terrain_raymarch.frag.
    if (pc.grass_params.w > 0.5 && !hang)
        base.y += max(floor(rot / 6.2831853), 0.0) * 0.004 * (1.0 - smoothstep(10.0, 26.0, dist));
    float max_d = max(pc.grass_params.x, 10.0);
    // Smooth shrink over the last 25% so the cull never pops; small
    // pebbles fade earlier than boulders (they're sub-pixel sooner).
    // Capped tighter than grass: a 0.5 m rock at 120 m is a 2-px dark
    // dot — pepper, not detail.
    float reach = max_d * clamp(scale * 2.2 + 0.22, 0.22, 0.85);
    float fade = 1.0 - smoothstep(reach * 0.75, reach, dist);
    // Plants thin out with distance instead of all vanishing at the range
    // limit: from 35 % of the reach a growing share (up to 70 %) shrinks
    // away, chosen by a per-plant hash, and the rest grows a little so a
    // flower drift keeps its colour.
    if (placed) fade = flora ? flora_fade : 1.0;
    else {
        float thin = smoothstep(reach * 0.35, reach * 0.9, dist) * 0.7;
        float ph = fract(sin(dot(base.xz, vec2(12.9898, 78.233))) * 43758.5453);
        fade *= smoothstep(thin - 0.10, thin + 0.02, ph + 0.02) * (1.0 + 0.6 * thin);
        // Winter: the flowers and the water lilies have died back - they bloomed on the ice (2026-12-29). The reeds stand, as straw (scatter.frag).
        if (!tuft && !debris && !sea && !carpet && !hang && !(tint.r > 0.28 && tint.r < 0.5 && tint.g > 0.3 && tint.b < 0.25 && tint.g < tint.r * 1.25))
            fade *= 1.0 - smoothstep(0.25, 0.60, scene.season.w);
    }
    vCullKill = (fade < 0.03) ? 1.0 : 0.0;
    if (vCullKill > 0.5) {
        gl_Position = vec4(2.0, 2.0, dz_buf(2.0), 1.0);
        vPrevClip   = gl_Position;
        vNormal = vec3(0, 1, 0); vColor = vec3(0);
        vWorldPos = vec3(0); vSunShadow = 0.0; vDistToCam = 0.0;
        vUv = vec2(0.0);
        return;
    }

    float c = cos(rot), s = sin(rot);
    mat3 R = mat3(vec3(c, 0, s), vec3(0, 1, 0), vec3(-s, 0, c));
    vec3 lpos = inPos;
    vRotSeed = vec2(rot, tuft ? dissolve : fract(sin(dot(base.xz, vec2(41.3, 17.9))) * 951.135) * 40.0);
    vObj = lpos;
    vStoneN = vec3(0.0, 1.0, 0.0);
    vInst = vec4(base, scale * fade);
    vec3 world = R * (lpos * scale * fade) + base;
    // Grass tufts: their own model (tuft_cd.glsl).
    vec3 wnormal = R * inNormal;
    if (debris) {
        // Use the same slope as the shadow, including beyond the home height map.
        vec3 gn = strand_up(tint.gb);
        tint.gb = fract(tint.gb);
        mat3 G = strand_frame(gn);
        vec3 ln = inNormal;
        if (loose_leaf(inUv.x)) leaf_shape(lpos, ln, base.xz, dist < 14.0 ? leaf_gust(base.xz, pc.color.xyz, pc.grass_params.z) : 0.0, pc.grass_params.z);
        world = G * (R * (lpos * scale)) + base + gn * kStrandLift;
        wnormal = G * (R * ln);
    }
    // THE STONE CARPET: the record's up axis (octahedral, 2 x 11 bits), colour (3 x 8 bits, 1/128), buried share and moss
    // (tuft_place.comp carpet_place). uv.y of the mesh = half its height; the ground line goes to local y 0.
    float sc_h = 0.0;
    if (carpet) {
        float q = inRotTint.y;
        vec2  oe = vec2(floor(q / 2048.0), mod(q, 2048.0)) / 2047.0 * 2.0 - 1.0;
        vec3  up = normalize(vec3(oe.x, max(1.0 - abs(oe.x) - abs(oe.y), 0.05), oe.y));
        float bw = inRotTint.w;
        float bury = stone_bury(bw, rot, dist);
        vec3  build = stone_build(base.xz);
        // Winter's snow lies deeper than most of these stand out of the ground: only a stone well over it is there. (One that
        // just broke the surface was a bright flat chip on the snow, its foot cut off by a sheet with no trace of it.)
        if (2.0 * inUv.y * build.y * scale * (1.0 - bury) < scene_snow() * 0.42) {
            vCullKill = 1.0;
            gl_Position = vec4(2.0, 2.0, dz_buf(2.0), 1.0);
            vPrevClip   = gl_Position;
            vNormal = vec3(0, 1, 0); vColor = vec3(0);
            vWorldPos = vec3(0); vSunShadow = 0.0; vDistToCam = 0.0;
            vUv = vec2(0.0);
            return;
        }
        vec3  lp = inPos;
        lp.y += inUv.y * (1.0 - 2.0 * bury);
        lp *= build;
        vec3 gt = normalize(cross(up, vec3(0.0, 0.0, 1.0)));
        mat3 G = mat3(gt, up, cross(gt, up));
        world = G * (R * (lp * scale)) + base;
        wnormal = G * (R * normalize(inNormal / build));
        sc_h = lp.y * scale;                                   // (metres over the ground line)
        // A finger's width toward the eye, on its line of sight: the soil's raised grains no longer cut a flat stone in pieces.
        vec3 to_eye = scene.camera_pos.xyz - world;
        world += to_eye * (min(0.05 * scale, 0.014) / max(length(to_eye), 0.5));
        float cw = inRotTint.z;
        tint = vec3(floor(cw / 65536.0), mod(floor(cw / 256.0), 256.0), mod(cw, 256.0)) / 128.0;
        vStoneN = up;
        vGround = vec4(mod(floor(bw / 256.0), 256.0) / 255.0, bury, inUv.y * build.y * scale, floor(bw / 65536.0) / 255.0);      // (moss, buried share, half the height in metres, the sandstone country)
    }
    if (sea) {
        // (pc.grass_params.z: the animation clock - VIBE_TEST_ANIM_TIME holds it)
        float tt = pc.grass_params.z;
        wnormal = inNormal;
        if (sea_part == 31 || sea_part == 32) world = sl_weed(lpos, wnormal, base, scale, rot, sea_part == 32, tt);
        else if (sea_part == 33) world = sl_fish(lpos, wnormal, clamp((inUv.x - 33.0) / 0.4, -1.0, 1.0), inUv.y, base, scale, rot, tint, tt);
        else if (sea_part == 34) world = sl_gull(lpos, wnormal, inUv.y, base, scale, rot, tint, tt);
        else if (sea_part == 74) world = sl_bubble(inNormal, inUv.y, base, rot, tt);
        else if (sea_part >= 69) world = sl_reef_swims(sea_part, lpos, wnormal, clamp((inUv.x - float(sea_part)) / 0.4, -1.0, 1.0), inUv.y, base, scale, rot, tint, tt);
        else if (sea_part >= 61) world = sl_reef_grown(sea_part, lpos, wnormal, inUv.y, base, scale, rot, tt);
        else { world = sl_raft(lpos, base, scale, rot); wnormal = normalize(R * inNormal); }
    }
    if (hang) {
        wnormal = inNormal;
        world = rp_bend(lpos, wnormal, base, scale * fade, rot, inRotTint.y, inRotTint.z, pc.grass_params.z,
                        pc.color.z * wind_gust(base.xz, normalize(pc.color.xy + vec2(1e-4, 0.0)), pc.grass_params.z));
    } else if (tuft) {
        wnormal = inNormal;
        bool gone;
        world = tuft_cd(lpos, wnormal, base, scale * fade, rot, clamp(plant_sway, 0.0, 1.0), floor(inUv.y * 32.0), dist,
                        !placed, pc.tex_params.x < 0.5, gone);
        if (gone) {
            vCullKill = 1.0;
            gl_Position = vec4(2.0, 2.0, dz_buf(2.0), 1.0);
            vPrevClip   = gl_Position;
            vNormal = vec3(0, 1, 0); vColor = vec3(0);
            vWorldPos = vec3(0); vSunShadow = 0.0; vDistToCam = 0.0;
            vUv = vec2(0.0);
            return;
        }
    }
    // Other plants: wind sway weighted by uv.y (0 at the root, 1 at the tips).
    if (!tuft && !debris && !sea && !carpet && !hang && plant_sway > 0.0) {
        float t = pc.grass_params.z;
        float ph = dot(base.xz, vec2(0.37, 0.23));
        vec2 wd = normalize(vec2(0.8, 0.45));
        float s = sin(t * 2.1 + ph) * 0.7 + sin(t * 4.7 + ph * 1.9) * 0.3 + 0.25;
        world.xz += wd * (s * 0.06 * scale * plant_sway * plant_sway);
        world.y  -= abs(s) * 0.015 * scale * plant_sway;
    }
    // Broadleaf herbs and flowers use the same persistent, height-gated
    // footprint field as blades. Keep roots anchored and shorten as they bend.
    if (!tuft && !debris && !sea && !carpet && !hang &&
        pc.emissive.w > 0.5 && dist < 48.0 && int(inUv.x+0.5) != 9) {
        vec2 uv = (base.xz - pc.emissive.xy)*pc.emissive.z;
        if (all(greaterThan(uv,vec2(0))) && all(lessThan(uv,vec2(1)))) {
            vec4 trail = textureLod(u_trail,uv,0.0);
            if (trail.w > 0.002) {
                vec3 stem = world - base;
                vec2 span = textureLod(u_trail_h,uv,0.0).xy;
                if (base.y > span.x-1.0 && base.y < span.y+0.2) {
                    vec2 dir = trail.xy / max(length(trail.xy),0.001);
                    float h = max(0.0, world.y-base.y);
                    float angle = clamp(trail.w,0.0,1.0)*1.23 * smoothstep(0.0,0.16,h);
                    world.xz += dir*(h*sin(angle));
                    world.y -= h*(1.0-cos(angle));
                    wnormal = normalize(wnormal + vec3(dir.x,0.0,dir.y)*sin(angle)*0.45);
                }
                if (trail.z > 0.001)
                    world = mix(world, base + crushed_stem(stem, vec3(0,1,0), trail.xy),
                                smoothstep(0.04, 0.74, trail.z));
            }
        }
    }
    vUv = carpet ? vec2(inUv.x, sc_h) : inUv;

    gl_Position = pc.mvp * vec4(world, 1.0);
    vPrevClip   = pc.prev_mvp * vec4(world, 1.0);
    // (what swims and sways under water: where it was a frame ago, so the upscaler does not smear it - water_sun.w is the
    //  clock's step)
    if (sea && sea_part >= 61 && scene.water_sun.w > 0.0) {
        vec3 pn = inNormal;
        float tp = pc.grass_params.z - scene.water_sun.w;
        vec3 pw = sea_part == 74 ? sl_bubble(inNormal, inUv.y, base, rot, tp) : sea_part >= 69 ? sl_reef_swims(sea_part, lpos, pn, clamp((inUv.x - float(sea_part)) / 0.4, -1.0, 1.0), inUv.y, base, scale, rot, tint, tp)
                                 : sl_reef_grown(sea_part, lpos, pn, inUv.y, base, scale, rot, tp);
        vPrevClip = pc.prev_mvp * vec4(pw, 1.0);
    }
    // (a leaf that rocks: where it was a frame ago)
    if (debris && dist < 14.0 && loose_leaf(inUv.x) && scene.water_sun.w > 0.0) {
        float tp = pc.grass_params.z - scene.water_sun.w;
        vec3  lp = inPos, ln = inNormal, gn = strand_up(inRotTint.zw);
        leaf_shape(lp, ln, base.xz, leaf_gust(base.xz, pc.color.xyz, tp), tp);
        vPrevClip = pc.prev_mvp * vec4(strand_frame(gn) * (R * (lp * scale)) + base + gn * kStrandLift, 1.0);
    }
    vWorldPos   = world;
    vNormal     = wnormal;
    vColor      = tint;
    vDistToCam  = dist;

    // Hybrid sun shadow sampled at the rock's TOP, not its base — the
    // base sits exactly at the terrain depth in the shadow map, so a
    // base sample self-shadows (acne) and every rock rendered black.
    // (Only where there is no lighting pass: nobody else reads it - scatter.frag.)
    float shadow = 0.0;
    if (scene.terrain_disp_params.w < 0.5) {
        vec3 probe = base + vec3(0.0, scale + 0.08, 0.0);
        vec4 lc = scene.light_vp * vec4(probe, 1.0);
        vec3 lndc = lc.xyz / lc.w;
        vec2 luv  = lndc.xy * 0.5 + 0.5;
        bool inFrustum = lndc.z >= 0.0 && lndc.z <= 1.0 &&
                         all(greaterThanEqual(luv, vec2(0.0))) &&
                         all(lessThanEqual(luv, vec2(1.0)));
        if (inFrustum) {
            shadow = 1.0 - textureLod(u_sun_shadow_map,
                                      vec3(luv, lndc.z - 0.00005), 0.0);
        } else {
            vec2 buv = (base.xz / 2048.0) + vec2(0.5);
            if (all(greaterThanEqual(buv, vec2(0.0))) &&
                all(lessThanEqual(buv, vec2(1.0)))) {
                shadow = step(0.5, textureLod(u_terrain_shadow, buv, 0.0).r);
            }
        }
    }
    vSunShadow = shadow;
}
