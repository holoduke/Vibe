// rock_form.glsl - the material of the rock formations (vk_engine/rock_formations.h; the
// meshes are made by tools/rocks/make_formations.py). Included by cube.frag (colour, normal,
// the blend into the ground) and by ssdm_height.frag (RF_HEIGHT_ONLY: the height alone, for
// the screen-space displacement) - one layout of the texture for both, so the stones that
// are moved are the stones that are drawn.
//
// The mesh carries the shape down to a hand's width; everything finer is the landscape's own
// rock scan (slot 7: colour, normal, height in the normal's alpha), laid on by WORLD position
// exactly as terrain_rm_main_ground.glsl lays it on a cliff - the same three planes, the same
// 0.30 repeats a metre, the same growth of the tile with distance (each band four times the
// last, two neighbouring bands laid over each other) and the same shift per band - so a
// formation standing in a cliff carries the cliff's rock on, and a large face never shows the
// tile as a grid. Within a plane the repeats are broken as the ground's are (rm_at): cells of
// two tiles, each turned by quarter turns and shifted, their borders bent, blended across
// the border.
//
// Needs before it: scene_ubo.glsl, u_normal[] (and u_albedo[] unless RF_HEIGHT_ONLY).

#include "nm_height.glsl"      // nm_ground: the scan's normal and its height
#include "scan_cell.glsl"
#include "rock_structure.glsl"   // the region's bedding: the colour's beds follow it (rf_colour)
#include "sandstone_region.glsl" // the white sandstone's palette and its level strata (rf_sand_colour)

const int   kRfRock = 7;
const float kRfTile = 0.30;

float rf_h21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
#include "corner_hash.glsl"
float rf_vn(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return ch_mix(ch_h21(i, i + 1.0, 33.33), f);
}
// A cut bank's beds of soil, as engine/cut_bank.h bed_place / kBed (keep in step): .x how far the bed stands out (-1 .. 1),
// .y the place within it (0 .. 1). x along the bank (object space), h metres over the water, o the bank's own order of beds.
// .z the bed's number.
vec3 cb_bed(float x, float h, float o) {
    const float bed[12] = float[12](.55, -.80, .15, .90, -.45, .30, -1.0, .70, -.20, .45, -.65, 1.0);
    float c = (3.6-.14*o)*(h + (.075+.012*o)*sin(.62*x+o) + .035*sin(1.9*x+1.3)) + .75*sin(2.1*h+.4+1.7*o) + 12.0 + 5.0*o;
    int i = int(floor(c)); float f = fract(c);
    return vec3(mix(bed[((i%12)+12)%12], bed[(((i+1)%12)+12)%12], smoothstep(.80,1.0,f)), f, float(i));
}
// The share of the second of two materials where both are present, by height (the reference
// game's blend; terrain_rm_heightfield.glsl rm_height_blend - keep the two the same).
float rf_height_blend(float ha, float hb, float w) {
    float a = max(ha, 0.01) * (1.0 - w), b = max(hb, 0.01) * w;
    float d = max(max(a, b) - 0.15, 0.0);
    a = max(a - d, 0.0); b = max(b - d, 0.0);
    return b / max(a + b, 1e-5);
}

// One cell's layout of the scan. alb += colour, nh += (normal xy turned back, height, 1).
void rf_cell(vec2 cell, vec2 uv, vec2 dx, vec2 dy, float w, inout vec3 alb, inout vec4 nh) {
    float h = rf_h21(cell - 32.0 * floor(cell / 32.0) + 0.37);
    float k = floor(h * 4.0);
    vec2 cs = k < 0.5 ? vec2(1.0, 0.0) : (k < 1.5 ? vec2(0.0, 1.0) : (k < 2.5 ? vec2(-1.0, 0.0) : vec2(0.0, -1.0)));
    vec2 u  = vec2(cs.x * uv.x - cs.y * uv.y, cs.y * uv.x + cs.x * uv.y) + vec2(fract(h * 7.13), fract(h * 13.7));
#ifdef RF_HEIGHT_ONLY
    // (the mip of the LONG side of the footprint: heights that jump from pixel to pixel comb
    //  the displacement grid into stripes at a slant - ssdm_height.frag)
    float fp = max(length(dx), length(dy)) * float(textureSize(u_normal[kRfRock], 0).x);
    nh += vec4(0.0, 0.0, nm_ground_h(kRfRock, u, log2(max(fp, 1.0)) + 0.5), 1.0) * w;
#else
    vec2 gx = vec2(cs.x * dx.x - cs.y * dx.y, cs.y * dx.x + cs.x * dx.y);
    vec2 gy = vec2(cs.x * dy.x - cs.y * dy.y, cs.y * dy.x + cs.x * dy.y);
    alb += textureGrad(u_albedo[kRfRock], u, gx, gy).rgb * w;
    vec4 s = nm_ground_grad(kRfRock, u, gx, gy);
    vec2 v = s.xy - 0.5;
    nh += vec4(cs.x * v.x + cs.y * v.y, cs.x * v.y - cs.y * v.x, s.a, 1.0) * w;
#endif
}
void rf_plane(vec2 uv, vec2 dx, vec2 dy, float w, inout vec3 alb, inout vec4 nh) {
    // Use the same interior test in the colour and displacement passes.
    bool seams = max(length(dx), length(dy)) * float(textureSize(u_normal[kRfRock], 0).x) < 128.0;
    vec2 p = uv * 0.5;
    if (scanNeedsWarp(p, seams))
        p += (vec2(rf_vn(uv * 0.61 + 3.7), rf_vn(uv * 0.61 + 21.3)) - 0.5) * 0.30;
    vec2 c = floor(p), f = p - c;
    vec2 wn = seams ? 0.5 * (1.0 - smoothstep(0.0, 0.09, min(f, 1.0 - f))) : vec2(0.0);
    rf_cell(c, uv, dx, dy, w * ((1.0 - wn.x) * (1.0 - wn.y) + wn.x * wn.y), alb, nh);
    if (wn.x > 0.004) rf_cell(c + vec2(f.x < 0.5 ? -1.0 : 1.0, 0.0), uv, dx, dy, w * wn.x * (1.0 - wn.y), alb, nh);
    if (wn.y > 0.004) rf_cell(c + vec2(0.0, f.y < 0.5 ? -1.0 : 1.0), uv, dx, dy, w * wn.y * (1.0 - wn.x), alb, nh);
}

