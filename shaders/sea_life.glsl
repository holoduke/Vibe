// sea_life.glsl - the sea's life drawn by scatter.vert / scatter.frag (2026-12-01): sea grass and kelp
// swaying with the waves' ORBITAL motion (not the wind), fish milling in shoals, gulls circling over
// the shore, kelp rafts riding the waves. Placed on the GPU by tuft_place.comp ("THE SEA"); meshes in
// engine/scatter_sea_meshes.inl (parts 31..35). Needs scene_ubo.glsl. Our own rules - the reference
// game moves its plants by the wind only (notes outside the repo: dev/cd-shaders/seashore/REPORT.md).

const float kSeaGrassH = 0.9, kKelpH = 1.6;       // the plants' heights at scale 1 (scatter_sea_meshes.inl)

// The open sea's level (water_level.glsl: 1 m under the datum, plus the tide) - where the weed grows.
float sl_sea_level() { return scene.water_params.y + (SW_ON(8192) ? -1.0 + scene.water_sw2.z : 0.0); }
float sl_hash(float n) { return fract(sin(n) * 43758.5453); }

// THE WAVES AT THE BED. Linear wave theory: under a wave of height H, period T over water d deep, a
// water particle at zb over the bed moves to and fro along the wave's way by
//     xi = (H / 2) cosh(k zb) / sinh(k d) * sin(k x - w t)
// k from the dispersion relation (Eckart's approximation). The waves: the surf's height for the
// wind (water_surf.glsl su_h0: 0.013 W^2, 0.35 - 1.8 m; never over 0.78 d - they have broken by
// then), the period growing with the wind (5 - 11 s), plus a shorter wind sea at a third of it.
// dir: the way the waves run (toward the shore: tuft_place.comp turns the plants to face it).
// Returns the excursion (m) along dir at zb, and in `vel` its rate (m/s).
float sl_orbital(vec2 xz, vec2 dir, float d, float zb, float t, out float vel) {
    float W  = max(scene.water_wind.z, scene.water_sun.z);
    float dd = max(d, 0.3);
    float H  = min(clamp(0.013 * W * W, 0.35, 1.8), 0.78 * dd);
    float T  = clamp(5.0 + 0.3 * W, 5.0, 11.0);
    float xi = 0.0;
    vel = 0.0;
    for (int i = 0; i < 2; ++i) {
        float Ti = i == 0 ? T : T * 0.43;
        float Hi = i == 0 ? H : 0.3 * H;
        float w  = 6.2831853 / Ti;
        float k0 = w * w / 9.81;
        float k  = k0 / sqrt(max(tanh(k0 * dd), 1e-3));
        vec2  di = i == 0 ? dir : normalize(dir + vec2(-dir.y, dir.x) * 0.6);
        float A  = 0.5 * Hi * cosh(k * min(zb, dd)) / max(sinh(k * dd), 1e-3);
        float ph = k * dot(xz, di) - w * t + float(i) * 1.7;
        xi  += A * sin(ph);
        vel -= A * w * cos(ph);
    }
    return clamp(xi, -1.5, 1.5);
}

// A plant bent by the water: its stem a circular arc that turns by `a` (rad) from root to tip (its
// length kept), every point carried with the stem's frame. rel = the vertex about the root (world
// axes, scaled and turned), L = the plant's height, dir = the sway's way (unit, xz). The normal turns
// with it.
vec3 sl_bend(vec3 rel, inout vec3 n, vec2 dir, float L, float a, float flutter) {
    float y  = max(rel.y, 0.0);
    float s  = clamp(y / max(L, 1e-3), 0.0, 1.2);
    vec2  pp = vec2(-dir.y, dir.x);
    float o  = dot(rel.xz, dir), q = dot(rel.xz, pp);
    float as = a * s;
    float cx = abs(a) < 1e-3 ? 0.5 * a * s * s * L : L * (1.0 - cos(as)) / a;
    float cy = abs(a) < 1e-3 ? y : L * sin(as) / a;
    float ca = cos(as), sa = sin(as);
    float u  = o * ca, v = -o * sa;
    vec3  P  = vec3(dir.x * (cx + u), cy + v, dir.y * (cx + u)) + vec3(pp.x, 0.0, pp.y) * (q + flutter * s * s);
    float nd = dot(n.xz, dir), nq = dot(n.xz, pp);
    float nd2 = nd * ca + n.y * sa, ny2 = -nd * sa + n.y * ca;
    n = normalize(vec3(dir.x * nd2 + pp.x * nq, ny2, dir.y * nd2 + pp.y * nq));
    return P;
}

