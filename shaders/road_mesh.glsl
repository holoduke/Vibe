// road_mesh.glsl - ASPHALT ON A MESH (cube.frag; material 16; 2026-12-04, the owner: "at some exits ... there are
// still a few artifacts in the join. It must fit perfectly").
// A road is drawn by the ground (terrain_raymarch.frag: the highways, the lanes, a junction's mouth) or by a mesh
// (an apron, an access road, a car park's slab, a forecourt, a bridge's deck, a ramp). Until now a mesh's asphalt
// was "a texture laid by the mesh's own uv under a tint, lit as any mesh": at every line where the two met the
// pattern stopped, the grey differed and the ground's road mirrored the sky toward the horizon while the mesh did
// not. THE RULE: asphalt is ONE material whoever draws it. A mesh's up-facing asphalt (texture slots 32 and 38)
//   - takes its colour, grain, gloss from the SAME functions as the ground (road_field.glsl rm_hw_asphalt, the
//     scan laid in WORLD space through road_at.glsl's anti-tiling: the pattern runs on across the seam),
//   - at the place on the road the highway's field gives it (its distance from the centre line, its metres
//     along): beside a road it is that road's edge, with the same dust; the tint and uv of the mesh are not used,
//   - never the road's paint: a mesh's markings are its own,
//   - and is lit as the ground's road: cube.frag writes material 16 with the gloss in the roughness channel,
//     deferred_lighting.frag adds road_sheen (road_sheen.glsl) in place of the plain highlight.
// Far from any road (a car park 60 m off, a bridge's deck: the field says "far" there) the place is taken from
// the world's coordinates instead - the same paving, unworn, without a seam where the nearest road changes.
// `VIBE_NO_ROAD_MESH=1` (water_wet.cpp, SW_ON(524288)) draws a mesh's asphalt as before, to compare.
#ifndef ROAD_MESH_GLSL
#define ROAD_MESH_GLSL
#include "road_field.glsl"
#include "road_at.glsl"
#include "road_wear.glsl"

// The roughness written to the G-buffer for a gloss (other passes read the channel as a plain roughness),
// and back (deferred_lighting.frag).
float road_gloss_to_rough(float g) { return clamp(0.70 - 0.45 * g, 0.05, 1.0); }
float road_rough_to_gloss(float r) { return clamp((0.70 - r) / 0.45, 0.0, 1.0); }

// A PLOT'S ASPHALT MIRRORS MORE (2026-12-13; the owner: "more specular on the asphalt used around building plots").
// Open paving - a car park, a yard, a forecourt, an apron: a mesh's asphalt away from every road - took the road's
// gloss "beyond the edge", the plain grain's 0.22 everywhere: no wheel track, no tar, so road_sheen gave it the
// faintest glint a road has, evenly - a matt sheet. A plot's asphalt is driven slowly and all over: the stone tops
// are polished, the binder is flushed up where cars turn and park. Its gloss here, in WORLD space (no seams, the
// same from every distance): 0.37 on average (the road's lanes have 0.22, its wheel tracks 0.38, a patch 0.30),
//   - sheets of some 20 m and 4 m that are older or newer (+-0.07): the sun's glint breaks up as it does on a yard,
//   - soft, wandering bands of some 3 m about the world's two axes where the cars run (up to +0.09: smoother aggregate),
//   - the stones' tops over the pores (the scan's height, +-0.05) close by only - beyond 25 m it is the mean:
//     nothing here is finer than a pixel, so nothing sparkles or crawls under the temporal filters.
// Never over 0.55: road_sheen's sky share at grazing is then 0.30 - worn asphalt, not a wet road (a wet road's own
// sheen is the rain's). Roughness written: 0.70 - 0.45 x gloss = 0.55 on average, 0.45 at the least.
float road_mesh_plot_gloss(vec2 wp, float t, float hgt, out vec2 weather) {
    float big = noise2(wp * 0.047 + 31.0), mid = noise2(wp * 0.23 + 7.0);
    // (the bands WANDER - the place is bent by a slow noise of 3 m before the bands are asked - and are soft: the
    //  first take's straight bands of +0.13 crossed as a plaid across a car park, seen low against the sky)
    vec2  wq = wp + 6.0 * (vec2(noise2(wp * 0.031 + 3.0), noise2(wp * 0.031 + 47.0)) - 0.5);
    float lx = noise2(vec2(wq.x * 0.34, wq.y * 0.035) + 5.0), lz = noise2(vec2(wq.x * 0.035, wq.y * 0.34) + 11.0);
    float worn = smoothstep(0.42, 0.90, max(lx, lz));
    weather = vec2(big - .5, worn - .5);
    float g = 0.35 + 0.10 * (big - 0.5) + 0.05 * (mid - 0.5) + 0.09 * worn;
    g += 0.10 * (hgt - 0.5) * (1.0 - smoothstep(8.0, 25.0, t));
    return clamp(g, 0.20, 0.55);
}

