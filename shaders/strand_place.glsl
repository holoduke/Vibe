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
// NO TWO LEAVES ALIKE (2026-12-30): a fallen leaf (part 21) is one mesh, curled along its rib, cupped across it and twisted by where
// it lies; one in three is loose and rocks on its stalk when it blows. For the picture and the shadow alike.
// `gust` 0..1 the wind here, `time` the plants' clock. Mesh units: 14 cm long (x), 8 wide (z).
bool loose_leaf(float part) { return int(part + 0.5) == 21; }
void leaf_shape(inout vec3 p, inout vec3 n, vec2 at, float gust, float time) {
    vec3  h = fract(sin(vec3(dot(at, vec2(41.3, 17.9)), dot(at, vec2(23.7, 61.1)), dot(at, vec2(71.9, 11.3)))) * 951.135);
    float curl = mix(-0.35, 1.0, h.x) * 3.4, cup = mix(0.1, 1.5, h.y) * 6.0, tw = (h.z - 0.5) * 9.0;
    float loose = step(0.66, fract(h.x * 7.31 + h.z * 3.17)) * gust;
    float rock = loose * (0.16 + 0.10 * sin(time * (7.0 + 4.0 * h.y) + 40.0 * h.z) + 0.05 * sin(time * 17.0 + 9.0 * h.x));
    float a = tw * p.x;
    p.y += curl * p.x * p.x + max(-curl, 0.0) * 0.0053 + cup * p.z * p.z + p.z * sin(a) + abs(tw) * 0.0014 + rock * (p.x + 0.0725);
    vec2 g = vec2(2.0 * curl * p.x + p.z * tw * cos(a) + rock, 2.0 * cup * p.z + sin(a));
    n = normalize(n - vec3(g.x, 0.0, g.y) * n.y);
}
// How hard it blows on a leaf: the wind's strength, in gusts that run over the ground.
float leaf_gust(vec2 at, vec3 wind, float time) {
    float run = dot(at, wind.xy) * 0.55 - time * 1.9;
    return smoothstep(0.12, 0.65, wind.z) * smoothstep(0.15, 0.95, 0.5 + 0.5 * sin(run) * sin(0.37 * run + dot(at, vec2(-wind.y, wind.x)) * 0.31));
}
// NO TWO STONES ALIKE (2026-12-28): a stone of the carpet is one of eight scanned shapes, made narrower, flatter or higher by where
// it lies (never wider: the ground was looked at under its full width). For the picture and the shadow alike.
vec3 stone_build(vec2 at) {
    vec3 h = fract(sin(vec3(dot(at, vec2(41.3, 17.9)), dot(at, vec2(23.7, 61.1)), dot(at, vec2(71.9, 11.3)))) * 951.135);
    return vec3(mix(0.72, 1.0, h.x), mix(0.78, 1.34, h.y * h.y), mix(0.72, 1.0, h.z));
}
// Winter's snow lies deeper than most of these stand out of the ground: only a stone well over it is there. (One that just broke the
// surface was a bright flat chip on the snow, its foot cut off by a sheet with no trace of it.) Asked where they are placed, by the
// flattest guess, by the picture and by the shadow's map (until 2027-01-02 not there: a shadow lay on the snow with nothing to cast it).
// half_h: half the mesh's height (uv.y; under 0.45 for all: test_stone_carpet.cpp).
bool stone_snowed_in(float half_h, float build_y, float scale, float bury, float snow) { return 2.0 * half_h * build_y * scale * (1.0 - bury) < snow * 0.42; }
// A boulder laid by hand of the rules on the CPU (rot < 0: the stones in the water, scatter.cpp) sinks out of sight at the end of its range.
const float kLaidRange = 250.0;
float stone_bury(float w, float rot, float dist) {
    float b = mod(w, 256.0) / 255.0 * 1.05;
    return rot < 0.0 ? mix(1.05, b, 1.0 - smoothstep(0.72 * kLaidRange, 0.97 * kLaidRange, dist)) : b;
}