// SEA GRASS (part 31) and KELP (32): rooted at `base` on the bed, turned by `rot` to face the shore.
vec3 sl_weed(vec3 lp, inout vec3 n, vec3 base, float scale, float rot, bool kelp, float t) {
    float c = cos(rot), s = sin(rot);
    mat3  R = mat3(vec3(c, 0, s), vec3(0, 1, 0), vec3(-s, 0, c));
    vec3  rel = R * (lp * scale);
    n = R * n;
    vec2  dir = vec2(c, s);
    float L = (kelp ? kKelpH : kSeaGrassH) * scale;
    float d = sl_sea_level() - base.y;
    // (each blade a little out of step with its neighbours: the phase shifts with the blade's root)
    float jit = dot(lp.xz, vec2(9.1, 5.3)) * 0.35 + sl_hash(dot(base.xz, vec2(0.71, 1.37))) * 0.8;
    float vel;
    float xi = sl_orbital(base.xz, dir, d, 0.7 * L, t + jit, vel);
    // the lean: the tip follows the water's excursion (kelp, buoyant and stiffer, a little less);
    // the drag of the flow bends it further while the water moves fast
    float a = clamp((xi * (kelp ? 1.1 : 1.4) + 0.25 * vel) / max(L, 0.1), -1.3, 1.3);
    float flut = (kelp ? 0.06 : 0.03) * L * sin(3.1 * t + 9.0 * lp.y + jit * 4.0) * (0.3 + abs(vel));
    return base + sl_bend(rel, n, dir, L, a, flut);
}

// A FISH of a shoal (part 33): every fish of the mesh is built at the origin (x forward); its number
// (uv.y) gives it a place on a ring round the shoal's centre, which wanders slowly; the shoal mills
// one way (tint.r), each fish at its own radius, height and speed, the tail beating.
vec3 sl_fish(vec3 lp, inout vec3 n, float along, float idx, vec3 base, float scale, float rot, vec3 tint, float t) {
    vec3  ctr = base + vec3(2.4 * sin(0.11 * t + rot), 0.3 * sin(0.07 * t + 2.0 * rot), 2.4 * sin(0.083 * t + 1.7 * rot + 1.0));
    float h1 = sl_hash(idx * 7.13 + rot * 3.1), h2 = sl_hash(idx * 3.71 + 1.9 + rot), h3 = sl_hash(idx * 5.3 + 4.2 + rot * 2.0);
    float sg = tint.r > 0.5 ? 1.0 : -1.0;
    float rr = (0.45 + 0.95 * h1) * scale;
    float sp = 0.45 + 0.3 * h2;
    float ang = sg * (sp / rr) * t + 6.2831853 * h3;
    vec3  p = ctr + vec3(cos(ang) * rr, (h2 - 0.5) * 0.8 * scale + 0.06 * sin(1.3 * t + 6.0 * h3), sin(ang) * rr * 0.8);
    vec3  fwd = normalize(vec3(-sin(ang), 0.0, cos(ang) * 0.8) * sg);
    vec3  up = vec3(0.0, 1.0, 0.0);
    vec3  side = normalize(cross(fwd, up));
    // the tail's beat: a travelling wave, strongest at the tail (along -1)
    float tail = pow(clamp((0.3 - along) / 1.3, 0.0, 1.0), 1.5);
    float beat = sin(16.0 * t * (0.8 + 0.4 * h2) - 4.0 * along + 6.2831853 * h1);
    vec3  q = lp;
    q.z += 0.035 * tail * beat;
    n = normalize(fwd * n.x + up * n.y + side * n.z);
    return p + (fwd * q.x + up * q.y + side * q.z) * scale;
}

