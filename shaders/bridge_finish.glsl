// THE INTERCHANGE'S CONCRETE AND GALVANISED STEEL (2026-12-22; cube.frag, after nuke_finish.glsl). A mesh part asks for
// one by its texture index (places/flyover_kit.h, which also makes the uv):
//   -71  CAST CONCRETE. uv = (metres along the road, class * 100 + metres below the edge the rain runs off). Classes:
//          0 a retaining wall or abutment (precast panels, tie holes)   1 a barrier's outer face and the deck's edge
//          2 a pier (formwork rings)   3 beams and soffit (dry, sooty)  4 a barrier's road face (tyre scuffs, road dirt)
//        Colour from the place in the world: tone of each pour, runs of dirt from the top edge, pinholes, joints.
//   -72  GALVANISED STEEL: spangle, white bloom, dull.
// Every pattern fades out before it is finer than a pixel: nothing here may shimmer.
// Out: the colour and the normal in place; g_kit_rm (gse_kit.glsl: roughness, metal).
#ifndef VIBE_BRIDGE_FINISH_GLSL
#define VIBE_BRIDGE_FINISH_GLSL

bool bf_any(int i) { return i == -71 || i == -72; }

// The grain (2026-12-29): a scan of a cast wall - pinholes, the boards' marks, the cement's skin -, without its stains, mean kBfMean
// (tools/textures/make_cast_scan.py). Each panel or pour has its own piece of it, so nothing comes back along a wall.
const int   kBfScan = 95;             // (vk_engine.h kTexCast)
const float kBfTile = 2.4, kBfMean = 0.35;

// How much of a pixel `foot` metres wide a dark line of half width hw covers, d metres from its middle.
float bf_line(float d, float hw, float foot) {
    float w = max(hw, 0.5 * foot);
    return (1.0 - smoothstep(w, w + 0.5 * foot + 0.002, d)) * min(1.0, hw / w);
}

