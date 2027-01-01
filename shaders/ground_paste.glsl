// ground_paste.glsl - every mesh that stands on the ground is pasted into it at its contact line
// (the reference game's paste pass, read from its compiled terrain-blend shader): within a zone
// above the ground - `1 - h / (zone + 2.9 saturate((dist - 500) 0.002))`, a hand's width close
// by and 3 m from a kilometre and a half - the ground's weight falls from 1 at the ground to 0
// at the zone's top, and of the two materials the one whose weight x height stands higher shows
// over a band of 0.15 (score = weight x height): soil in the mesh's low spots (mortar joints,
// the rock's clefts), its high points (stones, ribs) standing clear. Above the zone a stain of
// the same earth and the damp creep a little way up the foot, ragged; at the very foot the
// contact's own shade.
//
// The ground's height: the home tile's height map (the surface the terrain is drawn from, less
// its close relief - which is why the near zone is 22 cm and not the reference's 10), beyond it
// the ground baked round the camera for the world's grass (veg_stream.cpp wv_nf_poll; 1024 m at
// 1 m - grass_raymarch.frag nf_*: keep in step), else the caller's own ground line. The
// ground's MATERIAL there: the baked ground texture (terrain_bake.cpp; its colour, its
// material height, its normal - the same pictures the terrain is lit from, so the soil on the
// wall is the soil beside it), and where that is not readable (too far, not baked yet, a steep
// face) the soil scan the terrain lays (slot 9, 0.45 repeats a metre), green-brown where the
// grass mask has grass, the rock's tone on steep ground.
//
// Used by cube.frag for every surface that may touch the ground (see the gate there: which
// surfaces are left clean). Needs before it: scene_ubo.glsl, ground_fx.glsl, u_heightmap_full,
// u_grass_mask, u_albedo[], u_normal[], tnoise (cube_noise_rays.glsl).
#ifndef GROUND_PASTE_GLSL
#define GROUND_PASTE_GLSL

#include "nm_height.glsl"
#include "ground_sample.glsl"
#include "ground_relief_colour.glsl"

// The share of the second of two materials where both are present, by height (the reference
// game's blend; terrain_rm_heightfield.glsl rm_height_blend, rock_form.glsl rf_height_blend).
float gp_height_blend(float ha, float hb, float w) {
    float a = max(ha, 0.01) * (1.0 - w), b = max(hb, 0.01) * w;
    float d = max(max(a, b) - 0.15, 0.0);
    a = max(a - d, 0.0); b = max(b - d, 0.0);
    return b / max(a + b, 1e-5);
}

// Capture derivatives before the material branches (implicit LOD is undefined
// inside divergent control flow, especially along a moving silhouette).
vec2 gp_dx, gp_dy;

float gp_zone(float dist) {
    return gfx.paste.w + 2.9 * clamp((dist - 500.0) * 0.002, 0.0, 1.0);
}

// A stain can reach 0.75 + 0.20 - 0.05 m. The soil itself ends at zone.
float gp_reach(float zone) { return max(0.90, zone); }

struct GpGround {
    float above;
    vec2 uv;
    int source; // 0 = local rock base, 1 = home height map, 2 = streamed ground
};

#include "near_ground.glsl"
const float kGpNfSide = 1024.0; // veg_stream.cpp kNfSide
float gp_nf(vec2 uv) {
    return near_ground_linear(u_normal[22], uv * kGpNfSide - 0.5);
}

// THE GROUND UNFOLDED (2026-12-31). Its material is a picture from straight above: read at a wall's own xz one texel of grass was drawn
// out up the wall, a fringe of hair along every rock's foot. The face is folded down about its contact line instead, onto the ground that
// goes on under the rock: `above` up a face of slope t lies tan(t / 2) further in, so a metre of rock reads a metre of ground at any slope,
// and at the line it is the ground beside it. A building's wall is folded outward: inside it is a floor. gp_face: the mesh's own normal.
vec3 gp_face = vec3(0.0, 1.0, 0.0);
vec3 gp_unfold(vec3 wp, float above, bool rock) {
    vec2 to = rock ? -gp_face.xz / max(1.0 + gp_face.y, 0.6) : gp_face.xz;
    return wp + vec3(to.x, 0.0, to.y) * clamp(above, 0.0, 1.6);
}