// A GULL (part 34): circling the place it was put at (the circle's middle), 10 - 26 m across, banked
// into the turn, gliding with bursts of wing beats; the outer wing bends further in a beat.
vec3 sl_gull(vec3 lp, inout vec3 n, float span, vec3 base, float scale, float rot, vec3 tint, float t) {
    float sg = tint.g > 0.5 ? 1.0 : -1.0;
    float R  = 10.0 + 16.0 * tint.r;
    float v  = 8.0 + 2.0 * tint.b;
    float ang = sg * (v / R) * t + rot;
    vec3  p = base + vec3(cos(ang) * R, 1.5 * sin(0.13 * t + rot * 2.0), sin(ang) * R);
    vec3  fwd = normalize(vec3(-sin(ang), 0.0, cos(ang)) * sg);
    vec3  inw = -normalize(vec3(cos(ang), 0.0, sin(ang)));      // (toward the circle's middle)
    float bank = 0.38;
    vec3  up = normalize(vec3(0.0, 1.0, 0.0) * cos(bank) + inw * sin(bank));
    vec3  side = normalize(cross(fwd, up));
    // wing beats in bursts, else a glide with the wings a little raised
    float burst = smoothstep(0.55, 0.85, sin(0.37 * t + rot * 3.0));
    float flap = burst * 0.6 * sin(6.2831853 * 2.7 * t + rot) + 0.07;
    vec3  q = lp;
    if (span > 0.01) {
        float th = flap * (1.0 + 0.7 * smoothstep(0.5, 1.0, span));
        float z0 = abs(q.z), sz = sign(q.z);
        q = vec3(q.x, q.y + z0 * sin(th), sz * z0 * cos(th));
        n = normalize(vec3(n.x, n.y * cos(th) - sz * sin(th) * 0.0, -sz * sin(th) * n.y + n.z * cos(th)));
    }
    n = normalize(fwd * n.x + up * n.y + side * n.z);
    return p + (fwd * q.x + up * q.y + side * q.z) * scale;
}

// ==== THE REEF (2026-12-25; meshes engine/scatter_reef_meshes.inl, parts 61..73, placed by tuft_place.comp reef_place) ====
// Everything here keeps away from a swimmer: `push` is how far a thing at p is moved off the player's body.
vec3 sl_shy(vec3 p, float reach, float most) {
    vec3  d = p - scene.water_body.xyz;
    float l = max(length(d), 0.05), k = clamp(1.0 - l / reach, 0.0, 1.0);
    return d / l * (most * k * k * (3.0 - 2.0 * k));
}
mat3 sl_turn(float rot) { float c = cos(rot), s = sin(rot); return mat3(vec3(c, 0, s), vec3(0, 1, 0), vec3(-s, 0, c)); }

