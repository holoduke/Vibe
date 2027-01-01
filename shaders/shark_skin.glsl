// shark_skin.glsl - the shark's skin (2026-12-03; vk_engine/sharks.cpp draws it with normal index -17;
// the model and what its UVs mean: tools/shark/make_shark.py - keep the gill slits' places in step).
//   uv.x = metres behind the snout's tip / 4.6
//   uv.y = 2 * part + v: part 0 the body (v: 0 the belly's middle .. 1 the back's ridge), 1 a fin
//          (v: how dark), 2 an eye, 3 the mouth's inside (v: 1 the gum at the lips .. 0 deep), 4 teeth
// Countershading: a slate back and a white belly meeting in a ragged line along the flank. All of it
// is laid out in the skin's own coordinates, so it bends with the body. Included by cube.frag after
// people.glsl: it says "plain material, this roughness" through that file's two globals.

float sk_hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
#include "corner_hash.glsl"
float sk_noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return ch_mix(ch_sin(i), f);
}
float sk_fbm(vec2 p) {
    return 0.5 * sk_noise(p) + 0.25 * sk_noise(p * 2.03 + 7.1) + 0.125 * sk_noise(p * 4.1 + 3.3) + 0.0625 * sk_noise(p * 8.3 + 1.7);
}

// ---- THE MEGALODON (2026-12-25; tools/shark/make_megalodon.py: gills, mouth and eye stand where its GILL_Z, MOUTH_*, EYE_* say) ----
// 17 m and old: a back near black, a dirty belly, the line between them torn; rakes of parallel scars, healed bites, pits
// and pale growths. Its patterns are as fine as skin on something 3.8 times the great white's size. `side`: the rest
// position's x - the two flanks have scars of their own. mega_h is the relief (metres, about), mega_skin the colour.
float mk_seg(vec2 p, vec2 a, vec2 b) { vec2 q = p - a, d = b - a; return length(q - d * clamp(dot(q, d) / dot(d, d), 0.0, 1.0)); }
// (z in the model's metres, v 0 .. 1 is about 1.1 m round the flank: distances are taken in metres)
float mega_scars(vec2 uv, float side, float fw) {
    vec2 p = vec2(uv.x * 4.6, uv.y * 1.1);
    float s = 0.0;
    float w = max(0.0035, fw);
    if (side > 0.0) {
        for (int i = 0; i < 4; ++i) { float f = float(i); s = max(s, (1.0 - smoothstep(w * 0.4, w * 1.6, mk_seg(p, vec2(1.62 + 0.050 * f, 0.82 - 0.02 * f), vec2(2.05 + 0.055 * f, 0.56 - 0.015 * f)) + 0.0016 * sk_noise(p * 60.0)))); }
        s = max(s, 1.0 - smoothstep(w * 0.4, w * 1.8, mk_seg(p, vec2(0.30, 0.60), vec2(0.62, 0.74)) + 0.002 * sk_noise(p * 50.0)));
        s = max(s, 0.8 * (1.0 - smoothstep(w * 0.4, w * 1.6, mk_seg(p, vec2(2.7, 0.75), vec2(3.05, 0.62)))));
    } else {
        // a bite's half circle of tooth marks round the hollow in the left flank
        vec2 q = p - vec2(2.05, 0.66);
        float a = atan(q.y, q.x), r = length(q * vec2(1.0, 1.25));
        float mark = 1.0 - smoothstep(0.10, 0.24, abs(fract(a * 3.5) - 0.5));
        s = max(s, mark * (1.0 - smoothstep(0.008, 0.020, abs(r - 0.155))));
        for (int i = 0; i < 3; ++i) { float f = float(i); s = max(s, (1.0 - smoothstep(w * 0.4, w * 1.6, mk_seg(p, vec2(0.42 + 0.04 * f, 0.78), vec2(0.60 + 0.045 * f, 0.50)) + 0.0016 * sk_noise(p * 60.0)))); }
        s = max(s, 0.8 * (1.0 - smoothstep(w * 0.4, w * 1.8, mk_seg(p, vec2(1.35, 0.90), vec2(1.95, 0.98)))));
    }
    // and the many small ones: short scratches lying every way
    for (int k = 0; k < 2; ++k) {
        vec2 g = p * (k == 0 ? 5.0 : 11.0) + float(k) * 17.3 + step(0.0, side) * 41.0, c = floor(g);
        float h = sk_hash(c), an = 6.28 * sk_hash(c + 5.0);
        vec2 q = fract(g) - 0.5 - 0.3 * (vec2(sk_hash(c + 2.0), sk_hash(c + 3.0)) - 0.5), d = vec2(cos(an), 0.5 * sin(an));
        float l = length(q - d * clamp(dot(q, d) / dot(d, d), -0.35, 0.35)) / (k == 0 ? 5.0 : 11.0);
        // (few, in patches where it fought, each its own length and depth, thinning to its ends)
        float len = 0.10 + 0.25 * sk_hash(c + 7.0), along = clamp(dot(q, d) / dot(d, d), -len, len);
        l = length(q - d * along) / (k == 0 ? 5.0 : 11.0);
        float thin = 1.0 - 0.75 * abs(along) / len, much = smoothstep(0.50, 0.66, sk_fbm(p * 2.1 + 13.0 + float(k) * 5.0));
        s = max(s, step(0.80 - 0.25 * much, h) * (0.15 + 0.45 * sk_hash(c + 11.0)) * (1.0 - smoothstep(w * 0.2 * thin, w * 0.9 * thin + 0.0004, l)));
    }
    return s;
}
float mega_gills(float z, float v) {
    float gl = 0.0;
    for (int k = 0; k < 5; ++k) gl = max(gl, 1.0 - smoothstep(0.004, 0.013, abs(z - (0.98 + 0.08 * float(k) + 0.13 * (v - 0.45)) - 0.004)));
    return gl * smoothstep(0.10, 0.18, v) * (1.0 - smoothstep(0.66, 0.74, v));
}
// THE HIDE'S FOLDS (2026-12-25, the owner's picture): where the jaw works - cheek, throat, round the gills - the skin lies in
// creases that run down the flank, crossed by finer ones. 0 .. 1.
float mega_folds(float z, float v) {
    float where_ = smoothstep(0.42, 0.72, z) * (1.0 - smoothstep(1.30, 1.65, z)) * (1.0 - smoothstep(0.50, 0.68, v));
    if (where_ < 0.01) return 0.0;
    float warp = sk_fbm(vec2(z * 4.0, v * 6.0));
    float a = 1.0 - smoothstep(0.0, 0.11, abs(sk_noise(vec2(z * 15.0 + warp * 3.0 - v * 2.0, v * 3.5 + warp)) - 0.5));
    float b = 1.0 - smoothstep(0.0, 0.10, abs(sk_noise(vec2(z * 34.0 - v * 9.0 + warp * 5.0, v * 26.0 + z * 11.0)) - 0.5));
    return where_ * max(a * (0.45 + 0.55 * warp), 0.28 * b);
}
// (`P`: the rest position, model metres. A fin's v says only how dark it is, so what is drawn on a fin goes by the place)
vec2 mega_fin_p(vec3 P) { return vec2(P.z + 0.35 * P.x, P.y + 0.75 * P.x); }
// (round the snout's tip all the v's meet in one point and every pattern in them became pleats; and along the belly's and the back's middle
// the two flanks' own patterns met in a straight edge, seen under the chin. There the patterns go by the place, looked at from three sides
// and mixed by the way the hide faces: one slant through it drew them out into stripes under the snout, 2027-01-01)
vec3  g_mega_way = vec3(0.0, 1.0, 0.0);
void  mega_way(vec3 P) { vec3 n = abs(cross(dFdx(P), dFdy(P))); n /= max(max(n.x, n.y), max(n.z, 1e-20)); n = n * n * n; g_mega_way = n / (n.x + n.y + n.z); }
float mega_by_place(vec3 P, float k) {
    vec3 w = g_mega_way; float f = 0.0;
    if (w.x > 0.02) f += w.x * sk_fbm(P.zy * k);
    if (w.y > 0.02) f += w.y * sk_fbm(P.xz * k + 5.3);
    if (w.z > 0.02) f += w.z * sk_fbm(P.xy * k + 9.1);
    return f;
}
float mega_tip(float z) { return 1.0 - smoothstep(0.10, 0.50, z); }
float mega_mid(float v) { return 1.0 - smoothstep(0.03, 0.20, min(v, 1.0 - v)); }
// a pattern `k` times a metre on the flank's sheet `p`, off it (`off` 0 .. 1) where that sheet has an edge
float mega_fbm(vec2 p, vec3 P, float k, float off) { return mix(off < 1.0 ? sk_fbm(p * k) : 0.0, off > 0.0 ? mega_by_place(P, k) : 0.0, off); }
float mega_h(vec2 uv, vec3 P) {
    float side = P.x;
    float part = floor(uv.y * 0.5 + 1e-4), v = clamp(uv.y - 2.0 * part, 0.0, 1.0), z = uv.x * 4.6;
    if (part > 0.5) return part < 1.5 ? 0.0035 * sk_fbm(mega_fin_p(P) * 14.0) : 0.0;
    vec2 p = vec2(z, v * 1.1);
    // a smooth heavy hide, a little uneven; a few long creases behind the head; the scars are shallow grooves
    float tip = mega_tip(z), off = max(tip, mega_mid(v));
    float uneven = (1.0 - 0.4 * tip) * mega_fbm(p, P, 6.0, off), crease = 1.0 - smoothstep(0.02, 0.10, abs(sk_noise(vec2(z * 3.0, v * 17.0)) - 0.5));
    float grain = (1.0 - tip) * sk_noise(p * vec2(120.0, 160.0));
    float sc = mega_scars(vec2(uv.x, v), side, 0.0);
    return 0.0075 * uneven - 0.0012 * crease * smoothstep(0.5, 0.9, z) * (1.0 - smoothstep(1.3, 1.9, z)) + 0.0007 * grain - 0.0042 * sc - 0.020 * mega_gills(z, v) - 0.0040 * mega_folds(z, v);
}
vec3 mega_skin(vec2 uv, vec3 tint, vec3 P) {
    mega_way(P);
    float side = P.x;
    float fw = fwidth(uv.y);
    float part = floor(uv.y * 0.5 + 1e-4), v = clamp(uv.y - 2.0 * part, 0.0, 1.0), z = uv.x * 4.6;
    const vec3 back = vec3(0.100, 0.108, 0.120), ridge = vec3(0.046, 0.050, 0.058), belly = vec3(0.40, 0.41, 0.41);
    vec3 col; float rough = 0.60;
    if (part < 0.5) {
        vec2 p = vec2(z, v * 1.1) + step(0.0, side) * vec2(3.7, 1.9);
        // (the white climbs the whole cheek to just under the eye and drops behind the gills; its edge is torn, islands of either in the other)
        float line = mix(mix(0.47, 0.60, smoothstep(0.02, 0.34, z)), 0.40 + 0.03 * sin(z * 1.9 + 0.6), smoothstep(0.92, 1.55, z));
        line += (sk_fbm(vec2(p.x * 3.1, 1.0)) - 0.47) * 0.20 + (mix(sk_fbm(p * vec2(11.0, 8.0) + 3.0), mega_by_place(P, 8.0), mega_tip(z)) - 0.47) * 0.30 + (mix(sk_fbm(p * vec2(41.0, 27.0)), mega_by_place(P, 30.0), mega_tip(z)) - 0.47) * 0.12;
        float w = max(fw * 1.2, 0.006);
        float dark = smoothstep(line - w, line + w, v);
        float mid = mega_mid(v), off = max(mega_tip(z), mid);
        float mott = mega_fbm(p, P, 5.0, off), fine = mega_fbm(p, P, 23.0, off);
        vec3 up = mix(back, ridge, smoothstep(0.55, 1.0, v)) * (0.55 + 0.60 * mott + 0.38 * fine);
        up = mix(up, up * vec3(1.05, 1.02, 0.80), smoothstep(0.45, 0.65, mega_fbm(p + 4.1, P + 4.1, 2.2, mid)));      // (a brown-green bloom of age)
        vec3 dn = belly * (0.76 + 0.26 * mott + 0.12 * fine) * mix(1.0, 0.90, smoothstep(line - 0.20, line, v));
        dn = mix(dn, vec3(0.20, 0.19, 0.17), 0.40 * (1.0 - off) * smoothstep(0.50, 0.68, sk_fbm(p * 8.0 + 3.0)));      // (stained)
        col = mix(dn, up, dark);
        // pale spots where the dark reaches into the white, and the other way
        col = mix(col, mix(back, belly * 0.8, dark), 0.65 * smoothstep(0.70, 0.76, sk_noise(p * 30.0)) * (1.0 - smoothstep(0.03, 0.14, abs(v - line))));
        float sc = mega_scars(vec2(uv.x, v), side, fw * 0.8);
        col = mix(col, mix(vec3(0.25, 0.235, 0.23), vec3(0.42, 0.36, 0.34), sk_noise(p * 40.0)), sc * mix(0.35, 0.72, dark));
        // healed patches, and small pale growths on the head and along the back
        col = mix(col, vec3(0.17, 0.165, 0.165), 0.55 * dark * (1.0 - mid) * smoothstep(0.66, 0.74, sk_fbm(p * 3.4 + 21.0)));
        vec2 bc = p * 34.0, bi = floor(bc);
        float br = length(fract(bc) - 0.5 - 0.4 * (vec2(sk_hash(bi), sk_hash(bi + 9.0)) - 0.5));
        float grown = step(0.80, sk_hash(bi + 4.0)) * smoothstep(0.52, 0.62, sk_fbm(p * 2.7 + 31.0)) * (1.0 - smoothstep(0.10, 0.22, br));
        col = mix(col, vec3(0.40, 0.38, 0.32), 0.8 * grown);
        rough = mix(rough, 0.75, grown);
        float fold = mega_folds(z, v);
        col *= mix(vec3(1.0), vec3(0.50, 0.42, 0.42), mix(0.42, 0.80, dark) * fold);      // (the white cheek is nearly clean)
        // raw round the slits, the lips and the corners of the mouth
        float gl = mega_gills(z, v), near_ = 0.0;
        for (int k = 0; k < 5; ++k) near_ = max(near_, 1.0 - smoothstep(0.008, 0.034, abs(z - (0.98 + 0.08 * float(k) + 0.13 * (v - 0.45)) - 0.010)));
        near_ *= smoothstep(0.12, 0.22, v) * (1.0 - smoothstep(0.50, 0.66, v));
        col = mix(col, col * vec3(0.95, 0.52, 0.55), 0.70 * near_ * (1.0 - 0.6 * dark));
        col = mix(col, vec3(0.050, 0.010, 0.014), 0.90 * gl);
        // the nostrils; the snout's pores; the lips' edge is dark and raw
        vec2 nd = vec2((z - 0.150 - 0.10 * (v - 0.40)) / 0.017, (v - 0.40) / 0.060);
        col = mix(col, col * vec3(1.05, 0.74, 0.74), 0.55 * (1.0 - dark) * (1.0 - smoothstep(0.03, 0.12, length(vec2(z - 0.80, (v - 0.30) * 0.55)))));      // (raw where the jaws' corner works)
        col *= 1.0 - 0.85 * (1.0 - smoothstep(0.55, 1.0, length(nd)));
        if (z < 0.5) {
            vec2 pp = vec2(z * 95.0, v * 70.0), pi = floor(pp);
            float pore = 1.0 - smoothstep(0.12, 0.24, length(fract(pp) - 0.5 - (vec2(sk_hash(pi), sk_hash(pi + 9.0)) - 0.5) * 0.5));
            col *= 1.0 - 0.45 * pore * step(0.5, sk_hash(pi + 3.0)) * smoothstep(0.5, 0.25, z) * (1.0 - smoothstep(0.25, 0.6, fw * 70.0));
        }
        rough = mix(rough, mix(0.62, 0.56, dark), 1.0 - grown);
    } else if (part < 1.5) {
        vec2 q = mega_fin_p(P);
        float mott = sk_fbm(q * 5.0 + 5.0), fine = sk_fbm(q * 23.0);
        col = mix(belly * 0.72, back * 0.62, smoothstep(0.25, 0.75, v)) * (0.55 + 0.6 * mott + 0.35 * fine);
        col = mix(col, vec3(0.24, 0.23, 0.22), 0.30 * smoothstep(0.60, 0.78, sk_fbm(q * 17.0 + 3.0)));
        rough = 0.58;
    } else if (part < 2.5) {
        // the eye: a black that swallows the light, a thread of dark iris; its back - when it rolls - veined white
        col = v < 0.40 ? mix(vec3(0.004), vec3(0.030, 0.034, 0.042), smoothstep(0.20, 0.27, v) * (1.0 - smoothstep(0.33, 0.40, v)))
                       : mix(vec3(0.006), vec3(0.52, 0.47, 0.43), smoothstep(0.46, 0.54, v));
        rough = 0.07;
    } else if (part < 3.5) {
        // the mouth: raw at the gums, black within; the skin stretched at its corners is hide
        float veins = sk_fbm(vec2(z * 40.0, v * 14.0));
        // (a pale wet gum the teeth stand in, then flesh that darkens to the gullet; at the throat's sides the slits between the gill arches)
        col = mix(vec3(0.055, 0.014, 0.018), vec3(0.34, 0.075, 0.090), smoothstep(0.02, 0.34, v)) * (0.65 + 0.7 * veins);
        col = mix(col, vec3(0.62, 0.30, 0.31) * (0.80 + 0.35 * veins), smoothstep(0.42, 0.72, v));
        float ax = abs(P.x), slit = abs(fract((z + 0.55 * ax) / 0.036) - 0.5) * 0.036;
        col *= mix(1.0, 0.18 + 0.82 * smoothstep(0.003, 0.010, slit), smoothstep(0.09, 0.14, ax) * (1.0 - smoothstep(0.24, 0.28, ax)) * smoothstep(0.54, 0.60, z));
        col = mix(col, vec3(0.42, 0.20, 0.22) * (0.6 + 0.8 * veins), smoothstep(0.60, 0.72, z) * smoothstep(0.86, 0.95, v));      // (the stretched skin at the corners)
        rough = 0.22;
    } else {
        // teeth: old ivory, brown at the root, dark in the fine grooves, the saw along the edges, a stain here and there
        float edge = abs(uv.x * 2.0 - 1.0);
        col = mix(vec3(0.26, 0.17, 0.12), vec3(0.50, 0.475, 0.41), smoothstep(0.0, 0.30, v));
        col *= 0.86 + 0.20 * sk_noise(vec2(uv.x * 26.0, v * 3.0));
        col *= 1.0 - 0.45 * smoothstep(0.86, 0.97, edge) * step(0.5, fract(v * 34.0)) * (1.0 - smoothstep(0.3, 0.9, fw * 34.0));
        col = mix(col, vec3(0.33, 0.13, 0.10), 0.40 * smoothstep(0.24, 0.0, v));
        rough = 0.20;
    }
    g_people_mat = 1;
    g_people_rough = rough;
    return col * tint;
}
// the relief as a tilt of the normal: the heights a pixel over and a pixel up (their real steps from the derivatives)
vec3 mega_normal(vec3 N, vec2 uv, vec3 R, vec3 P) {
    // (no head in the ray-traced scene: the sun shone through it onto the tongue. Within the mouth the surface turns edge-on to the sun)
    float part = floor(uv.y * 0.5 + 1e-4);
    if (part > 2.5 && part < 3.5) {
        vec3 L = normalize(scene.sun_direction.xyz);
        float in_ = 1.0 - smoothstep(0.90, 1.0, uv.y - 6.0);
        return normalize(N - L * (max(dot(N, L), 0.0) + 0.02) * in_ + vec3(0.0, 1e-4, 0.0));
    }
    vec2 ux = dFdx(uv), uy = dFdy(uv);
    if (max(abs(ux.y), abs(uy.y)) > 0.4) return N;             // (the seam between two parts)
    vec3 dx = dFdx(P), dy = dFdy(P);
    float h = mega_h(uv, R), hx = (mega_h(uv + ux, R + dFdx(R)) - h) * 3.8, hy = (mega_h(uv + uy, R + dFdy(R)) - h) * 3.8;
    vec3 r1 = cross(dy, N), r2 = cross(N, dx);
    float det = dot(dx, r1);
    if (abs(det) < 1e-12) return N;
    vec3 g = (r1 * hx + r2 * hy) * sign(det);
    vec3 b = abs(det) * N - g;
    vec3 n = normalize(b);
    return dot(n, N) > 0.35 ? n : normalize(mix(n, N, 0.5));
}

