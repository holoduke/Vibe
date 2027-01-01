// rock_breaker.glsl - what every steep rock face shares, placed formation or the terrain's own
// cliff, and the rock kit's bake (vk_engine/rock_bake.cpp; made by tools/rocks/make_formations.py).
// After the reference game's rock material (read from its compiled terrain-mesh shaders):
//
//   * THE BREAKER (rk_breaker): one pattern for the region, 24 m a tile, laid on by world
//     position on what stands up - beds of uneven thickness and hardness, offset at faults, cut
//     by joints; streaks and blotches. Colour by `alpha x (1 - N.y)`; a bump
//     `saturate((0.2 k d2 + T k) x 4)^4` (T = the pattern's relief, 0 in its cracks) whose slope
//     bends the normal from 2 m on, full from 7 m (close by the fine scan carries the surface).
//     A formation and the cliff behind it carry the same beds on.
//   * THE COLOUR STRIP BY ALTITUDE (rk_gradient): bands of colour that follow height, with a
//     dip and bent by a noise, a darker foot at the water and a paler top, overlay-blended.
//   * THE BAKE of a kit piece (rk_bake): its sculpt's normal (the piece's own axes), height,
//     ambient occlusion and the ground's weight on its tops, in the piece's own unwrap.
//
// One array texture, two channels a layer: three layers a piece, then the breaker's two.
// Needs before it: ground_fx.glsl (gfx.rock: x pieces with a bake, y switches, z the breaker's
// first layer, w the layers' size in texels).
#ifndef ROCK_BREAKER_GLSL
#define ROCK_BREAKER_GLSL

#include "rock_structure.glsl"   // the rock's beds (rs_unfold): the pattern's run along them

layout(set = 0, binding = 63) uniform sampler2DArray u_rock_bake;
// The kits baked at half the size (shore, cliffs, river) in an array of their own, a quarter of the bytes
// (rock_bake.cpp, 2026-12-06): its levels are u_rock_bake's from the second on. Which pieces: gfx.rock.y
// from bit 4 the first, from bit 12 how many. The breaker's and the other pieces' layers close up in u_rock_bake.
layout(set = 0, binding = 76) uniform sampler2DArray u_rock_bake_h;

const int RK_TOPS = 1, RK_BAKE = 2, RK_BREAKER = 4, RK_ACCUM = 8;       // (rock_bake.cpp: VIBE_NO_ROCK_*)
#define RK_ON(b) ((int(gfx.rock.y + 0.5) & (b)) != 0)
const float kRkTile = 1.0 / 24.0;       // the breaker's repeats a metre

float rk_h21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
#include "corner_hash.glsl"
float rk_vn(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return ch_mix(ch_h21(i, i + 1.0, 33.33), f);
}

#include "rock_fracture.glsl"   // (blocks, joints, stains: the size between the sculpt and the scan)
// (rc: the pattern's relief and cracks; k = 1 - N.y)
float rk_b(vec2 rc, float k) { return pow(clamp((0.2 * k * 0.3 + rc.x * (1.0 - rc.y) * k) * 4.0, 0.0, 1.0), 4.0); }

