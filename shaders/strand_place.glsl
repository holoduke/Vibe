// Shoreside is outside the vertex shaders' fine height map. Carry the
// placement pass's ground normal in the unused whole parts of green and
// blue, leaving the instance layout and the fractional tint unchanged.
bool packed_ground_part(float part) {
    int id = int(part + 0.5);
    // Woodland debris uses the same slope frame for the visible and shadow mesh.
    return (id>=20 && id<=30) || (id>=41 && id<=52);
}
vec2 strand_pack(vec2 gb, vec3 n) {
    return min(gb, vec2(0.99)) + round(n.xz * 512.0) + 512.0;
}
vec3 strand_up(vec2 gb) {
    vec2 h = (floor(gb) - 512.0) / 512.0;
    return normalize(vec3(h.x, sqrt(max(1.0 - dot(h,h), 0.001)), h.y));
}
mat3 strand_frame(vec3 n) {
    vec3 x = normalize(vec3(n.y, -n.x, 0.0));
    return mat3(x, n, cross(x, n));
}
const float kStrandLift = 0.002;
// NO TWO STONES ALIKE (2026-12-28): a stone of the carpet is one of eight scanned shapes, made narrower, flatter or higher by where
// it lies (never wider: the ground was looked at under its full width). For the picture and the shadow alike.
vec3 stone_build(vec2 at) {
    vec3 h = fract(sin(vec3(dot(at, vec2(41.3, 17.9)), dot(at, vec2(23.7, 61.1)), dot(at, vec2(71.9, 11.3)))) * 951.135);
    return vec3(mix(0.72, 1.0, h.x), mix(0.78, 1.34, h.y * h.y), mix(0.72, 1.0, h.z));
}
// A boulder laid by hand of the rules on the CPU (rot < 0: the stones in the water, scatter.cpp) sinks out of sight at the end of its range.
const float kLaidRange = 250.0;
float stone_bury(float w, float rot, float dist) {
    float b = mod(w, 256.0) / 255.0 * 1.05;
    return rot < 0.0 ? mix(1.05, b, 1.0 - smoothstep(0.72 * kLaidRange, 0.97 * kLaidRange, dist)) : b;
}