// What grows (61 kelp, 62 fan, 63 soft coral, 64 anemone) sways with the waves' to and fro at its depth, each in its own
// way; 65..68 stand still.
vec3 sl_reef_grown(int part, vec3 lp, inout vec3 n, float t01, vec3 base, float scale, float rot, float t) {
    mat3  R = sl_turn(rot);
    vec3  rel = R * (lp * scale);
    n = normalize(R * n);
    if (part > 64) return base + rel;
    vec2  dir = vec2(cos(rot), sin(rot)), side = vec2(-dir.y, dir.x);
    float d = max(sl_sea_level() - base.y, 0.3);
    float ph = sl_hash(dot(base.xz, vec2(0.71, 1.37))) * 6.2831853;
    float vel, xi;
    if (part == 61) {
        // a stem on the way up to the surface: it leans with the water more the higher it is, a slow wave runs up it, its
        // blades flutter and stream after the flow; what reaches the surface trails along it
        float y = max(rel.y, 0.0), L = 6.0 * scale, s = clamp(y / L, 0.0, 1.0);
        xi = sl_orbital(base.xz, dir, d, y, t + 0.12 * ph, vel);
        vec2  off = dir * (xi * s * (1.6 - 0.6 * s) + 0.22 * L * s * s * sin(0.21 * t + ph)) + side * (0.13 * L * s * s * sin(0.17 * t + 1.7 * ph));
        off += (dir * sin(1.05 * y - 0.9 * t + ph) + side * cos(0.8 * y - 0.75 * t + 2.0 * ph)) * (0.10 * s * scale);
        float bl = smoothstep(0.2, 1.0, t01);
        vec3  fl = vec3(dir.x * vel, 0.0, dir.y * vel) * (0.16 * bl) + vec3(side.x, 0.35, side.y) * (0.05 * bl * sin(2.3 * t + 5.0 * t01 + 3.1 * lp.y + ph));
        vec3  p = base + rel + fl * scale;
        p.xz += off;
        p.y -= dot(off, off) / max(2.0 * L, 0.5) * s;                       // (its length kept, nearly)
        float top = sl_sea_level() - 0.10 + scene.water_swell.x * 0.5;
        if (p.y > top) { float ex = p.y - top; p.y = top - 0.04 * sin(ex * 9.0 + ph); p.xz += dir * ex * 0.9; }
        vec3 body = sl_shy(p, 0.9, 0.35);
        return p + vec3(body.x, 0.0, body.z) * s;
    }
    xi = sl_orbital(base.xz, dir, d, 0.3, t + 0.1 * ph, vel);
    float s = clamp(t01, 0.0, 1.0);
    if (part == 62) {
        float a = clamp(0.35 * xi + 0.10 * vel, -0.45, 0.45) * s * s;
        rel.xz += dir * (a * rel.y) + dir * (0.010 * s * sin(2.1 * t + 9.0 * lp.z + ph));
        n = normalize(n + vec3(dir.x, 0.0, dir.y) * 0.2 * a);
        return base + rel;
    }
    if (part == 63) {
        float a = clamp(0.30 * xi + 0.12 * vel, -0.4, 0.4) * s * s;
        rel.xz += dir * (a * 0.30 * scale) + side * (0.012 * s * s * scale * sin(1.7 * t + 20.0 * lp.x + ph));
        return base + rel;
    }
    // (an anemone's tentacles: each follows the water a little late, tips feeling about)
    float tq = smoothstep(0.2, 1.0, s), own = dot(lp.xz, vec2(71.0, 43.0));
    vec3  sh = sl_shy(base + rel, 0.6, 1.0);
    rel.xz += dir * (clamp(0.10 * xi + 0.05 * vel, -0.09, 0.09) * tq * scale);
    rel += vec3(sin(1.3 * t + own + ph), 0.4 * sin(1.1 * t + 1.7 * own), cos(1.1 * t + 1.3 * own + ph)) * (0.016 * tq * tq * scale);
    float shut = clamp(length(sh) * 1.6, 0.0, 0.8);                         // (it draws in when something comes near)
    rel.xz *= 1.0 - 0.75 * shut * tq; rel.y *= 1.0 - 0.45 * shut * tq;
    return base + rel;
}

