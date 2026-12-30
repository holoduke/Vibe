// THE SCRAPYARD'S SURFACES (2026-12-30; cube.frag, after forecourt_finish.glsl). A mesh part asks for one by its texture index
// (levels/city/places/westvale_salvage/place.pkg; tools/salvage):
//   -40  OLD CAR PAINT AND SHEET STEEL: the tint is the paint. Its coat chalked where the sun lies on it, scratches, then a brown halo and
//        rust - most where the sheet was bent, at edges, low down. For machines, racks and containers too.
//   -41  A YARD'S CONCRETE: slabs with joints and cracks, dust, tyre marks, oil that has soaked in and what still lies wet on it.
//   -42  WHAT DOES NOT RUST: rubber, hoses, plastic - dusty on top, greyed.        -43  PAINT ON THAT CONCRETE, worn through.
// uv is not a place in a texture. u how worn it is there (0..1), v how much dirt lies in it. -41: u oil, v mud and rust water.
// The patterns go by the place in the world, so no two of the same wreck are alike. Each fades out before it is finer than a pixel.
// Out: the colour and the normal in place; g_kit_rm (gse_kit.glsl: roughness, metal).
#ifndef VIBE_WRECK_FINISH_GLSL
#define VIBE_WRECK_FINISH_GLSL

bool wr_any(int i) { return i <= -40 && i >= -43; }

