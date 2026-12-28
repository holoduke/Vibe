// THE INSIDE OF A ROAD TUNNEL (2026-12-28; cube.frag, after bridge_finish.glsl; src/engine/sector_tunnel_tube.cpp makes the uv):
//   -88  ENAMELLED PANELS. uv = (metres along the road, metres over it): panels of 3 m, two rows (0.46 .. 1.70 .. 2.94). Glossy, a little
//        uneven, so that the lamps waver in them; what the wheels throw up lies on their foot, the washing lorry's brushes leave streaks.
//   -89  THE VAULT, cast in rings of 12 m against a steel shutter. uv = (metres along, metres along its outline from the walkway up).
//   -90  THE KERB AND THE WALKWAY, cast stones: uv = (metres along, metres across their section; from 0.2 to 0.33 the kerb's face, 1 and over the walkway).
// Every pattern fades out before it is finer than a pixel. Out: colour and normal in place, g_kit_rm (gse_kit.glsl: roughness, metal).
#ifndef VIBE_TUNNEL_FINISH_GLSL
#define VIBE_TUNNEL_FINISH_GLSL
// How far in from a portal a point of the tunnel's road lies: 0 at the mouth .. 1 from ten metres on (scene.tunnel_mouth: the two nearest).
float tunnel_depth(vec3 p) {
    float k = 1.0;
    for (int i = 0; i < 2; ++i) if (scene.tunnel_mouth[2 * i + 1].w > 0.5) {
        vec2 q = p.xz - scene.tunnel_mouth[2 * i].xz;
        if (dot(q, q) < 900.0) k = min(k, smoothstep(0.0, 10.0, dot(q, scene.tunnel_mouth[2 * i + 1].xy)));
    }
    return k;
}

bool tn_any(int i) { return i <= -88 && i >= -90; }