// One fish of a mesh put in its place: at p, swimming along fwd, its body bent by the tail's beat. lp the fish's own point
// (x forward, metres at scale 1), half its half length.
vec3 sl_swim(vec3 lp, inout vec3 n, float along, vec3 p, vec3 fwd, float scale, float hlen, float rate, float amp, float ph, float roll) {
    vec3  side = normalize(cross(fwd, vec3(0, 1, 0))), up = cross(side, fwd);
    float a = clamp(0.35 - along, 0.0, 1.4);
    float w = amp * hlen * a * a;
    float q = ph - 2.6 * along;
    lp.z += w * sin(q);
    float lean = -w * cos(q) * 2.6 / max(hlen, 1e-3) * 0.35;
    n = normalize(vec3(n.x - lean * n.z, n.y, n.z + lean * n.x));
    float cr = cos(roll), sr = sin(roll);
    vec3 U = up * cr + side * sr, S = side * cr - up * sr;
    n = normalize(fwd * n.x + U * n.y + S * n.z);
    return p + (fwd * lp.x + U * lp.y + S * lp.z) * scale;
}
vec3 sl_keep_in(vec3 p, float floor_y, float m) { p.y = clamp(p.y, floor_y + m, max(sl_sea_level() - m, floor_y + m)); return p; }