// IS THIS PIXEL A PLOT'S (set by road_mesh_surface)? It goes to the lighting pass in the LOWEST BIT of the roughness
// channel's ten (road_plot_rough; deferred_lighting.frag reads it back: `road_plot`) - the car paint's codes travel
// the same way. There a plot's asphalt takes a LAMP's highlight (a road's does not, drawn by the ground or by a mesh:
// the lamps light a road by its diffuse alone, and the two must agree at a join). 1 / 1023 of roughness is nothing
// to the passes that read the channel as a roughness.
bool g_road_plot = false;
float road_plot_rough(float rough, bool plot) {
    int q = clamp(int(rough * 1023.0 + 0.5), 2, 1021);
    return float((q & ~1) | (plot ? 1 : 0)) / 1023.0;
}

// WINTER ON A PLACE'S OWN ROAD (2026-12-28): ploughed, as the highway the ground draws is (terrain_rm_main_ground.glsl "WINTER ROADS"): the wheel tracks bare
// and dark, slush left along the edges and down the middle. The lighting pass's snow would lie on all of it: such a pixel tells it so by its roughness, folded into
// 0.75 .. 0.98, where no road's lies (deferred_lighting.frag `ploughed`). Not under a roof, where the road is clean anyway.
bool g_road_ploughed = false;
float road_ploughed_rough(float rough) { return 0.75 + 0.5 * (rough - 0.25); }
void road_plough(vec2 ruv, float snow, inout vec3 a) {
    if (snow <= 0.01 || ruv.x < RW_UV) return;
    g_road_ploughed = true;
    float f = floor(ruv.y / RW_FLAG + 0.5), x = abs(ruv.y - f * RW_FLAG);
    if (f > 3.5) x += 1.8 * max(x - 2.31, 0.0);      // (beside a ramp's edge - the gore, the foot of its wall - nobody drives: the plough leaves it there)
    vec2  p = vec2(ruv.x - RW_UV, ruv.y) * 1.7;
    float pn = noise2(p * 0.8 + 4.0) * 0.55 + noise2(p * 2.7 + 11.0) * 0.30 + noise2(p * 9.0) * 0.15;
    float cov = smoothstep(0.40, 0.56, pn) * (0.10 + 0.75 * smoothstep(2.35, 3.15, x) + 0.40 * (1.0 - smoothstep(0.2, 0.8, x)));
    cov = max(cov, smoothstep(2.95, 3.35, x + 0.5 * (pn - 0.5)));      // (the plough's bank begins at the edge)
    cov = smoothstep(0.15, 0.55, cov);      // (lying snow is there or not, as on the highway: half of it was a grey veil)
    a = mix(a * mix(1.0, 0.74, smoothstep(0.05, 0.4, snow)), vec3(0.78, 0.81, 0.86), cov * smoothstep(0.15, 0.6, snow));
}