// The breaker at wp on a face with normal Ng, `dist` from the eye, fp = metres a pixel there.
// Returns what the colour is multiplied by. grad: subtract from the shading normal (then
// normalise). bump: the pattern's height 0..1.
vec3 rk_breaker(vec3 wp, vec3 Ng, float dist, float fp, out vec3 grad, out float bump) {
    grad = vec3(0.0); bump = 0.0;
    float k = 1.0 - clamp(Ng.y, 0.0, 1.0);
    if (gfx.rock.x < 0.5 || !RK_ON(RK_BREAKER) || k < 0.03) return vec3(1.0);
    float l0 = gfx.rock.z;
    // (the wall's plane: the larger of the two level axes, blended only near the diagonal)
    vec2 w = Ng.xz * Ng.xz; w *= w;
    float ws = w.x + w.y;
    if (ws < 1e-6) return vec3(1.0);
    w /= ws;
    float lod = log2(max(fp * kRkTile * gfx.rock.w, 1.0));
    float e = 1.5 * exp2(lod) / gfx.rock.w;
    float nfade = clamp((dist - 2.0) * 0.2, 0.0, 1.0);
    vec2 tone = vec2(0.0);
    float crack = 0.0;
    // (the pattern's beds bent as the rock's are: rock_structure.glsl)
    vec3 q = rs_unfold(wp);
    for (int p = 0; p < 2; ++p) {
        float wq = p == 0 ? w.x : w.y;
        if (wq < 0.02) continue;
        vec3 ax = p == 0 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        vec2 uv = (p == 0 ? q.zy : q.xy) * kRkTile;
        vec2 t  = textureLod(u_rock_bake, vec3(uv, l0), lod).rg;
        vec2 r  = textureLod(u_rock_bake, vec3(uv, l0 + 1.0), lod).rg;
        float b0 = rk_b(r, k);
        tone += t * wq; crack += r.y * wq; bump += b0 * wq;
        if (nfade > 0.01) {
            float bu = rk_b(textureLod(u_rock_bake, vec3(uv + vec2(e, 0.0), l0 + 1.0), lod).rg, k);
            float bv = rk_b(textureLod(u_rock_bake, vec3(uv + vec2(0.0, e), l0 + 1.0), lod).rg, k);
            grad += (ax * (bu - b0) + vec3(0.0, bv - b0, 0.0)) * (wq * kRkTile / e);
        }
    }
    ws = max((w.x >= 0.02 ? w.x : 0.0) + (w.y >= 0.02 ? w.y : 0.0), 1e-4);
    tone /= ws; crack /= ws; bump /= ws;
    // (10 cm of relief; the slope kept within what a normal can show)
    grad = (grad - Ng * dot(grad, Ng)) * (0.10 * nfade / ws);
    float gl = length(grad);
    if (gl > 1.4) grad *= 1.4 / gl;
    vec3 c = vec3(0.42 + 1.16 * tone.x) * mix(vec3(0.66, 0.58, 0.48), vec3(1.26, 1.28, 1.30), tone.y) * (1.0 - 0.55 * crack);      // (2026-11-26: wider than at first - on a sunlit face the beds did not read)
    return mix(vec3(1.0), c, 0.85 * k);
}

// The colour strip by altitude laid over colour c (overlay). k = 1 - N.y; sea: the water's level.
vec3 rk_gradient(vec3 wp, vec3 c, float k, float sea) {
    if (!RK_ON(RK_BREAKER)) return c;
    float t  = wp.y - 0.035 * (wp.x + wp.z) + 6.0 * (rk_vn(wp.xz * 0.02) - 0.5);
    float b1 = rk_vn(vec2(t / 7.0, 3.3)), b2 = rk_vn(vec2(t / 2.3, 11.7));
    vec3  G  = vec3(0.5) + vec3(0.17, 0.13, 0.07) * (b1 - 0.5) * 2.0 + vec3(-0.05, 0.0, 0.06) * (b2 - 0.5) * 2.0;
    G += 0.07 * smoothstep(25.0, 70.0, t) - 0.17 * (1.0 - smoothstep(0.5, 7.0, t - sea));
    G = mix(vec3(0.5), G, smoothstep(0.1, 0.5, k));
    return mix(2.0 * c * G, 1.0 - 2.0 * (1.0 - c) * (1.0 - G), step(vec3(0.5), c));
}

