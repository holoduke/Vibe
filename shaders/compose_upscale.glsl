// =====================================================================
// FSR1 — Edge-Adaptive Spatial Upsampling (EASU) + Robust Contrast-
// Adaptive Sharpening (RCAS). Fresh GLSL implementation following the
// algorithm described in AMD's FidelityFX-FSR1 reference (MIT, 2021).
// AMD's reference shader: https://github.com/GPUOpen-Effects/FidelityFX-FSR
// Original GLSL port for mpv (also MIT, by agyild) was used as an
// algorithm cross-check. Both upstream sources retain their copyright
// notices; this port is a clean reimplementation of the same
// well-documented algorithm. © 2021 Advanced Micro Devices, Inc., MIT.
// =====================================================================

// EASU helper: weight = (1.25 * dist^2 - dist^2) * (clamp(...))
// computes the FSR1 base lobe profile around a tap distance from
// the output sample location. This is the "lanczos-2 like" core
// before edge-direction biasing.
float easu_lobe(float dist2) {
    // AMD FsrEasuTap: base = 25/16*(2/5*x - 1)^2 - (25/16 - 1),
    // window = (lob*x - 1)^2, lob = 1/4 (clip at x = 4). The previous
    // version had both factors' signs wrong: every weight was <= 0, the
    // sum hit the 1e-4 floor and the 2x2 clamp returned the darkest tap
    // (whole image eroded ~1 px, dark rims on every edge).
    float d = clamp(dist2, 0.0, 4.0);
    float wB = 0.4 * d - 1.0;
    float wA = 0.25 * d - 1.0;
    return ((25.0 / 16.0) * wB * wB - (25.0 / 16.0 - 1.0)) * (wA * wA);
}

// EASU directional weight — given the surface gradient direction
// (dir) and the per-tap offset, returns how strongly this tap
// contributes along the edge. Edges along the gradient get a long
// elliptical lobe; perpendicular gets a short one. This is the
// edge-aware part that makes EASU sharper than Lanczos.
float easu_direction(vec2 dir, vec2 off, float len) {
    // Project off onto dir → scalar tap distance along the edge.
    // dist2 is the "stretched" distance used by easu_lobe; len
    // controls how much the edge stretches the lobe.
    vec2 v = vec2(dot(off, dir), dot(off, vec2(-dir.y, dir.x)));
    v *= vec2(1.0 + (len - 1.0) * 0.5,    // stretch along edge
              1.0 / max(0.5, 1.0 - (len - 1.0) * 0.5));  // squash across
    return easu_lobe(dot(v, v));
}