// pos: the surface point; ng: the mesh's own normal there (up-facing). Out: n the normal with the scan's
// relief, gloss as rm_hw_asphalt's. Returns the albedo.
// ruv: the mesh's coordinates in metres. A PLACE'S OWN ROAD (2026-12-28; src/engine/road_wear.h) has RW_UV and the metres along it in x, the
// metres across in y (RW_FLAG more: no dents there; twice: no paint): it is asked for as a highway is, with its patches, cracks and paint.
vec3 road_mesh_surface(vec3 pos, vec3 ng, vec2 ruv, out vec3 n, out float gloss) {
    vec2  wp = pos.xz;
    float t  = distance(pos, scene.camera_pos.xyz);
    // (the scan: as terrain_rm_main_ground.glsl lays it for a highway)
    // (the mip from what a pixel really covers of the surface - the ground's formula, t * 2 / the picture's
    //  height, is for its per-pixel path and a mip and a half blunter than its baked texture, which is what one
    //  sees of the ground close by: beside it a mesh's asphalt was a smooth sheet without grain)
    vec2  fdx = dFdx(wp), fdy = dFdy(wp);
    float fp  = min(sqrt(length(fdx) * length(fdy)), t * 2.0 / max(scene.viewport.y, 1.0));
    float lod = max(log2(max(fp / TILE_CELL(2.6) * float(textureSize(u_albedo[32], 0).x), 1.0)) - 0.5, 0.0);
    RmAt  A   = rm_at(wp / TILE_CELL(2.6), lod);
    vec4  na  = rm_at_normal(32, A, lod);
    vec3  tex = rm_at_albedo(32, A, lod) * 0.50;
    // (where on which road: the field's, and a junction's own - as the ground asks)
    float near_w = 0.0, d = 64.0, s = 0.0, wk = 1.0;
    vec2 marks = vec2(-1.0, 0.0);
    bool own = ruv.x >= RW_UV, dents = false, ramp = false;      // (ramp: one lane, city_roads.cpp kRampK, with the highway's asphalt as it is - no rw_mend)
    if (own) {
        float flag = floor(ruv.y / RW_FLAG + 0.5), x = ruv.y - flag * RW_FLAG;
        ramp = flag > 3.5; wk = ramp ? 0.42 : 0.8; d = x / wk; s = ruv.x - RW_UV; near_w = 1.0;
        marks = vec2(flag > 1.5 ? -1.0 : 1.0, 0.0);
        dents = mod(flag, 2.0) < 0.5; g_hw_holes = false;
    } else if (rm_hw_in(wp)) {
        d = rm_hw_dh(wp).x;
        near_w = 1.0 - smoothstep(14.0, 24.0, abs(d));
        near_w *= 1.0 - rm_jn_open(wp);      // (a slab a road runs up to: open paving, not that road's edge - road_field.glsl kind 7)
        if (near_w > 0.0) {
            vec2 mk;
            s = rm_hw_s(wp); wk = rm_hw_width(wp);
            rm_hw_jn_surface(wp, t, d, s, wk, mk);
        }
    }
    float gl = 0.0, lvl = 1.0, gl2 = 0.0;
    vec3  a = vec3(0.0);
    // (the road's own surface, then the open paving: beyond a road's edge - 9 in its measure, a place no wheel track, patch or crack
    //  is laid -, the metres along and across from the world's own axes)
    RM_ONE_COPY for (int k = 0; k < 2; ++k) {
        float kw = k == 0 ? near_w : 1.0 - near_w, kg = 1.0;
        if (kw <= 0.0) continue;
        a += rm_hw_asphalt(wp, k == 0 ? d : 9.0 + 0.02 * wp.y, k == 0 ? s : wp.x, t, tex, na.a, k == 0 ? wk : 1.0, k == 0 ? marks : vec2(-1.0, 0.0), kg, lvl) * kw;
        if (k == 0) gl = kg; else gl2 = kg;
    }
    // (a plot's own sheen, away from every road: road_mesh_plot_gloss above. Within 18 m of a road's line the gloss is
    //  the road's as before - the ground draws the road and its end, and a step in gloss is a line across the join)
    float plot_w = 1.0;
    if (own) {
        plot_w = 0.0;
        vec2 lean = vec2(0.0);
        if (!ramp) rw_mend(s, d * wk, t, a, gl, lean);
        if (t < 60.0) {
            // which way along and across lie in the world
            vec3  dpx = dFdx(pos), dpy = dFdy(pos);
            vec2  ux = dFdx(ruv), uy = dFdy(ruv);
            float det = ux.x * uy.y - ux.y * uy.x;
            if (abs(det) > 1e-12) {
                vec3 along = (dpx * uy.y - dpy * ux.y) / det, over = (dpy * ux.x - dpx * uy.x) / det;
                if (dents) {
                    vec2 g; float ring, hole, q = rw_dent(s, d * wk, g, ring, hole);
                    lean += 1.7 * g * (1.0 - smoothstep(40.0, 60.0, t));      // (steeper than it is: there is no edge of it to see)
                    a *= 1.0 - 0.38 * q;                      // (dust and damp gather in it)
                    gl *= 1.0 - 0.25 * q;
                    if (ring > 0.01 && t < 36.0) {            // (round it the sheet is broken)
                        float id, w = 0.03 + max(t * 0.0022, 0.004) * 6.0;
                        float e = rm_hw_plates(vec2(s, d * wk) * vec2(4.6, 6.2) + 0.3 * (vec2(noise2(wp * 3.1), noise2(wp * 2.7 + 5.0)) - 0.5), id);
                        float cr = (1.0 - smoothstep(w * 0.3, w, e)) * ring * min(1.0, 0.03 / w) * (1.0 - smoothstep(20.0, 36.0, t));
                        a *= mix(1.0, mix(0.90, 1.06, id), ring) * (1.0 - 0.85 * cr);
                    }
                    if (hole > -0.12) {                       // (broken open: a ragged edge a few cm deep, stones and grit under it)
                        float fw = max(t * 0.0022, 0.004) * 1.5, in_h = smoothstep(-fw, fw, hole);
                        vec2 p = vec2(s, d * wk); float id = 0.0, e = 0.0, close = 1.0 - smoothstep(9.0, 20.0, t);
                        if (close > 0.0) e = rm_hw_plates(p * 23.0 + 0.8 * vec2(noise2(p * 31.0), noise2(p * 29.0 + 7.0)), id);
                        float grit = mix(0.5, 0.55 * noise2(p * 58.0) + 0.45 * na.a, close), stone = smoothstep(0.10, 0.42, e) * smoothstep(0.60, 0.72, id) * close;
                        float wall = in_h * (1.0 - smoothstep(0.0, 0.14, hole)), lip = (1.0 - in_h) * smoothstep(-0.12, 0.0, hole);
                        vec3 base = mix(vec3(0.050, 0.044, 0.037) * (0.45 + 1.1 * grit), vec3(0.120, 0.113, 0.103) * (0.6 + 1.3 * (id - 0.6)), stone * 0.8);
                        a = mix(a * (1.0 - 0.30 * lip), base * (1.0 - 0.62 * wall), in_h);
                        gl = mix(gl, 0.06, in_h);
                        vec2 dir = g / max(length(g), 1e-4);
                        lean += dir * 0.75 * wall * (1.0 - smoothstep(24.0, 40.0, t));
                    }
                }
                ng = normalize(ng - along * lean.x - over * lean.y);
            }
        }
    } else if (rm_hw_in(wp)) plot_w = smoothstep(18.0, 36.0, abs(d));
    if (!SW_ON(8388608)) plot_w = 0.0;       // (VIBE_NO_PLOT_SHEEN=1: as before 2026-12-13, to compare)
    vec2 weather = vec2(0.0);
    if (plot_w > 0.0) gl2 = mix(gl2, road_mesh_plot_gloss(wp, t, na.a, weather), plot_w);
    g_road_plot = plot_w * (1.0 - near_w) > 0.05;
    gloss = mix(gl2, gl, near_w);
    // Parking aprons: differently aged pours, sealed edges, and irregular
    // stains sunk into aggregate. Stay in world space across mesh seams.
    float yard = plot_w*(1.0-near_w)*(1.0-smoothstep(48.0,160.0,t));
    if (yard>0.001) {
        // Resurfaced strips have offset ends. Keep repairs anchored when
        // the world recentres and filter the seals over a pixel footprint.
        const vec2 dims = vec2(TILE_CELL(5.8), TILE_CELL(11.6));
        vec2 st = wp / dims;
        st.y += tile_h21(vec2(tile_wrap(floor(st.xx), TILE_N(5.8)).x, 6.7));
        float pour = tile_h21(floor(st) - (kTile / dims) * floor(floor(st) * (dims / kTile) + .5));
        vec2 seam = abs(fract(st+0.5)-0.5)*dims;
        float width = max(.024, max(length(fdx),length(fdy)));
        float gap = (1.0-smoothstep(0.0,width,min(seam.x,seam.y))) * (.024/width);
        gap *= 1.0-smoothstep(15.0,48.0,t);
        float stain = smoothstep(0.67,0.86,tile_noise2(wp,0.95,vec2(13.0))+0.18*(na.a-.5));
        // Reuse the gloss field for oxidised binder and dark polished paths.
        // Fine aggregate stays in the same place across a repair boundary.
        vec3 age = weather.x * vec3(.24,.18,.11) - weather.y * .11;
        a *= 1.0+yard*(age+(pour-0.5)*0.14-gap*0.29-stain*0.22);
        gloss = clamp(gloss+yard*(0.105*stain-0.06*gap),0.0,1.0);
    }
    vec3 rn = na.xyz * 2.0 - 1.0;
    n = normalize(ng + vec3(rn.x, 0.0, -rn.y));
    if (t < 24.0)
        rm_hw_grain(wp, t, dot(n, scene.camera_pos.xyz - pos) / max(t, 0.001), 1.0, a);
    return a;
}
#endif
