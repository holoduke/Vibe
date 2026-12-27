// THE SERVICE STATION'S FINISHES (2026-12-22; cube.frag, before bridge_finish.glsl). A mesh part asks for one by its texture
// index (levels/city/places/service_station/place.pkg, the f_* materials; tools/gasstation/forecourt_kit.py):
//   -73  PAINTED STEEL that stands outdoors: orange peel, chalked where the sun lies on it, dust low down and on ledges,
//        thin runs, small chips with rust.   -74  MOULDED PLASTIC: a fine grain, scuffs.   -75  CLOTH: weave, faded.
//   -76  FORECOURT CONCRETE: trowelled, blotched, tyre-polished.   -79  UPHOLSTERY: a boat's coated vinyl, satin, with a leather grain.
// `wp`: the place the pattern is laid by - the world's, or the part's own metres on something that moves (cube.frag: a boat).
// Every pattern fades out before it is finer than a pixel: nothing here may shimmer.
// Out: the colour and the normal in place; g_kit_rm (gse_kit.glsl: roughness, metal).
#ifndef VIBE_FORECOURT_FINISH_GLSL
#define VIBE_FORECOURT_FINISH_GLSL

bool ff_any(int i) { return (i <= -73 && i >= -76) || i == -79; }

void ff_surface(int idx, vec3 wp, inout vec3 N, inout vec3 albedo) {
    float foot = max(length(dFdx(wp)), length(dFdy(wp)));
    float k_grain = 1.0 - smoothstep(0.0012, 0.006, foot), k_fine = 1.0 - smoothstep(0.012, 0.06, foot);
    float broad = kit_n3(wp * 0.9), mid = mix(0.5, kit_n3(wp * 5.3), k_fine), fine = mix(0.5, kit_n3(wp * 31.0), k_grain);
    vec3  col = albedo; float rough = 0.4;
    vec3  tilt = vec3(kit_n3(wp * 150.0), kit_n3(wp * 150.0 + 17.0), kit_n3(wp * 150.0 + 41.0)) - 0.5;
    float grey = dot(col, vec3(0.30, 0.59, 0.11));
    if (idx == -73) {
        float up = smoothstep(0.45, 0.95, N.y), side = 1.0 - abs(N.y);
        col = mix(col, vec3(grey) * 0.75 + 0.10, 0.10 * broad + 0.10 * up);
        col *= 0.95 + 0.10 * mid;
        float run = smoothstep(0.60, 0.82, mix(0.5, kit_n3(wp * vec3(19.0, 0.7, 19.0)), k_fine)) * side;
        col = mix(col, col * vec3(0.62, 0.58, 0.52), 0.32 * run);
        col = mix(col, vec3(0.20, 0.18, 0.15), up * (0.10 + 0.22 * smoothstep(0.45, 0.8, mid)));
        float chip = smoothstep(0.80, 0.84, 0.65 * mid + 0.35 * fine + 0.18 * broad) * k_grain;
        col = mix(col, vec3(0.17, 0.075, 0.035), 0.85 * chip);
        rough = 0.30 + 0.12 * broad + 0.20 * up + 0.10 * run + 0.35 * chip;
        tilt *= 0.05;
    } else if (idx == -74) {
        float scuff = smoothstep(0.62, 0.80, mix(0.5, kit_n3(wp * vec3(9.0, 46.0, 9.0)), k_fine));
        col = mix(col, vec3(grey) * 0.8 + 0.06, 0.14 * broad + 0.14 * scuff);
        col *= 0.94 + 0.12 * fine;
        rough = 0.52 + 0.14 * scuff; tilt *= 0.12;
    } else if (idx == -75) {
        col = mix(col, vec3(grey) * 0.7 + 0.16, 0.16 * broad + 0.08 * mid) * (0.90 + 0.20 * fine);
        rough = 0.95; tilt *= 0.22;
    } else if (idx == -79) {
        float pore = mix(0.5, kit_n3(wp * 420.0), k_grain);
        col *= (0.97 + 0.05 * broad) * (0.93 + 0.12 * pore);
        rough = 0.44 + 0.10 * pore + 0.05 * mid; tilt *= 0.14;
    } else {
        float polish = smoothstep(0.40, 0.75, broad);
        col *= (0.86 + 0.22 * broad) * (0.90 + 0.20 * mid) * (0.94 + 0.12 * fine);
        col = mix(col, col * vec3(0.55, 0.53, 0.50), 0.55 * smoothstep(0.55, 0.80, 0.6 * kit_n3(wp * 0.37 + 5.0) + 0.4 * mid));
        // (years of cars: rubber drawn out along the lanes - they run north-south - and drips, thick in places)
        float lane = smoothstep(0.50, 0.78, 0.65 * kit_n3(wp * vec3(1.9, 1.0, 0.11)) + 0.35 * mix(0.5, kit_n3(wp * vec3(9.0, 1.0, 0.45)), k_fine));
        float drip = smoothstep(0.66, 0.80, mix(0.4, kit_n3(wp * 4.1 + 9.0), k_fine)) * smoothstep(0.42, 0.68, kit_n3(wp * 0.55 + 21.0));
        col *= 1.0 - 0.34 * lane;
        col = mix(col, vec3(0.040, 0.037, 0.034), 0.62 * drip);
        rough = 0.86 - 0.16 * polish - 0.22 * drip; tilt *= 0.14;
    }
    N = normalize(N + k_grain * tilt);
    albedo = clamp(col, vec3(0.008), vec3(0.88));
    g_kit_rm = vec2(clamp(rough, 0.2, 0.97), 0.0);
}
#endif
