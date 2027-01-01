// mountain_face.glsl - THE MOUNTAINS' OWN ROCK (2026-12-31, the owner: "go for next round of mountain rock improvements").
// A steep face high up is the same photographed rock as the walls that stand on it (rock_breaker.glsl rk_scan, rock_form.glsl rf_scan_colour): the
// walls as they look from in front, laid on the slope itself, over the same tone. What shows between two walls, and what lies further off than walls are stood, then goes on as rock. Until then the slope there was
// the palette's plain brown, and the walls lay on it like loose stones. Read by terrain_rm_main_ground.glsl (rm_cliff) and getMaterial (the palette's
// rock at that height). Needs before it: scene_ubo.glsl, rock_breaker.glsl, bruna_field.glsl.
#ifndef MOUNTAIN_FACE_GLSL
#define MOUNTAIN_FACE_GLSL

#include "mountain_share.glsl"
#if !defined(VIBE_WATER) && !defined(VIBE_LITE)
// The tone of the rock there: rock_form.glsl rf_scan_colour's, look 0 (keep the two in step).
vec3 mf_tone(vec3 wp, float face) {
    vec3 tone = mix(vec3(0.096, 0.094, 0.093), vec3(0.150, 0.141, 0.131), tile_noise2(wp.xz - wp.y * 0.4, 0.011, vec2(1.0)));
    tone *= mix(0.88, 1.12, tile_noise2(wp.xz + wp.y * 0.6, 0.045, vec2(9.0)));
    float by = rs_unfold(wp).y + 1.6 * tile_noise2(wp.xz, 0.021, vec2(3.0));
    return tone * mix(1.0, 1.0 + 0.19 * sin(0.42 * by) + 0.12 * sin(1.13 * by + 1.3), face);
}
// One side of the mountain, seen from in front: q metres to the right and up the face. c: the picture over its mean; n: the way its rock
// leans (x right, y up, z out; a wall leans back 25 degrees). The picture (tools/rocks/mountain_face.py) is 48 m of the walls seen from there. Two lattices of
// pieces of it, 36 m each, each another piece, some turned over, the one's borders in the middle of the other's; where they meet the brighter rock stands
// over the darker, so that no edge shows and no tile. Over it the same picture at a sixth of the size (its light and dark), so that there is something to see from close by too.
void mf_side(vec2 q, float fp, out vec3 c, out vec3 n) {
    const int   pic = rp_stones() + 1;      // (the picture after the small stones': rock_scans.cpp)
    float size = float(textureSize(u_scan_col[pic], 0).x);      // (smaller than it was made when video memory is short)
    // (the beds bend over a hundred metres: level rows of pieces were a ripple over a whole mountain)
    q += vec2(12.0, 26.0) * (vec2(rs_vn(q.yx * vec2(0.013, 0.004) + 7.0), rs_vn(q * vec2(0.010, 0.004))) - 0.5);
    // (0.6 fp is a pixel of the picture as it is drawn; under an upscaler, which finds finer detail over the frames, as much finer as every other
    //  texture is read. Without that the rock was a blur beside sharp ground from 100 m on - 2026-12-31. Not in the baked picture: nothing gathers there)
#ifdef VIBE_BAKE
    const float finer = 0.0;
#else
    float finer = RM_TEX_BIAS;
#endif
    float lod = max(log2(0.6 * fp * size / 48.0) - finer, 0.0);
    c = vec3(0.0); n = vec3(0.0);
    float sum = 0.0;
    for (int k = 0; k < 2; ++k) {
        vec2 g = q / 36.0 + float(k) * 0.5;
        g.x += 0.37 * floor(g.y);
        vec2 cell = floor(g), f = g - cell, e = min(f, 1.0 - f);
        float w = smoothstep(0.0, 0.26, e.x) * smoothstep(0.0, 0.26, e.y) + 0.004;
        if (w < 0.02 && sum > 0.5) continue;
        float h = rs_h21(cell + float(k) * vec2(19.0, 7.0)), over = fract(h * 13.7) > 0.5 ? -1.0 : 1.0;
        vec2 at = 0.75 * vec2(over < 0.0 ? 1.0 - f.x : f.x, 1.0 - f.y) + 0.25 * vec2(fract(h * 5.3), fract(h * 91.7));
        vec3 p = textureLod(u_scan_col[pic], at, lod).rgb / 0.22;
        vec2 s = (textureLod(u_scan_nrm[pic], at, lod).rg * 2.0 - 1.0) / 0.75;
        w *= w * w * (0.15 + min(dot(p, vec3(0.333)), 2.0));
        float r = dot(s, s);
        vec3 t = vec3(2.0 * s, 1.0 - r) / (1.0 + r);
        c += w * p; n += w * vec3(over * t.x, 0.90631 * t.y + 0.42262 * t.z, 0.90631 * t.z - 0.42262 * t.y);
        sum += w;
    }
    c /= sum;
    vec2 g = abs(fract(q / 16.0 + 0.31 * rs_vn(q * 0.03)) * 2.0 - 1.0);
    float lod2 = max(log2(0.6 * fp * size / 8.0) - finer, 0.0);
    float l = dot(textureLod(u_scan_col[pic], g, lod2).rgb, vec3(0.3333)) / 0.22;
    c *= mix(1.0, clamp(l, 0.3, 1.9), 0.6);
    n = normalize(n);
}
// The rock at p on a face whose slope (without its own small relief) is N; fp: metres a pixel. alb: its colour; grad: what its relief takes off the
// normal (nor = normalize(nor - grad)).
// From afar (0.9 to 2.4 m a pixel) five times as large and half as strong: a slope of a kilometre then has some tens of pieces on it and not thousands, whose
// sameness showed as stripes. A pixel reads one of the two sizes, both only in between.
void mf_far(vec2 q, float fp, out vec3 c, out vec3 n) {
    float far = smoothstep(0.9, 2.4, fp);
    c = vec3(0.0); n = vec3(0.0);
    vec3 a, b;
    if (far < 0.99) { mf_side(q, fp, a, b); c += (1.0 - far) * a; n += (1.0 - far) * b; }
    if (far > 0.01) { mf_side(q * 0.2 + 51.0, fp * 0.2, a, b); c += far * mix(vec3(1.0), a, 0.55); n += far * mix(vec3(0.0, 0.42262, 0.90631), b, 0.5); }
}
void mountain_face(vec3 p, vec3 N, float fp, out vec3 alb, out vec3 grad) {
    vec2  a = abs(N.xz);
    float kx = smoothstep(-0.16, 0.16, a.x - a.y + 0.10 * (rs_vn(vec2(p.x + p.z, p.y) * 0.11) - 0.5));
    float v = rs_unfold(p).y / 0.87;
    vec3  ph = vec3(0.0), lean = vec3(0.0);
    if (gfx.scan.y > 0.5) {
        vec3 c, n;
        if (kx > 0.01) {
            float d = N.x < 0.0 ? -1.0 : 1.0;
            mf_far(vec2(-d * p.z, v), fp, c, n);
            ph += kx * c; lean += kx * vec3(d * (n.z - 0.90631), n.y - 0.42262, -d * n.x);
        }
        if (kx < 0.99) {
            float d = N.z < 0.0 ? -1.0 : 1.0;
            mf_far(vec2(d * p.x + 213.0, v), fp, c, n);
            ph += (1.0 - kx) * c; lean += (1.0 - kx) * vec3(d * n.x, n.y - 0.42262, d * (n.z - 0.90631));
        }
        ph.b = min(ph.b, max(ph.r, ph.g));
        ph = pow(max(ph, vec3(0.02)), vec3(0.92));
    } else ph = vec3(1.0);
    alb = mf_tone(p, smoothstep(0.15, 0.6, 1.0 - abs(N.y)) * (1.0 - smoothstep(0.5, 1.8, fp))) * ph;      // (nor the beds' stripes from afar, one every 15 m)
    grad = -1.35 * lean;
}
// THE SAME ROCK BELOW THE MOUNTAINS (2026-12-31, the owner: "make sure that the rocks ... still have proper blending at various distances"). Between two
// walls on a hill of 60 or 90 metres lay the old grey, a blurred cloud with straight edges among sharp rock. From afar only (80 to 160 m): close by, on
// a road's cutting, the picture's clefts were dark stripes across the bank. Not on the sea cliffs nor the volcano's cone, whose rock is another.
float rock_low_share(vec3 p, float t) {
    float k = smoothstep(80.0, 160.0, t);
    if (k > 0.0 && scene.globe_info.x <= 0.5) k *= smoothstep(2550.0, 3400.0, distance(p.xz, brunaCentre));
    if (k > 0.0) k *= 1.0 - smoothstep(0.0, 0.35, scl_zone(p.xz));
    return k;
}
#endif
#endif
