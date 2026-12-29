// NORTHBANK'S OWN SURFACES (2026-12-29): the circuit wore a public road's asphalt - wheel tracks in two lanes, tarred cracks,
// mended patches. Now a race track's: laid in three passes of the paver, close and even, black with rubber where the cars run
// (northbank_line.glsl: the line worked out from the lap itself), locked wheels' streaks where they brake, crumbs and dust off
// the line; and kerbs and run-offs that the same tyres have crossed. Pure functions of the place; needs noise2, tile_noise2,
// rm_hw_hash and rm_hw_plates (road_field.glsl).
#ifndef CIRCUIT_WEAR_GLSL
#define CIRCUIT_WEAR_GLSL
#include "northbank_line.glsl"

vec3 nbl_cell(uint i) {
    i %= NBL_CELLS;
    uint c = (NBL[i >> 1] >> ((i & 1u) * 16u)) & 0xffffu;
    return vec3((float(c & 255u) / 127.5 - 1.0) * NBL_HALF, float((c >> 8) & 15u) / 15.0, float(c >> 12) / 15.0);
}
// The racing line at a place of the lap: x metres right of the road's middle, y how hard they lean on the tyres, z how hard they brake.
vec3 nbl_at(float lap) {
    float g = mod(lap, NBL_LAP) * (float(NBL_CELLS) / NBL_LAP);
    uint i = uint(g) + NBL_CELLS; float f = fract(g), q = 1.0 - f;
    return (nbl_cell(i - 1u) * (q * q * q) + nbl_cell(i) * (4.0 + f * f * (3.0 * f - 6.0)) +
            nbl_cell(i + 1u) * (1.0 + 3.0 * f * (1.0 + f * q)) + nbl_cell(i + 2u) * (f * f * f)) / 6.0;
}
// The lap's metres from the road field's (counted from each road's own middle). False in the pit lane, whose metres overlap.
bool nbl_lap(vec2 wp, float s, out float lap) {
    lap = s + NBL_REF;
    return !(wp.y > -3700.0 && lap > 1000.0 && lap < 4000.0);
}

// Black streaks of tyres that slid: s along, y metres from the racing line. `often` 0..1.
float circuit_skids(float s, float y, float often, float fw) {
    float m = 0.0;
    for (int k = 0; k < 3; ++k) {
        float fk = float(k), per = 43.0 + 19.0 * fk, g = s / per + 0.37 * fk, c = floor(g);
        float h1 = rm_hw_hash(c * 1.7 + fk * 31.0), h2 = rm_hw_hash(c * 3.1 + fk * 17.0 + 5.0);
        float h3 = rm_hw_hash(c * 5.3 + fk * 7.0 + 2.0), h4 = rm_hw_hash(c * 7.9 + fk * 3.0 + 4.0);
        if (h1 > often) continue;
        float u = ((g - c) - 0.05 - 0.35 * h2) / (0.22 + 0.36 * h3);
        if (u <= 0.0 || u >= 1.0) continue;
        float at = y - (h4 - 0.5) * 3.0 - (h3 - 0.5) * 1.3 * u * u;              // (it drifts as it slides)
        float tyre = abs(abs(at) - 0.80);
        float w = (1.0 - smoothstep(0.105 - 0.5 * fw, 0.125 + 0.5 * fw, tyre)) * min(1.0, 0.23 / fw);
        float ribs = 1.0 - 0.35 * (1.0 - smoothstep(0.010, 0.030, fw)) * smoothstep(0.4, 1.0, abs(sin(tyre * 105.0)));
        float hop = 0.80 + 0.20 * noise2(vec2(s * 1.9, c));                       // (the wheel chatters)
        m = max(m, w * ribs * hop * smoothstep(0.0, 0.10, u) * (1.0 - smoothstep(0.55, 1.0, u)) * (at < 0.0 ? 0.35 + 0.65 * h2 : 0.35 + 0.65 * h3));
    }
    return m;
}