// Only the centre height is needed to reject high or indoor pixels.
GpGround gp_ground(vec3 wp, float fallback_above) {
    if (scene.globe_info.x < 0.5 && max(abs(wp.x), abs(wp.z)) < 1020.0) {
        vec2 uv = wp.xz / 2048.0 + 0.5;
        return GpGround(wp.y - textureLod(u_heightmap_full, uv, 0.0).r, uv, 1);
    }
    if (scene.globe_info.z > 0.5) {
        vec3 mark = round(texelFetch(u_normal[22], ivec2(2, 0), 0).rgb * 255.0);
        if (mark == vec3(77.0, 123.0, 201.0)) {
            vec3 a = round(texelFetch(u_normal[22], ivec2(0, 0), 0).rgb * 255.0);
            vec3 b = round(texelFetch(u_normal[22], ivec2(1, 0), 0).rgb * 255.0);
            const vec3 bytes = vec3(65536.0, 256.0, 1.0);
            vec2 org = (vec2(dot(a, bytes), dot(b, bytes)) - 8388608.0) * 64.0;
            vec2 l = wp.xz - org;
            if (all(greaterThan(l, vec2(4.0))) && all(lessThan(l, vec2(kGpNfSide - 5.0)))) {
                vec2 uv = (l + 0.5) / kGpNfSide;
                return GpGround(wp.y - gp_nf(uv), uv, 2);
            }
        }
    }
    return GpGround(fallback_above, vec2(0.0), 0);
}

vec3 gp_slope(GpGround g) {
    vec2 uv = g.uv;
    float hx, hz;
    if (g.source == 1) {
        const vec2 d = vec2(1.5 / 2048.0, 0.0);
        hx = textureLod(u_heightmap_full, uv + d.xy, 0.0).r - textureLod(u_heightmap_full, uv - d.xy, 0.0).r;
        hz = textureLod(u_heightmap_full, uv + d.yx, 0.0).r - textureLod(u_heightmap_full, uv - d.yx, 0.0).r;
    } else if (g.source == 2) {
        const vec2 d = vec2(1.5 / kGpNfSide, 0.0);
        hx = gp_nf(uv + d.xy) - gp_nf(uv - d.xy);
        hz = gp_nf(uv + d.yx) - gp_nf(uv - d.yx);
    } else return vec3(0.0, 1.0, 0.0);
    return normalize(vec3(-hx, 3.0, -hz));
}

// Fallback only when the material bake cannot supply its finished albedo.
// Premultiplied colour and coverage of the bare ground layers.
vec4 stone_fallback(vec3 wp, GpGround g, float ny, float dist, float land) {
    if (!GND_RELIEF || dist >= kClayReach || land <= 0.01) return vec4(0.0);
    if (g.source == 2) g_grc_kept = max(near_kept(u_normal[22], g.uv * kGpNfSide - 0.5), 0.9 * green_valley(wp.xz));      // (beside roads, between buildings: engine/kept_ground.h)
    float detail = gr_detail(dist);
    float dry = grc_dry(wp.xz, 1.0);
    float worn = detail > 0.0 ? grc_worn(wp.xz) : 0.0;
    if (max(dry, worn) <= 0.001) return vec4(0.0);

    if (ny < 0.0) ny = gp_slope(g).y;
    vec3 pos = vec3(wp.x, wp.y - g.above, wp.z);
    float level = scene.water_params.y;
    // Same local sea-level estimate as the wet band on the mesh.
    if (scene.water_params.x > 0.5 && SW_ON(8192) && pos.y < level + 2.5)
        level += (scene.water_sw2.z - 1.0) * sw_sea_k_cheap(wp.xz);
    float open = land * smoothstep(0.5, 0.65, ny) * gr_above_shore(pos.y, level);
    if (open <= 0.01) return vec4(0.0);
    // Forest floor under tree roots, as in rm_trees.
    if (g.source == 1) open *= 1.0 - textureLod(u_albedo[22], g.uv, 0.0).b;
    if (g.source == 2) {
        float a = texelFetch(u_normal[22], ivec2(g.uv * kGpNfSide), 0).a * 255.0;
        if (a > 0.5 && a < 63.5) open *= (a - 1.0) / 62.0;
    }
    open *= gr_open(pos);
    if (open <= 0.01) return vec4(0.0);

    dry *= grc_clay_slope(ny);
    float w = grc_worn_at(pos.xz, worn * (1.0 - dry));
    // Keep the rock's own relief. Only carry soil colour across the seam.
    vec3 loam = gr_loam();
    if (w > 0.001) loam *= mix(1.0, 0.62, grc_rut(pos.xz) * w);
    float earth = w * detail * (1.0 - kGrCover * dry);
    float clay = dry * grc_clay_fade(dist);
    return vec4(loam * earth + kGrClayMean * clay, earth + clay) * open;
}

