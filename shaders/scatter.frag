#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_nonuniform_qualifier : require      // (rock_pictures.glsl)
#include "depth_conv.glsl"

// The small plants, the grass and the loose stones: their colour, normal and roughness into the G-buffer. The lighting
// pass (deferred_lighting.frag) lights them; without it they are lit here (at the end).

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vColor;
layout(location = 2) in vec3 vWorldPos;
layout(location = 3) in float vSunShadow;
layout(location = 4) in float vCullKill;
layout(location = 5) in float vDistToCam;
layout(location = 6) in vec4 vPrevClip;
layout(location = 7) in vec2 vUv;
layout(location = 8) in vec3 vObj;
layout(location = 9) flat in vec4 vInst;
layout(location = 10) flat in vec2 vRotSeed;
layout(location = 11) in vec3 vStoneN;
layout(location = 12) flat in float vDry;      // GPU-placed grass: its dryness by altitude (scatter.vert; scene_ubo.glsl grass_alt_dry)
layout(location = 13) flat in vec4 vGround;    // grass blades: the ground's albedo under the clump (rgb) and how dead its grass is (a) - scatter.vert, grass_ground.glsl

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;   // .y = 1 for plants
} pc;

// THREE BUILDS OF THIS FILE (2026-12-29; tools/cmake/shaders.cmake, pipelines_setup.cpp init_scatter_pipeline), each with only the code of
// what it draws, so the compiler can drop the rest (docs/systems/rendering.md "The small plants in three builds"):
//   VIBE_STONES  the loose stones (part 40): nothing is cut out of them, so their depth is tested and written before the shading
//   VIBE_BLADES  the grass and the heath (parts 8, 10 .. 14)
//   neither      all other plants, the debris and the sea's life
// The depth is the triangle's own: a write of gl_FragDepth, even of the same value, costs the early depth write.
#ifdef VIBE_STONES
layout(early_fragment_tests) in;
#endif
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outMotion;
layout(location = 2) out vec4 outGBuffer0;
layout(location = 3) out vec4 outGBuffer1;

const int kTextureCount = 99;      // (the whole set, cube.frag's: 45 = the rock scan for THE STONE CARPET)
layout(set = 0, binding = 3) uniform sampler2D u_albedo[kTextureCount];
layout(set = 0, binding = 4) uniform sampler2D u_normal[kTextureCount];

layout(set = 0, binding = 32) uniform sampler2D u_cloud_shadow;   // sunlight through the cloud layer (clouds.comp)
#define CLOUD_SHADOW_MAP u_cloud_shadow
#include "scene_ubo.glsl"
#include "bruna_lake.glsl"
#include "sky_light.glsl"       // the sky's light on a surface: ONE source for every lit shader
#include "volcanic_rock.glsl"

#include "rock_sdf.glsl"
#include "ground_fx.glsl"      // (VIBE_TEST_DEBRIS: gfx.lsd_fade.z)
#include "water_course.glsl"   // the stream's surface (wc_stream_surface)
#include "shore_wet.glsl"      // materials at the water: a stone at the waterline is wet, weed on its top under water
#include "shore_tidal.glsl"    // the tidal zone on stones by the sea (sw_tidal)
#include "heath_cards_cut.glsl"   // the heath's cards: the cut that keeps a mip's cover (written by tools/foliage/make_heath_cards.py)
#include "plant_cards_cut.glsl"   // the photographed leaves and flowers: the same for theirs (tools/foliage/make_plant_cards.py)
#include "sea_life.glsl"       // the sea's life (parts 31..35): sl_sea_level

#include "nm_height.glsl"      // nm_ground_grad: a scan's normal and its height
#include "ground_sample.glsl"
#include "stone_scan.glsl"      // THE STONE CARPET's photographs
#include "strand_place.glsl"    // ... and each stone's build

// Plants only need the base colour at the centre of the clump.
bool sc_ground_colour(vec2 xz, float dist, out vec3 alb) {
    alb = vec3(0.0);
    float t0 = gfx.paste.y;
    if (t0 <= 0.0) return false;
    float l0 = floor(max(log2(max(dist / t0, 1.0)), gfx.paste.z));
    if (l0 > 6.0) return false;
#ifdef VIBE_METAL
    float span0 = 1024.0 * 0.0075 * exp2(l0);
#else
    float span0 = 2048.0 * 0.0075 * exp2(l0);
#endif
    if (max(abs(xz.x - scene.camera_pos.x), abs(xz.y - scene.camera_pos.z)) > 0.47 * span0) return false;
    vec4 a = textureLod(u_gp_bake_a, vec3(xz / span0, l0), 0.0);
    alb = a.rgb * a.rgb;
    return true;
}

vec2 _octa_encode(vec3 n) {
    n /= (abs(n.x) + abs(n.y) + abs(n.z));
    vec2 e = (n.z >= 0.0)
        ? n.xy
        : ((1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0,
                                     n.y >= 0.0 ? 1.0 : -1.0));
    return e * 0.5 + 0.5;
}

// A LEAF THAT LAY THERE A WINTER (2026-12-30): blotches a centimetre across, dark specks, the edge browned and bitten; an even
// colour with ribs on it read as cut paper. A factor on its colour; within 9 m, the mean stays what it was. across: 0 the rib, 1 the edge.
vec3 leaf_worn(float across, float t, float seed) {
    float k = 1.0 - smoothstep(3.5, 9.0, vDistToCam);
    if (k <= 0.0) return vec3(0.90);
    float blot = rk_vnoise(vec3(vObj.xz * 85.0, seed * 37.0)), fine = rk_vnoise(vec3(vObj.xz * 340.0, seed * 11.0));
    float tooth = fract(t * 19.0 - 0.5 * across);
    if (across > 1.0 - k * (0.05 + 0.13 * tooth + 0.34 * smoothstep(0.62, 0.86, blot))) discard;
    vec3  lam = mix(vec3(0.60, 0.54, 0.50), vec3(1.42, 1.36, 1.18), smoothstep(0.22, 0.78, 0.72 * blot + 0.28 * fine));
    lam *= (1.0 - 0.55 * smoothstep(0.70, 0.80, fine)) * mix(1.06, 0.62, smoothstep(0.55, 1.0, across + 0.35 * (blot - 0.5)));
    return mix(vec3(0.90), lam, k);
}

