// THE OLD CABIN'S FINISHES (2026-12-24; the owner: "make high quality textures and shaders"): cube.frag, after gse_kit.glsl.
// A mesh part asks for one by its texture index (levels/city/places/old_shed/place.pkg; tools/shed/make_shed.py):
//   -80  BOARDS THAT STOOD OUTSIDE: silver, dark and damp at their foot, lichen, checks, knots, the black stain under each nail.
//   -81  WOOD INDOORS: its own warm colour, the saw's marks, dust on what looks up, worn smooth where hands go.
//   -82  SHEET IRON GONE TO RUST: the tint is what is left of its zinc or paint.   -83  FORGED AND CAST IRON: tools, the stove.
//   -84  THE PRINTED SHEET (tools/shed/sheet.py; two layers of binding 68): the uv is the place on it; colour = tint * sheet / 0.25.
//   -85  WOVEN CLOTH: threads, wear.   -86  ENAMEL: a hard gloss, chipped to black iron.
// The mesh gives uv in METRES, u along the grain (from a board's foot; from a roof sheet's ridge). Each piece of wood or iron
// has a number k of its own: u = 8 k + metres, v = 4 k + metres from its middle line - so no two share a pattern, and a nail's
// stain sits at its nail (an even k is a nailed board: make_shed.py NAILS). Nothing here goes by the place in the world but
// broad blotches: 2.5 km from the origin a position steps by a quarter of a millimetre.
// Every pattern fades out before it is finer than a pixel. Out: colour and normal in place; g_kit_rm (roughness, metal).
#ifndef VIBE_CABIN_FINISH_GLSL
#define VIBE_CABIN_FINISH_GLSL

bool cb_any(int i) { return i <= -80 && i >= -86; }

float cb_n(vec2 p) { return mf_noise(p); }
float cb_fbm(vec2 p) { return 0.55 * mf_noise(p) + 0.29 * mf_noise(p * 2.13 + 5.2) + 0.16 * mf_noise(p * 4.41 + 1.7); }

// Fibres: noise drawn out along x, every row of it beginning somewhere else - in a plain lattice all rows end on one line across the board.
float cb_fib(vec2 p) {
    float j = floor(p.y), f = p.y - j; f = f * f * (3.0 - 2.0 * f);
    vec2  o = 37.0 * fract(sin(vec2(j, j + 1.0) * 12.9898) * 43758.5453), x = p.x + o, i = floor(x), t = x - i; t = t * t * (3.0 - 2.0 * t);
    vec2  a = vec2(mf_hash(vec2(i.x, j)), mf_hash(vec2(i.y, j + 1.0))), b = vec2(mf_hash(vec2(i.x + 1.0, j)), mf_hash(vec2(i.y + 1.0, j + 1.0)));
    vec2  r = mix(a, b, t);
    return mix(r.x, r.y, f);
}

// The normal bent by a height (metres) that varies over the screen; `lim` caps the slope.
void cb_bump(float h, vec3 sx, vec3 sy, float lim, inout vec3 N) {
    vec3 r1 = cross(sy, N), r2 = cross(N, sx); float det = dot(sx, r1);
    vec3 g = sign(det) * (dFdx(h) * r1 + dFdy(h) * r2);
    float m = abs(det) * lim, l = length(g); if (l > m) g *= m / max(l, 1e-12);
    N = normalize(abs(det) * N - g + 1e-9 * N);
}

