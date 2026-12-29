// media_wall.glsl - part of cube.frag (included there). A WALL OF LIGHT (2026-12-29; the city of towers, tools/planet/highmill_*.py): the
// material of texture index -96 .. -99 (src/engine/facade_glass.h). No picture and no film: the wall draws what moves on it itself, out of its
// own texture coordinates and the time.
//   -96  flow      liquid light, slow                                   coordinates in metres
//   -97  script    a sign in a writing that does not exist              one unit a character, one a line
//   -98  koi       large fish of light, swimming in the dark            metres
//   -99  lines     contour lines that run over the wall                 metres
//   -100 .. -107   a film (systems/live_screens.h)                       0 .. 1 across and up
// The part of the coordinate over 256 (u = 256 x number + ..) is the wall's own number: its colours, its rhythm, its writing.
// Close by it is a grid of lamps, ten a metre; far away what is finer than a pixel fades into its mean (kMwMean, the same rt.cpp gives a
// mirror's ray), so that nothing crawls.
#ifndef VIBE_MEDIA_WALL_GLSL
#define VIBE_MEDIA_WALL_GLSL
float mw_hash(vec2 p) { vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float mw_noise(vec2 p) {
    vec2 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mw_hash(i), mw_hash(i + vec2(1, 0)), f.x), mix(mw_hash(i + vec2(0, 1)), mw_hash(i + vec2(1, 1)), f.x), f.y);
}
// two colours a wall, t from the one to the other
vec3 mw_tone(float t, float number) {
    int k = int(mod(number, 5.0));
    vec3 a = k == 0 ? vec3(0.02, 0.62, 1.00) : k == 1 ? vec3(0.30, 0.04, 1.00) : k == 2 ? vec3(0.00, 0.85, 0.55) : k == 3 ? vec3(1.00, 0.05, 0.10) : vec3(0.30, 0.60, 1.00);
    vec3 b = k == 0 ? vec3(1.00, 0.04, 0.50) : k == 1 ? vec3(1.00, 0.28, 0.03) : k == 2 ? vec3(0.06, 0.16, 1.00) : k == 3 ? vec3(1.00, 0.46, 0.05) : vec3(0.90, 0.35, 1.00);
    return mix(a, b, clamp(t, 0.0, 1.0));
}
float mw_seg(vec2 p, vec2 a, vec2 b) { vec2 q = p - a, d = b - a; return length(q - d * clamp(dot(q, d) / max(dot(d, d), 1e-6), 0.0, 1.0)); }