vec3 stone_coat(vec3 base, vec4 soil) {
    return base + kGrCover * (soil.rgb - base * soil.a);
}

#include "snow_depth.glsl"
float gp_snow_depth(vec2 wp) { return snow_drift_h(wp) + 0.5 * kSnowLump; }      // (its depth at full winter; the lumps at their mean)

// The ground's own material at the point's xz, for a rock's top that wears it (the rock branch
// of cube_main_surfaces.glsl): the baked ground texture, else the soil scan in an earth tone.
// n: the baked world normal or the fallback soil normal on level ground.
bool gp_top_material(vec3 wp, float dist, out vec3 col, out float h, out vec3 n) {
    float land;
    if (gp_bake(wp, dist, true, true, col, h, n, land)) return true;
    vec2  suv = wp.xz * 0.45;
    vec4  sn = nm_ground_grad(9, suv, gp_dx, gp_dy);
    vec3  sa = textureGrad(u_albedo[9], suv, gp_dx, gp_dy).rgb / max(textureLod(u_albedo[9], suv, 12.0).rgb, vec3(0.02));
    h = sn.a;
    col = gr_loam() * clamp(sa, vec3(0.5), vec3(1.7)) * mix(0.70, 1.08, smoothstep(0.15, 0.85, sn.a));
    n = normalize(vec3(sn.x - 0.5, 0.5, sn.y - 0.5));
    return false;
}

// Vary the height of the soil itself. A scale keeps the bottom sealed even in the
// low patches. World coordinates keep the patches fixed across frames and mesh LODs.
float gp_rock_scale(vec3 wp, float near_k, float patches, float relief) {
    if (near_k <= 0.0) return 1.0;
    float grain = tnoise(wp.xz * 9.7 + wp.y * vec2(4.7, -6.3));
    float rise = patches + 0.52 * (grain - 0.5) + 0.57 * (0.5 - relief);
    return 1.0 + near_k * clamp(0.10 + rise, -0.36, 0.70);
}

// The terrain pass adds soil relief and small stones above the height map
// (terrain_rm_heightfield.glsl). Approximate their crest, with the same fade
// as rm_ground_detail_raw. Keep shallow slabs clear of a full-size bank.
float gp_rock_relief(float dist, float slope_y, float band) {
    float lift = 0.080 + 0.070 * smoothstep(0.04, 0.44, 1.0 - slope_y);
    return min(lift, band * 0.72) * (1.0 - smoothstep(10.0, 26.0, dist));
}

