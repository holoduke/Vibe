// A TUNNEL PORTAL'S GRANITE, weathered (2026-12-28, the owner: "the stone work entrance tunnel could be a bit better. It's too clean"; cube.frag, texture
// index -91; src/engine/sector_tunnel_portal.cpp makes the uv). Every stone shows a piece of its own of the photographed old rock (slot 45, the
// water bed's steep rock: moss and lichen are in the picture), and over all of them lies what forty years do to such a wall: soot over the arch, black
// and white runs under the coping, rust under its iron, a damp foot with the road's spray, moss where water stands, lichen where it is dry.
//   uv = (metres from the opening's middle + 32 * the stone's number, metres over the road + 64 * 8 * half the opening's width)
//   number  0 .. 47 a hewn stone   48 .. 59 a dressed one (arch, coping)   60 the mortar   61 the threshold   62 the slab with its name
// Every pattern fades out before it is finer than a pixel. Out: colour and normal in place, g_kit_rm (roughness, metal).
#ifndef VIBE_TUNNEL_STONE_GLSL
#define VIBE_TUNNEL_STONE_GLSL
const float TS_TOP = 8.3, TS_HALF = 7.6, TS_WALL = 2.9, TS_VAULT = 3.3;      // (sector_tunnel.h kPortalTop, kPortalHalf, kWallTop, kVault)