struct RfMat {
    vec3  alb;      // the scan's colour (as it is in the texture)
    vec3  nrm;      // the surface normal with the scan's relief
    float h;        // the scan's height 0..1
};
// wp: the point; N: the mesh's normal there (unit); dpx / dpy: the point's change across one
// pixel; dist: metres from the eye. bump_out: what the scan's relief adds to the normal (the
// caller may lay it on another base normal - a piece's baked one - and scale it).
RfMat rf_material_b(vec3 wp, vec3 N, vec3 dpx, vec3 dpy, float dist, out vec3 bump_out) {
    vec3 w = abs(N);
    w *= w; w *= w;
    w /= (w.x + w.y + w.z);
    float bL = max(log2(max(dist, 1e-3) / 6.0) * 0.5, 0.0);
    float bi = floor(bL), bw = smoothstep(0.0, 1.0, bL - bi);
    float sA = pow(0.25, bi);
    vec3 alb = vec3(0.0), bump = vec3(0.0);
    float hs = 0.0, ws = 0.0;
    for (int b = 0; b < 2; ++b) {
        float wb = b == 0 ? 1.0 - bw : bw;
        if (wb < 0.004) continue;
        float sc = kRfTile * (b == 0 ? sA : sA * 0.25);
        vec2  bo = vec2(17.37, 9.13) * (bi + float(b));
        if (w.x > 0.03) {
            vec3 a = vec3(0.0); vec4 nh = vec4(0.0);
            rf_plane(wp.zy * sc + bo, dpx.zy * sc, dpy.zy * sc, 1.0, a, nh);
            float k = w.x * wb;
            alb += a * k; hs += nh.z * k; ws += k;
            bump += (vec3(0.0, 0.0, 1.0) * nh.x - vec3(0.0, 1.0, 0.0) * nh.y) * k;
        }
        if (w.y > 0.03) {
            vec3 a = vec3(0.0); vec4 nh = vec4(0.0);
            rf_plane(wp.xz * sc + bo, dpx.xz * sc, dpy.xz * sc, 1.0, a, nh);
            float k = w.y * wb;
            alb += a * k; hs += nh.z * k; ws += k;
            bump += (vec3(1.0, 0.0, 0.0) * nh.x - vec3(0.0, 0.0, 1.0) * nh.y) * k;
        }
        if (w.z > 0.03) {
            vec3 a = vec3(0.0); vec4 nh = vec4(0.0);
            rf_plane(wp.xy * sc + bo, dpx.xy * sc, dpy.xy * sc, 1.0, a, nh);
            float k = w.z * wb;
            alb += a * k; hs += nh.z * k; ws += k;
            bump += (vec3(1.0, 0.0, 0.0) * nh.x - vec3(0.0, 1.0, 0.0) * nh.y) * k;
        }
    }
    ws = max(ws, 1e-4);
    RfMat m;
    m.alb = alb / ws;
    m.h   = hs / ws;
    // (the scan's normal is stored 0..1: twice (xy - 0.5); 1.35 as on the cliff, a little flatter far off)
    bump_out = bump / ws * (2.0 * mix(1.35, 0.95, smoothstep(80.0, 600.0, dist)));
    m.nrm = normalize(N + bump_out);
    return m;
}
RfMat rf_material(vec3 wp, vec3 N, vec3 dpx, vec3 dpy, float dist) {
    vec3 b;
    return rf_material_b(wp, N, dpx, dpy, dist, b);
}