// THE START, painted on the asphalt: a chequered line and 24 numbered slots, two abreast, 12 m from one to the next on a side.
// p: x metres past the line (the way they race), y metres left of the middle; f: a pixel's size along x and along y.
// Returns x the white, y the yellow, z the black of the chequer, w the rubber of the cars that left there.
float nb_cov(float d, float w, float f) { return clamp((w - abs(d)) / f + 0.5, 0.0, 1.0) * min(1.0, 2.0 * w / f); }
float nb_digit(vec2 q, int n, vec2 f) {                                          // seven strokes; q: right, up from its middle
    const int kStrokes[10] = int[10](0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f);
    int m = kStrokes[clamp(n, 0, 9)];
    float side = nb_cov(abs(q.x) - 0.125, 0.034, f.x), flat_ = nb_cov(q.x, 0.159, f.x), c = 0.0;
    int up = q.y > 0.0 ? (q.x > 0.0 ? 2 : 32) : (q.x > 0.0 ? 4 : 16);
    if ((m & up) != 0) c = side * nb_cov(q.y, 0.30, f.y);
    if ((m & (q.y > 0.0 ? 1 : 8)) != 0) c = max(c, flat_ * nb_cov(abs(q.y) - 0.266, 0.034, f.y));
    if ((m & 64) != 0) c = max(c, flat_ * nb_cov(q.y, 0.034, f.y));
    return c;
}
vec4 circuit_start(vec2 p, vec2 f) {
    vec4 o = vec4(0.0);
    float line = nb_cov(p.x - 0.155, 0.465, f.x) * nb_cov(p.y, 4.90, f.y);
    if (line > 0.0) {
        vec2 c = clamp(sin(p / 0.31 * 3.14159265) * 0.197 / f, -1.0, 1.0);
        float white = 0.5 + 0.5 * c.x * c.y;
        o.x = line * white; o.z = line * (1.0 - white);
    }
    float base = p.y > 0.0 ? -10.0 : -16.0, row = floor((p.x - base + 5.0) / 12.0);
    vec2 q = vec2(p.x - base - 12.0 * row, abs(p.y) - 2.5);                      // (from the slot's front, from its middle)
    if (row > 0.5 || row < -11.5) return o;
    float box = nb_cov(q.x + 0.07, 0.07, f.x) * nb_cov(q.y, 1.42, f.y);
    box = max(box, nb_cov(q.x + 1.25, 1.25, f.x) * nb_cov(abs(q.y) - 1.35, 0.055, f.y));
    if (q.x > 0.05 && q.x < 0.95 && max(f.x, f.y) < 0.30) {
        int n = int(-row) * 2 + (p.y > 0.0 ? 1 : 2);
        vec2 r = vec2(p.y > 0.0 ? -q.y : q.y, q.x - 0.50);
        if (n < 10) box = max(box, nb_digit(r, n, f.yx));
        else box = max(box, r.x < 0.0 ? nb_digit(r + vec2(0.23, 0.0), n / 10, f.yx) : nb_digit(r - vec2(0.23, 0.0), n % 10, f.yx));
    }
    o.x = max(o.x, box);
    o.y = nb_cov(q.x + 0.64, 0.34, f.x) * nb_cov(q.y, 0.07, f.y);
    // (the driven wheels stand 3.6 m behind the slot's front and spin there)
    o.w = (1.0 - smoothstep(0.12, 0.17 + f.y, abs(abs(q.y) - 0.80))) * smoothstep(-4.0, -3.4, q.x) * (1.0 - smoothstep(-2.6, 6.6, q.x));
    return o;
}