// At distance a narrow contact line is smaller than a pixel. Carry the
// hillside's broad colour and lighting onto the stone, strongest at its base.
// Keep the rock's darker fissures and exposed ridges. Reject invalid tiles
// and pavement via the same material mask as the contact blend.
void gp_distant_rock(inout vec3 colour, inout vec3 normal, vec3 wp, float dist, float above) {
    if (gfx.paste.x < 0.5 || dist <= 30.0) return;
    vec3 soil, slope;
    float height, land;
    if (!gp_bake(gp_unfold(wp, above, true), dist, true, true, soil, height, slope, land)) return;
    float farWeight = smoothstep(30.0, 155.0, dist);
    float base = 1.0 - smoothstep(0.10, min(2.6, 0.34 + 0.006 * dist), above);
    float facing = smoothstep(-0.2, 0.85, dot(normal, slope));
    // Keep distinct stone faces on tall walls and the undersides of ledges.
    float weight = farWeight * mix(0.22 + 0.32 * facing, 0.78, base);
    if (int(vTexParams.y - 0.5) == -10) weight *= 0.2;      // (the sea cliffs' black rock on a pale beach: its foot was painted sand)
    if (rf_is_bluff() || g_gp_front != vec3(0.0)) weight *= 0.25;      // (the river's bluff: its beds are what is seen from the other side; a road's cut face: the same)
#ifdef VIBE_PART_BATCH
    // Close the remaining colour and lighting gap as coverage thins so
    // individual pixels at the far edge don't stand out against pale ground.
    float exitWeight = smoothstep(0.0, 0.82, g_part_lod_fade.y) * farWeight;
    weight = mix(weight, 0.95, exitWeight);
#else
    const float exitWeight = 0.0;
#endif
    const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
    float grain = clamp((dot(colour, luma) + 0.04) / (dot(soil, luma) + 0.04), 0.56, 1.52);
    colour = mix(colour, soil * mix(1.0, grain, 0.38 * (1.0 - exitWeight)), weight);
    normal = normalize(mix(normal, slope, weight * mix(0.25 + 0.23 * facing, 0.94, exitWeight)));
}