void wr_surface(int idx, vec3 wp, vec2 uv, inout vec3 N, inout vec3 albedo) {
    uv = clamp(uv, 0.0, 1.0);
    float foot = max(length(dFdx(wp)), length(dFdy(wp)));
    float k5 = 1.0 - smoothstep(0.0020, 0.008, foot), k4 = 1.0 - smoothstep(0.007, 0.028, foot), k3 = 1.0 - smoothstep(0.02, 0.09, foot), k2 = 1.0 - smoothstep(0.06, 0.28, foot);
    // five sizes of patches: a metre, a hand, a thumb, a grain of rice, sand
    float n1 = kit_n3(wp * 1.1), n2 = 0.5, n3 = 0.5, n4 = 0.5, n5 = 0.5;
    if (k2 > 0.0) n2 = mix(0.5, kit_n3(wp * 4.3 + 3.0), k2);
    if (k3 > 0.0) n3 = mix(0.5, kit_n3(wp * 13.1 + 7.0), k3);
    if (k4 > 0.0) n4 = mix(0.5, kit_n3(wp * 39.0), k4);
    vec3 grain = vec3(0.0); float k6 = 1.0 - smoothstep(0.0006, 0.0022, foot), n6 = k6 > 0.0 ? mix(0.5, kit_n3(wp * 390.0 + 9.0), k6) : 0.5;      // (and dust, at arm's length)
    if (k5 > 0.0) { n5 = mix(0.5, kit_n3(wp * 127.0), k5); grain = k5 * (vec3(n5, kit_n3(wp * 127.0 + 17.0), kit_n3(wp * 127.0 + 41.0)) - 0.5); }
    float up = smoothstep(0.35, 0.95, N.y), side = 1.0 - abs(N.y), rough;
    vec3  col = albedo, tilt = vec3(0.0), dusty = vec3(0.150, 0.130, 0.102);
    if (idx == -40) {
        float wear = uv.x, grey = dot(col, vec3(0.30, 0.59, 0.11));
        // the clear coat gone to chalk, first on what faces the sky
        float chalk = clamp(up * (0.20 + 0.8 * n1) + 0.30 * wear, 0.0, 1.0);
        col = mix(col, vec3(grey) * 0.50 + col * 0.42 + 0.030, 0.55 * chalk) * (0.88 + 0.24 * n2);
        // scratches, along the sheet
        float scr = k5 * smoothstep(0.76, 0.84, kit_n3(wp * vec3(7.0, 210.0, 7.0))) * smoothstep(0.50, 0.74, 0.5 * n2 + 0.3 * n3 + 0.8 * wear);
        col = mix(col, vec3(0.18, 0.17, 0.16), 0.45 * scr);
        // rust: all five sizes together (one alone is a giraffe's coat) and the wear. A stain spreads round it and runs down below it
        float r = 0.30 * n1 + 0.20 * n2 + 0.22 * n3 + 0.17 * n4 + 0.13 * n5 + 0.08 * n6 - 0.55 + 0.50 * wear;
        float stain = smoothstep(0.13, 0.27, r), rust = smoothstep(0.245, 0.275, r), deep = smoothstep(0.29, 0.44, r);
        float run = side * k3 * smoothstep(0.50, 0.78, kit_n3(wp * vec3(19.0, 0.9, 19.0))) * smoothstep(0.08, 0.20, r);
        col = mix(col, col * vec3(0.62, 0.40, 0.26) + vec3(0.030, 0.012, 0.004), max(0.65 * stain, 0.55 * run));
        vec3 ox = mix(vec3(0.190, 0.078, 0.034), vec3(0.070, 0.033, 0.023), clamp(deep + 0.7 * (n3 - 0.5), 0.0, 1.0));
        ox = mix(ox, vec3(0.270, 0.125, 0.048), 0.55 * smoothstep(0.56, 0.80, n2 + 0.35 * (n4 - 0.5)));
        ox *= (0.55 + 0.90 * n4) * (0.70 + 0.60 * n5) * (0.75 + 0.50 * n6);
        col = mix(col, ox, rust);
        // dust and leaves' dirt on what faces up, grime low down and in the corners
        float dust = up * smoothstep(0.36, 0.70, 0.45 * n1 + 0.35 * n2 + 0.20 * n3) * (0.35 + 0.65 * uv.y);
        col = mix(col, dusty, 0.55 * dust);
        col *= 1.0 - 0.45 * uv.y * smoothstep(0.30, 0.75, 0.6 * n2 + 0.4 * n3);
        rough = mix(mix(0.36 + 0.34 * chalk + 0.20 * scr, 0.92, max(rust, 0.6 * stain)), 0.95, dust);
        tilt = grain * mix(0.04, 0.40, rust) + rust * 0.30 * k4 * (vec3(n4, n3, n2) - 0.5);
        // (sheet that was hit is never flat again: its reflection swims)
        if (k2 > 0.0) tilt += k2 * (0.04 + 0.09 * wear) * (vec3(kit_n3(wp * 7.3 + 5.0), kit_n3(wp * 7.3 + 27.0), kit_n3(wp * 7.3 + 51.0)) - 0.5);
    } else if (idx == -42) {
        float grey = clamp(0.35 + 0.9 * (n1 - 0.5) + 0.8 * (n3 - 0.5), 0.0, 1.0);
        col = col * (0.75 + 0.5 * n2) + vec3(0.016, 0.015, 0.013) * grey;
        float dust = clamp(0.75 * up * smoothstep(0.25, 0.70, 0.5 * n2 + 0.5 * n3) + 0.22 * smoothstep(0.45, 0.75, n1), 0.0, 1.0);
        col = mix(col, dusty * 0.8, 0.55 * dust);
        rough = mix(0.72, 0.95, dust); tilt = 0.10 * grain;
    } else {
        bool  line = idx == -43;
        if (line) col = vec3(0.235, 0.228, 0.210);
        // slabs of 5 m, poured one by one: each its own tone, a sawn joint filled with dirt (thinner than a pixel: paler instead of wider)
        vec2  q = wp.xz / 5.0, cell = floor(q), e = (0.5 - abs(fract(q) - 0.5)) * 5.0; float edge = min(e.x, e.y);
        float tone = mf_hash(cell + 3.0), wj = 0.007 + 0.6 * foot, joint = (1.0 - smoothstep(0.5 * wj, wj, edge)) * min(1.0, 0.009 / wj), chipped = k3 * (1.0 - smoothstep(0.0, 0.035, edge)) * smoothstep(0.58, 0.70, n3);
        float fl = 0.5 * n1 + 0.5 * kit_n3(wp * 0.31 + 9.0), big = kit_n3(wp * 0.13 + 21.0);
        col *= (0.84 + 0.18 * tone) * (0.62 + 0.70 * fl) * (0.86 + 0.28 * n2) * (0.86 + 0.28 * n3) * (0.84 + 0.32 * n4) * (0.88 + 0.24 * n5);
        // cracks: where two slow patterns are equal; in one slab of three, thin
        float wc = 0.0016 + 0.45 * foot, c1 = abs(kit_n3(vec3(wp.xz * 0.47, tone * 9.0)) + 0.045 * (n2 - 0.5) + 0.022 * (n3 - 0.5) - 0.5), crack = (1.0 - smoothstep(0.35 * wc, wc, c1)) * min(1.0, 0.003 / wc) * step(0.66, tone);
        col = mix(col, vec3(0.30, 0.29, 0.27) * (0.6 + 0.8 * n5), 0.35 * k4 * smoothstep(0.62, 0.74, n4) * (1.0 - uv.x));      // (its stones, where it is worn)
        // paint on it, worn through in the grain and where wheels go
        if (line) col = mix(col, albedo * (0.70 + 0.5 * n2), 0.92 * (1.0 - smoothstep(0.40, 0.56, uv.x + 0.55 * (n1 - 0.5) + 0.40 * (n3 - 0.5) + 0.30 * (n4 - 0.5))));
        float oil = line ? 0.0 : uv.x, mud = clamp(uv.y * 1.30 * smoothstep(0.24, 0.60, 0.40 * fl + 0.35 * n2 + 0.25 * n3 + 0.30 * uv.y), 0.0, 1.0);
        col = mix(col, vec3(0.118, 0.088, 0.058) * (0.7 + 0.6 * n2), 0.75 * mud);
        // oil: soaked in and dull, drips, wet in the middle of a patch
        float o = oil + 0.50 * (n1 - 0.5) + 0.42 * (n2 - 0.5) + 0.26 * (n3 - 0.5) + 0.20 * (big - 0.5), soaked = smoothstep(0.24, 0.62, o), wet = smoothstep(0.80, 0.86, o);
        float drip = smoothstep(0.66, 0.80, n3 + 0.30 * (n4 - 0.5) + 0.55 * (n1 - 0.62)) * smoothstep(0.10, 0.40, oil);          // (drops, in the places where something stood)
        soaked = max(soaked, 0.70 * drip);
        col *= mix(vec3(1.0), vec3(0.30, 0.275, 0.25), soaked);
        col = mix(col, vec3(0.012, 0.011, 0.010), 0.85 * wet);
        col = mix(col, vec3(0.030, 0.027, 0.022), 0.80 * clamp(joint + crack + 0.6 * chipped, 0.0, 1.0) * (1.0 - wet));
        rough = mix(mix(0.90, 0.60, soaked), 0.08, wet);
        tilt = 0.22 * grain * (1.0 - 0.6 * soaked) * (1.0 - wet);
    }
    N = normalize(N + tilt);
    albedo = clamp(col, vec3(0.006), vec3(0.80));
    g_kit_rm = vec2(clamp(rough, 0.05, 0.97), 0.0);
}
#endif
