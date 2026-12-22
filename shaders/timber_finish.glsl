// WEATHERED TIMBER (2026-12-22; the owner: "make the pier much higher quality. textures, wear"): cube.frag, texture index -77.
// Boards, beams and piles that have stood by the sea for years. The mesh gives uv in METRES, u along the grain (beach_lib.py
// `along`), so no picture is stretched or repeated: growth bands with the fibre standing proud, checks (long cracks), knots,
// the sun's silver on what looks up, blotches where water stood, salt, green growth low down and in the shade, wood dark and
// wet at the water. Every pattern fades out before it is finer than a pixel: nothing here may shimmer.
#ifndef VIBE_TIMBER_FINISH_GLSL
#define VIBE_TIMBER_FINISH_GLSL
const float TF_SEA = 19.9;        // (the sea's mean level at home, where every such timber stands)

bool tf_any(int i) { return i == -77; }

void tf_surface(vec3 wp, vec2 uv, inout vec3 N, inout vec3 albedo) {
    vec3  sx = dFdx(wp), sy = dFdy(wp);
    float foot = max(length(sx), length(sy));
    float k_fibre = 1.0 - smoothstep(0.0007, 0.0035, foot), k_band = 1.0 - smoothstep(0.004, 0.020, foot), k_check = 1.0 - smoothstep(0.006, 0.030, foot);
    float up = smoothstep(0.35, 0.92, N.y), broad = kit_n3(wp * 0.8), mid = kit_n3(wp * 3.7);
    // each length of wood has its own stretch of grain: what it is cut from changes over a third of a metre across it
    float wander = kit_n3(vec3(uv.x * 0.55, uv.y * 3.1, 1.7));
    float bands = 0.5 + 0.5 * sin(6.2832 * (uv.y * 34.0 + 3.4 * wander + 0.6 * kit_n3(vec3(uv.x * 2.3, uv.y * 9.0, 4.1))));
    bands = mix(0.5, bands * bands * (3.0 - 2.0 * bands), k_band);
    float fibre = mix(0.5, kit_n3(vec3(uv.x * 11.0, uv.y * 270.0, 2.0)), k_fibre);
    // checks: where a slow noise drawn out along the grain crosses its middle, only in places
    float c = abs(kit_n3(vec3(uv.x * 0.9, uv.y * 15.0, 7.0)) - 0.5);
    float check = (1.0 - smoothstep(0.006, 0.030 + 2.0 * foot, c)) * smoothstep(0.46, 0.62, kit_n3(vec3(uv.x * 0.8 + 9.0, uv.y * 5.0, 2.5))) * k_check;
    // knots: one in every few cells of 0.9 m by 0.13 m, a dark eye with its rings
    vec2  q = uv * vec2(1.1, 7.6), cell = floor(q), h = fract(sin(vec2(dot(cell, vec2(127.1, 311.7)), dot(cell, vec2(269.5, 183.3)))) * 43758.5453);
    vec2  d = (fract(q) - 0.25 - 0.5 * h) / vec2(1.1, 7.6);
    float r = length(d * vec2(0.62, 1.0)) / (0.010 + 0.010 * h.x), knot = h.y < 0.30 ? (1.0 - smoothstep(0.75, 1.15, r)) * k_band : 0.0;

    vec3  col = albedo * (0.78 + 0.34 * broad) * (0.90 + 0.20 * mid);
    float grey = dot(col, vec3(0.30, 0.59, 0.11));
    col = mix(col, vec3(1.05, 1.03, 0.98) * grey * 1.18, 0.25 + 0.50 * up * smoothstep(0.25, 0.65, 0.6 * broad + 0.4 * wander));
    col *= mix(0.74, 1.10, bands) * mix(0.86, 1.12, fibre);
    col = mix(col, col * vec3(0.36, 0.28, 0.22), knot * (0.65 + 0.35 * sin(r * 14.0)));
    // where water stood: dark, edged blotches; a little salt on the dry wood round them
    float stood = smoothstep(0.52, 0.66, 0.65 * kit_n3(wp * 1.7 + 11.0) + 0.35 * mid);
    col *= 1.0 - 0.34 * stood;
    col = mix(col, vec3(0.52, 0.52, 0.49), 0.22 * up * smoothstep(0.66, 0.80, mix(0.5, kit_n3(wp * 6.3 + 3.0), k_check)) * (1.0 - stood));
    // green in the shade and low down, dark and wet at the water
    float over = wp.y - TF_SEA;
    float green = smoothstep(2.4, 0.2, over) * (0.08 + 0.92 * (1.0 - up)) * smoothstep(0.34, 0.62, 0.6 * mid + 0.4 * broad);
    col = mix(col, vec3(0.052, 0.074, 0.030) * (0.7 + 0.7 * fibre), 0.62 * green);
    float wet = smoothstep(0.85, 0.25, over + 0.35 * (mid - 0.5));
    col *= mix(vec3(1.0), vec3(0.50, 0.47, 0.44), wet);
    col = mix(col, col * 0.16, check);

    float relief = 0.0007 * bands * k_band + 0.00035 * fibre * k_fibre - 0.0030 * check - 0.0006 * knot;
    vec3  r1 = cross(sy, N), r2 = cross(N, sx); float det = dot(sx, r1);
    vec3  g = sign(det) * (dFdx(relief) * r1 + dFdy(relief) * r2);
    float lim = abs(det) * 0.55, gl = length(g); if (gl > lim) g *= lim / max(gl, 1e-9);
    N = normalize(abs(det) * N - g + 1e-9 * N);
    albedo = clamp(col, vec3(0.006), vec3(0.80));
    g_kit_rm = vec2(clamp(mix(0.84 - 0.10 * bands + 0.08 * check - 0.14 * stood * up, 0.34, wet), 0.25, 0.97), 0.0);
}
#endif