// EASU 12-tap upscale — the heart of FSR1's spatial reconstruction.
// Samples a 4×4 neighbourhood of source texels (corners are zero-
// weighted, leaving 12 effective taps), computes the local gradient
// from luma differences in the centre 2×2, and weights each tap by
// (lobe × direction). Output is clamped to the local 2×2 luma min/
// max to suppress ringing.
vec3 fsr1_easu(sampler2D tex, vec2 uv, vec2 src_size) {
    vec2 inv_src = 1.0 / src_size;
    // Source position centred between pixels (the "phase").
    vec2 pp     = uv * src_size - 0.5;
    vec2 pp_f   = floor(pp);
    vec2 pp_fract = pp - pp_f;

    // Sample the 4×4 neighbourhood. Corner taps (b,c,r,s) get zero
    // direct weight — they only feed the gradient estimate. The
    // centre 2×2 (h,i,k,l) is the "primary" tap group.
    //   a b
    //   c d e f
    //   g h i j   <- centre row at pp_f.y..pp_f.y+1
    //   k l m n
    //     o p
    // (read order is row-major across the 4×4 minus corners)
    vec2 base = (pp_f + 0.5) * inv_src;
    vec3 b = textureLod(tex, base + vec2( 0.0, -1.0) * inv_src, 0.0).rgb;
    vec3 c = textureLod(tex, base + vec2( 1.0, -1.0) * inv_src, 0.0).rgb;
    vec3 d = textureLod(tex, base + vec2(-1.0,  0.0) * inv_src, 0.0).rgb;
    vec3 e = textureLod(tex, base + vec2( 0.0,  0.0) * inv_src, 0.0).rgb;
    vec3 f = textureLod(tex, base + vec2( 1.0,  0.0) * inv_src, 0.0).rgb;
    vec3 g = textureLod(tex, base + vec2( 2.0,  0.0) * inv_src, 0.0).rgb;
    vec3 h = textureLod(tex, base + vec2(-1.0,  1.0) * inv_src, 0.0).rgb;
    vec3 i = textureLod(tex, base + vec2( 0.0,  1.0) * inv_src, 0.0).rgb;
    vec3 j = textureLod(tex, base + vec2( 1.0,  1.0) * inv_src, 0.0).rgb;
    vec3 k = textureLod(tex, base + vec2( 2.0,  1.0) * inv_src, 0.0).rgb;
    vec3 o = textureLod(tex, base + vec2( 0.0,  2.0) * inv_src, 0.0).rgb;
    vec3 p = textureLod(tex, base + vec2( 1.0,  2.0) * inv_src, 0.0).rgb;

    // Luma proxy — perceptual greyscale.
    #define _L(c) dot((c), vec3(0.5, 1.0, 0.5))
    float lE = _L(e), lF = _L(f), lI = _L(i), lJ = _L(j);

    // Gradient from the centre 2×2: horizontal & vertical luma
    // differences. The dominant axis becomes the edge direction.
    vec2 dir = vec2((lF + lJ) - (lE + lI),
                     (lI + lJ) - (lE + lF));
    float dir_len = length(dir);
    // Normalise; fall back to (1,0) on flat regions.
    if (dir_len < 1e-4) dir = vec2(1.0, 0.0);
    else                dir /= dir_len;
    // "Length" feature — strength of the edge, drives lobe stretch.
    float len = clamp(dir_len * 4.0, 0.0, 1.0);
    len = 1.0 + len * 0.5;       // 1.0 (no stretch) → 1.5 (long lobe)

    // Per-tap weight = lobe(dist²) × direction(off).
    // Tap offsets are relative to the output sample position pp_fract.
    vec3 sum = vec3(0.0);
    float w_tot = 0.0;
    #define TAP(c, ox, oy) { \
        vec2 off = vec2(ox, oy) - pp_fract; \
        float w = easu_direction(dir, off, len); \
        sum += (c) * w; w_tot += w; \
    }
    TAP(b,  0.0, -1.0)
    TAP(c,  1.0, -1.0)
    TAP(d, -1.0,  0.0)
    TAP(e,  0.0,  0.0)
    TAP(f,  1.0,  0.0)
    TAP(g,  2.0,  0.0)
    TAP(h, -1.0,  1.0)
    TAP(i,  0.0,  1.0)
    TAP(j,  1.0,  1.0)
    TAP(k,  2.0,  1.0)
    TAP(o,  0.0,  2.0)
    TAP(p,  1.0,  2.0)
    #undef TAP

    vec3 result = (abs(w_tot) > 1e-5) ? sum / w_tot : e;

    // Local 2×2 luma min/max box — clamp output to suppress any
    // overshoot/undershoot ringing from the directional weights.
    vec3 mn = min(min(e, f), min(i, j));
    vec3 mx = max(max(e, f), max(i, j));
    return clamp(result, mn, mx);

    #undef _L
}

// Each output pixel covers a rectangle in the supersampled image. Split
// at the nearest texel boundary. At up to 2.5x each side spans at most
// two source texels, so four bilinear reads integrate the whole footprint.
vec4 ssaa_box(sampler2D tex, vec2 uv, vec2 size, vec2 ratio) {
    vec2 p = uv * size;
    vec2 split = floor(p + 0.5);
    vec2 left = 0.5 * ratio + (split - p);
    vec2 right = ratio - left;
    vec2 f = right / ratio;
    // The usual 1.25x, 1.5x and 2x grids need just one weighted read.
    if (all(lessThanEqual(max(left, right), vec2(1.0001))))
        return textureLod(tex, (split - 0.5 + f) / size, 0.0);
    vec2 a = (split - 0.5 - max(left - 1.0, 0.0) / max(left, 1.0)) / size;
    vec2 b = (split + 0.5 + max(right - 1.0, 0.0) / max(right, 1.0)) / size;
    return mix(mix(textureLod(tex, a, 0.0), textureLod(tex, vec2(b.x, a.y), 0.0), f.x),
               mix(textureLod(tex, vec2(a.x, b.y), 0.0), textureLod(tex, b, 0.0), f.x), f.y);
}

// The first display-sized consumer resolves internal TAA. Later passes
// receive display-sized colour and stay on the single-read path. Preserve
// the exact bilinear sky coverage that compose matches against depth.
vec4 display_sample(sampler2D tex, vec2 uv, vec2 inv_output, bool refract_native) {
    vec2 size = vec2(textureSize(tex, 0));
    vec2 ratio = size * inv_output;
    if (any(greaterThan(ratio, vec2(1.00001)))) {
        vec4 box = ssaa_box(tex, uv, size, ratio);
        if (box.a <= 0.0) return box;
    }
    vec4 c = textureLod(tex, uv, 0.0);
    if (refract_native || (any(lessThan(ratio, vec2(0.99999))) && c.a <= 0.0))
        c.rgb = fsr1_easu(tex, uv, size);
    return c;
}

#include "compose_response.glsl"