// What swims. base: where the group was put (its middle), tint: three numbers of its own. part 69 a school, 70 a group over
// the reef, 71 one large fish, 72 a jellyfish, 73 a ray.
vec3 sl_reef_swims(int part, vec3 lp, inout vec3 n, float along, float num, vec3 base, float scale, float rot, vec3 tint, float t) {
    float sg = tint.b > 0.5 ? 1.0 : -1.0;
    if (part == 69) {
        // THE SCHOOL: one body of fish that streams round a wide loop, stretching and folding; every fish keeps its own place
        // in it and turns with it; near a swimmer it parts
        float h1 = sl_hash(num * 7.13 + 1.3), h2 = sl_hash(num * 3.71 + 4.9), h3 = sl_hash(num * 5.37 + 8.2);
        float R = 3.2 + 2.6 * tint.r, w = 0.62 / R * sg;
        float lag = (h1 - 0.5) * (2.6 + 1.0 * sin(0.13 * t + rot));          // (metres along the way)
        float a = w * t + rot + lag / R * sg;
        float br = 0.55 + 0.35 * sin(0.23 * t + 2.0 * a);
        float th = 6.2831853 * h2, rr = sqrt(h3) * (1.0 - 0.55 * abs(h1 * 2.0 - 1.0));
        float r = R + 0.9 * sin(2.0 * a + rot) + cos(th) * rr * br * 1.5;
        vec3  p = base + vec3(cos(a) * r, sin(th) * rr * (1.15 - br) * 1.5 + 0.5 * sin(1.0 * a + 0.11 * t) + 0.03 * sin(1.7 * t + 9.0 * h2), sin(a) * r);
        float a2 = a + 0.06 * sg, r2 = R + 0.9 * sin(2.0 * a2 + rot) + cos(th) * rr * br * 1.5;
        vec3  p2 = base + vec3(cos(a2) * r2, p.y - base.y + 0.5 * (sin(a2 + 0.11 * t) - sin(a + 0.11 * t)), sin(a2) * r2);
        vec3  sh = sl_shy(p, 2.6, 1.5);
        p += sh; p2 += sl_shy(p2, 2.6, 1.5);
        vec3 fwd = normalize(p2 - p + vec3(1e-4, 0, 0));
        fwd = normalize(vec3(fwd.x, clamp(fwd.y, -0.5, 0.5), fwd.z));
        p = sl_keep_in(p, base.y - 2.5, 0.25);
        float flash = 0.5 * sin(0.9 * t + 2.5 * h1 + 6.0 * a);               // (they roll a little: the silver flashes through the school)
        return sl_swim(lp, n, along, p, fwd, scale, 0.07, 0.0, 0.42, 11.0 * t * (0.85 + 0.3 * h2) + 6.2831853 * h3, 0.35 * flash);
    }
    if (part == 70) {
        // THE REEF'S FISH: each about a place of its own near the bed, short unhurried strokes, turning about
        float h1 = sl_hash(num * 6.31 + rot * 3.1), h2 = sl_hash(num * 2.17 + 1.9 + rot), h3 = sl_hash(num * 9.73 + 4.2 + rot);
        vec3  c = base + vec3((h1 - 0.5) * 3.6, h2 * 0.9, (h3 - 0.5) * 3.6);
        float w = (0.10 + 0.10 * h2) * (h3 > 0.5 ? 1.0 : -1.0), a = w * t * 6.2831853 * 0.5 + 6.2831853 * h1;
        vec2  e = vec2(0.45 + 0.5 * h3, 0.35 + 0.4 * h2);
        #define RF_AT(q) (c + vec3(cos(q) * e.x + 0.22 * sin(2.3 * (q) + 3.0 * h1), 0.12 * sin(1.7 * (q) + 5.0 * h2), sin(q) * e.y + 0.18 * cos(1.9 * (q) + 2.0 * h3)))
        vec3  p = RF_AT(a), p2 = RF_AT(a + 0.05 * sign(w));
        p += sl_shy(p, 1.8, 0.9); p2 += sl_shy(p2, 1.8, 0.9);
        vec3 fwd = normalize(p2 - p + vec3(1e-4, 0, 0));
        fwd = normalize(vec3(fwd.x, clamp(fwd.y, -0.35, 0.35), fwd.z));
        p = sl_keep_in(p, base.y - 0.35, 0.15);
        return sl_swim(lp, n, along, p, fwd, scale, 0.09, 0.0, 0.28, (4.5 + 2.0 * h2) * t + 6.2831853 * h3, 0.10 * sin(0.8 * t + 6.0 * h1));
    }
    if (part == 71 || part == 73) {
        bool  ray = part == 73;
        float R = (ray ? 7.0 : 3.2) + (ray ? 5.0 : 2.6) * tint.r, v = ray ? 0.95 : 0.40, a = sg * v / R * t + rot;
        #define BF_AT(q) (base + vec3(cos(q) * (R + 0.8 * sin(3.0 * (q))), (ray ? 0.9 : 0.35) * sin(2.0 * (q) + rot) + 0.15 * sin(0.3 * t), sin(q) * (R * 0.8 + 0.6 * cos(2.0 * (q)))))
        vec3  p = BF_AT(a), p2 = BF_AT(a + 0.03 * sg);
        vec3  sh = sl_shy(p, 3.0, 1.2);
        p += sh; p2 += sl_shy(p2, 3.0, 1.2);
        vec3 fwd = normalize(p2 - p + vec3(1e-4, 0, 0));
        fwd = normalize(vec3(fwd.x, clamp(fwd.y, -0.3, 0.3), fwd.z));
        p = sl_keep_in(p, base.y - (ray ? 1.2 : 0.5), 0.35);
        if (!ray) return sl_swim(lp, n, along, p, fwd, scale, 0.37, 0.0, 0.22, 3.2 * t + rot, 0.0);
        // (the wings beat slowly, the tips after the shoulders; beats and glides)
        float s = num, beat = 0.55 + 0.45 * smoothstep(-0.3, 0.5, sin(0.23 * t + rot));
        float ph = 2.1 * t + rot - 1.5 * s + 1.0 * along;
        float lift = 0.34 * beat * s * s * sin(ph) + 0.07 * s;
        float dl = 0.34 * beat * (2.0 * s * sin(ph) - 1.5 * s * s * cos(ph));
        float sd = sign(lp.z);
        n = normalize(vec3(n.x, n.y, n.z - sd * dl * n.y));
        lp.y += lift;
        lp.z *= 1.0 - 0.10 * beat * s * abs(sin(ph));
        if (along < -0.98) { lp.z += 0.12 * (lp.x + 0.3) * (lp.x + 0.3) * sin(0.9 * t + 2.0 * lp.x + rot); }
        return sl_swim(lp, n, along, p, fwd, scale, 0.6, 0.0, 0.0, 0.0, -0.22 * sg);
    }
    // 72 A JELLYFISH: the bell draws in quickly and opens slowly, it climbs on each stroke and sinks between; arms trail
    float T = 2.6 + 1.2 * tint.r, u = fract(t / T + tint.g);
    float sq = u < 0.28 ? smoothstep(0.0, 0.28, u) : 1.0 - smoothstep(0.28, 1.0, u);
    float hop = u < 0.35 ? smoothstep(0.0, 0.35, u) : 1.0 - smoothstep(0.35, 1.0, u);
    vec3  p = base + vec3(1.6 * sin(0.05 * t + rot), 0.9 * sin(0.067 * t + 2.0 * rot) + 0.10 * hop * scale, 1.6 * cos(0.043 * t + 1.3 * rot));
    p = sl_keep_in(p + sl_shy(p, 1.2, 0.4), base.y - 3.0, 0.5);
    float s = num;                                                          // (uv.y: 0 .. 0.45 the bell, 0.5 .. 1 what hangs)
    vec3  q = lp;
    if (s < 0.47) {
        float k = s / 0.45;
        q.xz *= 1.0 - 0.34 * sq * k * k;
        q.y = q.y * (1.0 + 0.16 * sq) - 0.02 * sq * k;
    } else {
        float k = (s - 0.5) * 2.0;
        q.xz *= mix(1.0 - 0.34 * sq, 0.8 + 0.2 * sin(0.4 * t + rot), k);
        float w = 1.6 * t - 5.0 * k + dot(lp.xz, vec2(17.0, 11.0));
        q.xz += vec2(sin(w), cos(0.8 * w + rot)) * (0.055 * k);
        q.y *= 1.0 - 0.08 * sq;
    }
    vec3 lean = normalize(vec3(0.25 * sin(0.05 * t + rot + 1.6), 1.0, 0.25 * cos(0.043 * t + 1.3 * rot + 1.6)));
    vec3 X = normalize(cross(lean, vec3(0, 0, 1))), Z = cross(X, lean);
    n = normalize(X * n.x + lean * n.y + Z * n.z);
    return p + (X * q.x + lean * q.y + Z * q.z) * scale;
}

