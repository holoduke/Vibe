// Height and slope with respect to phase. The second harmonic leans the
// crest over the lee face. Keep the two in step for displacement and light.
vec2 beach_crest(float phase) {
    float c = cos(phase), s = sin(phase);
    return vec2(c + 0.34f * s * c, -s + 0.34f * (c * c - s * s));
}

// Two trains of ripples merge or split as the prevailing direction changes.
// xy coordinates in metres, output height and both slopes. The slow bend
// of the ridges contributes negligible slope compared to the crest itself.
vec3 beach_relief(vec2 p, float bend, float fork, float exposure) {
    // Whole cycles per 16 m keep the phases aligned on the 6400 m tile.
    const vec2 a = vec2(70.f, 23.f) * 0.39269908f, b = vec2(56.f, 29.f) * 0.39269908f;
    vec2 h = beach_crest(dot(p, a) + bend);
    vec2 k = beach_crest(dot(p, b) + 0.8f * bend);
    return 0.0045f * exposure * mix(vec3(h.x, h.y * a), vec3(k.x, k.y * b), fork);
}

// Dampness above the last reach of the sea. Water wicks up through the
// sand, even where the sheet of water left by the wave has drained away.
float beach_damp(float above, float width, float pockets) {
    float reach = width * (1.35f + 0.4f * pockets);
    return 1.0f - smoothstep(0.0f, max(reach, 0.001f), above);
}

// Dry sand people have walked over: old prints the wind has rounded, one
// on the other. Height and both slopes, as beach_relief. use: 0..1.
// A print is a longish hollow with a low rim; the cells are 0.40 m and
// 0.29 m wide, so a pit never reaches past its neighbour cells.
vec3 beach_dice(vec2 c) {
    vec3 q = fract(vec3(c.x, c.y, c.x) * vec3(0.1031f, 0.1030f, 0.0973f));
    q += dot(q, vec3(q.y, q.z, q.x) + 33.33f);
    return fract((vec3(q.x, q.x, q.y) + vec3(q.y, q.z, q.z)) * vec3(q.z, q.y, q.x));
}
vec3 beach_pits(vec2 p, float cell, float seed, float use) {
    vec2 g = floor(p / cell);
    vec3 sum = vec3(0.0f);
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
        vec2 c = g + vec2(float(i), float(j));
        vec3 r = beach_dice(c + seed);
        vec3 k = beach_dice(c + seed + 71.7f);
        float worn = smoothstep(r.z, r.z + 0.25f, use * 1.25f) * (0.45f + 0.55f * k.y);
        if (worn <= 0.0f) continue;
        vec2 d = p - (c + vec2(0.5f) + 0.8f * (vec2(r.x, r.y) - 0.5f)) * cell;
        float a = 6.2831853f * k.x;
        vec2 ax = vec2(cos(a), sin(a)), ay = vec2(-ax.y, ax.x);
        vec2 e = vec2(dot(d, ax) / (0.40f * cell), dot(d, ay) / (0.23f * cell));
        float s = dot(e, e);
        if (s > 2.25f) continue;
        // (1 - s/2.25)^2 (1.5 s - 1): a hollow, a rim outside s = 0.67, flat at the end
        float f = 1.0f - s / 2.25f, w = 1.5f * s - 1.0f;
        float ds = f * (1.5f * f - 2.0f / 2.25f * w);
        float deep = 0.075f * cell * worn;
        vec2 grad = 2.0f * (e.x / (0.40f * cell) * ax + e.y / (0.23f * cell) * ay);
        sum += deep * vec3(f * f * w, ds * grad.x, ds * grad.y);
    }
    return sum;
}
vec3 beach_trodden(vec2 p, float use) {
    return beach_pits(p, 0.40f, 3.0f, use) + beach_pits(p, 0.29f, 57.0f, 0.8f * use);
}