void ts_surface(vec3 wp, vec2 uv, inout vec3 N, inout vec3 albedo) {
    float id = floor((uv.x + 16.0) / 32.0), k8 = floor((uv.y + 16.0) / 64.0), X = max(k8 / 8.0, 3.0);
    bool  bridge = k8 < -0.5;      // (2026-12-29: a bridge's, sector_bridge.cpp - heights over the river's water, -4 * its wall's top over that for the opening's width)
    vec2  p = uv - vec2(32.0 * id, 64.0 * k8);
    bool  dressed = id > 47.5 && id < 59.5, mortar = id > 59.5 && id < 60.5, sill = id > 60.5 && id < 61.5, plate = id > 61.5; float keep = plate ? 0.30 : 1.0;      // (a slab with letters on it is washed now and then)
    float up = smoothstep(0.30, 0.80, N.y);
    // its own piece of the picture: turned by quarters and moved; on top of a slab the picture lies flat
    vec2  t = abs(N.y) > 0.6 ? wp.xz : p; float turn = floor(mf_hash(vec2(id, 7.0)) * 3.999);
    if (turn > 2.5) t = vec2(-t.y, t.x); else if (turn > 1.5) t = -t; else if (turn > 0.5) t = vec2(t.y, -t.x);
    vec2  st = t / (mortar ? 0.9 : dressed ? 2.1 : 1.55) + vec2(mf_hash(vec2(id, 21.0)), mf_hash(vec2(id, 33.0))) * 7.0;
    vec2  dx = dFdx(st), dy = dFdy(st), ux = dFdx(p), uy = dFdy(p); vec3 px = dFdx(wp), py = dFdy(wp);
    float foot = max(length(ux), length(uy)), k_grain = 1.0 - smoothstep(0.002, 0.009, foot), k_fine = 1.0 - smoothstep(0.012, 0.05, foot), k_mid = 1.0 - smoothstep(0.06, 0.25, foot);
    vec4  tx = texture(u_albedo[45], st);
    float broad = kit_n3(wp * 0.55), mid = kit_n3(wp * 2.1 + 3.0), fine = mix(0.5, kit_n3(wp * 9.0), k_fine), grain = mix(0.5, kit_n3(wp * 130.0), k_grain);
    // how far under the coping, how far from the opening
    float top = bridge ? -0.25 * k8 : TS_TOP - max(abs(p.x) - TS_HALF, 0.0), below = max(top - p.y, 0.0);
    float arch = p.y < TS_WALL ? abs(p.x) - X : (length(vec2(p.x / X, (p.y - TS_WALL) / TS_VAULT)) - 1.0) * TS_VAULT; arch = bridge ? 1e3 : max(arch, 0.0);

    // ---- where moss can live: at the foot beside the road, under the coping's drip, on what looks up, in the joints
    float beside = bridge ? 1.0 : smoothstep(X + 0.4, X + 2.6, abs(p.x));
    float damp_at = clamp(0.95 * exp(-max(p.y + 0.2, 0.0) / (0.45 + 1.1 * broad)) * (0.25 + 0.75 * beside) + 0.55 * exp(-below / 0.35) + 0.75 * up + (mortar ? 0.30 : 0.0), 0.0, 1.0);
    // the photograph: its own moss stays where moss can live, elsewhere the stone goes on under it
    float lum = dot(tx.rgb, vec3(0.30, 0.55, 0.15)), green = smoothstep(0.0, 0.05, tx.g - tx.r) + (1.0 - smoothstep(0.03, 0.11, lum)) * 0.8; green = clamp(green, 0.0, 1.0);
    vec3  bare = mix(tx.rgb, vec3(0.30, 0.285, 0.255) * (0.72 + 0.56 * mid), green);
    vec3  rock = mix(bare, tx.rgb, clamp(0.12 + 1.1 * damp_at, 0.0, 1.0)) / vec3(0.33, 0.305, 0.262);      // (about 1)
    rock = mix(vec3(dot(rock, vec3(0.30, 0.55, 0.15))), rock, 0.62);      // (granite: greyer than the limestone in the picture)
    rock = mix(vec3(1.0), rock, dressed ? 0.55 : sill ? 0.45 : plate ? 0.30 : 0.74);
    float h1 = mf_hash(vec2(id, 3.0)), h2 = mf_hash(vec2(id, 5.0));
    vec3  tone = mix(vec3(1.12, 1.00, 0.86), vec3(1.00, 1.00, 0.98), h1) * (dressed ? 0.93 + 0.14 * h2 : 0.76 + 0.48 * h2);
    if (mortar) tone = vec3(1.02, 0.98, 0.90);
    if (plate) tone = vec3(1.42, 1.38, 1.28);
    vec3  col = albedo * rock * tone;
    // feldspar and mica: pale and black specks
    col *= 1.0 + 0.30 * (grain - 0.5) + 0.22 * (fine - 0.5);
    col = mix(col, col * vec3(0.60, 0.58, 0.54), 0.50 * keep * smoothstep(0.42, 0.78, 0.6 * broad + 0.4 * mid));      // (old dirt, in clouds)

    // ---- what runs down
    float s1 = mf_noise(vec2(p.x * 1.9, p.y * 0.16 + 3.0)), s2 = mf_noise(vec2(p.x * 7.3, p.y * 0.30 + 11.0)), s3 = mix(0.5, mf_noise(vec2(p.x * 27.0, p.y * 0.55 + 5.0)), k_mid);
    float far_down = 0.5 + 3.6 * mf_noise(vec2(p.x * 0.7, 7.0)), outer = 1.0 - 0.75 * up;
    float black = smoothstep(0.40, 0.70, 0.46 * s1 + 0.34 * s2 + 0.20 * s3) * exp(-below / far_down) * outer * (sill ? 0.0 : 1.0);
    col = mix(col, vec3(0.048, 0.047, 0.038) * (0.7 + 0.6 * fine), 0.74 * keep * black);
    float white = smoothstep(0.60, 0.80, 0.30 * s1 + 0.42 * mf_noise(vec2(p.x * 9.1 + 40.0, p.y * 0.24)) + 0.28 * s3) * smoothstep(0.35, 1.0, below) * exp(-below / (1.1 + far_down)) * outer * (1.0 - black);
    col = mix(col, vec3(0.50, 0.485, 0.44), 0.55 * white * (sill ? 0.0 : 1.0));
    // rust: under the lamps' arms, under the drains, under a railing post here and there
    float lx = abs(abs(p.x) - X - 1.55), rust = exp(-lx * lx / 0.006) * step(p.y, 4.02) * exp(-max(4.02 - p.y, 0.0) / 1.0);
    for (int i = 0; i < 2; ++i) { float qx = abs(p.x) - (i == 0 ? 7.3 : 10.1), w = 0.0030 + 0.010 * max(1.02 - p.y, 0.0); rust = max(rust, 1.1 * exp(-qx * qx / w) * step(p.y, 1.04) * step(-0.6, p.y)); }
    if (bridge) rust = 0.0;
    col = mix(col, vec3(0.150, 0.072, 0.030) * (0.7 + 0.6 * s3), 0.62 * rust * (0.45 + 0.75 * s2) * outer);
    // soot: out of the opening's crown and up the wall over it
    float soot = exp(-arch / (0.35 + 0.75 * mid)) * smoothstep(1.6, 5.4, p.y) + 0.75 * exp(-p.x * p.x / 7.0) * smoothstep(5.6, 6.4, p.y) * exp(-max(p.y - 6.2, 0.0) / 1.5) * (0.4 + 0.9 * s1);
    if (bridge) soot = 0.0;
    soot = clamp(soot * (0.55 + 0.75 * mid), 0.0, 1.0) * keep; col = mix(col, col * vec3(0.34, 0.325, 0.30), 0.74 * soot);
    // the foot: wet, and grey with what the wheels throw up
    float spray = exp(-max(p.y, 0.0) / (0.30 + 0.75 * mid)) * (1.0 - 0.6 * beside) * (sill ? 0.35 : 1.0), wet = exp(-max(p.y + 0.1, 0.0) / (0.25 + 0.6 * broad));
    col = mix(col, vec3(0.095, 0.087, 0.073), 0.62 * spray); col *= 1.0 - 0.38 * wet * (sill ? 0.4 : 1.0);

    // ---- what grows on it
    vec3  ms = texture(u_albedo[46], (abs(N.y) > 0.6 ? wp.xz : p) / 0.62).rgb;
    float moss = smoothstep(0.62, 0.86, damp_at * (0.42 + 0.62 * mid) + 0.42 * (fine - 0.5) + 0.36 * (broad - 0.5) + (mortar ? 0.16 : 0.0)) * (1.0 - 0.8 * soot) * (sill ? 0.25 : 1.0);
    col = mix(col, ms * vec3(0.42, 0.47, 0.30), 0.90 * moss);
    vec2  lc = p * 5.5, li = floor(lc); float lichen = 0.0, ochre = 0.0;      // (discs, their rims eaten; most in the dry, up to 9 cm across)
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
        vec2 c = li + vec2(i, j); float r = mf_hash(c + 0.5); if (r < 0.52) continue;
        vec2 o = c + vec2(mf_hash(c + 9.0), mf_hash(c + 23.0)) - lc; float d = length(o) + 0.30 * (fine - 0.5) + 0.22 * (grain - 0.5), w = 0.12 + 0.62 * (r - 0.52);
        float in_ = 1.0 - smoothstep(w - 0.07, w, d); if (in_ > lichen) { lichen = in_; ochre = step(0.86, r); }
    }
    lichen *= smoothstep(0.42, 0.62, broad * 0.7 + 0.3 * mid) * (1.0 - moss) * (1.0 - soot) * (1.0 - black) * smoothstep(0.6, 1.6, p.y) * k_mid * (sill || plate ? 0.0 : 1.0);
    col = mix(col, mix(vec3(0.40, 0.42, 0.355), vec3(0.42, 0.265, 0.060), ochre) * (0.75 + 0.5 * grain), 0.72 * lichen);

    // ---- its relief: the picture's own, and a chisel's facets
    float det = dx.x * dy.y - dy.x * dx.y; vec3 T = vec3(0.0), U = vec3(0.0);
    if (abs(det) > 1e-14) { T = (px * dy.y - py * dx.y) / det; U = (py * dx.x - px * dy.x) / det; float a = length(T), b = length(U); T = a > 1e-6 ? T / a : vec3(0.0); U = b > 1e-6 ? U / b : vec3(0.0); }
    vec2  nt = texture(u_normal[45], st).xy * 2.0 - 1.0; float rough_up = dressed ? 0.45 : sill ? 0.35 : plate ? 0.16 : 0.80;
    N = normalize(N + rough_up * (nt.x * T + nt.y * U));
    if (moss > 0.01) N = normalize(N + 0.5 * moss * k_grain * (vec3(kit_n3(wp * 60.0), kit_n3(wp * 60.0 + 17.0), kit_n3(wp * 60.0 + 41.0)) - 0.5));
    albedo = clamp(col, vec3(0.010), vec3(0.75));
    g_kit_rm = vec2(clamp(0.88 - 0.34 * wet * (1.0 - moss) - 0.10 * black, 0.42, 0.96), 0.0);
}
#endif