#ifndef RF_HEIGHT_ONLY
// The rock's colour: the cliff's own tone, beds and patches (terrain_rm_main_ground.glsl
// "A steep face is ROCK" - the same formulas, so a formation is the colour of the face it
// stands in), then what the mesh knows and the ground does not: dark and damp where little
// sky is seen (ao: the generator's ambient occlusion, per vertex), pale on worn edges and
// dirty in creases (curv: its curvature), and on what faces up dust, lichen, moss, and snow
// above the snow line.
vec3 rf_colour(vec3 wp, vec3 Ng, vec3 Nd, RfMat m, float ao, float curv) {
    vec3 mR = max(textureLod(u_albedo[kRfRock], vec2(0.5), 12.0).rgb, vec3(0.02));
    vec3 aK = m.alb / mR;
    float along  = dot(wp.xz, vec2(0.071, 0.053));
    float bed    = rs_unfold(wp).y * 0.42 + 0.7 * tile_noise2(wp.xz, 0.021, vec2(3.0)) + 0.35 * sin(along);
    float bands  = mix(0.80, 1.14, smoothstep(0.25, 0.75, fract(bed))) * mix(0.90, 1.08, fract(bed * 3.1 + 0.37));
    float patchy = mix(0.82, 1.16, tile_noise2(wp.xz + wp.y * 0.6, 0.045, vec2(9.0)));
    // (2026-11-28, the owner: "the rocks close by are artifacty - sometimes very dark and noisy". The colour
    //  stacked darkenings - a dark base, the scan's pits x 0.74, the bake's occlusion down to x 0.40, the
    //  creases x 0.75 - and the lighting then took its own ray-traced occlusion and shadow on top: clefts
    //  and the undersides of ledges came out near black, where only the bounce light reaches - the few
    //  samples of it showing as noise. Real rock is 0.2 - 0.35; the baked occlusion now only shades the
    //  colour a little: the light's occlusion does the rest.)
    // (2026-12-25, the owner: "black rocks" - dark basalt instead of grey; the terrain's steep face has the same tone;
    //  its mean stands in lsd_capture.frag, the far ground's picture of the rocks on it - KEEP IN STEP)
    vec3  tone   = mix(vec3(0.090, 0.088, 0.088), vec3(0.146, 0.137, 0.128), tile_noise2(wp.xz - wp.y * 0.4, 0.011, vec2(1.0)));
    float face   = smoothstep(0.15, 0.6, 1.0 - abs(Ng.y));
    vec3 c = tone * clamp(aK, vec3(0.45), vec3(1.9)) * mix(1.0, bands, face) * patchy;
    c *= mix(vec3(1.0), vec3(0.80, 0.95, 0.70), 0.35 * smoothstep(0.55, 0.8, tile_noise2(wp.xz, 0.09, vec2(4.0))));
    c *= mix(0.84, 1.06, smoothstep(0.15, 0.85, m.h));                       // the scan's pits darker
    float occ = 1.0 - clamp(ao, 0.0, 1.0);
    // The light pass also occludes recessed faces. Ease the baked occlusion
    // on steep stone so both layers together still leave the grain visible.
    c *= (1.0 + 0.13 * face) * mix(1.0, 0.68 + 0.12 * face, smoothstep(0.12, 0.85, occ));
    c  = mix(c, c * vec3(0.86, 0.80, 0.72), smoothstep(0.35, 0.9, occ));
    float edge = smoothstep(0.58, 0.85, curv) * (1.0 - occ);
    c  = mix(c, c * 1.30 + vec3(0.012), 0.5 * edge);                         // worn edges
    c *= mix(0.85 + 0.06 * face, 1.0, smoothstep(0.20, 0.42, curv));        // creases
    float up = smoothstep(0.55, 0.90, Nd.y);
    float n1 = tile_noise2(wp.xz, 0.9, vec2(13.0)), n2 = tile_noise2(wp.xz + wp.y * 0.7, 2.7, vec2(5.0)), n3 = tile_noise2(wp.xz, 0.23, vec2(7.0));
    c = mix(c, mix(vec3(dot(c, vec3(0.333))), vec3(0.23, 0.21, 0.18), 0.5), up * 0.35);                       // dust on the tops
    float lichen = smoothstep(0.60, 0.80, n2 * 0.6 + n1 * 0.4) * smoothstep(0.05, 0.6, Nd.y) * (1.0 - occ) * (1.0 - edge);
    c = mix(c, mix(vec3(0.30, 0.31, 0.24), vec3(0.34, 0.27, 0.13), step(0.5, n3)), lichen * 0.40);
    float moss = up * smoothstep(0.42, 0.70, n1 * 0.55 + n3 * 0.45 + 0.30 * occ) * (1.0 - edge);
    c = mix(c, vec3(0.070, 0.105, 0.038) * mix(0.8, 1.25, n2), clamp(moss, 0.0, 1.0) * 0.72);
    // (the ground's own snow line - terrain_rm_shading_helpers.glsl getMaterial: 70 - 90 m, lower
    //  on a north face, higher on a south one, on what is not steep; keep the two in step)
    // On the cone the fresh fractures are charcoal. Rust favours the
    // weathered skin and the hollows collect a thin layer of pale ash.
    float lava = brunaBare(wp);
    if (lava > 0.) {
        float rust = smoothstep(.44,.77,.62*n3+.25*n1+.13*n2) * (1.-.72*edge);
        float grit = clamp(dot(aK,vec3(.333)),.55,1.56) * mix(.79,1.12,m.h);
        vec3 basalt = mix(vec3(.053,.051,.056),vec3(.145,.065,.037),rust);
        basalt = mix(basalt,vec3(.188,.156,.129),up*.46*smoothstep(.35,.76,n2+.27*occ));
        basalt *= grit * (1.-.31*occ) * (1.+.38*edge);
        c = mix(c,basalt,lava);
    }
    float snow = brunaSnow(wp,Nd.z) * smoothstep(0.5, 0.8, Nd.y) * (wp.y > kSnowLowest ? stream_snow_clear(wp.xz) : 1.0);
    return mix(c, vec3(0.660, 0.682, 0.715), clamp(snow * (0.85 + 0.15 * n2), 0.0, 1.0));
}
#endif

