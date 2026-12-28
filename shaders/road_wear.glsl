// A road's dents (src/engine/road_wear.h, which says what this is; dent_in there is the same, number for number: the car
// drops into the dent that is drawn). Read by road_mesh.glsl.
#ifndef ROAD_WEAR_GLSL
#define ROAD_WEAR_GLSL
const float RW_UV = 12288.0, RW_FLAG = 64.0, RW_CELL = 17.0;
uint rw_mix(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float rw_part(uint h, int k) { return float((h >> (10 * k)) & 1023u) / 1023.0; }
// s, x: metres along and across. g: how the surface leans there (metres a metre, along and across); returns how far in the dent
// the point is (0 at its rim and outside it, 1 in its middle); ring: 1 at the rim, fading both ways (where the sheet is broken);
// hole: how far inside the edge of its pothole, in parts of its size (below 0: outside it, or it has none).
float rw_dent(float s, float x, out vec2 g, out float ring, out float hole) {
    g = vec2(0.0); ring = 0.0; hole = -1.0;
    float c = floor(s / RW_CELL), side = x < 0.0 ? -1.0 : 1.0;
    uint a = rw_mix(uint(int(c)) * 2u + (side > 0.0 ? 1u : 0u) + 77u), b = rw_mix(a);
    if (rw_part(a, 0) > 0.62) return 0.0;
    vec2 at = vec2((c + 0.2 + 0.6 * rw_part(a, 1)) * RW_CELL, side * (1.58 + (rw_part(a, 2) < 0.5 ? -0.78 : 0.78) + 0.24 * (rw_part(b, 0) - 0.5)));
    vec2 r = vec2(0.5 + rw_part(b, 1), 0.30 + 0.28 * rw_part(b, 2));
    bool broken = rw_part(a, 0) < 0.20;
    float deep = broken ? 0.045 + 0.020 * rw_part(b, 0) : 0.020 + 0.030 * rw_part(b, 0);
    vec2 u = (vec2(s, x) - at) / r;
    float qq = dot(u, u);
    ring = smoothstep(0.35, 0.9, qq) * (1.0 - smoothstep(1.0, 2.3, qq));
    if (broken) hole = 0.50 + 0.15 * rw_part(b, 2) - length(u * vec2(1.0, 0.9)) + 0.34 * (noise2(vec2(s, x) * 3.4) - 0.5) + 0.12 * (noise2(vec2(s, x) * 13.0) - 0.5);
    float q = 1.0 - qq;
    if (q <= 0.0) return 0.0;
    g = 4.0 * deep * q * u / r;
    return q;
}
// MENDED MANY TIMES (the look alone): on a sheet gone grey in the sun lie stretches that were laid anew (10 to 30 m of a lane or of the
// road) and small patches, sawn out and filled, some fresh and black, some old and pale, each a centimetre proud of the sheet with tar in its joint.
// a: the colour, gl: the gloss, lean: the slope (as rw_dent's g), t: metres from the eye; paint keeps its own colour.
void rw_mend(float s, float x, float t, inout vec3 a, inout float gl, inout vec2 lean) {
    float fw = max(t * 0.0022, 0.004), paint = smoothstep(0.20, 0.34, dot(a, vec3(0.333)));
    float side = x < 0.0 ? -1.0 : 1.0, tone = 1.30 + 0.22 * (noise2(vec2(s * 0.06, x * 0.35 + 9.0)) - 0.5), tar = 0.0;
    vec3  tint = vec3(1.03, 1.0, 0.955);
    float rough = (noise2(vec2(s, x) * 5.0) - 0.5) * 0.07;
    {   // a stretch laid anew
        float c = floor(s / 47.0);
        uint a0 = rw_mix(uint(int(c)) * 3u + 901u), b0 = rw_mix(a0);
        bool both = rw_part(a0, 0) < 0.22, one = !both && rw_part(a0, 0) < 0.55 && (rw_part(a0, 1) < 0.5) == (side < 0.0);
        if (both || one) {
            float len = 5.0 + 10.0 * rw_part(b0, 0), at = (c + 0.36 + 0.28 * rw_part(b0, 1)) * 47.0;
            float sd = max(abs(s - at) - len, both ? -9.0 : 0.05 - abs(x)) + rough * 0.6;
            float in_p = 1.0 - smoothstep(-fw, fw, sd);
            float n = rw_part(a0, 2) < 0.62 ? 0.66 + 0.16 * rw_part(b0, 2) : 1.55;
            tone = mix(tone, n, in_p); tint = mix(tint, vec3(0.985, 1.0, 1.02), in_p);
            tar = (1.0 - smoothstep(0.016, 0.016 + fw, abs(sd))) * min(1.0, 0.035 / fw);
        }
    }
    for (int k = 0; k < 2; ++k) {      // patches: two sorts of cells, so that some lie together
        float cell = k == 0 ? 9.0 : 13.7, c = floor(s / cell);
        uint a0 = rw_mix(uint(int(c)) * 4u + (side > 0.0 ? 1u : 0u) + (k == 0 ? 3001u : 7001u)), b0 = rw_mix(a0);
        if (rw_part(a0, 0) > 0.46) continue;
        vec2 hs = vec2(0.30 + 1.25 * rw_part(b0, 0) * rw_part(b0, 0), 0.24 + 0.52 * rw_part(b0, 1));
        vec2 l = vec2(s - (c + 0.25 + 0.5 * rw_part(a0, 1)) * cell, abs(x) - mix(0.22 + hs.y, 2.82 - hs.y, rw_part(a0, 2)));
        l.x += (rw_part(b0, 2) - 0.5) * 0.35 * l.y;      // (never quite square)
        vec2 q = abs(l) - hs;
        float sd = max(q.x, q.y) + rough * 0.8;
        if (sd > 0.2) continue;
        float in_p = 1.0 - smoothstep(-fw, fw, sd), age = rw_part(rw_mix(b0), 0);
        tone = mix(tone, age < 0.6 ? 0.50 + 0.42 * age : 1.45 + 0.5 * (age - 0.6), in_p); tint = mix(tint, vec3(0.98, 1.0, 1.03), in_p);
        gl = mix(gl, age < 0.6 ? 0.34 : 0.16, in_p * (1.0 - paint));
        tar = max(tar * (1.0 - in_p), (1.0 - smoothstep(0.014, 0.014 + fw, abs(sd))) * min(1.0, 0.03 / fw));
        float w = 0.045 + fw, rim = clamp(1.0 - abs(sd) / w, 0.0, 1.0);
        vec2 out_ = q.x > q.y ? vec2(sign(l.x), 0.0) : vec2(0.0, sign(l.y) * side);
        lean -= out_ * rim * 0.010 / w * (1.0 - smoothstep(12.0, 26.0, t));
    }
    a *= mix(vec3(1.0), tint * tone, 1.0 - paint);
    a = mix(a, vec3(0.013), tar * 0.8 * (1.0 - 0.5 * paint));
    gl = mix(gl, 0.55, tar * 0.7);
}
#endif
