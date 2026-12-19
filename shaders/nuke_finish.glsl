// Power station concrete and cladding. Keep the aggregate, joints and ribs
// at their authored scale. Replace the repeating broad stains with a
// continuous field shared by curved shells and their different mesh LODs.
#ifndef VIBE_NUKE_FINISH_GLSL
#define VIBE_NUKE_FINISH_GLSL

bool nk_any(int i) { return i == 63 || i == 64; }

vec3 nk_detail(int idx, vec2 uv, float footprint, vec3 base) {
    // Separate the fine detail from the colour of the underlying tile.
    // Fade as the pixel grows to cover the detail, before the mips alias.
    vec3 mean = textureLod(u_albedo[idx], vec2(0.5), 10.0).rgb;
    float width = idx == 63 ? 0.045 : 0.095;
    float detail = 1.0 - smoothstep(0.002, width, footprint);
    if (detail <= 0.0) return mean;
    vec3 local = textureLod(u_albedo[idx], uv, idx == 63 ? 5.0 : 6.5).rgb;
    float retain = idx == 63 ? 0.12 : 0.30;
    return max(vec3(0.0), mean + detail * (base - mix(local, mean, retain)));
}

void nk_surface(int idx, vec3 wp, vec3 N, inout vec3 albedo) {
    // A tangent reconstructed from the normal moves around a round
    // tower. Use fixed metric coordinates with no angular seam instead.
    vec3 p = wp - vec3(1705.0, 30.0, -3760.0);
    float broad = rk_vnoise(p * 0.037);
    vec3 q = p + (broad - 0.5) * vec3(4.5, 1.8, -3.2);
    float patchTone = rk_vnoise(q * vec3(0.17, 0.21, 0.17) + 8.3);
    float fine = rk_vnoise(q * vec3(0.81, 0.57, 0.81) + 19.2);
    float facade = 1.0 - smoothstep(0.55, 0.97, abs(N.y));
    float damp = facade * smoothstep(0.52, 0.90, 0.60 * patchTone + 0.40 * fine);
    float tone = (broad - 0.5)*0.20 + (patchTone - 0.5)*0.13 + (fine - 0.5)*0.055;
    if (idx == 63) {
        float splash = 1.0 - smoothstep(0.2, 2.8 + patchTone, p.y);
        albedo *= (0.965 + tone) * mix(vec3(1),vec3(0.87,0.87,0.84),damp + 0.45*splash*facade);
    } else {
        albedo *= (0.98 + 0.55*tone) * mix(vec3(1),vec3(0.98,0.91,0.86),damp);
    }
}

#endif