// x: metres right of the road's middle, s: metres along (the field's), t: metres from the eye; tex, hgt: the asphalt's scan.
vec3 circuit_asphalt(vec2 wp, float x, float s, float t, vec3 tex, float hgt, bool painted, out float gloss, out float lvl) {
    float near = 1.0 - smoothstep(4.0, 30.0, t), fw = max(t * 0.0022, 0.004);
    float lap; bool race = nbl_lap(wp, s, lap);
    // -- the sheet: three passes, each length of a pass another load of the mix
    float pass_ = clamp(floor((x + 5.4) / 3.6), 0.0, 2.0), g = s / (87.0 + 13.0 * pass_) + 0.31 * pass_, load_ = floor(g);
    vec3 a = tex * vec3(0.880, 0.868, 0.850) * (0.93 + 0.14 * rm_hw_hash(load_ * 3.7 + pass_ * 17.3));
    a *= mix(0.91, 1.09, noise2(vec2(s * 0.013, x * 0.23 + 7.0)));
    a *= mix(0.95, 1.05, tile_noise2(wp, 0.9, vec2(0.0)));
    gloss = 0.17; lvl = 0.92;
    float micro = near * (1.0 - smoothstep(0.008, 0.031, fw)), grit = 0.5;
    if (near > 0.001) {
        grit = tile_noise2(wp, 41.0, vec2(13.0, 9.0));
        float aggregate = smoothstep(0.48, 0.81, 0.66 * hgt + 0.34 * grit);
        a *= 1.0 + micro * ((grit - 0.5) * 0.24 + (aggregate - 0.3) * 0.34);
        gloss += micro * 0.06 * aggregate;
    }
    // (every part below is worked out only where it can show: this is the whole lower half of a driver's picture)
    float across = abs(abs(x) - 1.8);
    if (across < 0.03 && near > 0.0) across += 0.010 * (noise2(vec2(s * 1.3, 4.0)) - 0.5) * near;
    float along = min(fract(g), 1.0 - fract(g)) * (87.0 + 13.0 * pass_);
    float joint = max((1.0 - smoothstep(0.007, 0.010 + fw, across)) * min(1.0, 0.017 / fw), 0.7 * (1.0 - smoothstep(0.010, 0.014 + fw, along)) * min(1.0, 0.024 / fw));
    a *= 1.0 - 0.38 * joint; lvl *= 1.0 - 0.6 * joint;

    // -- the rubber: two wheels' tracks run together into one dark band, wider and blacker where they brake and lean
    vec3 line = race ? nbl_at(lap) : vec3(0.0, 0.0, 0.1);
    float y = x - line.x, work = max(line.y, line.z), wide = 1.05 + 0.45 * line.y;
    float groove = 0.0, skid = 0.0, band = exp(-y * y / (2.0 * wide * wide));
    if (band > 0.008) {
        float fine = 1.0 - smoothstep(0.020, 0.075, fw);
        float streak = 0.62 * noise2(vec2(s * 0.031, y * 4.7 + 9.0)) + 0.38 * (fine > 0.0 ? mix(0.5, noise2(vec2(s * 0.12, y * 17.0)), fine) : 0.5);
        float wheels = exp(-(abs(y) - 0.80) * (abs(y) - 0.80) / 0.13);
        groove = (band - 0.008) * (0.52 + 0.48 * wheels) * mix(0.50, 1.0, work) * (0.45 + 0.95 * streak) * (race ? 1.0 : 0.5);
        groove = clamp(groove * mix(0.85, 1.15, noise2(vec2(s * 0.007, 3.3))), 0.0, 1.0);
    }
    if (abs(y) < 3.2 + fw) skid = circuit_skids(s, y, race ? 0.10 + 0.88 * work : 0.25, fw) * (race ? 0.35 + 0.65 * work : 0.4);
    // (it lies on the stones' tops; the pores between them stay as they were)
    float tops = mix(1.0, smoothstep(0.12, 0.62, hgt + 0.35 * (grit - 0.5)), 0.65 * near);
    float laid = 1.0 - (1.0 - 0.86 * groove) * (1.0 - 0.88 * skid);
    a = mix(a, vec3(0.0225, 0.0222, 0.0230) * (0.72 + 0.75 * hgt), laid * tops);
    gloss = mix(gloss, 0.33, laid * tops);
    lvl *= 1.0 - 0.38 * laid;

    // -- off the line nobody sweeps: dust lies there, and the crumbs the tyres throw out of a bend
    float off = smoothstep(1.9, 3.7, abs(y));
    if (off > 0.0) a *= 1.0 + 0.20 * off * (0.6 + 0.8 * noise2(vec2(s * 0.06, x * 0.9)));
    if (race && near > 0.01 && off * work > 0.05) {
        float id, e = rm_hw_plates(vec2(s * 23.0, x * 31.0), id);
        float crumb = step(1.0 - 0.085 * off * work, id) * smoothstep(0.22, 0.34 + 20.0 * fw, e) * (1.0 - smoothstep(9.0, 22.0, t));
        a = mix(a, vec3(0.017) * (0.7 + 1.8 * fract(id * 91.0)), crumb); lvl += 0.35 * crumb; gloss *= 1.0 - 0.5 * crumb;
    }
    // -- the edge: soil and grass cuttings blown on to it
    if (abs(x) > 4.75) {
    float soil = smoothstep(4.75, 5.45, abs(x)) * smoothstep(0.30, 0.75, tile_noise2(wp, 1.63, vec2(42.0)) * 0.6 + 0.5 * noise2(vec2(s * 0.10, x)) + 0.12 * (grit - 0.5));
    soil *= 1.0 - 0.7 * smoothstep(2.4, 3.9, line.x * sign(x));        // (not where they cut across it)
    a = mix(a, vec3(0.135, 0.118, 0.084), 0.42 * soil); gloss *= 1.0 - 0.5 * soil;
    }

    vec2 st = vec2(wp.x - 680.0, -3600.0 - wp.y);       // (tools/track/make_northbank.py: the line's place in the world; the straight runs along +x)
    if (st.x > -152.0 && st.x < 2.0 && abs(st.y) < 4.96) {
        vec2 f = vec2(fw);
#ifndef VIBE_BAKE
        // (seen flat along the straight, a pixel is far longer than it is wide)
        float flat_d = distance(wp, scene.camera_pos.xz), up = sqrt(max(t * t - flat_d * flat_d, 0.09));
        f.x = fw * clamp(t / up, 1.0, 60.0);
#endif
        vec4 m = circuit_start(st, f);
        float strip = 0.55 + 0.45 * noise2(vec2(s * 0.7, x * 9.0));
        a = mix(a, vec3(0.0225, 0.0222, 0.0230) * (0.72 + 0.75 * hgt), 0.72 * m.w * strip * tops);
        float worn = smoothstep(0.50, 0.86, tile_noise2(wp, 1.7, vec2(7.0)) * 0.5 + grit * 0.3 * near + hgt * 0.3 * near + 0.08);
        float keep = 1.0 - mix(0.12, 0.42 * worn, near) - 0.45 * m.w * strip;
        a = mix(a, vec3(0.030), m.z * keep);
        a = mix(a, vec3(0.56, 0.55, 0.52), m.x * keep);
        a = mix(a, vec3(0.60, 0.39, 0.035), m.y * keep);
        float laid_on = max(m.x, max(m.y, m.z)) * keep;
        gloss = mix(gloss, 0.31, laid_on); lvl *= 1.0 - 0.35 * laid_on;
    }
    if (painted && abs(abs(x) - 5.018) < 0.093 + max(fw, 0.01)) {      // -- two solid white lines, scrubbed black where the cars use all the road
        float jit = (tile_noise2(wp, 11.0, vec2(0.0)) - 0.5) * 0.010 * near;
        float paint = clamp((0.083 + jit - abs(abs(x) - 5.018)) / max(fw, 0.01) + 0.5, 0.0, 1.0) * min(1.0, 0.166 / max(fw, 0.01));
        float worn = smoothstep(0.50, 0.86, tile_noise2(wp, 1.7, vec2(7.0)) * 0.5 + grit * 0.3 * near + hgt * 0.3 * near + 0.08);
        paint *= 1.0 - mix(0.12, 0.42 * worn, near);
        float scrub = smoothstep(2.5, 4.0, line.x * sign(x)) * (0.35 + 0.65 * smoothstep(0.35, 0.75, noise2(vec2(s * 0.16, x * 6.0))));
        vec3 white = vec3(0.56, 0.55, 0.52) * mix(0.90, 1.0, tile_noise2(wp, 0.8, vec2(0.0)));
        a = mix(a, mix(white, vec3(0.075), 0.72 * scrub), paint);
        gloss = mix(gloss, 0.31, paint); lvl *= 1.0 - 0.35 * paint;
    }
    return a;
}