void tn_surface(int idx, vec3 wp, vec2 uv, inout vec3 N, inout vec3 albedo) {
    vec2  dx = dFdx(uv), dy = dFdy(uv); vec3 px = dFdx(wp), py = dFdy(wp);
    float foot = max(length(dx), length(dy)), k_grain = 1.0 - smoothstep(0.002, 0.008, foot), k_fine = 1.0 - smoothstep(0.012, 0.05, foot), k_mid = 1.0 - smoothstep(0.06, 0.25, foot);
    // which way the metres run on it
    float det = dx.x * dy.y - dy.x * dx.y; vec3 T = vec3(0.0), U = vec3(0.0);
    if (abs(det) > 1e-14) { T = (px * dy.y - py * dx.y) / det; U = (py * dx.x - px * dy.x) / det; float a = length(T), b = length(U); T = a > 1e-6 ? T / a : vec3(0.0); U = b > 1e-6 ? U / b : vec3(0.0); }
    // (the left side has its heights below 0: the two sides are not each other's mirror)
    float s = uv.x, h = abs(uv.y), sd = uv.y < 0.0 ? 1.0 : 0.0; if (sd > 0.5) U = -U;
    if (idx == -88) {
        float up = step(1.70, h), y0 = mix(0.46, 1.70, up), y1 = mix(1.70, 2.94, up), id = floor(s / 3.0), fx = s - 3.0 * id, ex = min(fx, 3.0 - fx), ey = min(h - y0, y1 - h);
        float tone = mf_hash(vec2(id * 2.0 + up, 5.0 + sd)), broad = mf_noise(vec2(s * 0.13, 3.0 + 9.0 * sd)), n1 = mf_noise(vec2(s * 0.85, h * 1.9 + 11.0 + 9.0 * sd)), n2 = mix(0.5, mf_noise(vec2(s * 7.0, h * 8.0)), k_fine);
        vec3  col = albedo * (0.965 + 0.05 * tone);
        // the road's spray: grey-brown, thick at the foot and gone at a man's height, more of it here than there
        float low = exp(-max(h - 0.42, 0.0) / (0.20 + 0.34 * broad)), dirt = clamp(low * (0.35 + 0.75 * n1 + 0.35 * (n2 - 0.5)), 0.0, 1.0);
        dirt = max(dirt, 0.16 * smoothstep(0.35, 0.9, broad) * exp(-max(h - 0.42, 0.0) / 1.1));
        // drops that dried where they ran
        float drop = smoothstep(0.84, 0.93, mix(0.5, mf_noise(vec2(s * 61.0, h * 47.0)), k_fine)) * exp(-max(h - 0.46, 0.0) / 0.45);
        // the brushes went along: long pale streaks, a little of the grey between them
        float wipe = 0.6 * mf_noise(vec2(s * 0.30, h * 31.0)) + 0.4 * mix(0.5, mf_noise(vec2(s * 0.8 + 7.0, h * 83.0)), k_fine);
        // runs: from the cap and from every seam down
        float run = smoothstep(0.62, 0.84, mix(0.45, mf_noise(vec2(s * 13.0, id + up * 7.0 + 31.0 * sd + h * 0.30)), k_mid)) * exp(-(y1 - h) / (0.10 + 0.55 * broad));
        float seam = exp(-ex / 0.020) * 0.7 + exp(-ey / 0.016);
        vec3  grey = vec3(0.150, 0.138, 0.120);
        float film = clamp(0.80 * dirt + 0.34 * drop * (1.0 - dirt) + 0.24 * run + 0.26 * seam * k_mid + 0.10 * (wipe - 0.35), 0.0, 0.92);
        // its bolts: a washer, a head, and what the wet has washed down from them
        vec2  c = vec2(ex - 0.09, ey - 0.10); float r = length(c), aa = max(foot, 0.0008), body = 1.0 - smoothstep(0.0170 - aa, 0.0170 + aa, r), head = 1.0 - smoothstep(0.0105 - aa, 0.0105 + aa, r), show_ = 1.0 - smoothstep(0.012, 0.030, foot);
        float below = max((h - y0 < 0.5 * (y1 - y0) ? y0 + 0.10 : y1 - 0.10) - h, 0.0), weep = exp(-c.x * c.x / 0.00012) * step(0.012, below) * exp(-below / 0.09) * k_fine;
        film = max(film, 0.42 * weep * (0.4 + 0.9 * tone));
        col = mix(col, grey * (0.9 + 0.3 * n2), film);
        float rough = mix(0.235 + 0.05 * wipe, 0.66, clamp(1.25 * film, 0.0, 1.0));
        // sheet steel is never flat: a slow swell in each panel, and it dips to its bolts
        vec2  q = vec2(s * 1.35 + 5.0 * id, h * 1.7 + 3.0 * up), e2 = vec2(0.35, 0.0);
        float w0 = mf_noise(q), wx = mf_noise(q + e2) - w0, wy = mf_noise(q + e2.yx) - w0;
        N = normalize(N - 0.0110 * (wx * T + wy * U));
        if (show_ > 0.0 && r < 0.03) {
            float lip = smoothstep(0.0080, 0.0105, r) * head + smoothstep(0.0150, 0.0170, r) * body * (1.0 - head);
            vec2 o = c / max(r, 1e-5) * vec2(fx > 1.5 ? -1.0 : 1.0, h - y0 > 0.5 * (y1 - y0) ? -1.0 : 1.0);
            col = mix(col, mix(vec3(0.40, 0.41, 0.42), vec3(0.26, 0.265, 0.27), head), body * show_); col *= 1.0 - 0.6 * show_ * smoothstep(0.0170, 0.0185, r) * (1.0 - smoothstep(0.0185, 0.0235, r));
            N = normalize(N + 0.9 * lip * show_ * (o.x * T + o.y * U)); rough = mix(rough, 0.42, body * show_);
        }
        albedo = clamp(col, vec3(0.012), vec3(0.88)); g_kit_rm = vec2(rough, 0.0);
        return;
    }
    if (idx == -90) {
        float mid = kit_n3(wp * 1.1), fine = mix(0.5, kit_n3(wp * 9.0), k_fine), grain = mix(0.5, kit_n3(wp * 95.0), k_grain), walk = step(0.99, h);
        vec3  col = albedo * (0.95 + 0.10 * mf_hash(vec2(floor(s / mix(1.5, 3.0, walk) + 0.5 * (1.0 - walk)), 13.0 + sd))) * (1.0 + 0.16 * (mid - 0.5) + 0.12 * (fine - 0.5) + 0.20 * (grain - 0.5));
        // dust in the corner by the wall, the road's wet and black on the drain, tyres that rubbed along the kerb
        float corner = walk * exp(-max(1.76 - h, 0.0) / 0.10) * (0.5 + 0.6 * mid), drain = (1.0 - walk) * (1.0 - smoothstep(0.12, 0.24, h)), face = (1.0 - walk) * smoothstep(0.17, 0.21, h) * (1.0 - smoothstep(0.36, 0.44, h));
        col = mix(col, vec3(0.135, 0.125, 0.110), clamp(0.60 * corner + 0.52 * drain * (0.6 + 0.6 * mid) + walk * 0.22 * smoothstep(0.45, 0.8, mid), 0.0, 0.85));
        float rub = smoothstep(0.56, 0.74, mf_noise(vec2(s * 0.23, 5.0 + sd))) * smoothstep(0.42, 0.66, mix(0.5, mf_noise(vec2(s * 1.9, h * 60.0)), k_fine)); col = mix(col, vec3(0.030), 0.62 * rub * face);
        // footmarks go dry in the middle of the walkway: a paler lane
        col *= 1.0 + 0.10 * walk * exp(-(h - 1.40) * (h - 1.40) / 0.03);
        N = normalize(N + 0.10 * k_grain * (vec3(kit_n3(wp * 40.0), kit_n3(wp * 40.0 + 17.0), kit_n3(wp * 40.0 + 41.0)) - 0.5));
        albedo = clamp(col, vec3(0.02), vec3(0.8)); g_kit_rm = vec2(clamp(0.84 - 0.20 * rub * face - 0.16 * drain, 0.4, 0.95), 0.0);
        return;
    }
    // ---- the vault
    float ring = floor(s / 12.0), x = s - 12.0 * ring, jd = min(x, 12.0 - x), crown = clamp(-N.y, 0.0, 1.0);
    float broad = kit_n3(wp * 0.21), mid = kit_n3(wp * 0.93), fine = mix(0.5, kit_n3(wp * 6.1), k_fine), grain = mix(0.5, kit_n3(wp * 70.0), k_grain);
    vec3  col = albedo * (0.95 + 0.10 * mf_hash(vec2(ring, 2.0))) * (1.0 + 0.16 * (broad - 0.5) + 0.15 * (mid - 0.5) + 0.10 * (fine - 0.5) + 0.13 * (grain - 0.5));
    // the shutter's plates, 1.5 m by 1.2: each a shade of its own, a thin fin where two met, the pour's marks across
    vec2  pl = vec2(x / 1.5, h / 1.2), pf = fract(pl), pe = min(pf, 1.0 - pf) * vec2(1.5, 1.2); float pd = min(pe.x, pe.y);
    col *= 0.972 + 0.056 * mf_hash(floor(pl) + vec2(ring * 9.0, 40.0 + 20.0 * sd));
    float fin = (1.0 - smoothstep(0.0, 0.0035 + 0.7 * foot, pd)) * min(1.0, 0.0035 / max(0.5 * foot, 0.0035));
    col *= 1.0 - 0.30 * fin;
    vec2  pc_ = (pf - 0.5) * vec2(1.5, 1.2); pc_.x = abs(pc_.x) - 0.42; float plug = length(pc_), pk = 1.0 - smoothstep(0.008, 0.022, foot);
    float plug_in = 1.0 - smoothstep(0.017 - foot, 0.017 + foot + 0.001, plug); col *= 1.0 - pk * (0.10 * plug_in + 0.26 * (1.0 - smoothstep(0.0, 0.002 + foot, abs(plug - 0.0175))));
    // where the pour came up: faint level lines on the sides
    float lift_ = mf_noise(vec2(s * 0.22 + ring * 5.0, h * 3.1)); col *= 1.0 + 0.07 * (lift_ - 0.5) * (1.0 - crown);
    // soot: what the traffic leaves gathers under the crown, and in a band over the cables
    float soot = smoothstep(0.30, 1.0, crown) * (0.45 + 0.55 * mid) + 0.30 * exp(-abs(h - 3.9) / 0.35) * (0.4 + 0.6 * broad);
    col = mix(col, col * vec3(0.52, 0.50, 0.47), clamp(0.62 * soot, 0.0, 0.8));
    // water finds the joint between two rings: a dark damp edge, lime that has run down from it, a little rust in it
    float wet_here = smoothstep(0.42, 0.72, mf_noise(vec2(floor(s / 12.0 + 0.5) * 3.7, h * 0.45 + 2.0 + 23.0 * sd)));
    float edge_n = 0.10 + 0.42 * mf_noise(vec2(h * 1.6 + 40.0 * sd, floor(s / 12.0 + 0.5) * 5.0)) * wet_here;
    float damp = (1.0 - smoothstep(0.25 * edge_n, edge_n, jd)) * wet_here * (0.6 + 0.5 * mid);
    col = mix(col, col * vec3(0.64, 0.63, 0.61), 0.62 * damp);
    float lime = smoothstep(0.50, 0.78, mix(0.5, mf_noise(vec2(s * 15.0, h * 0.9 + 17.0 * sd)), k_mid) * 0.65 + 0.35 * mid) * exp(-jd / 0.16) * wet_here * (1.0 - 0.5 * crown);
    col = mix(col, vec3(0.58, 0.57, 0.53), 0.62 * lime);
    float rust = smoothstep(0.66, 0.86, mix(0.4, mf_noise(vec2(s * 21.0, h * 0.7 + 30.0 + 17.0 * sd)), k_mid)) * exp(-jd / 0.07) * wet_here; col = mix(col, vec3(0.21, 0.115, 0.055), 0.42 * rust);
    // the tray's arms weep onto the wall under them
    float bx = abs(fract(s / 3.0) - 0.5) * 3.0, by = 3.20 - h; float weep = exp(-bx * bx / 0.0012) * step(0.0, by) * exp(-by / 0.22) * step(0.45, mf_hash(vec2(floor(s / 3.0), 21.0 + sd)));
    col = mix(col, vec3(0.20, 0.125, 0.075), 0.40 * weep * k_mid);
    // hair cracks: one along the ring in one of three, one across it in one of four; they wander, and end somewhere. Some were filled and stand out pale
    {
        vec2 id = vec2(ring * 2.0 + sd, 61.0); float a = mf_hash(id), b = mf_hash(id + 7.0), aa = max(0.8 * foot, 0.0011), d = 1e3;
        if (a < 0.34) { float at = 3.4 + 5.0 * b + 0.55 * (mf_noise(vec2(s * 0.75, 3.0 + ring)) - 0.5) + 0.11 * (mf_noise(vec2(s * 5.5, 9.0)) - 0.5) + 0.02 * (mf_noise(vec2(s * 31.0, 9.0)) - 0.5); if (abs(x - 2.0 - 8.0 * b) < 1.6 + 3.0 * a * 3.0) d = abs(h - at); }
        if (b < 0.26) { float at = 2.0 + 8.0 * a + 0.50 * (mf_noise(vec2(h * 0.8, 5.0 + ring)) - 0.5) + 0.10 * (mf_noise(vec2(h * 6.0, 2.0)) - 0.5) + 0.02 * (mf_noise(vec2(h * 33.0, 2.0)) - 0.5); if (h > 3.0 + 2.0 * a && h < 6.0 + 9.0 * a) d = min(d, abs(x - at)); }
        float line = (1.0 - smoothstep(0.0011, 0.0011 + 1.6 * aa, d)) * min(1.0, 0.0022 / aa), seal = (1.0 - smoothstep(0.022, 0.024 + aa, d + 0.012 * (fine - 0.5))) * step(0.72, mf_hash(id + 3.0));
        col = mix(col, vec3(0.42, 0.415, 0.395), 0.40 * seal * k_mid); col *= 1.0 - 0.72 * line * (1.0 - 0.8 * seal);
    }
    // bubbles that stood against the steel
    float pin = smoothstep(0.76, 0.82, kit_n3(wp * 31.0)) * smoothstep(0.40, 0.60, mid) * k_grain; col *= 1.0 - 0.42 * pin;
    vec3 tilt = vec3(kit_n3(wp * 24.0), kit_n3(wp * 24.0 + 17.0), kit_n3(wp * 24.0 + 41.0)) - 0.5; N = normalize(N + 0.10 * k_grain * tilt);
    albedo = clamp(col, vec3(0.02), vec3(0.85));
    g_kit_rm = vec2(clamp(mix(0.80, 0.42, 0.85 * damp) - 0.05 * lift_, 0.35, 0.92), 0.0);
}
#endif