// The paste. albedo / N: the mesh's, changed in place. fine: shared world-space noise. mh: the mesh
// material's height 0..1 at the pixel (1 = what stands out). self_rock: the mesh is rock - on
// steep ground the ground's material IS its own (only the normal and the tone meet). shade:
// how deep the contact's own shade goes (0.62 for a loose rock, less for a building that has
// its own). Returns the ground's share (for the roughness).
float gp_paste(inout vec3 albedo, inout vec3 N, vec3 wp, float fine, float mh, float dist, float zone, GpGround g, bool self_rock, float shade, out float bare) {
    bare = 0.0;
    if (g.above >= gp_reach(zone)) return 0.0;
    // Against a rock the soil does not lie to one height: banked up half a metre here, washed clean there.
    if (self_rock) zone *= 1.0 + 1.7 * smoothstep(0.42, 0.78, tnoise(wp.xz * 0.43 + 31.0)) * (1.0 - smoothstep(40.0, 90.0, dist));
    // In winter a stone's foot stands in the snow, not in the soil. (The soil is seen from straight above: on a boulder's steep side it
    // was drawn out into upright stripes, half of them white; 2026-12-30)
    float thaw = self_rock ? 1.0 - smoothstep(0.10, 0.45, scene_snow()) : 1.0;
    if (thaw <= 0.0) return 0.0;
    float gn1 = fine, gn2 = tnoise(wp.xz * 0.7 + 9.0);
    vec3 slope = gp_slope(g);
    float grassy = g.source == 1 ? textureLod(u_grass_mask, g.uv, 0.0).r : 0.0;

    // Keep both ends pinned. Soil gathers higher in hollows and on slopes,
    // with broad patches broken up by finer grain near the camera.
    float patchiness = (gn1 - 0.5) * 0.85 + (gn2 - 0.5) * 0.55;
    float near_k = self_rock ? 1.0 - smoothstep(18.0, 52.0, dist) : 0.0;
    float foot = near_k * (1.0 - smoothstep(0.56, 0.90, g.above));
    float scale = gp_rock_scale(wp, foot, patchiness, mh);
    // Measure across the hillside so a steep bank gets the same width as level ground.
    float above = (g.above - foot * gp_rock_relief(dist, slope.y, zone)) *
                  mix(1.0, max(0.60, slope.y), foot) / scale;
    // Soil gathers against a rock's sides. On its flat top it lies in the seam only: a knee-high rock wore a blurred patch of soil
    // on top with its own rim pale round it, like a bowl (2026-12-28).
    if (self_rock) above *= mix(1.0, 2.8, near_k * smoothstep(0.55, 0.85, N.y) * smoothstep(0.02, 0.10, above));
    float t = clamp(above / zone, 0.0, 1.0);
    float wg = (1.0 - t) * (1.0 + t * (patchiness * (1.0 - near_k) + 0.25 * (1.0 - slope.y)));
    bool detail = wg > 0.0;
    float g_rock = smoothstep(0.56, 0.78, 1.0 - slope.y);        // (steep ground is the cliff's rock: terrain_rm_main_ground.glsl)
    vec3  earth = mix(vec3(0.105, 0.086, 0.060), vec3(0.060, 0.082, 0.036), max(smoothstep(0.3, 0.7, grassy), 0.5 * smoothstep(0.35, 0.70, gn2)));
    vec3 g_col, g_nrm;
    float g_h;
    float land;
    vec3 wu = gp_unfold(wp, g.above, self_rock);
    bool baked = gp_bake(wu, dist, detail, self_rock, g_col, g_h, g_nrm, land);
    if (baked) {
        if (self_rock) bare = grass_ground_dead(g_col);
        earth = stone_stain(earth, g_col, bare);
    } else if (self_rock) {
        vec4 soil = stone_fallback(wp, g, slope.y, dist, land);
        bare = soil.a;
        earth = stone_coat(earth, soil);
    }
    float share = 0.0;
    // Above the soil, only the stain colour is needed.
    if (detail) {
        if (baked) {
            // The bake already contains the world slope (rm_bake_fetch_a).
            if (self_rock) g_col = mix(g_col, albedo, g_rock);
            else g_nrm = normalize(slope + vec3(g_nrm.x, 0.0, g_nrm.z));
        } else {
            vec2 suv = wu.xz * 0.45;
            vec4 sn = nm_ground_grad(9, suv, gp_dx, gp_dy);
            vec3 sa = textureGrad(u_albedo[9], suv, gp_dx, gp_dy).rgb / max(textureLod(u_albedo[9], suv, 12.0).rgb, vec3(0.02));
            g_h = sn.a;
            vec3 rockc = self_rock ? albedo : vec3(0.16, 0.15, 0.135) * clamp(sa, vec3(0.6), vec3(1.5));
            g_col = mix(earth * clamp(sa, vec3(0.5), vec3(1.7)) * mix(0.70, 1.08, smoothstep(0.15, 0.85, sn.a)), rockc, g_rock);
            g_nrm = normalize(slope + vec3(sn.x - 0.5, 0.0, sn.y - 0.5) * 2.0 * (1.0 - g_rock));
        }
        // Keep the material relief without letting one dark texel cut a hole at the foot.
        share = mix(gp_height_blend(mh, g_h, wg), smoothstep(0.0, 1.0, wg), 0.30 + 0.32 * near_k);
        // On a sheer face the soil is thin: the rock's grain and some of its normal under it.
        if (self_rock) {
            float wall = near_k * (1.0 - smoothstep(0.30, 0.86, dot(N, slope)));
            float grain = clamp(dot(albedo, vec3(1.65)) + 0.5 * (mh - 0.5), 0.48, 1.55);
            g_col *= mix(1.0, grain, wall);
            share *= 1.0 - 0.36 * wall * smoothstep(0.02, 0.42, t + 0.14);
        }
        share *= thaw;
        N = normalize(mix(N, g_nrm, share));
    }
    // above the zone: earth thrown up by rain, thinner with height and ragged; the damp below it
    // (not on the cliff's own rock)
    float stain = (1.0 - smoothstep(0.0, 0.75, above - 0.20 * gn1 + 0.05)) * (1.0 - g_rock) * mix(0.44, 0.22, mh) * thaw;
    float damp  = (1.0 - smoothstep(0.0, 0.40, above - 0.12 * gn2)) * (1.0 - g_rock) * thaw;
    albedo = mix(albedo, earth * 1.05, stain * (1.0 - share));
    albedo *= mix(1.0, 0.78, damp * (1.0 - share) * mix(0.5, 1.0, 1.0 - mh));
    albedo = mix(albedo, g_col, share);
    // The contact shadow belongs to the seam, not the whole distant stone.
    if (self_rock) shade = mix(shade, 0.94, smoothstep(24.0, 115.0, dist));
    albedo *= mix(mix(shade, 0.88, near_k * share), 1.0, smoothstep(0.0, 0.30, above + 0.06));
    return max(share, 0.5 * stain);
}

#endif