// RCAS — Robust Contrast-Adaptive Sharpening. Operates on the EASU-
// upscaled image (or any image) and adds adaptive sharpness without
// ringing. Algorithm: sample centre + 4 cardinals, compute min/max,
// derive a "lobe" weight from local contrast (smaller for noisy
// regions), apply (lobe × blur + center) / (1 + 4×lobe).
//
// `sharpness` is in [0, 1]. 0 = no sharpening, 1 = max strength.
vec3 fsr1_rcas(vec3 c, vec3 n, vec3 s, vec3 e, vec3 w, float sharpness) {
    // AMD FsrRcasF on values compressed to [0,1) (x = c / (1 + c); the
    // input is still HDR here) - the previous version's (mn-1)/mx lobe
    // was almost always pinned at -0.1875, i.e. not contrast adaptive.
    vec3 C = c / (1.0 + c), N = n / (1.0 + n), S = s / (1.0 + s),
         E = e / (1.0 + e), W = w / (1.0 + w);
    vec3 mn4 = min(min(N, S), min(E, W));
    vec3 mx4 = max(max(N, S), max(E, W));
    vec3 hit_min = mn4 / max(4.0 * mx4, vec3(1e-4));
    vec3 hit_max = (1.0 - mx4) / min(4.0 * mn4 - 4.0, vec3(-1e-4));
    vec3 lobe_rgb = max(-hit_min, hit_max);
    float lobe = max(-0.1875, min(max(lobe_rgb.r, max(lobe_rgb.g, lobe_rgb.b)), 0.0)) * sharpness;
    vec3 lo = min(mn4, C), hi = max(mx4, C);
    vec3 sum = N + S + E + W;
    lobe *= sharpen_gain(C, sum, lo, hi);
    vec3 R = (lobe * sum + C) / (4.0 * lobe + 1.0);
    // Bound the negative lobe before expanding HDR. A compressed spike
    // near one otherwise turns a single sunlit texel into a white fleck.
    vec3 margin = min((hi - lo) * 0.125, 0.1 * (1.0 - hi));
    R = clamp(R, clamp(lo - margin, 0.0, 0.999), min(vec3(0.999), hi + margin));
    return R / (1.0 - R);
}

// 9-tap Catmull-Rom bicubic upscale (Jorge Jimenez / Filmic AA — the
// standard "sharper than bilinear, no halos" filter used by most TAA
// implementations for history reconstruction). Collapses 16 corner
// taps to 9 bilinear-filtered taps via the offset-into-tap-group
// trick. Significantly crisper than plain bilinear at low render
// scales without the ringing artefacts you get from a naive bicubic.
//
// Final result is clamped to the local 2×2 min/max box to suppress
// any negative-weight overshoots near hard edges.
vec3 sample_catmull_rom(sampler2D tex, vec2 uv, vec2 src_size) {
    vec2 sample_pos = uv * src_size;
    vec2 tex_pos_1  = floor(sample_pos - 0.5) + 0.5;
    vec2 f          = sample_pos - tex_pos_1;

    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);

    vec2 w12     = w1 + w2;
    vec2 off12   = w2 / w12;

    vec2 tp0  = (tex_pos_1 - 1.0) / src_size;
    vec2 tp3  = (tex_pos_1 + 2.0) / src_size;
    vec2 tp12 = (tex_pos_1 + off12) / src_size;

    vec3 result = vec3(0.0);
    result += texture(tex, vec2(tp0.x,  tp0.y)).rgb  * (w0.x  * w0.y);
    result += texture(tex, vec2(tp12.x, tp0.y)).rgb  * (w12.x * w0.y);
    result += texture(tex, vec2(tp3.x,  tp0.y)).rgb  * (w3.x  * w0.y);
    result += texture(tex, vec2(tp0.x,  tp12.y)).rgb * (w0.x  * w12.y);
    result += texture(tex, vec2(tp12.x, tp12.y)).rgb * (w12.x * w12.y);
    result += texture(tex, vec2(tp3.x,  tp12.y)).rgb * (w3.x  * w12.y);
    result += texture(tex, vec2(tp0.x,  tp3.y)).rgb  * (w0.x  * w3.y);
    result += texture(tex, vec2(tp12.x, tp3.y)).rgb  * (w12.x * w3.y);
    result += texture(tex, vec2(tp3.x,  tp3.y)).rgb  * (w3.x  * w3.y);

    // Local 2×2 box for overshoot clamp (kills the bicubic ringing
    // halos that show up near hard edges).
    vec2 inv = 1.0 / src_size;
    vec3 mn = vec3(1e10), mx = vec3(0.0);
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
            vec3 c = texture(tex, (tex_pos_1 + vec2(i, j)) * inv).rgb;
            mn = min(mn, c);
            mx = max(mx, c);
        }
    }
    return clamp(result, mn, mx);
}