// The painted concrete beside it. what: 1 a kerb (raised strips, two metres from ridge to ridge), 2 a run-off's paint.
// bare: the concrete under the paint; x, s as above. Changes the colour, returns how much smoother it is there (0..1).
float circuit_paint(int what, vec2 wp, float x, float s, float t, vec3 bare, inout vec3 a) {
    float lap;
    if (!nbl_lap(wp, s, lap)) return 0.0;
    float near = 1.0 - smoothstep(6.0, 40.0, t), fw = max(t * 0.0022, 0.004), sd = sign(x), lat = abs(x) - 5.20;
    vec3 line = nbl_at(lap);
    float use = smoothstep(1.6, 3.7, line.x * sd);                               // (the cars come this close on this side)
    float fine = 1.0 - smoothstep(0.020, 0.075, fw);
    float grain = mix(0.5, tile_noise2(wp, 9.0, vec2(5.0, 1.0)), 1.0 - smoothstep(0.03, 0.12, fw));
    float blot = tile_noise2(wp, 1.1, vec2(3.0, 8.0));
    float streak = 0.55 * noise2(vec2(s * 0.05, lat * 6.0 + 2.0)) + 0.45 * mix(0.5, noise2(vec2(s * 0.21, lat * 21.0)), fine);
    float ridge = what == 1 ? 0.5 - 0.5 * cos(lap * 3.14159265) : 0.5;
    // paint gone down to the concrete, first on the ridges and where the wheels climb
    float gone = smoothstep(0.60, 0.80, 0.55 * grain + 0.45 * blot + (what == 1 ? 0.16 * use * ridge + 0.05 * use : 0.04));
    a = mix(a, bare * vec3(0.62, 0.60, 0.56), 0.80 * gone);
    // dirt that washes into the hollows
    a *= 1.0 - (what == 1 ? 0.30 : 0.16) * (1.0 - ridge) * (0.4 + 0.8 * blot);
    // rubber
    float black = what == 1 ? use * (1.0 - smoothstep(0.35, 1.15, lat + 0.5 * (streak - 0.5))) * smoothstep(0.30, 0.66, streak + 0.10 * ridge)
                            : circuit_skids(s, x - line.x - sd * 2.2, 0.75, fw) + 0.30 * use * smoothstep(0.45, 0.8, streak) * (1.0 - smoothstep(0.5, 3.0, lat));
    black = clamp(black, 0.0, 1.0) * mix(1.0, 0.65 + 0.6 * grain, near);
    a = mix(a, vec3(0.021, 0.020, 0.021), 0.80 * clamp(black, 0.0, 1.0));
    return clamp(0.8 * black, 0.0, 1.0) - 0.4 * gone;
}
#endif