// Nothing under water has a wet shine (`down`: metres under the surface); the light that comes from all round there: deferred_lighting.frag
// THE LIGHT IN THE WATER.
vec3 mega_in_water(vec3 col, float down) {
    g_people_rough = mix(g_people_rough, max(g_people_rough, g_people_rough < 0.1 ? 0.18 : 0.70), smoothstep(0.0, 1.5, down));
    return min(col, vec3(0.90));
}

vec3 shark_skin(vec2 uv, vec3 tint) {
    float fw = fwidth(uv.y);
    float part = floor(uv.y * 0.5 + 1e-4);
    float v = clamp(uv.y - 2.0 * part, 0.0, 1.0);
    float z = uv.x * 4.6;
    const vec3 back = vec3(0.150, 0.164, 0.188), ridge = vec3(0.090, 0.099, 0.116), belly = vec3(0.46, 0.46, 0.45);
    vec3 col;
    float rough = 0.4;
    if (part < 0.5) {
        // THE BODY: where the back's grey ends - a line along the flank, wandering and torn
        float line = 0.43 + 0.03 * sin(z * 2.1 + 0.6) - 0.05 * smoothstep(1.3, 0.7, z) * smoothstep(0.3, 0.7, z);
        line += (sk_fbm(vec2(z * 2.6, 1.0)) - 0.47) * 0.24 + (sk_fbm(vec2(z * 11.0, 5.0)) - 0.47) * 0.10 + (sk_noise(vec2(z * 34.0, 9.0)) - 0.5) * 0.035;
        float torn = (sk_noise(vec2(z * 55.0, v * 38.0)) - 0.5) * 0.025;
        float w = max(fw * 1.2, 0.005);
        float dark = smoothstep(line - w, line + w, v + torn);
        float mott = sk_fbm(vec2(z * 5.0, v * 9.0));
        vec3 up = mix(back, ridge, smoothstep(0.62, 1.0, v)) * (0.86 + 0.30 * mott);
        // (the white is a little grey toward the line and down the middle of the belly it is cleanest)
        vec3 dn = belly * (0.90 + 0.10 * sk_noise(vec2(z * 9.0, v * 14.0))) * mix(1.0, 0.86, smoothstep(line - 0.16, line, v));
        col = mix(dn, up, dark);
        // old scars: pale scratches along the back and the flank
        float scar = smoothstep(0.87, 0.91, sk_noise(vec2(z * 2.3 + 11.0, v * 70.0))) * smoothstep(0.55, 0.75, sk_noise(vec2(z * 0.9, v * 3.0) + 40.0));
        col = mix(col, col * 1.8 + 0.03, scar * dark * 0.55);
        // the five gill slits (the model has their grooves): dark lines leaning back
        float gl = 0.0;
        for (int k = 0; k < 5; ++k) {
            float zg = 0.84 + 0.065 * float(k) + 0.07 * (v - 0.45);
            gl = max(gl, 1.0 - smoothstep(0.003, 0.010, abs(z - zg - 0.003)));
        }
        gl *= smoothstep(0.24, 0.30, v) * (1.0 - smoothstep(0.62, 0.68, v));
        col *= 1.0 - 0.72 * gl;
        // a nostril each side under the snout's edge, and the pores of the snout
        vec2 nd = vec2((z - 0.105) / 0.020, (v - 0.36) / 0.055);
        col *= 1.0 - 0.8 * (1.0 - smoothstep(0.55, 1.0, length(nd)));
        if (z < 0.34) {
            vec2 pp = vec2(z * 70.0, v * 34.0);
            float pore = 1.0 - smoothstep(0.10, 0.20, length(fract(pp) - 0.5 - (vec2(sk_hash(floor(pp)), sk_hash(floor(pp) + 9.0)) - 0.5) * 0.5));
            col *= 1.0 - 0.35 * pore * step(0.45, sk_hash(floor(pp) + 3.0)) * smoothstep(0.34, 0.2, z);
        }
        rough = mix(0.44, 0.36, dark);
    } else if (part < 1.5) {
        // A FIN: the back's grey or the belly's white as the model says, darker toward its edge
        col = mix(belly * 0.92, back * 0.66, smoothstep(0.25, 0.75, v)) * (0.88 + 0.24 * sk_fbm(vec2(z * 6.0, v * 3.0 + 5.0)));
        rough = 0.40;
    } else if (part < 2.5) {
        col = vec3(0.010, 0.011, 0.013);            // the eye: black, wet
        rough = 0.10;
    } else if (part < 3.5) {
        col = mix(vec3(0.045, 0.008, 0.012), vec3(0.46, 0.20, 0.21), v * v);      // the mouth: pink gums, dark behind
        rough = 0.30;
    } else {
        col = vec3(0.80, 0.78, 0.70);               // teeth
        rough = 0.22;
    }
    g_people_mat = 1;
    g_people_rough = rough;
    return col * tint;
}