// A kit piece's bake at the mesh's uv. piece: its number (< 0: none). m: the piece's axes in
// the world. Nv: the mesh's own normal (world). k: how much of the baked normal and height is
// in (it leaves as a texel shrinks under a pixel: the unwrap's islands run into each other in
// the small mips).
struct RkBake { vec3 n; float h; float ao; float w; float k; vec3 o; };      // (o: the baked normal in the piece's own axes; a wall's plane where there is none)
RkBake rk_bake(vec2 uv, float piece, mat3 m, vec3 Nv) {
    RkBake b;
    b.n = Nv; b.h = 0.5; b.ao = 1.0; b.w = 0.0; b.k = 0.0; b.o = vec3(0.0, 0.42262, 0.90631);
    if (piece < -0.5 || piece > gfx.rock.x - 0.5) return b;
    float pn = floor(piece + 0.5);
    int   sw = int(gfx.rock.y + 0.5);
    float h0 = float((sw >> 4) & 255), hn = float((sw >> 12) & 255);
    bool  hk = pn >= h0 && pn < h0 + hn;                 // (a half-size kit's piece)
    float l = (hk ? pn - h0 : (pn < h0 ? pn : pn - hn)) * 3.0;
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    vec2 c = hk ? textureGrad(u_rock_bake_h, vec3(uv, l + 2.0), dx, dy).rg : textureGrad(u_rock_bake, vec3(uv, l + 2.0), dx, dy).rg;
    b.ao = c.r; b.w = c.g;
    float fpx = max(length(dx), length(dy)) * gfx.rock.w;
    b.k = 1.0 - smoothstep(5.0, 14.0, fpx);
    if (b.k > 0.01) {
        vec2 a = hk ? textureGrad(u_rock_bake_h, vec3(uv, l), dx, dy).rg : textureGrad(u_rock_bake, vec3(uv, l), dx, dy).rg;
        vec2 d = hk ? textureGrad(u_rock_bake_h, vec3(uv, l + 1.0), dx, dy).rg : textureGrad(u_rock_bake, vec3(uv, l + 1.0), dx, dy).rg;
        vec3 no = vec3(a.x, d.x, a.y) * 2.0 - 1.0;
        b.o = normalize(mix(b.o, no, b.k) + vec3(0.0, 0.0, 1e-4));
        // A filtered texel across a cavity can combine opposite walls.
        // Fade those ambiguous directions back to the geometric surface.
        vec3 wn = m * no;
        wn *= inversesqrt(max(dot(wn, wn), 1e-12));
        float confidence = smoothstep(0.10, 0.42, dot(no, no)) *
                           smoothstep(-0.15, 0.18, dot(wn, Nv));
        b.n = normalize(mix(Nv, wn, b.k * confidence));
        b.h = mix(0.5, d.y, b.k);
    }
    return b;
}

