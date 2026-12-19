// THE POWER STATION'S WEATHERING (2026-12-19, agent "nuclear"; cube.frag, after skin_finish.glsl): large surfaces
// textured with the station's concrete (texture slot 63) or steel cladding (64) - the cooling towers' shells, the domes,
// the halls - repeat their 4 m / 2 m tiles over a hundred metres and read flat from afar. This varies them in WORLD space,
// so no two places of a wall are alike and nothing repeats with the tile:
//   - blotches of 8 - 40 m (darker / lighter pours, cleaner panels);
//   - streaks running DOWN walls (across: the horizontal position along the wall; along: height), dirtier lower down;
//   - concrete: pale efflorescence runs; steel: rust bleed under its fixings.
// Colour only (no new material id: lv_lit_material is untouched). Free of texture reads: four value-noise taps.
#ifndef VIBE_NUKE_FINISH_GLSL
#define VIBE_NUKE_FINISH_GLSL

bool nk_any(int i) { return i == 63 || i == 64; }

void nk_surface(int idx, vec3 wp, vec3 N, inout vec3 albedo) {
    float vert = 1.0 - abs(N.y);
    vec2 t = normalize(vec2(-N.z, N.x) + vec2(1e-4, 0.0));
    float across = dot(wp.xz, t);
    float b = mf_noise(wp.xz * 0.045 + vec2(wp.y * 0.02, 0.0)) * 0.6 + mf_noise(wp.xz * 0.17 + vec2(0.0, wp.y * 0.09)) * 0.4;
    albedo *= mix(0.80, 1.10, b);
    float s = mf_noise(vec2(across * 1.3, wp.y * 0.035));
    float s2 = mf_noise(vec2(across * 0.35 + 7.0, wp.y * 0.11));
    float streak = smoothstep(0.55, 0.85, s) * (0.5 + 0.5 * s2);
    albedo = mix(albedo, albedo * vec3(0.60, 0.59, 0.56), streak * vert * 0.65);
    if (idx == 63) {
        float e = smoothstep(0.80, 0.96, mf_noise(vec2(across * 0.8 + 3.0, wp.y * 0.25)));
        albedo = mix(albedo, vec3(0.80, 0.79, 0.75), e * vert * 0.30);
    } else {
        float r = smoothstep(0.72, 0.92, mf_noise(vec2(across * 2.6 + 11.0, wp.y * 0.30)));
        albedo = mix(albedo, albedo * vec3(1.05, 0.60, 0.36), r * vert * 0.45);
    }
}

#endif