// Sea cliffs (normal index -10). Both the screen-space displacement and the
// lighting use this relief. Avoid switching projection axis across a curved
// face. Fractures follow the dip and wander sideways through the beds.
float rf_chalk_h(vec3 wp, vec3 N, out float flint) {
    float u = dot(wp.xz, vec2(0.54, 0.84));
    float bed = .57 * wp.y + .091 * u + .69 * rf_vn(vec2(.12*u,.19*wp.y));
    float bi  = floor(bed), bf = bed - bi;
    float uj  = (u - 0.22 * wp.y) / 3.8 + rf_h21(vec2(bi, 3.0)) * 7.0 + 0.23 * rf_vn(vec2(u * 0.5, wp.y * 0.75));
    float ji  = floor(uj), jf = uj - ji;
    float part  = smoothstep(0.0, 0.09, min(bf, 1.0 - bf));
    float joint = smoothstep(0.0, 0.045, min(jf, 1.0 - jf));
    float fb = step(0.5, rf_h21(vec2(floor(bi / 4.0), 9.0)) ) * step(abs(mod(bi, 4.0) - 1.0), 0.5);      // (a band on about half of every fourth parting)
    flint = fb * (1.0 - smoothstep(0.03, 0.08, bf)) * step(0.42, rf_vn(vec2(u * 3.1, bi * 7.0)));
    float face = smoothstep(0.25, 0.6, 1.0 - abs(N.y));               // (tops and undersides carry no beds)
    return mix(1.0, part * joint * (0.6 + 0.4 * rf_h21(vec2(ji, bi))), face);
}
#ifndef RF_HEIGHT_ONLY
// Chalk's colour. hgt: metres above the piece's ground line (the sea, for a sea cliff);
// lines: rf_chalk_h's value (faded out by the caller where the blocks are smaller than a pixel).
vec3 rf_chalk_colour(vec3 wp, vec3 Ng, vec3 Nd, RfMat m, float ao, float curv, float hgt, float lines, float flint) {
    vec3  mR  = max(textureLod(u_albedo[kRfRock], vec2(0.5), 12.0).rgb, vec3(0.02));
    float lum = clamp(dot(m.alb / mR, vec3(0.333)), 0.55, 1.5);
    float u   = dot(wp.xz, vec2(0.54, 0.84));
    float face = smoothstep(0.25, 0.6, 1.0 - abs(Ng.y));
    float n1 = rf_vn(wp.xz * 0.09 + wp.y * 0.05), n2 = rf_vn(vec2(u * 0.31, wp.y * 0.27) + 7.0), n3 = rf_vn(wp.xz * 1.3 + wp.y * 0.7);
    // World-space bedding aligns the rock scan with the terrain behind it.
    vec3 c = scl_colour(wp, face) * mix(1.0, lum, 0.68) * mix(0.89, 1.11, n2);
    c *= mix(0.80, 1.04, smoothstep(0.15, 0.85, m.h));
    // streaks under seeps: rust and grey, long and upright
    float s1 = rf_vn(vec2(u * 0.9, wp.y * 0.055)), s2 = rf_vn(vec2(u * 0.55 + 40.0, wp.y * 0.04 + 3.0));
    c = mix(c, c * vec3(0.84, 0.66, 0.46), face * 0.55 * smoothstep(0.62, 0.86, s1));
    c = mix(c, c * vec3(0.66, 0.55, 0.46), face * 0.45 * smoothstep(0.58, 0.84, s2));
    // the blocks' joints and partings, and the flint
    c *= mix(0.80, 1.0, lines);      // (round 2: the partings fainter - the face read as even stripes)
    c = mix(c, vec3(0.37, 0.33, 0.27), flint * 0.38);
    // Pale lichen clings to projecting, well-drained edges above the spray.
    float lichen = smoothstep(0.61, 0.82, n3 * 0.68 + n1 * 0.32) *
                   smoothstep(3.7, 8.6, hgt) * smoothstep(0.35, 0.71, curv);
    c = mix(c, vec3(0.40, 0.40, 0.24), 0.49 * lichen);
    // algae from the splash zone up, the foot dark and wet
    // (the foot's wet band and the algae: scl_colour, by the sea's level)
    float occ = 1.0 - clamp(ao, 0.0, 1.0);
    c *= mix(1.0, 0.48 + 0.24 * face, smoothstep(0.12, 0.85, occ));
    c  = mix(c, c * vec3(0.86, 0.80, 0.72), smoothstep(0.35, 0.9, occ));      // (round 2: warm in the clefts, not green-grey)
    c *= mix(0.80, 1.0, smoothstep(0.20, 0.42, curv));
    // turf: on the top and on every ledge that holds earth (not on the fallen blocks at the foot)
    float turf = smoothstep(0.62, 0.86, Nd.y) * smoothstep(3.5, 6.0, hgt) * (1.0 - smoothstep(0.3, 0.7, occ));
    vec3  green = mix(vec3(0.060, 0.105, 0.030), vec3(0.105, 0.135, 0.045), n3) * mix(0.8, 1.2, n1);
    c = mix(c, green, turf * 0.92);
    c *= mix(vec3(1.),vec3(.68,.46,.39),brunaBare(wp));
    float snow = brunaSnow(wp,Nd.z) * smoothstep(0.5, 0.8, Nd.y) * (wp.y > kSnowLowest ? stream_snow_clear(wp.xz) : 1.0);
    return mix(c, vec3(0.660, 0.682, 0.715), clamp(snow, 0.0, 1.0));
}