void main() {
#ifndef VIBE_STONES
    if (vCullKill > 0.5) discard;
#endif

    vec3 N = normalize(vNormal);
#if defined(VIBE_STONES)
    const bool carpet = true, blade = false, gravel = false, photo = false;
    int part = 40;
#elif defined(VIBE_BLADES)
    const bool carpet = false, blade = true, gravel = false, photo = false;
    int part = int(vUv.x + 0.5);
#else
    const bool carpet = false, blade = false;
    int part = int(vUv.x + 0.5);
    bool gravel = part == 22 || part == 26 || part == 27;
    bool photo = part >= 76 && part <= 78;      // (a photographed leaf or flower)
#endif
    vec3 wpos = vWorldPos;
    if (!carpet) {
        // Two-sided cards / fronds: face the normal toward the viewer.
        vec3 V = normalize(scene.camera_pos.xyz - vWorldPos);
        if (dot(N, V) < 0.0) N = -N;
    }

    vec3 albedo = vColor;
    // Sample directly below the fragment. A single stone can span the edge of a clay patch.
    bool hasg = false;
    vec3 gcl = vec3(0.0);
    float gh = 0.0;                       // (the height the ground is raised by there, 0 .. 1)
    float damp = vGround.x;
    // Asphalt and dirt roads supply a darker aggregate tint directly.
    bool roadGrit = part==26 && vColor.r<.17;
    if (carpet || (gravel && !roadGrit)) {
        float land;
        vec3 n;
        float over = carpet ? smoothstep(0.0, 0.5 * vGround.z, vUv.y) : 0.0;
        hasg = gp_bake(wpos, gp_stone_dist(vDistToCam, vInst.w, over), false, true, gcl, gh, n, land);
        // (by a road the mean has asphalt in it and is refused)
        if (!hasg && over > 0.0) hasg = gp_bake(wpos, vDistToCam, false, true, gcl, gh, n, land);
        if (carpet) damp *= hasg ? 1.0 - grass_ground_dead(gcl) : 0.0;
    }
    // THE STONE CARPET (part 40, 2026-12-13; engine/stone_carpet.h, tuft_place.comp carpet_place): a stone's own material at
    // ITS scale - since 2026-12-28 a real stone's photograph and fine normal (stone_scan.glsl; until then the rock wall's scan
    // laid on it three ways, seven reads) - round the tone of the ground it lies on (the baked ground texture under it: the
    // scree's, the rock's, the sandstone's own colour) times the stone's own factor; moss on its top where the ground is damp; its
    // foot in the soil with a crease; darker toward the ground (the light it does not get there - the stones are not in the
    // ray-traced scene); wet and glossy in the rain.
    float c_rough = 0.8;
    bool  sb_on = (scene.rm_perf.flags & 262144) == 0;      // (stoneblend, 2026-12-13; VIBE_NO_STONE_SKY=1: off)
    if (carpet) {
        // A grazing face on a tiny stone can occupy a whole pixel. Gradually
        // average its response with the supporting slope as the footprint falls.
        float size  = max(vInst.w, 0.001);
        float small = smoothstep(48.0, 174.0, vDistToCam / size);
        float share = vDistToCam * 2.0 * scene.viewport.w / size;      // (a pixel's share of the stone's width)
        vec3  build = stone_build(vInst.xz);
        vec3  op = vObj * build * (size * 3.0), opx = dFdx(op), opy = dFdy(op);      // (the close grain's own space: three repeats a metre)
        float settled = smoothstep(0.55, 1.04, vGround.y);
        float blend = mix(small * 0.68, 0.96, settled);
        float hgt = 0.53, grain = 1.0;
        vec3  photo_c = vec3(1.0);
        float nk = 0.7 * (1.0 - smoothstep(6.0, 22.0, vDistToCam)) * (1.0 - small);
        float shape = floor((vUv.x - 40.0) * 16.0 + 0.5);
        bool  worn  = shape == 3.0 || shape == 7.0;            // (river stones)
        {
            vec3 sc_n;
            float tile = shape + (fract(vRotSeed.y * 1.7) < 0.55 ? 0.0 : 8.0);
            if (stone_scan(vObj, tile, photo_c, sc_n)) {
                grain = max(dot(photo_c, vec3(0.3333)), 0.05);
                photo_c /= grain;
                grain = clamp(pow(grain, 1.35), 0.3, 2.2);
                hgt = clamp(0.53 + 0.8 * (grain - 1.0), 0.0, 1.0);      // (the pits are the dark of it: make_stones.py)
                // THE CLOSE GRAIN (2026-12-28): a stone's picture is 256 points wide, soft on one that fills a part of the screen. From
                // where a pixel is finer than it on, the rock scan's crystals, pits and hairline cracks lie on it, from the three
                // sides of the stone's own space - no more reads than the stones close by cost.
                float dk = 1.0 - smoothstep(0.0030, 0.0110, share);
                if (dk > 0.0) {
                    vec3 q = op + vRotSeed.y, w = sc_n * sc_n, t = vec3(0.0), bump = vec3(0.0);
                    w *= w; w *= step(0.04, w); w /= w.x + w.y + w.z;
                    float hs = 0.0;
                    if (w.x > 0.0) { vec4 s = nm_ground_grad(7, q.zy, opx.zy, opy.zy); t += w.x * textureGrad(u_albedo[7], q.zy, opx.zy, opy.zy).rgb; bump += w.x * vec3(0.0, 0.5 - s.y, s.x - 0.5); hs += w.x * s.a; }
                    if (w.y > 0.0) { vec4 s = nm_ground_grad(7, q.xz, opx.xz, opy.xz); t += w.y * textureGrad(u_albedo[7], q.xz, opx.xz, opy.xz).rgb; bump += w.y * vec3(s.x - 0.5, 0.0, 0.5 - s.y); hs += w.y * s.a; }
                    if (w.z > 0.0) { vec4 s = nm_ground_grad(7, q.xy, opx.xy, opy.xy); t += w.z * textureGrad(u_albedo[7], q.xy, opx.xy, opy.xy).rgb; bump += w.z * vec3(s.x - 0.5, 0.5 - s.y, 0.0); hs += w.z * s.a; }
                    vec3  tm = textureLod(u_albedo[7], vec2(0.5), 12.0).rgb;
                    float g  = clamp(dot(t, vec3(0.3333)) / max(dot(tm, vec3(0.3333)), 0.02), 0.45, 1.7);
                    grain *= mix(1.0, g * mix(0.72, 1.08, smoothstep(0.15, 0.5, hs)), dk * (worn ? 0.55 : 0.8));
                    sc_n   = normalize(sc_n + bump * (dk * (worn ? 0.8 : 1.5)));
                    hgt    = mix(hgt, clamp(0.6 * hgt + 0.5 * hs, 0.0, 1.0), dk);
                }
                sc_n = normalize(sc_n / build);
                grain = mix(grain, 1.0, small); hgt = mix(hgt, 0.53, small);
                // the stone's turn, then its lean on the slope (scatter.vert)
                float rc = cos(vRotSeed.x), rs = sin(vRotSeed.x);
                sc_n = vec3(rc * sc_n.x - rs * sc_n.z, sc_n.y, rs * sc_n.x + rc * sc_n.z);
                vec3 up = normalize(vStoneN), gt = normalize(cross(up, vec3(0.0, 0.0, 1.0)));
                sc_n = gt * sc_n.x + up * sc_n.y + cross(gt, up) * sc_n.z;
                // (a face the mesh's own outline has turned from the eye keeps the mesh's normal)
                N = normalize(mix(N, sc_n, smoothstep(-0.15, 0.15, dot(sc_n, normalize(scene.camera_pos.xyz - vWorldPos)))));
            }
        }
        N = normalize(mix(N, vStoneN, blend));
        // (a stone is the rock of the place - greyer and lighter than the soil it lies in, as cobbles are lighter than their
        //  joints: that is what makes them read; in the sandstone country its cream - the baked floor there is a duller buff)
        // (round 2, "blend better with nature": nearer the ground's own colour - more of its hue, a little less lift)
        vec3 tone = hasg ? mix(vec3(dot(gcl, vec3(0.333))) * vec3(1.0, 0.98, 0.94), gcl, 0.6) * 1.18 : scene.rm_rock.rgb;
        tone = mix(tone, vec3(0.60, 0.54, 0.44), vGround.w);
        bool black = vColor.g < 0.30;            // (a cliff's broken rock: tuft_place.comp cliff_near)
        if (black) tone = vec3(0.33, 0.333, 0.345);
        albedo = tone * vColor * grain * photo_c;
        // moss on its top (vGround.x: how damp and green the place is), in patches over the stone
        float mn = 0.35 * smoothstep(0.25, 0.75, rk_vnoise(vWorldPos * 26.0))
                 + 0.65 * (0.5 + 0.5 * sin(dot(vWorldPos, vec3(7.1, 5.3, 6.7)) + 6.2831 * fract(vInst.x * 0.13)));
        float mz = damp * smoothstep(0.30, 0.85, N.y) * smoothstep(0.40, 0.70, mn);
        albedo = mix(albedo, vec3(0.062, 0.072, 0.036) * mix(1.0, grain, 0.5), mz * 0.6);
        // its foot: the soil it lies in, a crease where it goes in, and the lower part in the shade of the ground round it
        float hg = vUv.y;                                            // (metres over the ground line: scatter.vert)
        // THE GROUND LINE AS IT IS DRAWN (2026-12-28): the soil's clods stand up round the stone by the height in the baked ground
        // (tuft_place.comp carpet_raised put the stone's middle on it): the soil on its foot follows them, not a level line.
        if (hasg && vDistToCam < 14.0) {
            float gm = gp_height(vInst.xyz, vDistToCam);
            if (gm >= 0.0) hg -= clamp((gh - gm) * 0.20, -0.5 * vGround.z, 0.5 * vGround.z) * (1.0 - smoothstep(9.0, 14.0, vDistToCam));
        }
        // (round 2: a stronger foot - the soil splashed and caked on its lower part, thinning upward, then the band's own)
        float band = clamp(0.55 * vGround.z, 0.008, 0.07);
        band *= 1.0 + nk * 0.75 * (0.5 - hgt);
        float foot = 1.0 - smoothstep(0.0, band, hg);
        float dirt = (1.0 - smoothstep(0.0, 2.2 * band, hg)) * (0.55 + 0.45 * mn);
        if (hasg) albedo = mix(albedo, gcl * 0.82 * mix(1.0, grain, 0.4), max(foot * foot * 0.92, dirt * 0.45));
        // (moss creeps up from the soil on the damp side too: the lower band, where the place is damp)
        albedo = mix(albedo, vec3(0.06, 0.075, 0.03), damp * dirt * smoothstep(0.55, 0.8, mn) * 0.5);
        // (the crease and the shade toward the ground fade out once the stone is a few pixels: far off they made dark dots)
        float near_k = 1.0 - smoothstep(0.35, 1.2, vDistToCam / max(vInst.w * 60.0, 0.1));
        // (2026-12-28: a third of what it was - with the lower part's own shade and the ground's contact shadow three dark rings lay
        //  round every pebble, like a drawn outline)
        albedo *= 1.0 - 0.20 * smoothstep(0.55, 1.0, foot) * near_k;
        albedo *= mix(0.86, 1.0, smoothstep(0.0, 1.2 * vGround.z, hg));
        c_rough = (mix(0.92, 0.76, smoothstep(0.5, 1.0, hgt)) - (worn ? 0.12 : 0.0)) * mix(1.0, 1.05, mz);      // (as matt as the ground round it; the worn rims a little smoother)
        // (stoneblend: in dry places the ground's dust lies on its up faces - the same colour as the ground round it, so from
        //  afar a stone fades into the ground's tone instead of standing out lighter; damp places keep the moss)
        if (sb_on && hasg) albedo = mix(albedo, gcl * mix(1.0, grain, 0.3), smoothstep(0.6, 0.95, N.y) * (1.0 - damp) * (1.0 - mz) * (black ? 0.10 : 0.24));
        if (sb_on) {
            // STONEBLEND ROUND 2 (2026-12-14): what makes a stone sit IN the ground, at every distance.
            float vis_h = max(2.0 * vGround.z * (1.0 - vGround.y), 0.01);       // (how much of it stands out of the ground, m)
            float rel   = clamp(hg / vis_h, 0.0, 1.0);                          // (0 at the ground line .. 1 at its top)
            // (1) the lower third: the ground's own colour, soaked up and splashed on, a soft gradient, and in the
            //     ground's shade - the sky it cannot see down there (the traced occlusion does not see the stone itself)
            float low = 1.0 - smoothstep(0.0, 0.40, rel);
            //     (a block's less: it is as high as a man's knee)
            if (hasg) albedo = mix(albedo, gcl * 0.88 * mix(1.0, grain, 0.45), low * mix(0.50, 0.25, smoothstep(0.25, 0.60, size)));
            albedo *= mix(0.88, 1.0, smoothstep(0.0, 0.5, rel));
            // (3) moss on the north side (-z) and in the grain's pits where the place is damp; lichen on old exposed tops
            float north = smoothstep(-0.1, 0.7, -N.z) * (1.0 - smoothstep(0.6, 0.95, N.y));
            float pits  = 1.0 - smoothstep(0.25, 0.55, hgt);
            float mossk = clamp(damp * 1.4, 0.0, 1.0) * max(north * smoothstep(0.35, 0.65, mn), pits * 0.6) * (1.0 - low * 0.5);
            albedo = mix(albedo, vec3(0.055, 0.070, 0.030) * mix(1.0, grain, 0.5), mossk * 0.75);
            // (lichen spots were tried - hashed cells read as flat facets, a sine pattern as rows of dots: left out)
            // (4) from 15 m out the stone is the ground's tone (the ground's own pebble texture beside it): no lift, no
            //     extra saturation, so stones and the ground's drawn pebbles read the same where the carpet ends
            float far_k = smoothstep(12.0, 30.0, vDistToCam);
            if (hasg && black) albedo = mix(albedo, gcl, 0.35 * blend);      // (black on sand or grass: it stays seen from afar)
            else if (hasg) {
                albedo = mix(albedo, mix(albedo, gcl * mix(1.0, grain, 0.5), 0.55) * 0.92, far_k);
                albedo = mix(albedo, gcl * mix(vColor, vec3(1.0), 0.75), blend);
            }
        }
        // Crusts of lichen on the exposed clinker of the cone. Only there do
        // loose stones lie this high. Broken up by the scan's own grain, gone
        // before a patch is a pixel wide and on what is too young or too small.
        float crust = smoothstep(125.0, 210.0, vWorldPos.y) * (1.0 - smoothstep(690.0, 900.0, vWorldPos.y))
                    * (1.0 - smoothstep(9.0, 20.0, vDistToCam)) * smoothstep(0.05, 0.11, vInst.w) * step(scene.globe_info.x, 0.5);
        // (not on what the lake covers or splashes)
        if (brunaLakeZone(vWorldPos.xz)) crust *= smoothstep(0.2, 0.9, vWorldPos.y - scene.water_params.y - brunaLakeRise);
        if (crust > 0.01) {
            float age = fract(vInst.x * 0.731 + vInst.z * 0.417);
            vec3  lp  = vWorldPos + vInst.xyz * 0.13;
            float spot = 0.42 * rk_vnoise(lp * 19.0) + 0.33 * rk_vnoise(lp * 61.0) + 0.25 * rk_vnoise(lp * 173.0) + 0.30 * (hgt - 0.5);
            float grown = smoothstep(0.35, 0.95, age) * smoothstep(-0.15, 0.55, N.y) * smoothstep(1.1, 2.4, hg / max(band, 1e-3));
            float edge = 0.66 - 0.20 * grown;
            float k = crust * grown * smoothstep(edge, edge + 0.20, spot);
            vec3  tint = age > 0.93 ? vec3(0.170, 0.092, 0.034) : mix(vec3(0.158, 0.163, 0.138), vec3(0.118, 0.128, 0.078), fract(age * 7.3));
            albedo = mix(albedo, tint * grain, 0.62 * k);
            c_rough = mix(c_rough, 0.94, k);
        }
        // wet in the rain as the ground is (scene ripple_info.z: its fraction is the ground's wetness, its whole part the snow)
        float wet = fract(scene.ripple_info.z);
        albedo *= mix(1.0, 0.60, wet);
        c_rough = mix(c_rough, mix(0.30, 0.45, foot), wet);
        // (what the relief turns within one pixel widens the gloss instead of glittering: Tokuyoshi and Kaplanyan 2019)
        vec3 nx = dFdx(N), ny = dFdy(N);
        c_rough = sqrt(min(c_rough * c_rough + min(0.5 * (dot(nx, nx) + dot(ny, ny)), 0.18), 1.0));
        if (gfx.lsd_fade.z > 0.5) albedo = vec3(1.0, 0.0, 1.0);       // (VIBE_TEST_DEBRIS=1: where they lie)
        // (VIBE_TEST_STONE_CARPET=3: does it hang in the air? How far below its ground line it is seen - red: down to its underside)
        if (pc.color.w > 2.5) {
            float under = -vUv.y / max(2.0 * vGround.z * vGround.y, 1e-3);
            albedo = under > 0.7 ? vec3(1.0, 0.0, 0.0) : (under > 0.3 ? vec3(1.0, 0.6, 0.0) : vec3(0.0, 0.8, 0.0));
        } else
        if (pc.color.w > 1.5) albedo = hasg ? gcl : vec3(1.0, 0.0, 0.0);      // (VIBE_TEST_STONE_CARPET=2: the baked ground's colour under it; red = not read)
    }
    // (part 10 = a flowering stalk of the meadow: a grass blade in everything but its head)
    float stalk_u = 0.0;
    bool  stalk = blade && part == 10;
    if (stalk) stalk_u = 2.0;
    // (THE HEATH, 2026-12-06 - heath_region.glsl: 11 = a plume grass's stalk and plume, 12 = a heather sprig, 13 = a
    //  plume grass's leaf. Blades in how they stand, move and are lit; what they show is drawn below.)
    bool  plume = blade && part == 11, sprig = blade && part == 12, hleaf = blade && part == 13;
    bool  spike = blade && part == 14;      // (the meadow's stalk with its spike of small yellow flowers, a card: scatter_plant_meshes.inl build_meadow)
    if (plume || sprig || hleaf || spike || part == 15) stalk_u = float(part) - 8.0;
    bool  hang = part == 15 || part == 78;      // (what hangs over the rock: rock_plants.glsl - its foot is its top)
    if (blade) part = 8;
    // (dissolve + 2: the instance's colour is the plant's own - scatter.vert, tuft_place.comp THE HEATH)
    float dis = vRotSeed.y;
    bool  own_col = false;
    if (blade && dis > 1.5) { own_col = true; dis -= 2.0; }
    float ign = 1.0;       // (this pixel's number for the dissolve - and for the plume's haze)
    if (blade && (dis < 0.999 || plume || sprig)) {
        // Grass tufts at the end of their range dissolve (the reference game's foliage pixel
        // shader: interleaved gradient noise against the instance's fade, a new pattern
        // every frame for the temporal filter to even out).
        uint  fr = uint(pc.grass_params.z * 60.0);
        float nn = float((((fr * 73u) & 255u) * 73u + uint(gl_FragCoord.w * 65536.0)) & 255u);
        float noise = fract(52.98292 * fract(dot(gl_FragCoord.xy + nn * vec2(32.665, 11.815), vec2(0.06711056, 0.00583715))));
        if (noise < 1.0 - dis) discard;
        ign = noise;
    }
    if (!carpet) {
        // Part colours: stems / leaves green (ferns carry their own
        // tint), petals = instance colour, flower centre golden.
        bool fern = vColor.g > vColor.r * 1.5 && vColor.g > vColor.b * 1.5 && vColor.g < 0.35;
        bool reed = vColor.r > 0.28 && vColor.r < 0.5 && vColor.g > 0.3 && vColor.b < 0.25 && vColor.g < vColor.r * 1.25;
        vec3 leaf = fern ? vColor : vec3(0.11, 0.22, 0.05);
        leaf *= 0.8 + 0.4 * vUv.y;                // tips catch more light
        albedo = (part == 0) ? leaf : (part == 1 ? vColor : vec3(0.75, 0.55, 0.04));
        if (part == 9) {
            // Lily pad. Leaf coordinates from the mesh: angle round the pad
            // centre and radius. Glossy deep green; paler veins fan out from
            // the centre and fork toward the rim; a thin brown, slightly
            // nibbled margin. The underside (seen from under water) is the
            // purplish red of a real lily pad, with the veins standing out.
            float pang = (vUv.x - 9.0) / 0.4 * 3.14159265;
            float pr   = clamp(vUv.y * 32.0 / 0.98, 0.0, 1.0);
            float nv   = mix(11.0, 22.0, smoothstep(0.45, 0.75, pr));          // veins fork further out
            float vd   = abs(fract(pang / 6.2831853 * nv + 0.5) - 0.5) * 2.0;
            float vw   = max(fwidth(pang / 6.2831853 * nv) * 2.0, 0.02);
            float veins = (1.0 - smoothstep(0.06, 0.06 + vw + 0.10, vd)) * smoothstep(0.03, 0.2, pr);
            float mott = fract(sin(dot(floor(wpos.xz * 60.0), vec2(12.9898, 78.233))) * 43758.5453);
            vec3 top = mix(vec3(0.045, 0.140, 0.038), vec3(0.085, 0.215, 0.055), veins * 0.75);
            top *= 0.85 + 0.30 * mott;
            top = mix(top, vec3(0.20, 0.16, 0.05), smoothstep(0.90, 1.0, pr) * 0.75);
            top = mix(top, vec3(0.12, 0.10, 0.03), step(0.93, mott) * smoothstep(0.5, 1.0, pr) * 0.6);   // blemishes
            vec3 under = mix(vec3(0.22, 0.07, 0.10), vec3(0.34, 0.20, 0.16), veins);
            // The flowers shade the pads under them (soft contact shadow),
            // and each pad darkens a little toward where the next one
            // overlaps it.
            if (!(vColor.r < 0.05 && vColor.g < 0.05 && vColor.b < 0.05)) {
                float f1 = length(vObj.xz - vec2(0.15, -0.12)), f2 = length(vObj.xz - vec2(-0.30, 0.24));
                top *= mix(0.42, 1.0, smoothstep(0.03, 0.17, f1)) * mix(0.50, 1.0, smoothstep(0.02, 0.12, f2));
            }
            top *= mix(0.80, 1.0, smoothstep(0.0, 0.25, pr));          // deeper green at the centre
            bool from_below = scene.camera_pos.y < wpos.y;
            albedo = from_below ? under : top;
        }
        if ((part >= 20 && part <= 30) || part == 51 || part == 52) {
            // Details follow each piece through rotation and changes of mesh.
            albedo = vColor * (0.85 + 0.3 * fract(vUv.y * 3.7 + vRotSeed.y));
            float u = fract(vUv.x)*2.5, t = vUv.y;
            if (part == 26 && roadGrit) {
                albedo = vColor*(.53+1.12*t)*mix(.63,1.,smoothstep(-.003,.009,vObj.y));
                albedo *= 1.-.38*fract(scene.ripple_info.z);
            } else if (part == 21) {
                float across = abs(u-.5)*2.;
                float veins = smoothstep(.91,1.,cos((t-.23*across)*44.));
                albedo = vColor * (leaf_worn(across, t, vRotSeed.y) + 0.15 * veins + 0.32 * (1.0 - smoothstep(0.01, 0.055, across)));
            } else if (part == 20) {
                // a twig: bark in long fibres, darker knots, a fleck of moss on its upper side
                float fib = rk_vnoise(vec3(vObj.x * 45.0, vObj.yz * 520.0)), knot = rk_vnoise(vObj * 37.0 + vRotSeed.y * 13.0);
                albedo = vColor * mix(vec3(0.40, 0.40, 0.42), vec3(1.02, 0.97, 0.90), 0.55 * fib + 0.45 * knot);
                albedo = mix(albedo, vec3(0.052, 0.078, 0.020), 0.75 * smoothstep(0.60, 0.74, knot) * smoothstep(0.1, 0.8, N.y));
            } else if (part == 23) {
                // needles: each its own age, from dark rot to straw (u its number: scatter_debris_meshes.inl)
                albedo = vColor * mix(vec3(0.30, 0.25, 0.22), vec3(1.08, 1.02, 0.86), u * u) * (0.82 + 0.30 * t);
            } else if (part == 25) {
                float band = abs(t-.50-.135*sin(u*8.378));
                albedo = mix(vColor,vec3(.82,.76,.57),1.-smoothstep(.055,.078,band));
                if (u>.85 || t<.105 || t>.91)
                    albedo = vec3(.54,.55,.53)*(u>.85 ? .5+.5*smoothstep(.72,.93,t) : 1.);
            } else if (part == 51) {
                float ink = step(.12,u)*step(u,.75+.14*sin(23.*floor(t*19.)))*
                            step(.25,t)*step(t,.9)*step(.67,fract(t*19.));
                float printWeight = 1.-smoothstep(1.6,4.0,vDistToCam);
                albedo = vColor*(.94-.51*ink*printWeight);
                if (t>.08 && t<.20 && abs(u-.5)<.42)
                    albedo *= mix(vec3(.72,.32,.23),vec3(.18,.37,.42),step(.5,fract(vRotSeed.y)));
            } else if (part == 52) {
                float groove = smoothstep(.64,.98,cos((t+.20*abs(u-.5))*61.));
                albedo = vColor*(1.-.44*groove+.17*t);
            }
            // The strand line (tuft_place.comp THE STRAND LINE): wrack - each frond its own shade, the
            // air bladders a paler yellow-brown; shells - fine growth rings, the mussel blue-black;
            // driftwood - the grain running along it, cracks darker.
            if (part == 28) {
                float rib = 1.0 - smoothstep(0.0, 0.10, abs(vUv.x - 28.0));
                albedo = vUv.y > 0.9 ? vColor * vec3(1.9, 1.7, 1.2)
                    : vColor * (0.55 + vUv.y + 0.37 * rib);
            }
            if (part == 29) {
                float radius = (vUv.x - 29.0) / 0.38;
                float rings = 0.93 + 0.07 * sin(radius * 29.0);
                vec3 nacre = mix(vec3(0.66,0.42,0.29), vec3(1.0,0.97,0.91), smoothstep(0.0,0.8,radius));
                albedo = vUv.y > 0.85 ? mix(vec3(0.022,0.024,0.046),vec3(0.09,0.11,0.15),radius)
                    : vColor * nacre * rings * (0.70 + 0.48 * vUv.y);
            }
            if (part == 30) {
                float grain = 0.82 + 0.18 * sin(dot(vObj, vec3(9.0, 40.0, 63.0)) + 3.0 * sin(dot(vObj, vec3(31.0, 0.0, 17.0))));
                float fibre = sin(dot(vObj, vec3(11.0, 240.0, 390.0)) + 2.0 * sin(vObj.x * 17.0));
                grain *= 1.0 - 0.33 * smoothstep(0.65, 1.0, fibre) * smoothstep(0.21, 0.32, vColor.r);
                albedo = vColor * grain;
            }
            if (gfx.lsd_fade.z > 0.5) albedo = vec3(1.0, 0.0, 1.0);       // (VIBE_TEST_DEBRIS=1: where it lies)
        }
        // Resting woodland debris. UV.x holds the part plus 0.4 times
        // angular or cross-leaf position. Keep the shading in local space.
        if (part>=41 && part<=50) {
            float u=(vUv.x-float(part))*2.5;
            float t=vUv.y;
            float seed=fract(vRotSeed.y*0.39);
            float wet=clamp(fract(scene.ripple_info.z)*1.1,0.0,1.0);
            float mottling=0.5+0.25*sin(dot(vObj,vec3(19.0,47.0,23.0))+seed*33.0)
                                +0.25*sin(dot(vObj,vec3(38.0,-29.0,43.0)));
            if (part==41) {
                vec2 uv=vec2(u,t*0.92)+vec2(seed,seed*2.7);
                vec3 photo=texture(u_albedo[16],uv).rgb;
                float grain=clamp(dot(photo,vec3(1.0,1.8,0.7)),0.32,1.72);
                float moss=smoothstep(0.47,0.75,mottling+0.18*wet)*smoothstep(0.12,0.85,N.y);
                albedo=mix(vColor,vec3(0.092,0.129,0.025),moss)*grain;
            } else if (part==42) {
                float rings=t*87.0+2.6*mottling;
                float grain=1.0+0.14*cos(rings)*(1.0-smoothstep(0.4,2.4,fwidth(rings)));
                float split=smoothstep(0.94,1.0,sin(u*44.0+seed*3.1))*smoothstep(0.42,0.89,t);
                albedo=mix(vec3(0.31,0.16,0.069),vec3(0.48,0.31,0.15),mottling)
                      *grain*(1.0-0.65*split)*(1.0-0.65*smoothstep(0.86,1.0,t));
            } else if (part==43) {
                // Concentric bands and chalky lip of a bracket fungus.
                float band=0.5+0.5*sin(29.0*t+2.0*mottling);
                albedo=mix(vec3(0.67,0.51,0.29),mix(vec3(0.17,0.064,0.018),vec3(0.34,0.17,0.048),band),smoothstep(0.04,0.27,t));
            } else if (part==44) {
                albedo=vec3(0.51,0.38,0.222)*(0.77+0.23*mottling);
            } else if (part==45) {
                vec3 cap=mix(vec3(0.24,0.079,0.028),vec3(0.51,0.195,0.034),seed);
                albedo=mix(vec3(0.56,0.38,0.18),cap,smoothstep(0.02,0.26,t))*(0.78+0.34*mottling);
            } else if (part==46) {
                float tone=fract(floor(t*0.5)*0.63+seed);
                float mid=1.0-smoothstep(0.0,0.048,abs(u-0.5));
                float veins=smoothstep(0.91,1.0,cos((t-abs(u-0.5)*0.41)*37.7));
                albedo=vColor*mix(vec3(0.56,0.47,0.4),vec3(1.62,1.47,0.83),tone)
                    *(leaf_worn(abs(u-0.5)*2.0,mod(t,2.0),seed+floor(t*0.5)*0.37)+0.25*mid+0.13*veins);
            } else if (part==48) {
                // Furled leaflets, with a pale centre rib and lighter new tips.
                float rib=1.0-smoothstep(0.0,0.067,abs(u-0.5));
                albedo=vColor*(0.68+0.46*t+0.23*rib+0.25*mottling);
            } else if (part==49) {
                float veins=sin(21.0*u+2.0*t);
                albedo=mix(vec3(0.68,0.39,0.054),vec3(0.79,0.68,0.72),
                           smoothstep(0.05,0.4,t))*(0.92+0.08*veins);
            } else if (part==50) {
                albedo=mix(vec3(0.25,0.007,0.005),vec3(0.62,0.028,0.012),seed)
                       *(0.72+0.32*mottling+0.18*t);
            } else {
                vec3 speckle=texture(u_albedo[16],vObj.xz*2.7+seed).rgb;
                float tips=clamp(0.63*mottling+1.86*speckle.g-0.15,0.0,1.0);
                albedo=mix(vec3(0.033,0.046,0.011),vec3(0.176,0.216,0.038),tips)
                      *mix(0.58,1.05,smoothstep(0.0,0.7,t));
            }
            albedo*=mix(0.54,1.0,smoothstep(-0.02,0.117,vObj.y))*(1.0-0.29*wet);
        }
        if (part >= 31 && part <= 35) {
            // THE SEA'S LIFE (sea_life.glsl; meshes scatter_sea_meshes.inl). t: along the blade / frond.
            float t = clamp(vUv.y, 0.0, 1.0);
            float u = clamp((vUv.x - float(part)) / 0.4, -1.0, 1.0);
            vec3  Vv = normalize(scene.camera_pos.xyz - vWorldPos);
            if (part == 31) {
                // sea grass: deep green, paler toward the tips, a few tips browned and frayed
                albedo = vColor * mix(0.55, 1.15, smoothstep(0.0, 0.8, t));
                float dead = step(0.8, fract(vInst.x * 0.37 + vInst.z * 0.61 + floor(vObj.x * 40.0) * 0.13));
                albedo = mix(albedo, vec3(0.20, 0.16, 0.07), dead * smoothstep(0.65, 0.95, t));
            } else if (part == 32) {
                // kelp: the stipe dark, the fronds olive-brown, lighter and yellower toward their edges and tips
                // kelp (scatter_sea_meshes.inl: stipes t < 0.185, bladders t = 0.19, blades 0.2 .. 1):
                // olive-brown, darker toward the base; faint streaks along the blade; the edges rippled
                // (a normal pattern across the blade's width); seen AGAINST the light the blade lets it
                // through tinted green-gold (lit as a leaf - material 2 - the back-light takes this hue),
                // seen with the light it stays brown
                vec3  Ls = normalize(scene.sun_direction.xyz);
                float back = smoothstep(0.0, 0.7, dot(-Vv, Ls));
                if (t < 0.185) albedo = vColor * 0.45;
                else if (t < 0.195) albedo = vColor * vec3(1.35, 1.25, 0.8);
                else {
                    float streak = 0.88 + 0.12 * sin(u * 7.0 + t * 23.0 + vObj.x * 37.0);
                    albedo = vColor * mix(0.55, 1.05, smoothstep(0.2, 0.75, t)) * streak;
                    albedo *= mix(0.6, 1.0, smoothstep(0.0, 1.3, vObj.y));          // (darker toward the stand's base)
                    albedo = mix(albedo, albedo * vec3(1.15, 1.45, 0.55), back);
                    // the rippled edge: the normal tilted across the blade, a wave along its length, strongest at the edges
                    vec3  dp1 = dFdx(vWorldPos), dp2 = dFdy(vWorldPos);
                    vec2  du1 = dFdx(vec2(u, t)), du2 = dFdy(vec2(u, t));
                    vec3  Tu = dp1 * du2.y - dp2 * du1.y;
                    if (dot(Tu, Tu) > 1e-12) {
                        Tu = normalize(Tu - N * dot(N, Tu));
                        float rip = sin(t * 95.0 + vObj.y * 13.0) * smoothstep(0.35, 1.0, abs(u)) * sign(u);
                        N = normalize(N + Tu * (0.45 * rip));
                    }
                }
            } else if (part == 33) {
                // a fish: countershaded - a dark back, silver flanks, a white belly; a dark line along its side
                float ny = normalize(vNormal).y;
                albedo = mix(vec3(0.50, 0.53, 0.56), vec3(0.045, 0.065, 0.075), smoothstep(0.15, 0.6, ny));
                albedo = mix(albedo, vec3(0.78, 0.79, 0.78), 1.0 - smoothstep(-0.7, -0.3, ny));
                albedo *= 1.0 - 0.45 * (1.0 - smoothstep(0.03, 0.12, abs(ny - 0.08)));
                albedo *= 0.85 + 0.3 * vColor.g;
            } else if (part == 34) {
                // a gull: a white body and underwings, grey above, black wing tips with a white spot
                bool under = dot(normalize(vNormal), Vv) < 0.0;
                float span = vUv.y;
                albedo = span < 0.01 ? (normalize(vNormal).y > 0.55 ? vec3(0.55, 0.57, 0.60) : vec3(0.85, 0.85, 0.83))
                                     : (under ? vec3(0.82, 0.82, 0.80) : vec3(0.52, 0.54, 0.58));
                float tip = smoothstep(0.80, 0.84, span);
                albedo = mix(albedo, vec3(0.035), tip);
                float spot = (1.0 - smoothstep(0.015, 0.03, abs(span - 0.93))) * step(0.0, u) * tip;
                albedo = mix(albedo, vec3(0.85), 0.9 * spot);
            } else {
                // a kelp raft: wet olive-brown fronds and a pale stick
                albedo = vUv.y > 0.9 ? vec3(0.46, 0.44, 0.40) : vec3(0.10, 0.075, 0.032) * (0.7 + 0.6 * fract(vUv.y * 1.43));
            }
            // under the water: the bed's tint by depth (shore_wet.glsl) and the light lost on its way down
            float below = sl_sea_level() - vWorldPos.y;
            if (below > 0.0 && part != 34) {
                float rk;
                vec3 tb = sw_bed_tint(albedo, below, clamp(scene.water_color.rgb * 2.5, vec3(0.01), vec3(0.9)), rk);
                albedo = mix(albedo, tb, part == 32 ? 0.35 : 0.5);      // (kelp keeps more of its own brown; the light lost on the way down is compose's: underwater.glsl, 2026-12-25)
            }
        }
        if (part == 74) {
            // a bubble of air: a mirror toward its rim, clear in the middle, a spark of sky on top
            float rim = 1.0 - abs(dot(N, normalize(scene.camera_pos.xyz - vWorldPos)));
            float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy + 5.588238 * float(scene.rt_flags.w & 63), vec2(0.06711056, 0.00583715))));
            float spark = smoothstep(0.90, 0.97, dot(normalize(vNormal), normalize(vec3(0.25, 0.9, 0.3))));
            if (ign > max(0.12 + 0.80 * rim * rim, spark)) discard;
            albedo = mix(vec3(0.70, 0.80, 0.82), vec3(0.92), spark);
        }
        if (part >= 61 && part <= 73) {
            // THE REEF (2026-12-25; sea_life.glsl "THE REEF", meshes scatter_reef_meshes.inl). u across / round / along the body,
            // t up the plant or a fish's number, vObj the mesh's own point (metres).
            float t = clamp(vUv.y, 0.0, 1.0), u = clamp((vUv.x - float(part)) / 0.4, -1.0, 1.0);
            vec3  Vv = normalize(scene.camera_pos.xyz - vWorldPos), Ls = normalize(scene.sun_direction.xyz);
            float back = smoothstep(0.0, 0.8, dot(-Vv, Ls));
            float grain = rk_vnoise(vObj * 55.0) * 0.6 + rk_vnoise(vObj * 140.0) * 0.4;
            float near_k = 1.0 - smoothstep(6.0, 16.0, vDistToCam);
            vec3  c0 = vColor;
            if (part == 61) {
                // giant kelp: amber stems and floats, blades from olive to gold with a pale midrib and wrinkles; gold against the light
                if (t < 0.185) albedo = vec3(0.17, 0.115, 0.035) * (0.8 + 0.4 * grain);
                else if (t < 0.195) albedo = vec3(0.36, 0.25, 0.07);
                else {
                    float wr = sin(t * 60.0 + 5.0 * abs(u) + vObj.y * 3.0) * near_k;
                    albedo = mix(vec3(0.105, 0.095, 0.022), vec3(0.24, 0.175, 0.035), smoothstep(0.25, 1.0, t)) * (0.9 + 0.12 * wr);
                    albedo *= mix(0.8, 1.15, c0.r);
                    albedo = mix(albedo, albedo * 1.4, 1.0 - smoothstep(0.0, 0.10, abs(u)));
                    albedo *= mix(vec3(1.0), vec3(1.30, 1.25, 0.70), back);
                    vec3 Tu = normalize(cross(N, vec3(0.31, 0.9, 0.2)));
                    N = normalize(N + Tu * (0.35 * wr));
                }
            } else if (part == 62) {
                // a sea fan: purple, crimson or gold, paler toward the rim, dotted with its polyps
                vec3 a = c0.r < 0.42 ? vec3(0.33, 0.055, 0.30) : (c0.r < 0.75 ? vec3(0.52, 0.070, 0.055) : vec3(0.62, 0.33, 0.050));
                albedo = mix(a * 0.65, a * 1.25, t) * (0.8 + 0.4 * grain);
                albedo = mix(albedo, vec3(0.80, 0.72, 0.62), step(0.72, rk_vnoise(vObj * 260.0)) * 0.45 * near_k);
                albedo *= 1.0 + 0.6 * back;
            } else if (part == 63) {
                // soft coral: cream, orange, rose or lilac fingers, furred with open polyps
                vec3 a = c0.r < 0.3 ? vec3(0.72, 0.62, 0.46) : (c0.r < 0.58 ? vec3(0.74, 0.27, 0.060) : (c0.r < 0.8 ? vec3(0.68, 0.20, 0.27) : vec3(0.42, 0.24, 0.56)));
                float pol = smoothstep(0.45, 0.8, rk_vnoise(vObj * 190.0));
                albedo = a * mix(0.55, 1.05, smoothstep(0.0, 0.5, t)) * (0.85 + 0.3 * grain);
                albedo = mix(albedo, mix(a, vec3(0.92, 0.88, 0.80), 0.65), pol * 0.55 * mix(0.4, 1.0, near_k));
            } else if (part == 64) {
                // an anemone: green or fawn with violet tips, or all rose
                vec3 a = c0.r < 0.45 ? vec3(0.20, 0.30, 0.090) : (c0.r < 0.75 ? vec3(0.42, 0.33, 0.20) : vec3(0.60, 0.17, 0.21));
                vec3 tip = c0.r < 0.45 ? vec3(0.56, 0.16, 0.52) : (c0.r < 0.75 ? vec3(0.72, 0.66, 0.78) : vec3(0.88, 0.60, 0.60));
                albedo = t < 0.2 ? a * 0.7 * (0.8 + 0.4 * grain) : mix(a * mix(0.45, 1.2, smoothstep(0.2, 0.7, t)), tip, smoothstep(0.86, 0.95, t));
                albedo *= 1.0 + 0.5 * back;
            } else if (part == 65) {
                // tube sponges: yellow, violet or rust, ribbed and pitted, dark inside
                vec3 a = c0.r < 0.4 ? vec3(0.70, 0.46, 0.055) : (c0.r < 0.75 ? vec3(0.32, 0.17, 0.44) : vec3(0.58, 0.18, 0.070));
                float pit = smoothstep(0.35, 0.65, rk_vnoise(vObj * vec3(120.0, 60.0, 120.0)));
                albedo = a * (0.55 + 0.6 * pit) * mix(0.7, 1.1, smoothstep(0.0, 0.4, t));
                albedo *= t > 0.72 ? mix(0.75, 0.10, smoothstep(0.80, 0.98, t)) : 1.0;
            } else if (part == 66) {
                // a coral head: winding ridges with green or fawn valleys, dead and overgrown toward its foot
                vec3  q = vObj * 9.0 + c0.g * 7.0;
                vec3  w = vec3(rk_vnoise(q), rk_vnoise(q + 17.0), rk_vnoise(q + 41.0)) - 0.5;
                float m = sin(dot(vObj, vec3(152.0, 126.0, -139.0)) + 17.0 * w.x + 12.0 * w.y) * mix(0.3, 1.0, 1.0 - smoothstep(5.0, 14.0, vDistToCam));
                vec3  a = c0.r < 0.4 ? vec3(0.46, 0.34, 0.15) : (c0.r < 0.7 ? vec3(0.33, 0.37, 0.13) : vec3(0.50, 0.30, 0.25));
                vec3  b = c0.r < 0.4 ? vec3(0.17, 0.24, 0.080) : (c0.r < 0.7 ? vec3(0.13, 0.22, 0.16) : vec3(0.22, 0.13, 0.13));
                albedo = mix(b, a, smoothstep(-0.9, 0.9, 0.75 * m)) * (0.85 + 0.3 * grain);
                N = normalize(N + (vec3(152.0, 126.0, -139.0) / 242.0) * (0.45 * cos(asin(clamp(m, -0.99, 0.99))) * near_k * sign(w.z)));
                vec3  dead = mix(vec3(0.22, 0.20, 0.15), vec3(0.12, 0.13, 0.05), rk_vnoise(vObj * 21.0));
                albedo = mix(dead, albedo, smoothstep(0.10, 0.45, t + 0.35 * (rk_vnoise(vObj * 7.0) - 0.5)));
            } else if (part == 67) {
                // a starfish: orange, brick or violet, knobbled in rows
                vec3 a = c0.r < 0.5 ? vec3(0.72, 0.24, 0.045) : (c0.r < 0.8 ? vec3(0.50, 0.085, 0.060) : vec3(0.28, 0.12, 0.38));
                float kn = smoothstep(0.55, 0.75, rk_vnoise(vObj * 130.0));
                albedo = mix(a * (0.75 + 0.4 * grain), mix(a, vec3(0.9, 0.8, 0.62), 0.6), kn);
            } else if (part == 68) {
                vec3 a = c0.r < 0.6 ? vec3(0.022, 0.014, 0.026) : vec3(0.17, 0.060, 0.12);
                albedo = mix(a * 0.8, a * 1.8, t);
            } else if (part >= 69 && part <= 71) {
                // the fishes: vObj.x forward, vObj.y up, in metres of the fish
                float ny = normalize(vNormal).y;
                float hl = part == 69 ? 0.068 : (part == 70 ? 0.095 : 0.375);
                float x = vObj.x / hl, y = vObj.y / hl;                     // (-1 tail .. 1 nose)
                float hs = fract(sin(floor(vUv.y + 0.5) * 12.9898 + vInst.x) * 43758.5453);
                bool  fin = x < -0.80 || abs(y) > (part == 69 ? 0.21 : part == 70 ? 0.57 : 0.30);
                float sc = near_k * (part == 71 ? 1.0 : 0.6) * (0.5 + 0.5 * sin(x * (part == 71 ? 95.0 : 60.0) + 3.14159 * floor(y * (part == 71 ? 50.0 : 30.0)))) ;
                if (part == 69) {
                    albedo = mix(vec3(0.62, 0.66, 0.68), vec3(0.055, 0.12, 0.15), smoothstep(0.02, 0.13, y));
                    albedo = mix(albedo, vec3(0.86, 0.87, 0.85), 1.0 - smoothstep(-0.16, -0.05, y));
                    albedo = mix(albedo, vec3(0.35, 0.42, 0.20), 0.6 * (1.0 - smoothstep(0.012, 0.03, abs(y - 0.03))));
                } else if (part == 70) {
                    // three kinds: gold with a dark eye bar, black and white bands, blue with a yellow tail
                    float kind = fract(vColor.r * 7.31);
                    float bw = 0.5 + 0.5 * sin(x * 9.5 + 0.9 + 0.6 * y);
                    if (kind < 0.36) { albedo = mix(vec3(0.86, 0.52, 0.035), vec3(0.88, 0.74, 0.30), smoothstep(0.1, -0.5, y)); albedo = mix(albedo, vec3(0.03, 0.025, 0.03), 1.0 - smoothstep(0.06, 0.09, abs(x - 0.60))); }
                    else if (kind < 0.70) { albedo = mix(vec3(0.84, 0.83, 0.74), vec3(0.030, 0.030, 0.045), smoothstep(0.42, 0.60, bw)); albedo = mix(albedo, vec3(0.80, 0.55, 0.06), smoothstep(0.25, 0.5, y) * 0.8); }
                    else { albedo = mix(vec3(0.035, 0.13, 0.52), vec3(0.09, 0.30, 0.66), smoothstep(-0.4, 0.3, -y) * 0.8); albedo = mix(albedo, vec3(0.86, 0.62, 0.05), smoothstep(-0.62, -0.74, x)); albedo = mix(albedo, vec3(0.02, 0.03, 0.10), (1.0 - smoothstep(0.05, 0.10, abs(y - 0.18 - 0.1 * x))) * step(-0.6, x)); }
                } else {
                    // a big reef fish: olive-brown marbled, pale under, spotted
                    float mb = rk_vnoise(vObj * 13.0 + vInst.x) * 0.6 + rk_vnoise(vObj * 31.0) * 0.4;
                    albedo = mix(vec3(0.115, 0.085, 0.040), vec3(0.34, 0.26, 0.15), smoothstep(0.35, 0.65, mb));
                    albedo = mix(albedo, vec3(0.62, 0.56, 0.44), 0.8 * (1.0 - smoothstep(-0.26, -0.08, y)));
                    albedo = mix(albedo, vec3(0.42, 0.14, 0.055), 0.55 * smoothstep(0.62, 0.72, rk_vnoise(vObj * 48.0 + 9.0)));
                }
                albedo *= 1.0 - 0.16 * sc * (fin ? 0.0 : 1.0);
                if (fin) albedo *= 0.75 + 0.25 * sin(atan(y, x + 0.4) * 46.0) * near_k;
                // the eye, the gill cover
                vec2  ep = vec2(x - (part == 69 ? 0.80 : 0.74), y - (part == 70 ? 0.10 : 0.045));
                float er = part == 69 ? 0.085 : (part == 70 ? 0.080 : 0.050), el = length(ep);
                albedo = mix(albedo, vec3(0.78, 0.72, 0.48), 1.0 - smoothstep(er * 0.85, er, el));
                albedo = mix(albedo, vec3(0.012), 1.0 - smoothstep(er * 0.52, er * 0.64, el));
                float gl = abs(length(vec2(x - 0.74, y * 0.9)) - (part == 70 ? 0.36 : 0.31));
                albedo *= 1.0 - 0.35 * (1.0 - smoothstep(0.008, 0.025, gl)) * step(x, 0.70) * step(abs(y), 0.4) * (fin ? 0.0 : 1.0);
                albedo *= 0.85 + 0.3 * hs;
            } else if (part == 72) {
                // a jellyfish: glass with a milky rim, four rose horseshoes inside, drawn through a screen of pixels
                float ndv = abs(dot(N, Vv)), rim = 1.0 - ndv;
                vec3  a = mix(vec3(0.80, 0.86, 0.92), vec3(0.92, 0.62, 0.72), step(0.5, c0.b));
                float cov;
                if (t < 0.47) {
                    float k = t / 0.45, ph = atan(vObj.z, vObj.x), g = length(vObj.xz) / 0.16;
                    vec2  gp = abs(vObj.xz) - vec2(0.050);
                    float gon = 1.0 - smoothstep(0.007, 0.014, abs(length(gp) - 0.030));
                    cov = 0.16 + 0.55 * rim * rim + 0.25 * smoothstep(0.90, 1.0, k) + 0.10 * (0.5 + 0.5 * cos(ph * 16.0)) * smoothstep(0.4, 1.0, k);
                    cov = mix(cov, 0.75, gon * step(k, 0.75));
                    albedo = mix(a, vec3(0.86, 0.30, 0.42), gon * step(k, 0.75));
                } else {
                    cov = abs(u) < 0.98 && t < 0.955 ? mix(0.60, 0.20, (t - 0.5) * 2.0) : 0.45;
                    albedo = a * vec3(1.0, 0.92, 0.90);
                }
                float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy + 5.588238 * float(scene.rt_flags.w & 63), vec2(0.06711056, 0.00583715))));
                if (ign > cov) discard;
                albedo *= 1.0 + 0.5 * back;
            } else {
                // an eagle ray: blue-black above with rings of white spots, white below
                bool under = normalize(vNormal).y < 0.0;
                vec2 g = vObj.xz * 15.0, cid = floor(g);
                vec2 j = fract(sin(vec2(dot(cid, vec2(127.1, 311.7)), dot(cid, vec2(269.5, 183.3)))) * 43758.5453);
                float ds = length(g - cid - 0.3 - 0.4 * j);
                albedo = vec3(0.030, 0.042, 0.060) * (0.8 + 0.4 * grain);
                if (vObj.x > -0.45) albedo = mix(albedo, vec3(0.70, 0.74, 0.74), (1.0 - smoothstep(0.13, 0.19, ds)) * (1.0 - smoothstep(0.03, 0.10, abs(ds - 0.05) - 0.09)));
                if (under) albedo = mix(vec3(0.80, 0.81, 0.79), vec3(0.10, 0.12, 0.14), smoothstep(0.75, 1.0, t));
            }
            // (the water between the surface and here: compose takes the light down; only a hint of the bed's green here)
            float below = max(sl_sea_level() - vWorldPos.y, 0.0);
            albedo = clamp(albedo * mix(vec3(1.0), vec3(0.86, 0.98, 0.95), clamp(below * 0.12, 0.0, 1.0)), vec3(0.0), vec3(0.92));
        }
        if ((part == 1 || part == 2) && vColor.r < 0.05 && vColor.g < 0.05 && vColor.b < 0.05) discard;   // lily raft without a flower
        if (part == 1 && vColor.r > 0.85 && vColor.b > 0.5) {
            // Lily petals: translucent, a touch warmer toward the base.
            // Petals: warm and shaded deep in the cup, clean at the tips,
            // the inner faces a touch darker than the lit outsides.
            float ph = smoothstep(0.0, 0.07 * vInst.w, wpos.y - vInst.y - 0.03 * vInst.w);
            float pr2 = min(length(vObj.xz - vec2(0.15, -0.12)) / 0.13, length(vObj.xz - vec2(-0.30, 0.24)) / 0.09);
            albedo = vColor * mix(vec3(0.78, 0.66, 0.50), vec3(1.0), smoothstep(0.10, 0.75, pr2));
            albedo *= mix(0.80, 1.0, ph);
        }
        if (part == 6) {
            // Mushroom stem + gills: pale cream, fibrous streaks, gills darker.
            float gn = fract(sin(dot(floor(wpos * vec3(420.0, 60.0, 420.0)), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
            albedo = vec3(0.70, 0.64, 0.52) * (0.85 + 0.25 * gn);
            albedo *= mix(0.55, 1.0, smoothstep(-0.3, 0.6, N.y + 0.6));   // undersides (gills) in their own shade
        }
        if (part == 7) {
            // Mushroom cap: instance colour, paler toward the rim, fine
            // mottling; red ones get the white flecks of a fly agaric.
            float m1 = fract(sin(dot(floor(wpos * 160.0), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
            albedo = vColor * (0.88 + 0.22 * m1) * mix(1.0, 1.25, smoothstep(0.55, 1.0, N.y < 0.9 ? 1.0 - N.y : 0.0));
            if (vColor.r > 0.6 && vColor.g < 0.2) {
                float fl = fract(sin(dot(floor(wpos * 70.0), vec3(7.13, 157.1, 113.7))) * 43758.5453);
                albedo = mix(albedo, vec3(0.86, 0.84, 0.78), step(0.86, fl) * smoothstep(0.2, 0.6, N.y));
            }
        }
        if (part == 5) {
            // Cattail head: dense, velvety, dark chocolate brown with fine
            // vertical grain and a slightly lighter, worn top.
            float gn = fract(sin(dot(floor(wpos * vec3(260.0, 90.0, 260.0)), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
            albedo = vec3(0.16, 0.085, 0.04) * (0.80 + 0.40 * gn);
            albedo = mix(albedo, vec3(0.26, 0.17, 0.10), smoothstep(0.75, 1.0, fract(wpos.y * 4.0)) * 0.3);
        }
        if (part == 4) {
            // Petal: the photographed petal structure (atlas right half), tinted.
            float pu = clamp((vUv.x - 4.0) / 0.4, -1.0, 1.0);
            float pt = clamp(fract(vUv.y * 32.0) / 0.98, 0.0, 1.0);
            vec3 pet = texture(u_albedo[18], vec2(0.25 + (pu * 0.5 + 0.5) * 0.25, (1.0 - pt) * 0.498)).rgb;      // (the atlas is the upper half of the slot's left half: world_textures.cpp)
            vec3 pm  = textureLod(u_albedo[18], vec2(0.375, 0.25), 9.0).rgb;
            albedo = vColor * clamp(pet / max(pm, vec3(0.05)), vec3(0.5), vec3(1.4));
            albedo *= mix(0.80, 1.0, smoothstep(0.0, 0.35, pt));      // deeper toward the centre
        }
        if (blade) {
            // Grass tuft blade: the instance tint is the grass colour. Darker
            // and shaded toward the root (the clump shades itself), a pale
            // midrib, lighter and a little yellower toward the tip.
            float u = clamp((vUv.x - 8.0 - stalk_u) / 0.4, -1.0, 1.0);
            float t = clamp(fract(vUv.y * 32.0) / 0.98, 0.0, 1.0);
            float mid = 1.0 - smoothstep(0.0, 0.35, abs(u));
            vec3 bladec = vColor;
            // (a plume grass's leaves: fine, grey-green, flushed with the clump's own red toward the tips)
            if (hleaf) bladec = mix(vec3(0.085, 0.125, 0.050), vColor * 0.55, 0.18 + 0.42 * smoothstep(0.35, 1.0, t));
            // (the purple moor grass, flora_community.glsl slot 32: green leaves; the purple is its seed heads, over them on every
            //  other stalk and dusty - whole tufts in it stood in the meadow like pink sponges, 2026-12-27)
            else if (own_col && min(vColor.r, vColor.b) > 1.4 * vColor.g) {
                float bh = fract(sin(floor(vUv.y * 32.0) * 12.9898 + vInst.x * 0.37 + vInst.z * 0.61) * 43758.5453);
                vec3 leafc = mix(vec3(0.080, 0.140, 0.042), vec3(0.160, 0.170, 0.066), fract(bh * 5.17));
                bladec = mix(leafc, mix(vColor, vec3(0.62, 0.46, 0.44) * max(vColor.r, vColor.b), 0.45), smoothstep(0.40, 0.72, t) * step(0.42, bh));
            }
            albedo = bladec * mix(0.42, 1.12, smoothstep(0.0, 0.75, t));
            albedo = mix(albedo, albedo * vec3(1.25, 1.18, 0.80), smoothstep(0.6, 1.0, t) * 0.6);
            albedo *= 1.0 + 0.18 * mid;
            if (!own_col) {
            // (a dry area: the blade itself a little yellower too - scene_ubo.glsl meadow_dry_area; the ground's hue below has it as well)
            albedo = meadow_dry_tint(albedo, meadow_dry_area(vWorldPos.xz) * smoothstep(0.5, 6.0, vWorldPos.y - scene.water_params.y));
            // (GRASS BY ALTITUDE: a little yellower toward the snow line, fresh by the stream - the clump's own number, scatter.vert)
            albedo = grass_alt_tint(albedo, vDry);
            // One surface with the ground (the reference game's foliage tint, read from its compiled
            // foliage shader pixel shader): the blade takes the HUE of the ground it stands on and
            // keeps its own brightness - albedo -> sqrt(ground * albedo), scaled back to the
            // albedo's luminance. Wholly at the root (where blade and turf meet), partly above.
            {
                const vec3 kLum = vec3(0.212671, 0.71516, 0.072169);
                // (2026-12-11: the ground's own albedo under the clump - its dry earth / green mix, red sand, the meadow's
                //  patches, drier with height: grass_ground.glsl, once per clump in scatter.vert. It was the grass tint
                //  alone, so the brown patches the ground shows from 40 m ended where the grass began.)
                vec3  gcol = vGround.rgb;
                vec3  g    = sqrt(max(gcol * albedo, vec3(0.0)));
                vec3  hued = g * (dot(albedo, kLum) / max(dot(g, kLum), 0.001));
                albedo = mix(albedo, hued, mix(0.9, 0.4, smoothstep(0.0, 0.3, t)));
                // DEAD GRASS ON BROWN GROUND (2026-12-11, the owner: "a more brownish / dead colour of the grass on those
                // spots"): where the ground's hue is brown (vGround.a, grass_ground_dead) the blades turn straw - pale
                // yellow to dull brown, less saturated, a little lighter (dry leaves) - each blade its own shade and
                // amount, so a dead patch is a mix of dead and half-dead blades, not one flat colour.
                if (vGround.a > 0.001) {
                    float bh = fract(sin(floor(vUv.y * 32.0) * 12.9898 + vInst.x * 0.37 + vInst.z * 0.61) * 43758.5453);
                    vec3  sc = mix(vec3(1.50, 1.28, 0.60), vec3(1.32, 1.00, 0.66), bh);
                    vec3  straw = sc * (dot(albedo, kLum) / dot(sc, kLum)) * mix(0.95, 1.18, fract(bh * 7.13));
                    albedo = mix(albedo, straw, vGround.a * mix(vDry > 1.0 ? 0.80 : 0.55, 1.0, fract(bh * 3.71)));
                    albedo *= 1.0 + 0.85 * clamp(vDry - 1.0, 0.0, 1.0);
                }
            }
            }
            // THE HEATH (second pass, 2026-12-06). A plume's head and a heather spray are CARDS (scatter_plant_meshes.inl
            // heath_strip): u across, t along; what they show is cut out of the heath's four pictures in the lower half
            // of slot 18 (assets/foliage/heath_cards.png, tools/foliage/make_heath_cards.py; world_textures.cpp packs
            // it): R = flower (the clump's own colour), G = leaf, the rest wood; B = brightness; A = cover.
            // THE CUT KEEPS ITS COVER AT ANY DISTANCE: a card is cut where its cover passes a level, and the level is
            // the one at which THIS mip leaves as much of the card standing as the full picture cut at one half
            // (heath_cards_cut.glsl: a mip's texel is a mean, so cut at one half a far spray thins away or closes
            // into a slab). The plume's edge is thinned by the dissolve's noise, a new pattern every frame for the
            // temporal filter: hairs, not a cut-out. Past the last mips of a card the pixel is kept by the card's own
            // mean cover (the same noise): a far clump is a haze of its colour, not a quad.
            if (plume || sprig) {
                float bi  = floor(vUv.y * 32.0);
                float hsh = fract(sin(bi * 12.9898 + vInst.x * 0.37 + vInst.z * 0.61) * 43758.5453);      // (this card of this clump)
                float tt  = sprig ? t : (t - 0.58) / 0.42;          // (0.58: ScatterSet::kPlumeHead - the stalk is bare below it)
                if (tt > 0.0) {
                    float col = (sprig ? 0.0 : 2.0) + step(0.5, hsh);
                    float uu  = fract(hsh * 7.31) < 0.5 ? u : -u;
                    vec2  cuv = vec2((col + 0.5 + 0.47 * uu) * 0.125, 0.5 + 0.5 * clamp(1.0 - tt, 0.004, 0.996));
                    float lod = max(textureQueryLod(u_albedo[18], cuv).y - 0.5, 0.0);      // (the mip the read below takes)
                    vec4  card = texture(u_albedo[18], cuv, -0.5);
                    int   l0  = int(min(lod, 6.0));
                    float cut = sprig ? mix(kHeathCutHeather[l0], kHeathCutHeather[l0 + 1], clamp(lod - float(l0), 0.0, 1.0))
                                      : mix(kHeathCutPlume[l0], kHeathCutPlume[l0 + 1], clamp(lod - float(l0), 0.0, 1.0));
                    float far = smoothstep(5.0, 7.0, lod);                       // (the card is a few texels: a haze by its mean cover)
                    float soft = sprig ? 0.04 : 0.22;                            // (the plume: an airy edge)
                    float keep = clamp((card.a - cut) / soft + 0.5, 0.0, 1.0);
                    keep = mix(keep, clamp(card.a * 1.6, 0.0, 1.0), far);
                    if (keep <= ign * 0.999) discard;
                    float lum = 0.40 + 0.95 * card.b;
                    float woodk = max(1.0 - card.r - card.g, 0.0);
                    if (sprig) {
                        // heather: the bells in the clump's colour, scale leaves green (brown-green toward the foot), wood dark
                        vec3 leafc = mix(vec3(0.062, 0.058, 0.028), vec3(0.046, 0.078, 0.030), smoothstep(0.10, 0.45, t));
                        albedo = (vColor * 1.18 * card.r + leafc * card.g + vec3(0.085, 0.060, 0.040) * woodk) * lum;
                        albedo *= mix(0.58, 1.0, smoothstep(0.0, 0.6, t));          // (the cushion's inside is in its own shade)
                    } else {
                        // plume: spikelets and awns in the clump's colour, the axis and the branches straw; paler, pinker tips
                        // (a seed head is silk on straw: the clump's pink only half way)
                        albedo = (mix(vColor, vec3(0.44, 0.35, 0.26), 0.5) * 1.12 * card.r + vec3(0.30, 0.24, 0.13) * (card.g + woodk)) * lum;
                        albedo = mix(albedo, albedo * 1.22 + vec3(0.04, 0.022, 0.03), tt * tt * 0.5);
                    }
                } else albedo = mix(vec3(0.20, 0.17, 0.08), vColor * 0.6, 0.35) * mix(0.6, 1.0, t / 0.58);      // (the plume's bare stalk)
            }

            // (the game brightens the face turned from the camera a little: thin blades let light through)
            if (!gl_FrontFacing) albedo *= 1.1;
            // THE MEADOW'S SPIKE OF FLOWERS (2026-12-27): the stalk green, over its upper three tenths the card - cut where its mip keeps its cover.
            if (spike) {
                albedo = mix(vec3(0.075, 0.115, 0.030), vec3(0.15, 0.20, 0.055), t) * mix(0.55, 1.0, smoothstep(0.0, 0.5, t));
                float tt = (t - 0.70) / 0.30;                      // (0.70: ScatterSet::kMeadowHead)
                if (tt > 0.0) {
                    float hsh = fract(sin(floor(vUv.y * 32.0) * 12.9898 + vInst.x * 0.37 + vInst.z * 0.61) * 43758.5453);
                    vec4  R   = kPlantRaceme[hsh < 0.5 ? 0 : 1];
                    float uu  = fract(hsh * 7.31) < 0.5 ? u : -u;
                    vec2  cuv = vec2(mix(R.x, R.z, 0.5 + 0.5 * uu), mix(R.w, R.y, clamp(tt, 0.004, 0.996)));
                    float lod = max(textureQueryLod(u_albedo[18], cuv).y - 0.5, 0.0);
                    vec4  card = texture(u_albedo[18], cuv, -0.5);
                    int   l0  = int(min(lod, 6.0));
                    if (card.a < mix(kPlantCut[l0], kPlantCut[l0 + 1], clamp(lod - float(l0), 0.0, 1.0)) * mix(1.0, 0.7, smoothstep(3.0, 6.0, lod))) discard;
                    albedo = card.rgb * mix(0.92, 1.18, fract(hsh * 3.17)) * (gl_FrontFacing ? 1.0 : 1.08);
                }
            }
            // The meadow's flower head: yellow from where the stalk swells, a little deeper at its
            // base and paler at the tip, each clump its own shade (from its tint).
            if (stalk && !plume && !sprig && !hleaf && !spike) {
                float hd = smoothstep(0.58, 0.68, t);
                float sh = dot(vColor, vec3(2.0, 1.2, 4.0));
                vec3  yel = mix(vec3(0.80, 0.50, 0.02), vec3(0.93, 0.72, 0.05), clamp(sh * 0.9 - 0.25 + 0.4 * t, 0.0, 1.0));
                albedo = mix(albedo, yel * (gl_FrontFacing ? 1.0 : 1.08), hd);
            }
        }
        if (part == 3) {
            // Leaf blade with real leaf-space coordinates: u across (-1..1),
            // t along (0 base .. 1 tip). Procedural venation - a pale midrib,
            // side veins sweeping forward from it, fine cross-veining - plus
            // the colour structure of a real leaf (paler along the veins and
            // toward the base, darker blade, slightly yellowed margin) and a
            // matching relief in the shading normal.
            float u = clamp((vUv.x - 3.0) / 0.4, -1.0, 1.0);
            float t = clamp(fract(vUv.y * 32.0) / 0.98, 0.0, 1.0);
            float au = abs(u);
            float fw = max(fwidth(u), 1e-3);
            float mid = 1.0 - smoothstep(0.035, 0.035 + fw * 1.5 + 0.03, au);
            float vph = t * 7.0 - au * 1.6;                       // veins angle toward the tip
            float vd  = abs(fract(vph) - 0.5) * 1.8;
            float vfw = max(fwidth(vph), 1e-3);
            float side = (1.0 - smoothstep(0.03, 0.03 + vfw * 1.5 + 0.04, vd)) *
                         smoothstep(0.02, 0.15, au) * (1.0 - smoothstep(0.75, 1.0, au)) *
                         (1.0 - smoothstep(0.25, 0.9, vfw));     // fade out when sub-pixel
            float fine = sin(vph * 6.2832 * 4.0 + au * 23.0) * 0.5 + 0.5;
            fine *= 1.0 - smoothstep(0.08, 0.5, vfw * 4.0);
            float vein = max(mid * 0.8, side * 0.38);
            vec3 blade = vec3(0.085, 0.20, 0.045) * (0.86 + 0.20 * fine);
            blade = mix(blade, blade * vec3(1.25, 1.12, 0.75), smoothstep(0.7, 1.0, au));   // margin
            blade *= mix(1.15, 0.92, t);                                                   // paler base
            albedo = mix(blade, vec3(0.30, 0.42, 0.14), vein);
            // Photographed leaf surface (atlas left half) as the fine structure.
            {
                vec3 lt = texture(u_albedo[18], vec2((u * 0.5 + 0.5) * 0.25, (1.0 - t) * 0.498)).rgb;
                vec3 lm = textureLod(u_albedo[18], vec2(0.125, 0.25), 9.0).rgb;
                albedo *= clamp(lt / max(lm, vec3(0.03)), vec3(0.55), vec3(1.6));
                if (fern) albedo = albedo * (vColor / vec3(0.085, 0.20, 0.045)) * 0.9;   // ferns keep their own green
                // Reed blades: grey-green with straw tips, parallel veins only.
                if (reed) albedo = mix(albedo, vColor * 0.55, 0.6) * mix(1.0, 1.25, smoothstep(0.75, 1.0, t)) +
                                   vec3(0.10, 0.08, 0.02) * smoothstep(0.82, 1.0, t);
            }
            // (the alpine rose, by its crimson-pink bells: a dark evergreen leaf - engine/scatter_flora_meshes.inl)
            if (vColor.r > 0.55 && vColor.g < 0.32 && vColor.b > 0.22 && vColor.b < 0.52) albedo *= vec3(0.46, 0.56, 0.72);
            // Relief: the blade bulges between the veins.
            vec3 across = normalize(cross(N, vec3(0.0, 1.0, 0.0)) + vec3(1e-4));
            float bump = (fract(vph) - 0.5) * (1.0 - vein) * (1.0 - smoothstep(0.25, 0.9, vfw));
            N = normalize(N + across * (sign(u) * 0.10 * (1.0 - mid)) + cross(N, across) * (bump * 0.35));
        }
        // A PHOTOGRAPHED LEAF (76) OR FLOWER (77) - 2026-12-27; engine/plant_cards.h, scatter_photo_meshes.inl: the photo's own
        // colours, cut where its mip leaves as much standing as the full picture. A plant's leaves lean a little lighter or
        // yellower than the next one's; a flower of another colour than its photo (a gentian on the buttercup's mesh) takes
        // the instance's colour by the photo's light and dark. From here on they are a leaf (3) and a petal (4).
        if (photo) {
            vec2  cuv = vec2(0.5 + 0.5 * ((vUv.x - float(part)) / 0.8 + 0.5), vUv.y);
            float lod = max(textureQueryLod(u_albedo[18], cuv).y - 0.35, 0.0);
            vec4  card = texture(u_albedo[18], cuv, -0.35);
            int   l0 = int(min(lod, 6.0));
            if (card.a < mix(kPlantCut[l0], kPlantCut[l0 + 1], clamp(lod - float(l0), 0.0, 1.0))) discard;
            albedo = card.rgb;
            float ph = fract(sin(dot(floor(vInst.xz * 64.0), vec2(12.9898, 78.233))) * 43758.5453);
            if (part != 77) albedo *= mix(vec3(0.98, 1.05, 0.95), vec3(1.42, 1.32, 1.05), ph);
            else if (vColor.b > max(vColor.r, vColor.g) * 1.15) albedo = vColor * (dot(card.rgb, vec3(0.5, 0.45, 0.05)) * 1.9);
            else albedo *= mix(0.92, 1.12, ph);
            if (!gl_FrontFacing) albedo *= part != 77 ? vec3(1.12, 1.15, 1.10) : vec3(0.92);
            part = part != 77 ? 3 : 4;
        }
        // (the reeds: dead leaves in winter, half of it in autumn)
        if (reed && (part == 0 || part == 3)) albedo = mix(albedo, dot(albedo, vec3(0.3, 0.5, 0.2)) * vec3(2.05, 1.50, 0.86), max(0.92 * scene.season.w, 0.45 * scene.season.z));
    }

    vec3  L = normalize(scene.sun_direction.xyz);
    // Plant-scale light and dark side. Every leaf / petal is shaded on its
    // own (two-sided, wrapped), so a whole flower or fern came out evenly
    // lit. The half of the plant turned away from the sun sits in the
    // plant's own shade: darken it by where the point lies around the
    // plant's centre, seen from the sun.
    if (!carpet) {
        float sc  = max(vInst.w, 0.05);
        // Horizontal offset from the plant's axis, against the sun's compass
        // direction: the far half of a flower head / fern is in shade even
        // with a high sun. Lower parts are shaded by the parts above them.
        vec2  rel = wpos.xz - vInst.xz;
        float rl  = length(rel);
        vec2  Lh  = L.xz / max(length(L.xz), 1e-3);
        float side = rl > 1e-4 ? dot(rel / rl, Lh) : 0.0;  // +1 sun side .. -1 shade side
        float k    = smoothstep(0.0, 0.05 * sc, rl);
        if (part == 6 || part == 7) k *= 0.25;                         // mushrooms: solid caps keep their own shape
        if (photo) k *= 0.35;                                          // (its leaves lie as they were built: a mat, a rosette - no ball)
        if (part >= 20) k = 0.0;                                       // (debris: lying flat, no plant-scale shade)
        float lit_side = mix(0.38, 1.10, smoothstep(-0.8, 0.7, side));
        float h01  = clamp((wpos.y - vInst.y) / ((photo ? 0.16 : 0.45) * sc), 0.0, 1.0);
        // Plant-level normal (the crown trick of the trees): bend the
        // shading normal outward from the stem, so the deferred sun term
        // itself goes dark on the far side. Scaling the albedo alone was
        // washed out by the bright sun after tone mapping.
        vec3 outw = normalize(vec3(rel.x, 0.55 * rl + 0.02 * sc, rel.y));
        N = normalize(mix(N, outw, 0.88 * k));
        if (hang) { h01 = 1.0; k *= 0.5; }
        if (part >= 31) h01 = 1.0;                                     // (the sea's life: its own shading above)
        albedo *= mix(1.0, mix(0.55, 1.05, smoothstep(-0.8, 0.7, side)), k) * mix(0.62, 1.0, h01);
        // THE PLUME GRASS AGAINST THE LIGHT: a seed head is a cloud of fine hairs - it takes the light from wherever it
        // comes (its normal leans to the sun), and seen toward a low sun it glows: the light comes through it, paler
        // and pinker than the head lit from the front. The heather's bells let a little through as well.
        if (plume || sprig) {
            vec3  Vv   = normalize(scene.camera_pos.xyz - vWorldPos);
            float day  = smoothstep(0.0, 0.12, L.y);
            float back = smoothstep(-0.15, 0.85, dot(-Vv, L)) * day;
            if (plume) {
                N = normalize(mix(N, L, 0.55 * day));
                albedo = mix(albedo, albedo * vec3(2.10, 1.60, 1.35) + vec3(0.05, 0.022, 0.02), back);
            } else albedo *= 1.0 + 0.30 * back;
        }
    }
    // Plants grow OUT of the ground (2026-11-27; the reference game's foliage takes the ground's
    // colour at its root): within a band over the plant's foot the albedo takes the hue of the
    // ground it stands on (the baked ground texture under it - sc_ground_colour; the blade's own
    // brightness kept, sqrt(ground x albedo) as the tufts' rule above), the soil itself at the very
    // foot, and the foot is in the plant's own shade. Not the lily rafts (parts 1, 2, 9: on the
    // water) nor the debris (>= 20: lying flat).
    if (part != 1 && part != 2 && part != 9 && part < 20) {
        float zone = (blade ? 0.09 : 0.14) * clamp(vInst.w, 0.4, 2.5);
        float rb = 1.0 - smoothstep(0.0, zone, wpos.y - vInst.y);
        if (photo) rb *= 0.35;      // (low plants: they would be all foot)
        if (hang) rb = 0.0;
        if (hang && blade) {      // (last year's blades among them, most in the lower layers; every blade yellower toward its end)
            float bh = fract(sin(floor(vUv.y * 32.0) * 12.9898 + vInst.x * 0.37 + vInst.z * 0.61) * 43758.5453), t = clamp(fract(vUv.y * 32.0) / 0.98, 0.0, 1.0);
            vec3 straw = vec3(0.265, 0.205, 0.098) * (0.65 + 0.55 * fract(bh * 7.3)) * mix(0.6, 1.0, t);
            albedo = mix(albedo, straw, bh > 0.70 ? 0.85 : 0.35 * smoothstep(0.55, 1.0, t));
        }
        vec3 gcl;
        if (rb > 0.001 && sc_ground_colour(vInst.xz, vDistToCam, gcl)) {
            const vec3 kLumR = vec3(0.212671, 0.71516, 0.072169);
            vec3 g = sqrt(max(gcl * albedo, vec3(0.0)));
            vec3 hued = g * (dot(albedo, kLumR) / max(dot(g, kLumR), 0.001));
            albedo = mix(albedo, hued, 0.75 * rb);
            albedo = mix(albedo, gcl, 0.35 * rb * rb);
        }
        if (!blade) albedo *= mix(1.0, 0.72, rb);       // (a tuft's blade is shaded toward its root already)
        // As individual blades become subpixel, blend their contrasting
        // flanks toward the canopy normal and the local ground colour.
        // Keep the dry patches, flower heads and coloured heath distinct.
        if (blade && !own_col && !stalk && !plume && !sprig && !hleaf && !spike && vDistToCam > 10.0) {
            float field = smoothstep(10.0, 46.0, vDistToCam);
            N = normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.32 * field));
            vec3 soil = clamp(vGround.rgb * 0.65, 0.55 * albedo, 1.65 * albedo);
            albedo = mix(albedo, soil, (0.34 + 0.16 * rb) * field);
        }
    }
    // STONES LIE IN THE GROUND (2026-12-09, agent "stones"; the owner: "blend the stones with the terrain better close
    // up"). The debris' pebbles, gravel and stones (parts 22, 26, 27: tuft_place.comp gives them one plain grey) were
    // the same grey on chalk, sand and red earth - and on a pale quarry floor they stood out chalk-white, with a clean
    // foot. Now a piece is the rock of the ground it lies on (the baked ground under it, as the streamed scree's tone:
    // the piece's own grey kept as its variation, the hue toned down), its lower part takes the soil, and the crease
    // where it goes into the ground is darker (the contact the ground cannot shade: the pieces are not in the TLAS).
    if (gravel) {
        if (hasg) {
            float hgt  = max(wpos.y - vInst.y, 0.0);                          // (over the piece's base, metres)
            float foot = 1.0 - smoothstep(0.004, part == 27 ? 0.06 : 0.018, hgt);
            vec3  tone = mix(vec3(dot(gcl, vec3(0.333))), gcl, 0.55);
            // (0.34: the grey tuft_place.comp gives them - their own colour a variation round it, held to 0.6 .. 1.25 x the
            //  ground's tone: 2026-12-10, the sandstone country's stones were 1.5 x and lay chalk white on the quarry's floor)
            albedo = mix(albedo, tone * clamp(albedo / 0.34, vec3(0.6), vec3(1.25)) * 0.9, 0.65);
            albedo = mix(albedo, gcl * 0.8, foot * foot * 0.8);
            albedo *= 1.0 - (part == 27 ? 0.45 : 0.35) * smoothstep(0.6, 1.0, foot);      // (a stone's crease deeper: it reads as lying in the ground)
            if (sb_on) {
                // (stoneblend: the ground's dust on their tops where it is dry, and wet as the ground in rain)
                float wet = fract(scene.ripple_info.z);
                albedo = mix(albedo, gcl * 1.05, smoothstep(0.55, 0.95, N.y) * 0.30 * (1.0 - wet) * (1.0 - foot));
                albedo *= mix(1.0, 0.62, wet);
            }
            // (stoneblend round 3: from 10 m out a pebble is the ground's own tone - its crease and its own grey gone - so where
            //  the meshes end they and the ground's drawn pebbles are the same; dark specks on the quarry's pale floor before)
            if (sb_on) {
                float far_k = smoothstep(8.0, 28.0, vDistToCam);
                albedo = mix(albedo, gcl * clamp(albedo / max(tone, vec3(0.02)), vec3(0.85), vec3(1.1)), far_k * 0.8);
            }
        }
    }
    // Its light: the lighting pass's own, from the G-buffer (deferred_lighting.frag). Only where there is no such pass it is lit here
    // (cube.frag "Deferred fast path": the same flag) - until 2026-12-29 every plant and stone was lit twice and this one thrown away.
    outColor = vec4(0.0, 0.0, 0.0, 1.0);
    if (scene.terrain_disp_params.w < 0.5) {
        // Half-Lambert wrap (same reason as grass.frag): hard Lambert on
        // randomly-rotated faceted rocks floors half the faces to black.
        float wrap = dot(N, L) * 0.5 + 0.5;
        float lit_sun = wrap * wrap * (1.0 - vSunShadow * 0.7) * cloud_shadow(vWorldPos);
        vec3  amb = sky_irradiance(N) + land_light(N);      // (sky_light.glsl)
        outColor.rgb = albedo * (scene.sun_color.rgb * scene.sun_color.a * lit_sun + amb);
    }
    // Material 1: the deferred pass re-shades with RT sun shadows, AO and
    // GI like the rest of the world (was pre-lit material 5 with only
    // the coarse shadow map).
    // (material 2 = a grass tuft: lit as a leaf, with the game's back-light - deferred_lighting.frag)
    // (the sea's weed - sea grass, kelp, a raft's fronds - is lit as a leaf too: thin, the light comes through)
    bool sea_leaf = part == 31 || part == 32 || part == 35 || part == 61 || part == 62 || part == 64 || part == 72;
    outGBuffer0 = vec4(clamp(albedo, vec3(0.0), vec3(1.0)), (blade || sea_leaf ? 2.0 : 1.0) / 255.0);
    // Plants: flagged as leaves so the deferred pass lights them with the
    // foliage scattering model (wrap + transmission).
    // Mushrooms (parts 6 / 7) are solid vegetation: no leaf transmission.
    // Grass blades: glossier close by, matt with distance (the game's rule - a field of small
    // highlights far off turns to noise).
    float rough = blade ? min(vDistToCam * 0.005 + 0.45, 0.99) : (part >= 20 ? 0.8 : 0.6);
    if (part == 25) rough = fract(vUv.x)>.34 ? .28 : .41;
    // (the strand line and the sea's life: wet wrack and weed glossy, shells half, driftwood dry and
    //  matt, fish sleek, a gull's feathers matt)
    if (part == 28 || sea_leaf) rough = 0.38;
    else if (part == 29) rough = 0.45;
    else if (part == 30) rough = 0.9;
    else if (part == 33) rough = 0.22;
    else if (part == 34) rough = 0.75;
    else if (part >= 69 && part <= 71) rough = part == 69 ? 0.24 : 0.36;      // (the reef: fish sleek, a ray satin, the rest matt)
    else if (part == 73) rough = 0.42;
    else if (part == 74) rough = 0.12;
    else if (part >= 63 && part <= 68) rough = 0.78;
    else if (part>=41 && part<=50) {
        float dry = part==50 ? 0.32 : part==48 ? 0.56 : part==45 ? 0.48 : 0.89;
        rough=mix(dry,min(dry,0.39),fract(scene.ripple_info.z));
    }
    if (carpet) rough = c_rough;
    // (stoneblend: the debris' pebbles, grit and stones and the kit's stones wet in the rain as the ground and the
    //  carpet are - they stayed dry and pale on a dark wet ground)
    if (sb_on && (part == 22 || part == 26 || part == 27)) {
        rough = mix(rough, 0.38, fract(scene.ripple_info.z));
        outGBuffer0 = vec4(clamp(albedo, vec3(0.0), vec3(1.0)), outGBuffer0.a);
    }
    // At the water (shore_wet.glsl, as the ground and the meshes): the stones' wet band, weed on
    // their submerged tops, the tint by depth. (Stones only; the light above is the forward fallback.)
    // First THE TIDAL ZONE on a stone by the sea (shore_tidal.glsl sw_tidal: wrack, green weed,
    // barnacles, lichen by height over the sea; VIBE_NO_SHORE_DETAIL) - under the water's rules, as
    // cube.frag; and at the open sea the line is the sea's own level (as cube.frag).
    if (carpet && scene.water_params.x > 0.5 && SW_ON(1)) {
        if (SW_ON(131072)) {
            float tk;
            vec3 ta = sw_tidal(albedo, N, rough, vWorldPos, 0.5, tk);
            if (tk > 0.0) { albedo = ta; outGBuffer0 = vec4(clamp(albedo, vec3(0.0), vec3(1.0)), 1.0 / 255.0); }
        }
        float st = wc_stream_surface(vWorldPos.xz);
        float wl0 = scene.water_params.y;
        if (SW_ON(131072) && SW_ON(8192)) wl0 = mix(wl0, wl0 - 1.0 + scene.water_sw2.z, sw_sea_k_cheap(vWorldPos.xz));
        float wl = max(wl0, st);
        float W  = st > wl0 ? scene.water_wet.w : scene.water_wet.z;
        if (vWorldPos.y < wl + W) {
            float v = sw_band(vWorldPos.y, wl, W, vWorldPos.xz), m = sw_wet_m(v);
            albedo = sw_wet_albedo(albedo, m);
            rough = sw_wet_rough(rough, v, m);
            float below = wl - vWorldPos.y;
            if (below > 0.0) {
                float g = sw_growth(vWorldPos.xz, 0.5, N.y, below);
                if (g > 0.0) { float gh; albedo = mix(albedo, sw_growth_col(vWorldPos.xz, gh), g); rough = mix(rough, 0.6, g); }
                float rk;
                albedo = sw_bed_tint(albedo, below, clamp(scene.water_color.rgb * 2.5, vec3(0.01), vec3(0.9)), rk);
            }
            outGBuffer0 = vec4(clamp(albedo, vec3(0.0), vec3(1.0)), 1.0 / 255.0);
        }
    }
    // (winter: the drift runs up a stone's foot - as on the rocks of cube.frag)
    if (carpet && scene_snow() > 0.02) N = normalize(mix(N, vStoneN, 0.9 * scene_snow() * (1.0 - smoothstep(0.30, 0.52, vUv.y))));
    outGBuffer1 = vec4(_octa_encode(N), rough, carpet ? 0.0 : (part == 6 || part == 7 || (part >= 20 && !sea_leaf)) ? 1.0 / 3.0 : 1.0);
    {
        vec2 current_uv = gl_FragCoord.xy * scene.viewport.zw;
        if (vPrevClip.w > 0.0) {
            vec2 prev_ndc = vPrevClip.xy / vPrevClip.w;
            // Unjittered motion, same convention as cube.frag.
            outMotion = current_uv - (prev_ndc * 0.5 + 0.5) - scene.restir_params.zw;
        } else {
            outMotion = vec2(0.0);
        }
    }
}
