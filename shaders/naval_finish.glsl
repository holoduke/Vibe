// THE CARGO SHIP'S PAINT (texture slots 80 .. 87, vk_engine.h kTexShip; tools/harbor/make_ship_tex.py). The slots are drawn as
// every textured mesh; here comes what a repeating picture cannot give. The UVs are the ship's own metres - along her, and DOWN
// from the waterline on what stands (cargo_ship_kit.py) - so plates, welds, rust and the waterline's stain sail with her.
#ifndef VIBE_NAVAL_FINISH_GLSL
#define VIBE_NAVAL_FINISH_GLSL

bool ns_any(int i) { return i == 80 || i == 82 || i == 83; }

void ns_surface(int idx, vec2 p, inout vec3 N, inout vec3 albedo) {
    vec2  dx = dFdx(p), dy = dFdy(p);
    float foot  = max(length(dx), length(dy));
    float near  = 1.0 - smoothstep(0.010, 0.060, foot);
    float panel = 1.0 - smoothstep(0.16, 0.80, foot);
    float broad = rk_vnoise(vec3(p * vec2(0.11, 0.23), 3.1));
    float mid   = rk_vnoise(vec3(p * vec2(0.62, 0.90), 7.7));
    if (idx == 82) {                                   // the non-skid: worn and lighter where one walks, stained, damp in patches
        albedo *= 0.80 + 0.26 * broad + 0.18 * mid * panel;
        float rub = smoothstep(0.62, 0.86, 0.6 * mid + 0.4 * broad);
        albedo = mix(albedo, albedo * vec3(1.30, 1.25, 1.18), 0.55 * rub);
        g_kit_rm = vec2(mix(0.86, 0.70, rub), 0.0);
        return;
    }
    float h = -p.y;                                    // metres over the waterline she floats at
    bool  wall = abs(N.y) < 0.55;
    if (idx == 83) {                                   // under water: slime near the surface, scraped patches
        albedo *= 0.72 + 0.42 * broad;
        albedo = mix(albedo, vec3(0.045, 0.060, 0.030), wall ? 0.55 * smoothstep(-2.2, -0.3, h) * (0.35 + 0.65 * mid) : 0.0);
        g_kit_rm = vec2(0.72, 0.0);
        return;
    }
    // ---- grey paint over welded plates: strakes 2.35 m high, butts 7 m apart and staggered, frames every 0.7 m
    float row = floor((p.y + 40.0) / 2.35);
    vec2  size = vec2(7.0, 2.35), cell = vec2(p.x + 3.1 * mod(row, 2.0) + 1.3 * mod(row, 3.0) + 200.0, p.y + 40.0) / size;
    vec2  off = (fract(cell + 0.5) - 0.5) * size;
    float plate = fract(sin(dot(floor(cell), vec2(12.99, 78.23))) * 437.585);
    float bead = near * (1.0 - smoothstep(0.004, 0.022, min(abs(off.x), abs(off.y))));
    albedo *= 1.0 + panel * (0.085 * (plate - 0.5) + 0.16 * (broad - 0.5) + 0.09 * (mid - 0.5)) - 0.10 * bead;
    float rough = 0.50 + 0.12 * (mid - 0.5);
    if (wall) {
        vec3 along = normalize(cross(vec3(0.0, 1.0, 0.0), N)), up = cross(N, along);
        vec2 bend = vec2(sin(p.x * 8.976), sin(p.y * 5.347)) * vec2(0.0095, 0.0055) * panel;      // (the plating sinks a little between its frames)
        bend += sign(off) * 0.20 * near * (1.0 - smoothstep(vec2(0.004), vec2(0.022), abs(off)));
        N = normalize(N + along * bend.x + up * bend.y);
        // ---- what runs down: soot and salt in thin streaks, rust from fittings and seams (the picture of slot 81: its warm part)
        float hull = 1.0 - smoothstep(6.8, 7.4, h);
        float trail = rk_vnoise(vec3(p.x * 5.5, p.y * 0.33, 1.7)), fine = rk_vnoise(vec3(p.x * 19.0, p.y * 0.8, 4.2));
        float run = smoothstep(0.52, 0.92, 0.55 * trail + 0.25 * fine + 0.30 * broad);
        albedo *= 1.0 - run * (0.13 + 0.12 * hull) * (1.0 - smoothstep(0.10, 0.45, foot));
        vec2 q = p / 3.6 + vec2(0.0, 0.37 * floor(p.x / 3.6));
        vec3 r = textureGrad(u_albedo[81], q, dx / 3.6, dy / 3.6).rgb;
        float warm = smoothstep(0.035, 0.26, r.r - r.b);
        float where = smoothstep(0.50, 0.74, broad * 0.55 + rk_vnoise(vec3(p * vec2(0.21, 0.10), 11.3)) * 0.55 + 0.16 * hull * smoothstep(3.4, 0.4, h) + 0.10 * hull * smoothstep(5.4, 6.8, h) - 0.05 * (1.0 - hull));
        float rust = warm * where;
        albedo = mix(albedo, r * vec3(0.62, 0.47, 0.40), 0.88 * rust);
        rough = mix(rough + 0.06 * run, 0.82, rust);
        // ---- the waterline: a pale salt line, slime under it
        float tide = h + 0.30 * (mid - 0.5) + 0.16 * (trail - 0.5);
        albedo = mix(albedo, vec3(0.085, 0.095, 0.070), 0.62 * (1.0 - smoothstep(0.45, 1.10, tide)));
        albedo += vec3(0.055, 0.058, 0.055) * (1.0 - smoothstep(0.0, 0.16, abs(tide - 1.12))) * (0.35 + 0.65 * fine) * panel;
    }
    g_kit_rm = vec2(clamp(rough, 0.2, 0.95), 0.0);
}

#endif