// A SCANNED CLIFF WALL (rock_breaker.glsl rk_scan): the photograph's own light and dark, joints, stains, lichen and moss
// (`photo`, 1 = its mean) on the rock of the place - the sea cliffs' basalt, the mountains' dark rock, the white sandstone, the
// cone's lava: the tones of rf_chalk_colour, rf_colour and rf_sand_colour without the beds and patches those have to draw.
// grain: the tiling scan close by, 1 = none. The baked occlusion is in the photograph already.
vec3 rf_scan_colour(vec3 wp, vec3 Ng, vec3 Nd, vec3 photo, float grain, int look) {
    float face = smoothstep(0.15, 0.6, 1.0 - abs(Ng.y));
    float green = clamp((photo.g - max(photo.r, photo.b)) * 3.0, 0.0, 1.0);      // (moss and grass on the scan keep their colour, whatever the rock)
    vec3 tone;
    if (look == -10) {
        // (2026-12-28: the whole coast was one grey. What weather does to such a face, metres to tens of metres large: iron washed out of a
        //  bed, dark streaks where water runs down from the turf, a grey-green bloom of lichen high up, white under the birds' ledges)
        tone = scl_colour_k(wp, face, 0.9);
        float u = dot(wp.xz, vec2(0.54, 0.84)), hs = wp.y - kSclWater, by = rs_unfold(wp).y;
        float iron = smoothstep(0.50, 0.80, 0.62 * tile_noise2(vec2(u, 2.6 * by), 0.055, vec2(3.0, 8.0)) + 0.38 * tile_noise2(vec2(u, 1.8 * wp.y), 0.31, vec2(5.0, 1.0)));
        tone = mix(tone, tone * vec3(1.62, 1.08, 0.66), 0.80 * iron * smoothstep(3.0, 7.0, hs));
        float run = tile_noise2(vec2(u, 0.07 * wp.y), 0.62, vec2(1.0, 4.0)), wide = tile_noise2(vec2(u, 0.2 * wp.y), 0.052, vec2(9.0, 2.0));
        tone *= 1.0 - 0.52 * face * smoothstep(0.55, 0.85, run) * smoothstep(0.42, 0.62, wide);
        tone = mix(tone, vec3(0.150, 0.158, 0.118), 0.42 * smoothstep(9.0, 26.0, hs) * smoothstep(0.52, 0.80, tile_noise2(wp.xz + wp.y * vec2(0.7, 0.4), 0.17, vec2(2.0))));
        float colony = smoothstep(0.60, 0.74, tile_noise2(vec2(u, 1.3 * wp.y), 0.036, vec2(6.0, 3.0))) * smoothstep(9.0, 14.0, hs);
        if (colony > 0.0) {
            float drip = tile_noise2(vec2(u, 0.30 * wp.y), 1.6, vec2(4.0, 7.0)), blot = tile_noise2(vec2(u, 0.8 * wp.y), 0.55, vec2(8.0, 5.0));
            tone = mix(tone, vec3(0.40, 0.39, 0.35), 0.62 * colony * smoothstep(0.56, 0.88, 0.32 * drip + 0.68 * blot + 0.22 * (1.0 - face)));
        }
    }
    else if (look == -11 || look == -12) tone = 0.86 * sand_key_colour(clamp(sand_strata_key(wp, Ng, 0.5 * (length(dFdx(wp)) + length(dFdy(wp)))), 0.0, 1.0));
    else {
        tone = mix(vec3(0.096, 0.094, 0.093), vec3(0.150, 0.141, 0.131), tile_noise2(wp.xz - wp.y * 0.4, 0.011, vec2(1.0)));
        tone *= mix(0.88, 1.12, tile_noise2(wp.xz + wp.y * 0.6, 0.045, vec2(9.0)));
        float by = rs_unfold(wp).y + 1.6 * tile_noise2(wp.xz, 0.021, vec2(3.0));     // (its beds: darker and paler, metres thick, bent as they run)
        tone *= mix(1.0, 1.0 + 0.19 * sin(0.42 * by) + 0.12 * sin(1.13 * by + 1.3), face);
        float lava = brunaBare(wp);
        if (lava > 0.0) tone = mix(tone, mix(vec3(0.056, 0.054, 0.058), vec3(0.135, 0.066, 0.040), smoothstep(0.44, 0.77, tile_noise2(wp.xz, 0.23, vec2(7.0)))), lava);
    }
    vec3 ph = pow(max(photo, vec3(0.02)), vec3(0.92));                          // (dark stone keeps a little less contrast than the pale one that was photographed)
    if (look == -11 || look == -12) ph = mix(vec3(1.0), ph, 0.7);
    vec3 c = mix(tone * ph, vec3(0.105, 0.100, 0.094) * ph, 0.8 * green) * grain;
    float snow = look == -12 || look == -11 ? 0.0 : brunaSnow(wp, Nd.z) * smoothstep(0.5, 0.8, Nd.y) * (wp.y > kSnowLowest ? stream_snow_clear(wp.xz) : 1.0);
    return mix(min(c, vec3(0.85)), vec3(0.660, 0.682, 0.715), clamp(snow, 0.0, 1.0));
}