// THE SCANNED CLIFF WALLS AND BOULDERS (vk_engine/nature/rock_scans.cpp; tools/rocks/make_scan_cliffs.py, scan_boulders.py): the photograph of a piece and the
// scan's own fine normal, in the same unwrap as its bake. c: the photograph over its own mean (1 = the rock's mean colour: the
// caller has the place's), n: the normal in the world, fp: texels of the photograph a pixel.
layout(set = 0, binding = 85) uniform sampler2DArray u_scan_col;
layout(set = 0, binding = 86) uniform sampler2DArray u_scan_nrm;
const float kRkBlocks = 4.0, kRkStacks = 3.0;       // (engine/cliff_assets.h kScanBlocks, kScanStacks)
const float kRkBoulders = 32.0, kRkBoulderOwn = 8.0, kRkBoulderStereo = 0.5;      // (the first kit, its pictures after the walls', the small stones' and the mountains' ground: kBoulders, kBoulderOwn)
const int kRkScattered[8] = int[8](0, 2, 15, 17, 13, 18, 3, 20);      // (the pieces that lie scattered over the home land: kScattered)
struct RkScan { vec3 c; vec3 n; float fp; float near; };
// The mountains' walls (tools/rocks/vary_cliffs.py, engine/cliff_assets.h kVary: a test compares them) come after those: which wall each is made
// from - its photograph -, less than 0 its mirror image (-1 - the wall).
const int kRkVary[12] = int[12](-1, 0, -2, 1, -3, 2, -4, 3, -5, -7, -8, -9);
// The faces cut for a road (tools/rocks/cut_faces.py, kCut) after those, two to a photograph, the second its mirror image; their photographs are the last
// layers, after the boulders'.
const float kRkCut = 6.0;
bool rk_is_cut(float piece) { return piece > gfx.scan.x + gfx.scan.y + 11.5; }      // (of a scanned piece)
bool rk_is_scan(float piece) { float k = floor(piece + 0.5) - gfx.scan.x; return gfx.scan.y > 0.5 && ((k > -0.5 && k < gfx.scan.y + 11.5 + kRkCut) || (piece > -0.5 && piece < kRkBoulders - 0.5)); }
// Where a piece's pictures lie: the layer, with uv and its changes moved into it. k: the wall it is (made from), over -1: its mirror image.
float rk_scan_place(float piece, inout vec2 uv, inout vec2 dx, inout vec2 dy, out float k, out bool loose, out bool vary, out float over) {
    loose = piece < kRkBoulders - 0.5;
    k = floor(piece + 0.5) - (loose ? 0.0 : gfx.scan.x);
    float own = loose ? kRkBoulderOwn : gfx.scan.z, layer = k;
    over = 1.0;
    vary = k > gfx.scan.y - 0.5 && !loose;
    if (vary && rk_is_cut(piece)) {
        float q = k - gfx.scan.y - 12.0;
        over = mod(q, 2.0) > 0.5 ? -1.0 : 1.0;
        layer = gfx.scan.z + ceil((gfx.scan.y - gfx.scan.z) * 0.25 - 0.01) + 2.0 + kRkBoulderOwn + ceil((kRkBoulders - kRkBoulderOwn) * 0.25) + floor(q * 0.5 + 0.01);
        k = 0.0;                                         // (a wall with a picture of its own)
    } else if (vary) {
        int w = kRkVary[clamp(int(k - gfx.scan.y + 0.5), 0, 11)];
        over = w < 0 ? -1.0 : 1.0;
        layer = k = float(w < 0 ? -1 - w : w);
    }
    if (k > own - 0.5) {                                 // (a small piece: a quarter of a picture)
        float q = k - own;
        layer = own + floor(q * 0.25 + 0.01);
        q = mod(q, 4.0);
        uv = (clamp(uv, vec2(0.002), vec2(0.998)) + vec2(mod(q, 2.0), floor(q * 0.5 + 0.01))) * 0.5;
        dx *= 0.5; dy *= 0.5;
    }
    return loose ? layer + gfx.scan.z + ceil((gfx.scan.y - gfx.scan.z) * 0.25 - 0.01) + 2.0 : layer;
}
// How light a scanned piece's photograph is there over its own mean: its joints and cracks are dark, its faces pale (the screen-space displacement's height).
float rk_scan_tone(vec2 uv, float piece) {
    vec2  dx = dFdx(uv), dy = dFdy(uv);
    float k, over;
    bool  loose, vary;
    float layer = rk_scan_place(piece, uv, dx, dy, k, loose, vary, over);
    return dot(textureGrad(u_scan_col, vec3(uv, layer), dx, dy).rgb, vec3(0.3333 / 0.22));
}
// wx, wy: how the point in the world changes across a pixel.
// lean: the bake's normal there (RkBake.o). On a mountain's wall that is how its bent plane leans, which the photograph's fine normal goes along with.
RkScan rk_scan(vec2 uv, float piece, mat3 m, vec3 Nv, vec3 lean, vec3 wx, vec3 wy) {
    vec2  dx = dFdx(uv), dy = dFdy(uv);
    float k, over;
    bool  loose, vary;
    float layer = rk_scan_place(piece, uv, dx, dy, k, loose, vary, over);
    bool above = loose || k > gfx.scan.y - kRkBlocks - 0.5;      // (broken rock lying about, the last pieces of the walls' kit, and every boulder: seen from above)
    RkScan r;
    r.fp = max(length(dx), length(dy)) * gfx.scan.w;
    // WHERE THE PICTURE IS DRAWN OUT (2027-01-01). A wall was photographed from in front: on a flank that faces along it a texel reaches
    // across decimetres one way and a centimetre the other, and the photograph ran over it as stripes. How far it is drawn out at this
    // point is known from how the picture and the world change across a pixel (the two stretches' squares: the eigenvalues of H^-1 G);
    // there it is read as coarse the short way as it is the long way, and the caller's grain takes over (`near`).
    vec3  G = vec3(dot(dx, dx), dot(dx, dy), dot(dy, dy)), H = vec3(dot(wx, wx), dot(wx, wy), dot(wy, wy));
    float dh = max(H.x * H.z - H.y * H.y, 1e-16), tr = 0.5 * (G.x * H.z + G.z * H.x - 2.0 * G.y * H.y) / dh, dt = max(G.x * G.z - G.y * G.y, 0.0) / dh;
    float ro = sqrt(max(tr * tr - dt, 0.0)), lo = sqrt(max(dt / max(tr + ro, 1e-16), 1e-16)), hi = sqrt(tr + ro);      // (the picture's share to a metre: the long way, the short way)
    float drawn = clamp(hi / lo / 1.6, 1.0, 10.0);
    dx *= drawn; dy *= drawn;
    r.c = textureGrad(u_scan_col, vec3(uv, layer), dx, dy).rgb / 0.22;
    r.c.b = min(r.c.b, max(r.c.r, r.c.g));               // (over a warm mean the grey of a lichen came out blue: no rock is)
    if (above) r.c = mix(vec3(dot(r.c, vec3(0.3333))), r.c, 0.4);      // (the boulders are of two colours: the light and dark of it, on the place's rock)
    // stereographic from the front of the wall: x along it, y up it, z out of it - a wall is made leaning back 25 degrees
    // CLOSER BY THAN THE PHOTOGRAPH CAN SHOW (2027-01-01; a texel of it is 1 to 2 cm, a walker on the castle lane stands a metre off): its
    // smallest marks, blown up, were soft blots of light all over the stone. There the fine normal keeps its broad forms - a coarser mip - and
    // `near` tells the caller to lay its own grain over it at full strength.
    float fine = lo * sqrt(sqrt(dh)) * gfx.scan.w;      // (texels a pixel, the long way)
    r.near = 1.0 - smoothstep(0.22, 0.80, fine);
    float fd = r.fp * drawn, wide = mix(fd, max(fd, 3.2), r.near) / max(fd, 1e-4);
    dx *= wide; dy *= wide;
    vec2 e = (textureGrad(u_scan_nrm, vec3(uv, layer), dx, dy).rg * 2.0 - 1.0) / (loose ? kRkBoulderStereo : 0.75);
    float s = dot(e, e);
    vec3 t = vec3(2.0 * e, 1.0 - s) / (1.0 + s);
    if (above) t = t.xzy;
    else t = vec3(t.x, 0.90631 * t.y + 0.42262 * t.z, 0.90631 * t.z - 0.42262 * t.y);
    if (!loose && abs(k - gfx.scan.z + 0.5 * kRkStacks + 0.5) < 0.5 * kRkStacks) {      // (the sea stack and the crags, the last with a picture of their own: u goes round it - make_scan_cliffs.py drum_unwrap)
        float a = (uv.x * 2.0 - 1.0) * 3.14159265, ca = cos(a), sa = sin(a);
        t = vec3(t.x * ca + t.z * sa, t.y, t.z * ca - t.x * sa);
    }
    if (vary) {
        const vec3 plane = vec3(0.0, 0.42262, 0.90631);
        t.x *= over;
        float up = max(dot(lean, plane), 0.3);
        t = normalize(t + (lean - plane * up) * (dot(t, plane) / up));      // (what is pushed out of a plane by a height keeps its place along it: its normal loses the height's slope)
    }
    vec3 wn = normalize(m * t);
    r.n = normalize(mix(Nv, wn, smoothstep(-0.10, 0.20, dot(wn, Nv))));      // (the hidden back shows the front's picture: its own normal there)
    return r;
}

#endif