void bf_surface(int idx, vec3 wp, vec2 uv, inout vec3 N, inout vec3 albedo) {
    float foot = max(length(dFdx(wp)), length(dFdy(wp)));
    vec2  gx = dFdx(uv) / kBfTile, gy = dFdy(uv) / kBfTile;
    float k_grain = 1.0 - smoothstep(0.002, 0.010, foot), k_fine = 1.0 - smoothstep(0.02, 0.10, foot);
    if (idx == -72) {
        float spangle = mix(0.5, kit_n3(wp * 55.0), k_grain), bloom = smoothstep(0.50, 0.85, mix(0.5, kit_n3(wp * 7.0), k_fine));
        albedo *= 0.88 + 0.24 * spangle;
        albedo = mix(albedo, vec3(0.50, 0.51, 0.51), 0.35 * bloom);
        g_kit_rm = vec2(0.50 + 0.10 * spangle + 0.16 * bloom, 1.0);
        return;
    }
    int   cls = int(floor((uv.y + 1.0) / 100.0));
    float d = max(uv.y - 100.0 * float(cls), 0.0), s = uv.x;
    float upright = smoothstep(0.35, 0.75, 1.0 - abs(N.y));
    float broad = kit_n3(wp * 0.21), mid = kit_n3(wp * 0.93), fine = mix(0.5, kit_n3(wp * 6.1), k_fine);
    vec3  col = albedo * (1.0 + 0.24 * (broad - 0.5) + 0.20 * (mid - 0.5) + 0.12 * (fine - 0.5));

    // joints, and the tone of what lies between them
    float jd = 1e3, tone = 0.5, hole = 0.0;
    if (cls == 0) {
        float row = floor(d / 1.5), x = s / 3.0 + 0.5 * mod(row, 2.0), fx = fract(x), fy = fract(d / 1.5);
        jd = min(min(fx, 1.0 - fx) * 3.0, min(fy, 1.0 - fy) * 1.5);
        tone = mf_hash(vec2(floor(x), row) + 3.3);
        vec2 q = vec2((abs(fx - 0.5) - 0.25) * 3.0, (abs(fy - 0.5) - 0.25) * 1.5);
        hole = 1.0 - smoothstep(0.014, 0.014 + foot + 0.002, length(q));
        hole *= 1.0 - smoothstep(0.012, 0.03, foot);
    } else if (cls == 1 || cls == 4) {
        float fx = fract(s / 4.0);
        jd = min(fx, 1.0 - fx) * 4.0;
        tone = mf_hash(vec2(floor(s / 4.0), 7.0));
    } else if (cls == 2) {
        float fy = fract(d / 2.4);
        jd = min(fy, 1.0 - fy) * 2.4 + 0.004;
        tone = mf_hash(vec2(floor(d / 2.4), floor(wp.x / 9.0)));
    } else {
        tone = mf_hash(vec2(floor(s / 12.0), 2.0));
    }
    col *= 0.94 + 0.12 * tone;
    if (cls == 1 || cls == 0) col *= mix(1.0, 0.60, smoothstep(0.25, 0.7, N.y));      // (dirt lies on every ledge: clean, the string course was a white line in the sun)
    float joint = bf_line(jd, 0.007, foot);

    // the rain: runs down from the top edge, longest where the water gathers; a dark lip under the edge
    if (cls != 3) {
        float n1 = mf_noise(vec2(s * 1.7 + 1.3 * mid, d * 0.22 + 4.0)), n2 = mix(0.5, mf_noise(vec2(s * 11.0 + 2.0 * mid, d * 0.4 + 9.0)), k_fine);
        float run = smoothstep(0.46, 0.80, 0.62 * n1 + 0.38 * n2) * exp(-d / (0.7 + 3.2 * broad)) * upright;
        col = mix(col, col * vec3(0.46, 0.44, 0.40), 0.60 * run);
        col *= 1.0 - 0.28 * exp(-d / 0.09) * upright;
        // (and what seeps out at a joint: pale lime in places, a little green where it stays damp)
        float seep = exp(-jd / 0.10) * smoothstep(0.52, 0.74, mid) * upright;
        col = mix(col, vec3(0.56, 0.55, 0.51), 0.30 * seep);
        float damp = cls == 0 || cls == 2 ? smoothstep(0.50, 0.78, broad) * smoothstep(0.8, 3.5, d) * upright : 0.0;
        col = mix(col, col * vec3(0.74, 0.80, 0.62), 0.55 * damp * (0.5 + 0.5 * fine));
    } else {
        col *= mix(0.94, 0.80, smoothstep(0.35, 0.95, -N.y)) * (0.92 + 0.16 * smoothstep(0.35, 0.7, mid));
    }
    if (cls == 4) {
        // the road's dirt thrown up from the toe; black rubber where a wheel has rubbed along
        float low = smoothstep(0.35, 0.85, d);
        col = mix(col, col * vec3(0.56, 0.53, 0.48), 0.62 * low);
        float patches = smoothstep(0.58, 0.74, mf_noise(vec2(s * 0.13, 5.0)));
        float rub = smoothstep(0.62, 0.80, mf_noise(vec2(s * 0.5, d * 24.0))) * smoothstep(0.30, 0.45, d) * (1.0 - smoothstep(0.72, 0.84, d));
        col = mix(col, vec3(0.055), 0.60 * rub * patches * k_fine);
    }
    if (cls == 1 || cls == 4) {
        // (rust that weeps from a rail post's bolts: the posts stand every two metres)
        float px = abs(fract(s * 0.5 + 0.5) - 0.5) * 2.0, some = step(0.62, mf_hash(vec2(floor(s * 0.5 + 0.5), 11.0)));
        col = mix(col, vec3(0.24, 0.13, 0.065), 0.45 * some * exp(-px * px / 0.0016) * exp(-d / 0.16) * k_fine);
    }
    vec2 g = vec2(s, d) / kBfTile + vec2(tone * 7.31, tone * 23.7);
    col *= pow(textureGrad(u_albedo[kBfScan], g, gx, gy).rgb / kBfMean, vec3(1.25));
    col *= 1.0 - 0.62 * max(joint, 0.85 * hole);
    vec2 slope = textureGrad(u_normal[kBfScan], g, gx, gy).xy * 2.0 - 1.0;
    vec3 T = normalize(abs(N.y) < 0.9 ? vec3(-N.z, 0.0, N.x) : vec3(1.0, 0.0, 0.0));
    N = normalize(N + 3.0 * k_grain * (T * slope.x + cross(N, T) * slope.y));
    albedo = clamp(col, vec3(0.02), vec3(0.85));
    g_kit_rm = vec2(clamp(0.88 - 0.10 * (tone - 0.5), 0.7, 0.95), 0.0);
}
#endif