// ---- WHITE SANDSTONE: the third look (normal index -11; rock_sandstone.cpp) -------------------
// Its colour is BAKED: the sculpt's own strata at every texel (make_formations.py sand_tone) as
// one key in the bake's third layer, second channel (where the other kits keep the ground's
// weight on tops): 0 .. 0.55 the beds - cream-white, warm cream, pale pink, ochre, per set and
// per lamina, with iron bands; 0.6 .. 1 desert varnish, the dark streaks that hang from a rim
// down a face. Here the key becomes colour; the scan adds only its grain (a third of its
// contrast), the bake's occlusion darkens clefts and the tafoni's cells a little.
// (2026-12-01, second pass - the first look read grey-brown: brighter, the pink and ochre fainter,
//  the varnish thinner - its darkest only in the strongest streaks; third pass: warmer - the palette
//  is sandstone_region.glsl sand_key_colour, shared with the terrain's sandstone cliffs)
// Normal index -12: the same look on a piece whose bake has no colour key (a cliff wall or scree in
// the sandstone country - rock_cliffs.cpp): the key from the level strata in the world instead
// (sandstone_region.glsl sand_strata_key).
vec3 rf_sand_key(float t) { return sand_key_colour(t); }

// ---- THE RIVER'S BLUFF (2026-12-25; make_formations.py --set banks, engine/river_bluff.h) ------------
// The beds of the river's old plain. The same branch as the white sandstone (the key is in the bake); told from it by the
// albedo's index, the soil's (rock_formations_gpu.cpp look 6).
const int kRfBluffSoil = 9, kRfBluffStones = 43;      // (the soil's scan; the river's bed of stones)
const float kRfBluffPlain = 60.0;      // (the level it hangs from: river_bluff.h kPlain - a test compares them)
bool rf_is_bluff() { return int(vTexParams.x + 0.5) == kRfBluffSoil && int(vTexParams.y - 0.5) == -11; }
bool gp_top_material(vec3 wp, float dist, out vec3 col, out float h, out vec3 n);      // (ground_paste.glsl, after this file)
vec3 rf_bank_key(float k) {
    // (make_formations.py K_SOD .. K_PALE: sod, topsoil, blue-grey clay, brown clay, silt, gravel, iron pan, ochre, sand, pale sand)
    const float t[10] = float[10](0.06, 0.10, 0.20, 0.28, 0.37, 0.53, 0.69, 0.77, 0.85, 0.98);
    const vec3  c[10] = vec3[10](vec3(0.060, 0.068, 0.026), vec3(0.055, 0.038, 0.025), vec3(0.150, 0.152, 0.146), vec3(0.172, 0.128, 0.088), vec3(0.265, 0.200, 0.132),
                                 vec3(0.285, 0.248, 0.200), vec3(0.315, 0.158, 0.068), vec3(0.390, 0.238, 0.115), vec3(0.445, 0.325, 0.190), vec3(0.510, 0.432, 0.318));
    vec3 r = c[0];
    for (int i = 1; i < 10; ++i) r = mix(r, c[i], clamp((k - t[i - 1]) / (t[i] - t[i - 1]), 0.0, 1.0));
    return r;
}
vec3 g_rf_bank_bump = vec3(0.0);       // what those stones add to the normal (for the light, by the caller)
vec3 rf_bank_colour(float key, vec3 wp, vec3 Ng, vec3 Nd, RfMat m, float ao, float curv, float hgt) {
    float dist = distance(wp, scene.camera_pos.xyz);
    vec3  soil = max(textureLod(u_albedo[kRfBluffSoil], vec2(0.5), 12.0).rgb, vec3(0.02));
    // (the soil scan on the face itself, laid on by the plane it lies in: grain, not colour)
    // (along the piece's own front, or across it on the side of a buttress: an axis that turned with the pixel's normal swung three
    //  kilometres of coordinate with every bump - the scan was read at its last mip and gave nothing. 2026-12-29)
    bool  flat_ = abs(Ng.y) > 0.82;
    vec2  hor = normalize(pc.model[0].xz);
    if (abs(dot(Ng.xz, hor)) > 0.72 * length(Ng.xz)) hor = vec2(-hor.y, hor.x);
    vec3  wx = dFdx(wp), wy = dFdy(wp);
    vec2  guv = flat_ ? wp.xz : vec2(dot(wp.xz, hor), wp.y), gx = flat_ ? wx.xz : vec2(dot(wx.xz, hor), wx.y), gy = flat_ ? wy.xz : vec2(dot(wy.xz, hor), wy.y);
    vec3  gs = textureGrad(u_albedo[kRfBluffSoil], guv * 0.8, gx * 0.8, gy * 0.8).rgb / soil;
    float grain = clamp(dot(gs, vec3(0.333)), 0.5, 1.6);
    key = clamp(key, 0.0, 1.0);
    vec3 c = rf_bank_key(key) * mix(1.0, grain, 0.55);
    float lies = smoothstep(0.48, 0.68, Ng.y) * step(wp.y, kRfBluffPlain - 1.5);
    // NO BED IS ONE COLOUR ALL ALONG (2026-12-29, the owner: "a bit more variation"): cooler here, warmer there over some sixty metres, each
    // height its own; rust where water stood in it. In the world, so the same piece twice is not the same picture twice.
    float along = dot(wp.xz, vec2(0.83, 0.56));
    float bed   = smoothstep(0.13, 0.18, key);
    float w1    = rf_vn(vec2(along * 0.16, wp.y * 0.55)) - 0.5;      // (moves what lies in the beds up and down: domain warping's first step)
    c *= mix(vec3(1.0), mix(vec3(0.82, 0.90, 0.99), vec3(1.15, 1.0, 0.82), rf_vn(vec2(along * 0.017, wp.y * 0.41))) * mix(0.84, 1.13, rf_vn(vec2(along * 0.05 + 31.0, wp.y * 1.1))), bed);
    float rust  = smoothstep(0.58, 0.86, rf_vn(vec2(along * 0.21 + 5.0 + 1.3 * w1, wp.y * 0.75 + 1.6 * w1))) * smoothstep(0.34, 0.45, key) * (1.0 - 0.8 * lies);
    c = mix(c, c * vec3(1.10, 0.74, 0.46), 0.62 * rust);
    // Close by: the floods' own layers, a few centimetres and a finger thick, in clay, silt and sand; in gravel and in what ran out of the
    // beds the river's stones. Each gone where a pixel covers it.
    float px    = 0.5 * length(vec2(wx.y, wy.y)) + 1e-5;
    float stony = smoothstep(0.43, 0.49, key) * (1.0 - smoothstep(0.61, 0.66, key));
    float layw  = bed * (1.0 - stony) * (1.0 - lies);
    if (layw > 0.01 && px < 0.030) {
        // (the second step is itself moved by the first: the layers flow, pinch out and swell; level on the whole)
        float w2 = rf_vn(vec2(along * 0.85 + 3.0 * w1, wp.y * 2.4 + 4.0 * w1)) - 0.5;
        float ly = wp.y + 0.34 * w1 + 0.13 * w2;
        float lay = (rf_vn(vec2(along * 0.45 + 2.0 * w2, ly * 21.0)) - 0.5) * 0.46 * (1.0 - smoothstep(0.012, 0.030, px));
        if (px < 0.010) lay += (rf_vn(vec2(along * 0.9 + 9.0, ly * 66.0)) - 0.5) * 0.34 * (1.0 - smoothstep(0.004, 0.010, px));
        c *= 1.0 + lay * layw;
    }
    if (stony > 0.01) {
        vec3 sm = max(textureLod(u_albedo[kRfBluffStones], vec2(0.5), 12.0).rgb, vec3(0.02));
        vec3 st = textureGrad(u_albedo[kRfBluffStones], guv * 0.62, gx * 0.62, gy * 0.62).rgb / sm;
        c *= mix(vec3(1.0), clamp(st, vec3(0.30), vec3(1.9)), 0.85 * stony);
        vec2 sn = textureGrad(u_normal[kRfBluffStones], guv * 0.62, gx * 0.62, gy * 0.62).xy - 0.5;
        g_rf_bank_bump = ((flat_ ? vec3(1.0, 0.0, 0.0) : vec3(hor.x, 0.0, hor.y)) * sn.x - (flat_ ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0)) * sn.y) * (2.2 * stony);
    }
    // damp seeps out over the clay
    float seep = smoothstep(0.55, 0.80, rf_vn(vec2(dot(wp.xz, vec2(0.21, 0.27)), wp.y * 0.05)));
    c *= 1.0 - 0.30 * seep * (1.0 - smoothstep(0.24, 0.42, key));
    float occ = 1.0 - clamp(ao, 0.0, 1.0);
    c *= mix(1.0, 0.72, smoothstep(0.15, 0.85, occ));
    float edge = smoothstep(0.58, 0.85, curv) * (1.0 - occ);
    c = mix(c, min(c * 1.15 + vec3(0.012), vec3(0.85)), 0.5 * edge);
    // The benches and the apron: what ran out of the beds, darker for the damp in it, and turf that has taken hold of it - more
    // of it toward the foot, where it goes over into the land's. By noise in the world, not by the key (its borders had a dark line).
    c *= 1.0 - 0.22 * lies;
    float tn = 0.46 * rf_vn(wp.xz * 0.14) + 0.32 * rf_vn(wp.xz * 0.47 + 7.0) + 0.22 * rf_vn(wp.xz * 1.9 + 3.0);
    float low = 1.0 - smoothstep(kRfBluffPlain - 24.0, kRfBluffPlain - 14.0, wp.y);
    // (only on what ran out and on the benches, 0.40 .. 0.76 in the key, bank_tone: not on a ledge a hand wide within a bed of sand)
    float turf = lies * smoothstep(0.42, 0.60, tn + 0.20 * low + 0.16 * (grain - 1.0)) * smoothstep(0.34, 0.42, key) * (1.0 - smoothstep(0.76, 0.84, key));
    // (some stretches green, others bare; hardly any on the steep cones, which still run: they stood as smooth green humps)
    turf *= smoothstep(0.66, 0.84, Ng.y) * smoothstep(0.25, 0.60, rf_vn(vec2(along * 0.031 + 3.0, wp.y * 0.12)) + 0.25 * low);
    // turf: the ground's own colour where it lies, so the plain runs out over the edge without a line
    float sod = max(1.0 - smoothstep(0.035, 0.075, key), turf);
    if (sod > 0.004) {
        vec3 tc, tn; float th;
        vec3 hang = vec3(0.052, 0.074, 0.024) * mix(0.7, 1.2, grain);
        // (no ground bake there - it lies round the player: a mean turf, or the foot was bare brown loam from a fast plane)
        if (!gp_top_material(wp, dist, tc, th, tn)) tc = vec3(0.066, 0.080, 0.030) * mix(0.75, 1.2, grain);
        c = mix(c, mix(hang, tc, smoothstep(0.35, 0.75, Ng.y)), sod);
    }
    return c;
}
vec3 rf_sand_colour(float key, vec3 wp, vec3 Ng, vec3 Nd, RfMat m, float ao, float curv, float hgt) {
    if (rf_is_bluff()) return rf_bank_colour(key, wp, Ng, Nd, m, ao, curv, hgt);
    vec3  mR  = max(textureLod(u_albedo[kRfRock], vec2(0.5), 12.0).rgb, vec3(0.02));
    float lum = clamp(dot(m.alb / mR, vec3(0.333)), 0.55, 1.5);
    vec3  c   = rf_sand_key(clamp(key, 0.0, 1.0)) * mix(1.0, lum, 0.2);
    c *= mix(0.92, 1.03, smoothstep(0.15, 0.85, m.h));
    float occ = 1.0 - clamp(ao, 0.0, 1.0);
    c *= mix(1.0, 0.84, smoothstep(0.15, 0.85, occ));                        // clefts, the cells of the tafoni (the light's own occlusion does the rest)
    float edge = smoothstep(0.58, 0.85, curv) * (1.0 - occ);
    c  = mix(c, min(c * 1.12 + vec3(0.02), vec3(0.85)), 0.5 * edge);          // worn edges paler
    c *= mix(0.80, 1.0, smoothstep(-0.2, 0.9, hgt));                          // the foot damp from the sand it stands in
    float n1 = rf_vn(wp.xz * 0.9 + wp.y * 0.3);
    float lichen = smoothstep(0.78, 0.92, n1) * smoothstep(0.3, 0.8, Nd.y) * (1.0 - occ) * 0.35;
    c = mix(c, vec3(0.30, 0.31, 0.22), lichen);
    // (no snow on it: the sandstone country is dry - getMaterial keeps its ground clear too. 2026-12-01:
    //  the formations stand 90 - 130 m up, over the snow line, and the snow's grey-blue on every top
    //  and ledge was what read as "pale grey-cream" from a hundred metres on)
    return c;
}
#endif