vec3 mw_flow(vec2 p, float n, float t) {
    vec2 q = p * 0.055 + vec2(n * 7.3, n * 3.1);
    for (int i = 0; i < 4; ++i) q += 0.55 * sin(q.yx * (1.35 + 0.42 * float(i)) + vec2(0.13, -0.10) * t + vec2(float(i) * 1.7, n));
    float v = 0.5 + 0.5 * sin(q.x * 2.1 + q.y * 1.3);
    float ridge = exp(-5.5 * abs(sin(q.x * 1.6 - q.y * 0.9)));
    return mw_tone(v, n) * (0.10 + 0.55 * v * v + 1.05 * ridge) + vec3(0.9, 0.95, 1.0) * 0.16 * pow(ridge, 6.0);
}
// one character: a few strokes over a lattice of 3 x 4 points, some with a dot or a ring
float mw_glyph(vec2 f, float id) {
    vec2  p = vec2((f.x - 0.5) * 2.6 + 1.0, (f.y - 0.5) * 3.7 + 1.5);      // (0 .. 2 across, 0 .. 3 up)
    float d = 9.0;
    int   strokes = 3 + int(mw_hash(vec2(id, 1.0)) * 3.0);
    for (int i = 0; i < strokes; ++i) {
        float a = mw_hash(vec2(id, 3.0 + float(i) * 2.0)), b = mw_hash(vec2(id, 4.0 + float(i) * 2.0));
        vec2  o = vec2(floor(a * 2.999), floor(b * 3.999));
        vec2  way = i % 3 == 0 ? vec2(o.x < 1.5 ? 2.0 - o.x : -o.x, 0.0) : i % 3 == 1 ? vec2(0.0, o.y < 1.5 ? 3.0 - o.y : -o.y) : vec2(o.x > 0.5 ? -1.0 : 1.0, o.y > 1.5 ? -1.4 : 1.4);
        d = min(d, mw_seg(p, o, o + way));
    }
    float r = mw_hash(vec2(id, 21.0));
    if (r > 0.72) d = min(d, abs(length(p - vec2(1.0, r > 0.86 ? 0.8 : 2.2)) - 0.5));
    return d;
}
vec3 mw_script(vec2 uv, vec2 w, float n, vec3 tint, float t) {
    vec2  id = floor(uv), f = uv - id;
    float turn = floor((t + 11.0 * mw_hash(id + n)) / 14.0);      // (now and then one becomes another)
    float d = mw_glyph(f, id.x * 7.0 + id.y * 131.0 + n * 977.0 + turn * 17.0);
    float px = max(w.x * 2.6, w.y * 3.7);
    float tube = clamp((0.15 - d) / max(px, 0.02) + 0.5, 0.0, 1.0), core = clamp((0.06 - d) / max(px, 0.03) + 0.5, 0.0, 1.0);
    vec3  c = tint * (1.35 * tube + 0.45 * exp(-3.4 * max(d - 0.1, 0.0))) + vec3(0.34) * core;
    c = mix(c, tint * 0.62, smoothstep(0.35, 1.1, px));
    // (one sign in nine has a tube that is on its way out)
    float bad = step(mw_hash(vec2(n, 5.0)), 0.11) * step(0.5, mw_hash(vec2(id.x + id.y, n)));
    return c * (1.0 - bad * 0.75 * step(0.55, mw_noise(vec2(t * 9.0, n)) * step(0.45, mw_noise(vec2(t * 0.7, n + 3.0)) + 0.2)));
}
// a koi from above at the origin, its head toward +x, two units long: x how much of the fish is here, y where along it, z the fins' share
vec3 mw_fish(vec2 p, float t) {
    p.y -= 0.16 * sin(2.6 * p.x - 3.6 * t) * (0.9 - p.x) * 0.55;
    float x = p.x;
    float half_w = 0.28 * sqrt(max(1.0 - pow(abs(x * 0.95 - 0.12), 2.0) * 1.05, 0.0)) * smoothstep(-1.15, 0.35, x);
    float body = step(-0.92, x) * step(x, 1.12) * smoothstep(0.03, -0.03, abs(p.y) - half_w);
    float tail = smoothstep(0.05, -0.05, abs(p.y) - (-x - 0.72) * 0.62) * smoothstep(-1.62, -1.35, x + 0.18 * cos(p.y * 7.0)) * step(x, -0.72);
    vec2  s = vec2(x - 0.32, abs(p.y) - 0.18);
    float fin = smoothstep(0.05, -0.05, length(s * vec2(1.0, 0.8) - vec2(-0.16, 0.16)) - 0.20) * step(0.0, s.y) * step(x, 0.40);
    return vec3(body, x, max(tail, 0.75 * fin) * (1.0 - body));
}
vec3 mw_koi(vec2 p, float n, float t) {
    const vec2 kCell = vec2(26.0, 20.0);
    vec2  id = floor(p / kCell), q = p - id * kCell;
    // the water: dark, a net of light on it
    vec2  c = p * 0.24; for (int i = 0; i < 3; ++i) c += 0.6 * sin(c.yx * 1.4 + vec2(0.35, -0.29) * t + float(i) * 2.0);
    float net = pow(1.0 - abs(sin(c.x) * cos(c.y)), 7.0);
    vec3  col = vec3(0.004, 0.018, 0.045) + vec3(0.02, 0.22, 0.34) * (0.10 + 0.55 * net);
    for (int i = 0; i < 3; ++i) {
        float h = mw_hash(id + float(i) * 13.1 + n * 3.7), a = t * (0.10 + 0.06 * h) + 6.28 * h + float(i) * 2.1;
        vec2  r = kCell * vec2(0.30, 0.27), m = kCell * 0.5 + r * vec2(cos(a), sin(a * (i == 1 ? 2.0 : 1.0))), v = normalize(r * vec2(-sin(a), cos(a * (i == 1 ? 2.0 : 1.0)) * (i == 1 ? 2.0 : 1.0)));
        float len = 2.6 + 1.3 * h;
        vec2  o = (q - m) / len;
        vec3  k = mw_fish(vec2(dot(o, v), dot(o, vec2(-v.y, v.x))), t * 1.3 + 9.0 * h);
        float patch_ = smoothstep(0.46, 0.56, mw_noise(vec2(dot(o, v), dot(o, vec2(-v.y, v.x))) * 2.6 + 40.0 * h));
        vec3  skin = mix(vec3(1.0, 0.92, 0.84), i == 2 ? vec3(1.0, 0.55, 0.05) : vec3(1.0, 0.10, 0.02), patch_);
        col = mix(col, skin * 1.25, k.x);
        col += (i == 2 ? vec3(1.0, 0.5, 0.1) : vec3(1.0, 0.24, 0.16)) * 0.75 * k.z;
    }
    return col;
}
vec3 mw_lines(vec2 p, float w, float n, float t) {
    vec2  q = p * vec2(0.045, 0.030) + n * 5.0;
    float v = mw_noise(q + vec2(0.05, 0.02) * t) + 0.5 * mw_noise(q * 2.1 - vec2(0.03, 0.06) * t) + 0.25 * mw_noise(q * 4.3 + 0.05 * t);
    float f = v * 13.0, g = max(length(vec2(dFdx(f), dFdy(f))), 1e-4);
    float e = abs(fract(f) - 0.5), line = clamp((0.5 - e - 0.40) * 0.0 + (0.09 - (0.5 - e)) / g + 0.5, 0.0, 1.0);
    line = mix(line, 0.18, smoothstep(0.35, 1.0, g));
    float wave = 0.35 + 0.65 * pow(0.5 + 0.5 * sin(v * 5.0 - 0.5 * t + n), 3.0);
    return mw_tone(v * 0.75, n) * (line * 1.9 * wave + 0.02);
}
// A FILM: its brightness and its colour picture (binding 88), as the .mp4 has them (BT.709, 16 .. 235). Close by it is a wall of lamps, one a pixel
// of the film, each a red, a green and a blue one; in between the wall's cabinets, a hair darker at their edges. Now and then the picture tears.
const int kMwFilms = 8;
layout(set = 0, binding = 88) uniform sampler2D u_film[2 * kMwFilms];
vec3 mw_film_at(int k, vec2 st, vec2 dx, vec2 dy) {
    float y = (textureGrad(u_film[k], st, dx, dy).r * 255.0 - 16.0) / 219.0;
    vec2  c = (textureGrad(u_film[k + kMwFilms], st, dx, dy).rg * 255.0 - 128.0) / 224.0;
    vec3  rgb = clamp(vec3(y + 1.5748 * c.y, y - 0.1873 * c.x - 0.4681 * c.y, y + 1.8556 * c.x), 0.0, 1.0);
    return pow(rgb, vec3(2.2));
}
vec3 mw_film(int k, vec2 uv, vec2 dx, vec2 dy, float t) {
    if (k >= kMwFilms) return vec3(0.0);      // (not read yet)
    vec2  st = vec2(uv.x, 1.0 - uv.y), size = vec2(textureSize(u_film[k], 0));
    // (a tear: a quarter of a second, some of the bands pushed aside, their colours apart)
    float beat = floor(t * 4.0), torn = step(0.985, mw_hash(vec2(beat, float(k) + 0.5))), apart = 0.0;
    if (torn > 0.5) {
        float band = floor(st.y * 24.0), h = mw_hash(vec2(band, beat));
        st.x += (h - 0.5) * 0.10 * step(0.62, h); apart = 0.006;
    }
    vec2  px = st * size, w = max(abs(dx), abs(dy)) * size;
    float near = smoothstep(0.42, 0.14, max(w.x, w.y));
    vec2  at = mix(st, (floor(px) + 0.5) / size, step(0.001, near));
    vec3  c = mw_film_at(k, at, dx, dy);
    if (apart > 0.0) { c.r = mw_film_at(k, at + vec2(apart, 0.0), dx, dy).r; c.b = mw_film_at(k, at - vec2(apart, 0.0), dx, dy).b; }
    // the lamps: three upright bars a pixel, dark between
    vec2  f = fract(px);
    vec3  bar = smoothstep(vec3(0.17), vec3(0.10), abs(vec3(f.x) - vec3(0.2, 0.5, 0.8))) * smoothstep(0.42, 0.30, abs(f.y - 0.5));
    c *= mix(vec3(1.0), bar * 3.6 + 0.05, near);
    // the cabinets: 64 pixels a side
    vec2  e = abs(fract(px / 64.0 - 0.5) - 0.5) * 64.0;
    c *= 1.0 - 0.22 * smoothstep(1.0, 0.0, min(e.x, e.y)) * smoothstep(1.2, 0.5, max(w.x, w.y));
    return c;
}
const vec3 kMwMean = vec3(0.34, 0.24, 0.42);
// kind 0 .. 3 (above), night 0 .. 1, tint the material's own colour. The light that comes off the wall to the eye.
vec3 media_wall(vec3 P, vec3 N, vec2 uv, float night, int kind, vec3 tint) {
    float n = kind >= 4 ? 0.0 : floor(uv.x / 256.0), t = mod(scene.water_params.w, 7200.0) + n * 37.0;
    uv.x -= n * 256.0;
    vec2  w = max(fwidth(uv), vec2(1e-5));
    if (max(w.x, w.y) > 128.0) w = vec2(0.05);      // (across the step from one number to the next: there is none within a wall)
    vec3  c;
    if (kind >= 4) c = mw_film(kind - 4, uv, dFdx(uv) * vec2(1.0, -1.0), dFdy(uv) * vec2(1.0, -1.0), t) * tint * 2.1;
    else if (kind == 1) c = mw_script(uv, w, n, tint, t);
    else {
        // (a grid of lamps, ten a metre: the picture in steps of a lamp, each a round one with dark between)
        float near = smoothstep(0.045, 0.015, max(w.x, w.y));
        vec2  p = mix(uv, (floor(uv * 10.0) + 0.5) * 0.1, step(0.001, near));
        c = (kind == 0 ? mw_flow(p, n, t) : kind == 2 ? mw_koi(p, n, t) : mw_lines(p, max(w.x, w.y), n, t)) * tint;
        float dot_ = smoothstep(0.46, 0.30, length(fract(uv * 10.0) - 0.5));
        c *= mix(1.0, 1.75 * dot_ + 0.06, near);
    }
    float ndv = abs(dot(N, normalize(scene.camera_pos.xyz - P)));
    c *= mix(1.35, 0.85, night) * (0.45 + 0.55 * smoothstep(0.0, 0.5, ndv));      // (less by night: the eye is wide open then, and what is too bright has no colour)
    return c + iw_day_light(N) * 0.022 * (1.0 - night);      // (the dark glass over the lamps, by day)
}
#endif