// A DIVER'S BUBBLES (part 74): one puff left the mouth at base when the clock stood at t0; each bubble (num) lets go a
// little later, wobbles its way up, the big ones faster, and is gone at the surface. n: the ball's own normal.
vec3 sl_bubble(vec3 n, float num, vec3 base, float t0, float t) {
    float h1 = sl_hash(num * 6.31 + t0), h2 = sl_hash(num * 2.17 + 1.9 + t0), h3 = sl_hash(num * 9.73 + 4.2 + t0);
    float age = t - t0 - 0.9 * h1 * h1;
    float r = 0.0022 + 0.0125 * h2 * h2 * h2;
    float v = 0.20 + 9.0 * r + 0.10 * h3;
    float a = 6.2831853 * h3;
    vec3  p = base + vec3(cos(a), 0.0, sin(a)) * (0.03 + 0.10 * h1 * (1.0 - exp(-max(age, 0.0) * 0.8)));
    p.y += v * max(age, 0.0);
    p.xz += vec2(sin(7.0 * age + 6.0 * h1), cos(6.1 * age + 5.0 * h2)) * (0.012 + 0.4 * r) * smoothstep(0.0, 0.5, age);
    float top = scene.water_params.y + scene.water_swell.x;
    if (age <= 0.0 || p.y > top - r) return base - vec3(0.0, 500.0, 0.0);
    r *= smoothstep(0.0, 0.12, age) * (1.0 + 0.05 * (p.y - base.y));
    float flat_k = 1.0 - 0.35 * smoothstep(0.004, 0.012, r) * (0.8 + 0.2 * sin(17.0 * age + 6.0 * h1));      // (large ones are caps, and quiver)
    return p + n * vec3(r, r * flat_k, r);
}
