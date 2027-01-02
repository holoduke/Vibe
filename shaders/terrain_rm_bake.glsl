// terrain_rm_bake.glsl - part of terrain_raymarch.frag: the baked ground texture.
//
// The ground's material (terrain_rm_main_ground.glsl and the colour part of
// terrain_rm_main_light.glsl) does not change from frame to frame, yet it was worked out for
// every pixel of every frame. vk_engine/terrain_bake.cpp keeps it in a texture round the
// camera instead: kBakeLevels square pictures of kBakeSize texels, each level's texel twice
// the last (kBakeTexel0 = 7.5 mm at level 0), all centred on the camera and addressed by the
// world position itself (the sampler repeats: a texel's place in the picture is its world
// index modulo the picture's size, so when the camera moves only the strip that came into
// the window is drawn anew). They are drawn by a build of this same shader (VIBE_BAKE: main()
// stands over each texel, looking straight down from the level's own distance, runs the same
// material code and writes what the lighting needs instead of lighting it).
//
// Stored block-compressed (BC7 / BC5 / BC3, terrain_bake_bc.comp) unless VIBE_GROUND_VT_RAW=1.
// Three pictures per level:
//   u_bake_a  rgb = sqrt(albedo), a = the height for the screen-space displacement / kGndSsdmMax
//   u_bake_n  the normal's x and z (0..1)
//   u_bake_m  r = highway asphalt share, g = sand cover, b = the asphalt's gloss,
//             a = 1 where the texel may be used, 0.5 ground under the water (only the bed seen
//                 through the water reads it: rm_bake_fetch_a; 0: a steep face - a picture laid out from
//                 above has too few texels down a wall -, ground at or under the water, the
//                 castle's floor)
// The level goes by the DISTANCE (level 0 to g_bake_t0, each further level twice as far, the
// two nearest blended): everything in the material that fades with distance is then read at
// very nearly the distance it was baked for.
// Levels 0..6 are the near ground, 7..11 the far ground (0.96 .. 15.36 m a texel, read out to
// 2048 x t0 = 6.5 km and, the last one stretched, to 14 km - the reference game keeps its ground in a cache out to the far terrain too).
// Without them (VIBE_NO_GROUND_VT=1: t0 arrives with 4 added, terrain_raymarch.frag) g_bake_top
// is 6 and the ground beyond 64 x t0 is worked out per pixel, as before.
const int   kBakeLevels = 12;
#ifdef VIBE_METAL      // (state/terrain_bake.h kSize)
const int   kBakeSize   = 1024;
#else
const int   kBakeSize   = 2048;
#endif
const float kBakeTexel0 = 0.0075;
// THE GROUND BEFORE THE FEET (2026-12-29): two levels finer than 0 - "-1" and "-2", 3.75 and 1.9 mm a texel - in the arrays' last
// two layers, kept only while somebody looks at ground that near (src/engine/foot_ground.h, terrain_bake.cpp).
const int   kBakeFine   = 2;
float g_bake_fine = 0.0;        // how many of them may be read (0: none; between two while the finer one fades in)
float g_bake_near = 0.0;        // the share of the pixels before the feet that read them (the rest is worked out per pixel)
float g_bake_t0 = 0.0;          // the distance level 0 is made for (0 = no baked texture this frame); main()
float g_bake_lmin = 0.0;        // the first level in use (the finest are left alone while the camera moves fast)
bool  g_bake_fill = false;      // a fill is under way: ground nearer than the first level is worked out, not read from it
float g_bake_top = float(kBakeLevels - 1);   // the last level there is (6 without the far ones)
float g_bake_lf = 0.0;         // the level the last read came from (a slope's is finer than its distance asks for)
int   g_bake_why = 0;      // why the last read failed (the VIBE_RM_SKIP=134217728 view): 1 far, 2 footprints, 3 tracks, 4 not usable
float g_bake_ma = 1.0;     // ... and the flag read there (4)
vec3  g_dbg_mate = vec3(0.0), g_dbg_nor = vec3(0.0, 1.0, 0.0), g_dbg_mat = vec3(0.0);   // the material as it left part 2 (debug views)
#if !defined(VIBE_WATER) && !defined(VIBE_MARCH_ONLY)
// The sun-shadow terms from the low-resolution pass (settings: 'sun shadows at low resolution'):
// the four blocks round this pixel, each used only if its hit lies on this pixel's own surface -
// its distance must be what a neighbouring ray would find on the plane through this point. False
// where none qualifies (an edge, something in front, a ridge): the pixel works its shadows out
// itself. Np: the surface's normal without the fine relief. (Was inline in
// terrain_rm_main_ground.glsl; the baked pixels take it too.)
bool rm_lo_shadow(vec3 rd, float t, vec3 Np, out vec2 lo_sh) {
    lo_sh = vec2(0.0);
    if ((scene.rm_perf.flags & 5) != 5 || pc.emissive.x >= 0.0 || t <= 0.0 || t >= 1400.0) return false;
    float dv = scene.rm_perf.march_div;
    vec2  tc = gl_FragCoord.xy / dv - 0.5;
    ivec2 i0 = ivec2(floor(tc));
    vec2  f  = fract(tc);
    ivec2 mx = textureSize(u_shade_lo, 0) - 1;
    float cg  = max(abs(dot(rd, Np)), 0.04);
    // (+ the relief the low-resolution hit leaves out, along this ray)
    float tol = t * (1.6 * dv * 1.68 * scene.viewport.w / cg + 0.004) + 0.05 + 0.32 * (1.0 - smoothstep(10.0, 26.0, t)) / cg;
    float ws = 0.0;
    for (int k = 0; k < 4; ++k) {
        ivec2 o = ivec2(k & 1, k >> 1);
        vec4 s = texelFetch(u_shade_lo, clamp(i0 + o, ivec2(0), mx), 0);
        float w = ((o.x == 1) ? f.x : 1.0 - f.x) * ((o.y == 1) ? f.y : 1.0 - f.y);
        w *= (s.w > 0.5 && abs(s.z - t) < tol) ? 1.0 : 0.0;
        lo_sh += s.xy * w; ws += w;
    }
    if (ws > 0.2) { lo_sh /= ws; return true; }
    lo_sh = vec2(0.0);
    return false;
}
#endif
#if !defined(VIBE_WATER) && !defined(VIBE_BAKE) && !defined(VIBE_MARCH_ONLY) && !defined(VIBE_LITE)
layout(set = 0, binding = 46) uniform sampler2DArray u_bake_a;
layout(set = 0, binding = 47) uniform sampler2DArray u_bake_n;
layout(set = 0, binding = 48) uniform sampler2DArray u_bake_m;
// The material at `pos`, `t` from the eye, from the baked pictures. False: not there (too far,
// a texel that may not be used, footprints near by - they change from step to step): the
// caller works it out as before.
void rm_bake_near() {
    float q = floor(pc.grass_params.z * 0.5);
    g_bake_fine = mod(q, 16.0) * 0.25; g_bake_near = floor(q / 16.0) / 15.0;
}
float bake_layer(float l) { return l < -0.5 ? float(textureSize(u_bake_m, 0).z - 1 - kBakeFine) - l : l; }
// THE FULL BUILD IS DEAR FOR ONE PIXEL TOO (2026-12-29): 0.8 to 1.5 ms of a frame for a few hundred pixels - a wheel's track on the
// asphalt, a cliff on the horizon -, 0.05 for none. So the picture is left only where the difference is seen:
// * A FACE FAR OFF is read from the picture however steep it is (g_bake_face: from 60 to 80 m, set by the caller; not under snow, which
//   lies by the slope): a level finer where there is one. Close by it stays per pixel - there the stretched rock was a smear.
// * PRINTS AND TRACKS only where the ground takes them (rm_takes_prints).
// * A SLOPE of 44 to 60 degrees (2026-12-30) from 10 to 14 m on, at whatever level its window leaves: the level finer it is read at (below) is there
//   for two thirds of the distances only, so every hill had bands of the dear build across it - for a texel at most 1.7 pixels long.
float g_bake_face = 1e9, g_bake_slope = 1e9;
bool rm_takes_prints(vec3 p, float sand) {      // (what the per-pixel path asks: foot_depth's callers - sand on the paving, the beaches, the white sand, snow of any kind)
    return g_snow > 0.0 || rm_far_chart() || sand > 0.004 || p.y < max(scene.water_params.y, 0.0) + 2.5 || p.y > kSnowLowest ||
           brunaLakeZone(p.xz) || max(beach_sand(p.xz), sand_ground(p.xz)) > 0.0;
}
// A SMALL STONE'S EDGE FROM ITS FORMULA (2026-12-30). On a steep bank the eye is half a metre from the ground, and a texel of the finest
// level covers up to ten pixels: the grit lay there as blurred squares. The picture knows a stone's colour well enough, only not where
// it ends - and that the formula tells to the pixel (peb_layer_g's stones: gravel, grit and pebbles). So what lies within a texel
// of an outline is read further from it, on its own side: the earth beside a stone from a texel off, and a stone's whole face from its picture
// without the outer texel (a grain two or three texels wide: from its middle). Returns by how far (m). As many reads of the picture
// as before; where no stone was drawn (grass, paving) nearly nothing shows.
// face: how much steeper the stone's own facet stands here than its top (the picture's normal is the top's now), and the shade at its foot.
// w: a texel (m).
vec2 bake_edge(vec2 wp, float w, out vec3 face) {
    face = vec3(0.0);
    g_peb_keep = peb_wood(rm_trees(wp));
    if (g_peb_keep < 0.02) return vec2(0.0);
    vec3  dens = peb_density(wp, beach_sand(wp));
    vec2  push = vec2(0.0);
    float top = 0.0, near = w;
    RM_ONE_COPY for (int c = 0; c < 12; ++c) {      // (three sizes, the four cells round the point: one copy of the shape in the code)
        int   l = c >> 2;
        float cell = l == 0 ? 0.110 : (l == 1 ? 0.034 : 0.010);
        float pn = max(round(kTile / cell), 1.0), cs = kTile / pn;
        vec2  q  = (wp + (l == 0 ? 0.0 : (l == 1 ? 3.7 : 9.1))) / cs, ip = floor(q), fq = q - ip;
        vec2  g  = step(vec2(0.5), fq) - 1.0 + vec2(float(c & 1), float((c >> 1) & 1));
        vec3  r3 = peb_h3(tile_wrap(ip + g, pn) + float(l + 1) * 71.3);
        if (r3.z > dens[l]) continue;
        vec2  o  = g + 0.5 + (r3.xy - 0.5) * 0.55 - fq;
        float rr = mix(0.27, 0.50, fract(r3.z * 17.3));
        if (dot(o, o) > 1.55 * rr * rr) continue;
        float a  = r3.x * 6.2832, ca = cos(a), sa = sin(a), sy = mix(1.0, 1.75, r3.y), k;
        vec2  sg;
        float sh = peb_shape(vec2(ca * o.x + sa * o.y, (-sa * o.x + ca * o.y) * sy) / rr, r3, k, sg) - kPebBury;
        vec2  in_ = -vec2(ca * sg.x - sa * sy * sg.y, sa * sg.x + ca * sy * sg.y) / rr;      // (the shape's slope on the map, up the stone ...)
        sg = (vec2(r3.z, fract(r3.x * 9.1)) - 0.5) * 0.55;
        vec2  tp = -vec2(ca * sg.x - sa * sy * sg.y, sa * sg.x + ca * sy * sg.y) / rr;        // (... and its top's: peb_shape)
        float sl = max(length(in_), 1e-3), d = sh / sl * cs;                                   // (metres inside the outline; < 0: outside)
        if (sh > 0.0) {
            float am = cell * rr * mix(0.55, 1.05, fract(r3.x * 7.7)), sk = min(w * sqrt(sy) / (0.70 * rr * cs), 0.85);
            if (am * sh > top) { top = am * sh; push = o * cs * sk; face = vec3((in_ - tp) * (am / cs * 0.5 * min(1.2 * sk, 1.0)), 0.0); }      // (half: the picture has some of it)
        } else if (top <= 0.0 && -d < near) { near = -d; push = in_ / sl * -(w + d); face = vec3(0.0, 0.0, (1.0 + d / w) * (1.0 + d / w)); }
    }
    return push;
}
bool rm_bake_fetch_a(vec3 pos, float t, float min_a, out vec3 nor, out vec3 mate, out float hw_pave, out float hw_gloss, out float sand_cov) {
    nor = vec3(0.0, 1.0, 0.0); mate = vec3(0.0); hw_pave = 0.0; hw_gloss = 0.0; sand_cov = 0.0;
    float lf = log2(max(t / g_bake_t0, 1.0));
    // Before the feet: a level finer than the pixel's own size (the frames' jitter resolves it, as the scans' bias does per pixel), as
    // far as its window reaches; over to the pixel's own between 2.7 and 3.7 m.
    bool fine = g_bake_near > 0.0 && t < 3.7 && min_a > 0.9;
    if (fine) {
        vec2  off = abs(pos.xz - scene.camera_pos.xz);
        float x   = log2(max(max(off.x, off.y), 1e-3) / (0.47 * float(kBakeSize) * kBakeTexel0)), l = ceil(x);
        lf = max(max(log2(max(t, 0.05) / g_bake_t0) - (1.0 + 0.25 * RM_TEX_BIAS) * (1.0 - smoothstep(2.7, 3.7, t)), -g_bake_fine), l + smoothstep(l - 0.25, l, x));
    }
    if (lf > g_bake_top) {
        // Beyond the last level's distance: the last level itself, while the point lies in its window
        // (with the far levels only - out to about 3.5 km, a texel then up to two pixels; what the
        // material fades with distance stays as it was made for 512 x t0)
        float span_t = float(kBakeSize) * kBakeTexel0 * exp2(g_bake_top);
        if (g_bake_top < float(kBakeLevels - 1) - 0.5 ||
            max(abs(pos.x - scene.camera_pos.x), abs(pos.z - scene.camera_pos.z)) > 0.45 * span_t) { g_bake_why = 1; return false; }
        lf = g_bake_top;
    }
    if (g_bake_fill && lf < g_bake_lmin) { g_bake_why = 1; return false; }
    vec3 face = vec3(0.0);
    if (!fine) lf = max(lf, g_bake_lmin);
    else {
        // (px: a pixel of the finished picture, half of one drawn, by the depth and not the distance - toward the corners of a wide view it is smaller.
        //  Standing on level ground a texel is a pixel or less: nothing to do. A bank half a metre off: four, in the corner nine)
        float w = kBakeTexel0 * exp2(lf), px = dot(vec3(pc.mvp[0][3], pc.mvp[1][3], pc.mvp[2][3]), pos - scene.camera_pos.xyz) * scene.viewport.w;
        // (not under snow, winter's or the summits': the formula knows nothing of it, and drew every buried stone's outline on the white.
        //  The weather's own number: this shader is built without winter - it is in the picture -, so g_snow and scene_snow() are 0 here)
        float sharp = smoothstep(1.3, 2.0, w / px) * (1.0 - smoothstep(0.02, 0.15, floor(scene.ripple_info.z) / 255.0)) * (1.0 - smoothstep(kSnowLowest - 6.0, kSnowLowest, pos.y));
        if (sharp > 0.0) pos.xz += bake_edge(pos.xz, 1.3 * w * sharp, face);
    }
    float l0 = floor(lf), f = lf - l0;
    float span0 = float(kBakeSize) * kBakeTexel0 * exp2(l0);
    vec3 u0 = vec3(pos.xz / span0, bake_layer(l0));
    vec4 m = textureLod(u_bake_m, u0, 0.0);
    vec4 a = textureLod(u_bake_a, u0, 0.0);
    vec2 n = textureLod(u_bake_n, u0, 0.0).rg;
    if (f > 0.02 && l0 < g_bake_top - 0.5) {
        vec3 u1 = vec3(pos.xz / (span0 * 2.0), bake_layer(l0 + 1.0));
        m = mix(m, textureLod(u_bake_m, u1, 0.0), f);
        a = mix(a, textureLod(u_bake_a, u1, 0.0), f);
        n = mix(n, textureLod(u_bake_n, u1, 0.0).rg, f);
    }
    g_bake_lf = lf;
    if (fine && m.a >= 0.83) { }      // (a slope's texels, twice as long at 60 degrees, are still finer than the pixel)
    else if (m.a < min_a) {
        // A SLOPE IS READ A LEVEL FINER (2026-12-23). A picture from above has 1 / ny too few texels down a slope, so ground over 44
        // degrees was worked out per pixel: a hillside close by cost 4 to 15 ms where flat ground costs 0.5. But the level under
        // the one a distance asks for reaches out to 2.4 times its own distance, and its texels are half as long: read from it
        // a slope of 60 degrees is as sharp as one of 44 was. Along the contour, where nothing is stretched, that would be too
        // fine for the pixel: two taps half a pixel apart there.
        g_bake_why = 4; g_bake_ma = m.a;
        bool face = t > g_bake_face && m.a > 0.4;
        if (min_a < 0.9 || (m.a < 0.83 && !face) || fine) return false;
        vec2  off = abs(pos.xz - scene.camera_pos.xz);
        float x   = log2(max(max(off.x, off.y), 1e-3) / (0.47 * float(kBakeSize) * kBakeTexel0));      // (the finest level whose window holds the point)
        float l   = max(ceil(x), g_bake_lmin);
        float w   = smoothstep(l - 0.25, l, x);                     // (toward the window's edge: over to the next)
        // (only where the finer level makes up for the stretch, log2(0.72 / 0.5) = 0.53: right before the eye there is no finer
        //  one, and a rock face read from the same level was a smear down the fall line - there it stays per pixel)
        bool  slope = t > g_bake_slope;
        if (lf - (l + w) < 0.5 && !face && !slope) return false;
        if (lf - (l + w) > 0.1) {
            vec2  g  = n * 2.0 - 1.0;
            vec2  sd = vec2(-g.y, g.x) / max(length(g), 0.05) * (t * scene.viewport.w * 0.5);
            m = vec4(0.0); a = vec4(0.0); n = vec2(0.0);
            float s0 = float(kBakeSize) * kBakeTexel0 * exp2(l);
            for (int i = 0; i < 2; ++i) {
                vec3 u = vec3((pos.xz + (i == 0 ? sd : -sd)) / s0, l), v = vec3(u.xy * 0.5, min(l + 1.0, g_bake_top));
                m += 0.5 * mix(textureLod(u_bake_m, u, 0.0), textureLod(u_bake_m, v, 0.0), w);
                a += 0.5 * mix(textureLod(u_bake_a, u, 0.0), textureLod(u_bake_a, v, 0.0), w);
                n += 0.5 * mix(textureLod(u_bake_n, u, 0.0).rg, textureLod(u_bake_n, v, 0.0).rg, w);
            }
            if (m.a < (face ? 0.4 : (slope ? 0.69 : 0.83))) return false;
            g_bake_lf = l + w;
        }
    } else if (t > 4.0 && !RMDBG(2)) {
        // GROUND SEEN AT A SLANT (2026-12-24, "smear at medium distances"). The picture's texel is a pixel or two wide and square; seen flat it
        // is that wide and a tenth as high on the screen: every speck a sideways streak. There it is read up to one level finer (its
        // window reaches out to 2.4 times its own distance), and averaged along the pixel's long side only: one to three taps.
        vec3  v  = (pos - scene.camera_pos.xyz) / max(t, 1e-3);
        vec2  g  = n * 2.0 - 1.0;
        vec3  gn = vec3(g.x, sqrt(max(1.0 - dot(g, g), 0.04)), g.y);
        float c  = max(abs(dot(v, gn)), 0.07);
        vec2  off = abs(pos.xz - scene.camera_pos.xz);
        float x  = log2(max(max(off.x, off.y), 1e-3) / (0.47 * float(kBakeSize) * kBakeTexel0));
        float l  = max(ceil(x), g_bake_lmin);
        float lx = max(lf - (1.0 - smoothstep(0.40, 0.75, c)), l + smoothstep(l - 0.25, l, x));
        if (lf - lx > 0.1) {
            float b0 = floor(lx), bf = lx - b0, s0 = float(kBakeSize) * kBakeTexel0 * exp2(b0);
            if (textureLod(u_bake_m, vec3(pos.xz / s0, b0), 0.0).a >= 0.995) {
                vec3 er = normalize(cross(v, vec3(0.0, 1.0, 0.0)) + vec3(1e-5, 0.0, 0.0)), eu = cross(er, v);
                vec2 st = (eu + v * (dot(eu, gn) / c)).xz * (t * 0.8 * scene.viewport.w);      // (the pixel's long side on the ground, two fifths of it: the frames' jitter
                                                                                                       //  covers the rest - all of it drew the ground out up and down instead)
                int  nt = c > 0.4 ? 1 : (c > 0.2 ? 2 : 3);
                a = vec4(0.0); n = vec2(0.0);
                RM_ONE_COPY for (int i = 0; i < nt; ++i) {
                    vec3 u = vec3((pos.xz + st * ((float(i) + 0.5) / float(nt) - 0.5)) / s0, b0), w = vec3(u.xy * 0.5, min(b0 + 1.0, g_bake_top));
                    a += mix(textureLod(u_bake_a, u, 0.0), textureLod(u_bake_a, w, 0.0), bf);
                    n += mix(textureLod(u_bake_n, u, 0.0).rg, textureLod(u_bake_n, w, 0.0).rg, bf);
                }
                a /= float(nt); n /= float(nt);
                g_bake_lf = lx;
            }
        }
    }
    // (after the flag, 2026-12-22: steep ground is worked out in its own way, with prints near by or not - asked before it, its
    //  bare rock went under smooth snow wherever somebody walked)
    // (tracks: post_fx.cpp - every wheel and foot leaves one, on any ground)
    bool foot = g_foot_r2 > 0.0 && dot(pos.xz - g_foot_c, pos.xz - g_foot_c) < g_foot_r2 + 1.0;
    if (!foot) { vec2 tr = track_dr(pos.xz); if (tr.x + tr.y > 0.002) g_bake_why = 3; } else g_bake_why = 2;
    if ((foot || g_bake_why == 3) && rm_takes_prints(pos, m.g)) return false;
    g_bake_why = 0;
    n = n * 2.0 - 1.0;
    nor = vec3(n.x, sqrt(max(1.0 - dot(n, n), 0.04)), n.y);
    nor = normalize(nor - vec3(face.x, 0.0, face.y));
    mate = a.rgb * a.rgb * (1.0 - 0.30 * face.z);
    g_gnd_ssdm_h = a.a * kGndSsdmMax;
    hw_pave = m.r; sand_cov = m.g; hw_gloss = m.b;
    return true;
}
#ifdef VIBE_WATER_PASS
// THE GROUND IN THE WATER AND UNDER IT (2027-01-01): its colour and its normal as the baked picture has them, by the length of the
// light's way, t (camera, water, ground: never shorter than the ground's own distance, so the level's window holds the point). Before,
// every mirrored point worked the whole material out of its formulas - a tenth of the water's time - and the mirror's colours
// were not quite the bank's. A steep face reads too (stretched: in moving water nobody sees it). False: no picture there.
bool rm_bake_plain(vec3 pos, float t, out vec3 nor, out vec3 mate) {
    nor = vec3(0.0, 1.0, 0.0); mate = vec3(0.0);
    if (g_bake_t0 <= 0.0) return false;
    vec2  off = abs(pos.xz - scene.camera_pos.xz);
    float lf = max(log2(max(t / g_bake_t0, 1.0)), g_bake_lmin), top = g_bake_top;
    if (g_bake_fill && lf < g_bake_lmin) return false;
    if (lf > top) lf = top;
    if (max(off.x, off.y) > 0.45 * float(kBakeSize) * kBakeTexel0 * exp2(floor(lf))) return false;
    float l0 = floor(lf), f = lf - l0;
    vec2  p = pos.xz / (float(kBakeSize) * kBakeTexel0 * exp2(l0));
    vec3  a = textureLod(u_bake_a, vec3(p, bake_layer(l0)), 0.0).rgb;
    vec2  n = textureLod(u_bake_n, vec3(p, bake_layer(l0)), 0.0).rg;
    if (l0 < top - 0.5) {
        vec3 u1 = vec3(p * 0.5, bake_layer(l0 + 1.0));
        a = mix(a, textureLod(u_bake_a, u1, 0.0).rgb, f);
        n = mix(n, textureLod(u_bake_n, u1, 0.0).rg, f);
    }
    n = n * 2.0 - 1.0;
    nor = normalize(vec3(n.x, sqrt(max(1.0 - dot(n, n), 0.04)), n.y));
    mate = a * a;
    return true;
}
#endif
bool rm_bake_fetch(vec3 pos, float t, out vec3 nor, out vec3 mate, out float hw_pave, out float hw_gloss, out float sand_cov) {
    return rm_bake_fetch_a(pos, t, 0.995, nor, mate, hw_pave, hw_gloss, sand_cov);
}
// [road 2026-12-03] The baked ground's normal WITHOUT its fine relief (grain, stones, the asphalt's scan):
// the same pictures three levels coarser (a texel 8 times as wide, made for 8 times the distance - what the
// material fades with distance has faded in them), two levels blended so that no ring shows where the level
// changes. For light that grazes the ground (a car's lamps: terrain_rm_main_gi.glsl). False: not there.
bool rm_bake_macro_n(vec3 pos, float t, out vec3 n_out, float min_a) {
    n_out = vec3(0.0, 1.0, 0.0);
    if (g_bake_t0 <= 0.0 || (g_bake_fill && t < g_bake_t0 * exp2(g_bake_lmin))) return false;
    float lf = min(max(log2(max(t / g_bake_t0, 1.0)), g_bake_lmin) + 3.0, g_bake_top);
    float l0 = floor(lf), f = lf - l0;
    float span0 = float(kBakeSize) * kBakeTexel0 * exp2(l0);
    vec3 u0 = vec3(pos.xz / span0, l0);
    if (min_a > 0.0 && textureLod(u_bake_m, u0, 0.0).a < min_a) return false;
    vec2 n = textureLod(u_bake_n, u0, 0.0).rg;
    if (f > 0.02 && l0 < g_bake_top - 0.5) n = mix(n, textureLod(u_bake_n, vec3(pos.xz / (span0 * 2.0), l0 + 1.0), 0.0).rg, f);
    n = n * 2.0 - 1.0;
    n_out = normalize(vec3(n.x, sqrt(max(1.0 - dot(n, n), 0.04)), n.y));
    return true;
}
bool rm_bake_macro_n(vec3 pos, float t, out vec3 n_out) { return rm_bake_macro_n(pos, t, n_out, 0.995); }
// THE GROUND'S RELIEF ROUND THE EYE (2026-12-30). The near march of rm_patch_hit (terrain_rm_heightfield.glsl) follows the view ray down into
// the height the baked picture holds beside the colour: earth, clods, rock, scree, stones, a trail's edge, ruts - all layers already
// laid over each other by their heights, so what stands higher in the colour is what stands higher here, in every border too. One read a
// step. Before that rock and scree were marched from their own scans, on a plane taken from two pixels' heights: neighbouring
// pixels lay on different ones and the relief was a speckle; and bare earth and moss, most of the ground, had none at all.
// The displacement does the rest further off (gnd_near_share).
// bk_march_begin ONCE a pixel. site: x its share, y 1 / the picture's width in metres, z its layer, w steps a metre along the ground.
// land: the land's slope there, half a metre's, smooth from pixel to pixel - the relief stands out square to it.
bool bk_march_begin(vec3 p, float t, out vec4 site, out vec2 land) {
    site = vec4(0.0); land = vec2(0.0);
    if (!GND_LAYERS || !GND_ROCK || t > 9.0 || g_bake_t0 <= 0.0 || (g_bake_fill && t < g_bake_t0 * exp2(g_bake_lmin))) return false;
    // The third level at every distance, 3 cm a texel: what stands up is a clod or a stone, round. From the first (7.5 mm) every grain of
    // the scan stood up to its full height and the ground was needles, each with one texel's colour drawn out along it; the grain is the normal's.
    float l = max(2.0, g_bake_lmin), span = float(kBakeSize) * kBakeTexel0 * exp2(l);
    // (nothing stands up round here - a lawn, sand, water: no march. The picture a level up: a hand's width)
    if (l > 2.5 || textureLod(u_bake_a, vec3(p.xz / (2.0 * span), l + 1.0), 0.0).a < 0.012) return false;
    vec2  n  = textureLod(u_bake_n, vec3(p.xz / (8.0 * span), l + 3.0), 0.0).rg * 2.0 - 1.0;
    float ny = sqrt(max(1.0 - dot(n, n), 0.04));
    // (not on steep faces: marched there - 45 to 55 degrees - the relief's risers stretched the picture into streaks and steps)
    float share = smoothstep(0.70, 0.88, ny) * (1.0 - smoothstep(6.5, 9.0, t));
    if (scene.water_params.x > 0.5) share *= smoothstep(0.2, 0.5, p.y - scene.water_params.y);
    if (share < 0.02) return false;
    land = -n / ny;
    site = vec4(share * kGndSsdmMax * 0.4 / ny, 1.0 / span, l, 1.0 / (kBakeTexel0 * exp2(l)));      // (0.6: at its full height, 12 cm for the tallest, the risers are drawn out)
    return true;
}
float bk_march_step(vec2 xz, vec4 site) { return min(max(textureLod(u_bake_a, vec3(xz * site.y, site.z), 0.0).a - 0.006, 0.0) * site.x, 0.06); }
// How much of the sun the raised ground around leaves the point at `pos` (1 = all): the stones
// the screen-space displacement lifts shade each other - cobbles, the soil's stones, kerbs. A
// short march toward the sun over the baked height (u_bake_a.a), the ray starting on the
// displaced surface and rising with the sun; `amp` = the pass's amplitude factor at this distance.
// (Ours: the reference game gets this from its screen-space shadow pass on the displaced depth;
//  our ground is lit before the displacement runs.)
float rm_bake_relief_shadow(vec3 pos, float t, vec3 L, float amp, vec3 n) {
    if (g_bake_t0 <= 0.0 || L.y < 0.03 || (g_bake_fill && t < g_bake_t0 * exp2(g_bake_lmin))) return 1.0;
    float lf = max(log2(max(t / g_bake_t0, 1.0)), g_bake_lmin);
    if (lf > 3.0) return 1.0;                                   // (texels of 6 cm and more: no stones in them)
    float l0 = floor(lf);
    float span0 = float(kBakeSize) * kBakeTexel0 * exp2(l0);
    float hmax = kGndSsdmMax * amp;
    float h0 = textureLod(u_bake_a, vec3(pos.xz / span0, l0), 0.0).a * hmax;
    float lxz = length(L.xz);
    if (lxz < 1e-3) return 1.0;
    // metres up per metre along, over the ground as it slopes (2026-12-30: over a level one, before - under a low sun a bank that
    // faces it was striped with shadows a metre long)
    float rise = max(dot(L, n), 0.0) / (lxz * max(n.y, 0.3));
    float smax = min((hmax - h0) / max(rise, 0.05), 0.9);       // until the ray is over the tallest stone
    if (smax < 0.004) return 1.0;
    vec2  dir = L.xz / lxz;
    // (Steps that grow, each read from the level whose texels are as wide as the way to the next: nothing is stepped over, and no noise. Until
    //  2026-12-30 eight equal ones, 11 cm each under a low sun, over a picture of 7.5 mm: a pixel's own shift hid the gaps, always the
    //  same one - black chessboards beside every clod.)
    // The first step is over two texels: a clod's shadow. A pit of a finger's width has its light from its own walls - it was an ink spot.
    float occ = 0.0, s = 2.4 * kBakeTexel0 * exp2(l0);
    for (int i = 0; i < 9 && s < smax; ++i) {
        float l  = min(l0 + floor(0.73 * float(i) + 1.0), g_bake_top);
        float hs = textureLod(u_bake_a, vec3((pos.xz + dir * s) / (float(kBakeSize) * kBakeTexel0 * exp2(l)), l), 0.0).a * hmax;
        occ = max(occ, hs - (h0 + s * rise));
        s *= 1.66;
    }
    return 1.0 - smoothstep(0.0, 0.035 * amp, occ);
}
#endif