void cb_surface(int idx, vec3 wp, vec2 uv, inout vec3 N, inout vec3 albedo) {
    vec3  sx = dFdx(wp), sy = dFdy(wp);
    float foot = max(length(sx), length(sy));
    if (idx == -84) {
        if (textureSize(u_kit, 0).z < 6) { g_kit_rm = vec2(0.8, 0.0); return; }
        vec4 c = texture(u_kit, vec3(uv, 4.0)), n = texture(u_kit, vec3(uv, 5.0));
        albedo = clamp(albedo * 4.0 * pow(c.rgb, vec3(2.2)) * n.a, vec3(0.004), vec3(0.85));
        g_kit_rm = vec2(clamp(c.a, 0.05, 1.0), 0.0);
        vec2 ux = dFdx(uv), uy = dFdy(uv);
        vec3 tu = sx * uy.y - sy * ux.y, tv = sy * ux.x - sx * uy.x;
        tu -= N * dot(tu, N); tv -= N * dot(tv, N);
        float lu = length(tu), lv = length(tv);
        if (lu > 1e-12 && lv > 1e-12) {
            vec2 d = (n.xy - 0.5) * 2.0;
            N = normalize(N + (tu / lu * d.x + tv / lv * d.y) * ((ux.x * uy.y - ux.y * uy.x) < 0.0 ? -1.0 : 1.0));
        }
        return;
    }
    float k = floor(uv.y / 4.0 + 0.5), v = uv.y - 4.0 * k, u = uv.x - 8.0 * k;
    vec2  p = vec2(u + 3.17 * mod(k, 13.0), v + 0.73 * mod(k, 17.0)), h = fract(sin(vec2(k * 12.9898, k * 78.233)) * 43758.5453);
    float up = smoothstep(0.35, 0.92, N.y), broad = kit_n3(wp * 0.9), lum = dot(albedo, vec3(0.30, 0.59, 0.11));
    float k1 = 1.0 - smoothstep(0.0004, 0.0018, foot), k2 = 1.0 - smoothstep(0.0012, 0.006, foot), k3 = 1.0 - smoothstep(0.005, 0.022, foot);
    vec3  col = albedo;

    if (idx == -80 || idx == -81) {
        bool  outside = idx == -80;
        // knots, one in every few cells of 0.55 m by 0.10 m; the grain runs round them
        vec2  q = p * vec2(1.8, 9.5), cell = floor(q), kh = fract(sin(vec2(dot(cell, vec2(127.1, 311.7)), dot(cell, vec2(269.5, 183.3)))) * 43758.5453);
        vec2  kd = (fract(q) - 0.28 - 0.44 * kh) / vec2(1.8, 9.5);
        float kr = 0.007 + 0.011 * kh.x, r = length(kd * vec2(0.55, 1.0)) / kr, has = kh.y < 0.34 ? 1.0 : 0.0;
        vec2  ke = min(fract(q), 1.0 - fract(q));
        float bend = has * exp(-0.35 * r * r) * kd.y * 0.75 * smoothstep(0.0, 0.12, ke.x) * smoothstep(0.0, 0.10, ke.y);
        // growth bands: cathedral figure in the middle of a flat-sawn board, straight at its edges
        // (sines, not lattice noise: the bands bent by a lattice step at its lines)
        float wander = 0.5 + 0.26 * sin(1.9 * u + 40.0 * h.x + 5.0 * v) + 0.09 * sin(4.3 * u + 40.0 * h.y - 13.0 * v) + 0.030 * sin(10.7 * u + 70.0 * h.x + 29.0 * v) + 0.012 * sin(23.0 * u + 90.0 * h.y - 47.0 * v);
        float ph = (p.y - bend) * (24.0 + 40.0 * h.x) + 6.0 * wander;
        float late = fract(ph); late = smoothstep(0.0, 0.72, late) * (1.0 - smoothstep(0.80, 1.0, late));
        late = mix(0.36, late, k3);
        float fibre = mix(0.5, cb_fib(vec2(p.x * 13.0, (p.y - bend) * 620.0)), k1), fib2 = mix(0.5, cb_fib(vec2(p.x * 5.0 + 3.0, (p.y - bend) * 210.0)), k2);
        // checks along the grain, longest from the ends
        float c0 = abs(cb_fib(vec2(p.x * 1.1, (p.y - bend) * 26.0 + 7.0)) - 0.5), cw = outside ? 0.022 : 0.010;
        float check = (1.0 - smoothstep(cw * 0.25, cw + 4.0 * foot, c0)) * smoothstep(0.60, 0.74, cb_n(vec2(p.x * 1.4 + 9.0, p.y * 9.0))) * k3;
        float knot = has * (1.0 - smoothstep(0.80, 1.08, r)) * k3, ring = has * smoothstep(0.7, 1.0, r) * (1.0 - smoothstep(1.0, 1.35, r)) * k3;
        float mid = cb_fbm(p * vec2(1.6, 5.5) + 11.0), rough;

        col *= 0.80 + 0.42 * h.y;
        col = mix(col, vec3(1.03, 1.0, 0.97) * lum, 0.35 * h.x * (outside ? 1.0 : 0.25));
        col *= mix(1.12, outside ? 0.76 : 0.74, late) * (0.90 + 0.20 * cb_fib(vec2(p.x * 0.8, (p.y - bend) * 34.0))) * mix(0.84, 1.14, fibre) * mix(0.90, 1.09, fib2) * (0.80 + 0.38 * mid);
        if (outside) {
            // the sun's silver, water marks, damp and algae at the foot, lichen
            float silver = smoothstep(0.30, 0.70, 0.6 * mid + 0.4 * wander);
            col = mix(col, vec3(1.02, 1.01, 0.98) * dot(col, vec3(0.30, 0.59, 0.11)) * 1.25, 0.70 * silver);
            float damp = (k > 0.5 ? smoothstep(0.55, -0.05, u + 0.35 * (mid - 0.5)) : 0.0);
            col *= mix(vec3(1.0), vec3(0.50, 0.46, 0.40), 0.75 * damp);
            col = mix(col, vec3(0.060, 0.072, 0.034), 0.55 * damp * smoothstep(0.42, 0.62, cb_fbm(p * 21.0)));
            float li = smoothstep(0.655, 0.70, cb_fbm(p * vec2(13.0, 15.0) + 4.0) * 0.6 + 0.4 * broad) * k3;
            col = mix(col, mix(vec3(0.30, 0.33, 0.25), vec3(0.42, 0.34, 0.12), step(0.66, h.x)) * (0.75 + 0.5 * cb_n(p * 240.0)), 0.8 * li);
            rough = 0.88 + 0.06 * li - 0.08 * damp;
        } else {
            // the saw's strokes across the grain, dust, hands
            float saw = mix(0.5, cb_n(vec2((p.x + 0.12 * p.y) * 330.0, p.y * 6.0)), k2) * smoothstep(0.40, 0.60, cb_n(p * vec2(2.1, 3.0) + 21.0));
            col *= 0.95 + 0.11 * saw;
            float dust = up * (0.22 + 0.55 * smoothstep(0.35, 0.70, mid));
            float worn = smoothstep(0.56, 0.74, cb_n(p * vec2(1.3, 4.0) + 31.0));
            col = mix(col, vec3(0.185, 0.165, 0.135), 0.55 * dust * (1.0 - 0.6 * worn));
            float spill = smoothstep(0.62, 0.78, cb_fbm(p * vec2(5.0, 6.5) + 2.0)) * up;      // (what was put down wet: ringed, dark)
            col *= 1.0 - 0.34 * spill;
            rough = 0.80 + 0.14 * dust - 0.26 * worn * (1.0 - dust) - 0.10 * late;
        }
        col = mix(col, col * vec3(0.34, 0.25, 0.19) * (0.8 + 0.4 * sin(r * 11.0)), 0.85 * knot);
        col *= 1.0 - 0.45 * ring;
        // iron and oak make ink: black round a nail, running down from it
        if (mod(k, 2.0) < 0.5 && k > 0.5) {
            float a = u - 0.09 - 0.92 * floor((u - 0.09) / 0.92 + 0.08), b = abs(abs(v) - 0.045);
            float halo = exp(-(a * a + b * b) / 0.00016), tear = a < 0.0 && a > -0.074 ? exp(-b * b / 0.000020) * (1.0 + a / 0.074) : 0.0;
            float along = smoothstep(0.0, 0.004, a) * exp(-a * 26.0) * exp(-b * b / 0.000012);
            col = mix(col, vec3(0.035, 0.024, 0.018), 0.80 * clamp(halo + (outside ? 0.9 * tear : 0.25 * tear) + 0.4 * along, 0.0, 1.0) * k3);
        }
        col = mix(col, col * 0.12, check);
        float relief = (outside ? 0.00045 : 0.00009) * late * k3 + (outside ? 0.00030 : 0.00012) * fibre * k1 + 0.00018 * fib2 * k2 - 0.0026 * check + 0.0005 * knot;
        cb_bump(relief, sx, sy, outside ? 0.65 : 0.45, N);
        albedo = clamp(col, vec3(0.006), vec3(0.75));
        g_kit_rm = vec2(clamp(rough + 0.10 * check, 0.30, 0.97), 0.0);
        return;
    }
    if (idx == -82) {
        // rust starts at the edges, the laps and the nail holes, and runs down the slope
        float run = 0.6 * cb_fib(vec2(p.x * 1.3, p.y * 22.0)) + 0.4 * cb_fib(vec2(p.x * 2.9 + 3.0, p.y * 61.0)), blot = cb_fbm(p * vec2(3.1, 4.3) + 13.0), fine = mix(0.5, cb_n(p * 190.0), k2), grit = mix(0.5, cb_n(p * 620.0), k1);
        float r = 0.46 * blot + 0.34 * run + 0.20 * broad + 0.22 * (h.x - 0.35) + 0.07 * (fine - 0.5);
        if (k > 0.5) r += 0.13 * smoothstep(0.22, 0.0, u) + 0.10 * smoothstep(0.55, 0.95, fract(u / 1.3)) * run;
        float light = smoothstep(0.37, 0.47, r), deep = smoothstep(0.50, 0.63, r), flake = smoothstep(0.62, 0.66, r + 0.10 * (fine - 0.5));
        vec3  rust = mix(vec3(0.335, 0.135, 0.046), vec3(0.128, 0.050, 0.028), deep) * (0.72 + 0.56 * fine) * (0.86 + 0.28 * grit);
        rust = mix(rust, vec3(0.060, 0.034, 0.026), 0.8 * flake);
        col *= (0.78 + 0.40 * blot) * (0.92 + 0.16 * fine);
        col = mix(col, col * vec3(0.80, 0.62, 0.47), 0.7 * smoothstep(0.30, 0.42, r));      // (a brown bloom before the rust)
        col = mix(col, rust, light);
        cb_bump(0.00016 * fine * k2 * light + 0.00007 * grit * k1 * light - 0.0004 * flake * k3, sx, sy, 0.5, N);
        albedo = clamp(col, vec3(0.006), vec3(0.75));
        g_kit_rm = vec2(clamp(mix(0.44 + 0.16 * blot, 0.90, light), 0.2, 0.97), 0.0);      // (no metal: what is left of the zinc is a dull grey crust, and a metal in a dark room is black)
        return;
    }
    if (idx == -83) {
        float blot = cb_fbm(p * vec2(11.0, 17.0)), fine = mix(0.5, cb_n(p * 260.0), k2), grit = mix(0.5, cb_n(p * 900.0), k1);
        float pit = smoothstep(0.72, 0.84, mix(0.5, cb_n(p * 330.0 + 9.0), k2)) * smoothstep(0.42, 0.6, blot), bloom = smoothstep(0.50, 0.68, 0.7 * blot + 0.3 * broad);
        col *= (0.74 + 0.40 * blot) * (0.86 + 0.28 * grit);
        col = mix(col, vec3(0.150, 0.068, 0.034) * (0.7 + 0.6 * fine), 0.62 * bloom);
        col = mix(col, vec3(0.165, 0.150, 0.125), 0.40 * up * smoothstep(0.40, 0.70, cb_fbm(p * 6.0 + 3.0)));       // dust
        cb_bump(0.00010 * fine * k2 + 0.00004 * grit * k1 - 0.0003 * pit, sx, sy, 0.45, N);
        albedo = clamp(col, vec3(0.006), vec3(0.75));
        g_kit_rm = vec2(clamp(0.42 + 0.34 * bloom + 0.14 * grit + 0.12 * up, 0.25, 0.97), 0.0);      // (as above: under its bloom of rust and grease)
        return;
    }
    if (idx == -85) {
        float warp = sin(6.2832 * p.x * 520.0), weft = sin(6.2832 * p.y * 520.0), th = mix(0.5, 0.5 + 0.25 * (warp * step(0.0, weft * warp) + weft), k1);
        float slub = mix(0.5, cb_n(p * vec2(16.0, 420.0)) * 0.5 + cb_n(p * vec2(420.0, 16.0)) * 0.5, k2), blot = cb_fbm(p * 4.6 + 2.0);
        col *= (0.72 + 0.50 * th) * (0.80 + 0.40 * slub) * (0.76 + 0.44 * blot);
        col = mix(col, vec3(0.92, 0.88, 0.80) * dot(col, vec3(0.30, 0.59, 0.11)) * 1.1, 0.30 * blot);
        col = mix(col, vec3(0.19, 0.17, 0.14), 0.20 * up);
        cb_bump(0.00016 * th * k1 + 0.0002 * slub * k2, sx, sy, 0.5, N);
        albedo = clamp(col, vec3(0.006), vec3(0.80));
        g_kit_rm = vec2(0.95, 0.0);
        return;
    }
    // -86 enamel
    float blot = cb_fbm(p * 9.0), chipn = cb_fbm(p * vec2(26.0, 31.0) + 4.0), chip = smoothstep(0.765, 0.775, chipn + 0.10 * (h.x - 0.5)) * k3, rim = smoothstep(0.735, 0.765, chipn + 0.10 * (h.x - 0.5)) * k3;
    col *= 0.90 + 0.14 * blot;
    col = mix(col, col * vec3(0.72, 0.60, 0.44), 0.55 * smoothstep(0.52, 0.75, cb_fbm(p * vec2(6.0, 3.0) + 17.0)));       // years of tea and smoke
    col = mix(col, vec3(0.22, 0.10, 0.05), 0.7 * rim);
    col = mix(col, vec3(0.022, 0.019, 0.018), chip);
    cb_bump(-0.0004 * chip, sx, sy, 0.6, N);
    albedo = clamp(col, vec3(0.006), vec3(0.82));
    g_kit_rm = vec2(mix(0.16 + 0.22 * blot + 0.25 * up, 0.80, rim), 0.0);
}
#endif
