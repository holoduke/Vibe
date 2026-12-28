// Rock detail + small-stone shape.
//
// Rocks are REAL MESHES (world_props.cpp builds the formations at up to
// 20k triangles; scatter.vert shapes the small stones from a unit
// icosphere). The earlier version ray-marched an implicit surface inside
// a bounding hull; that field was not a true distance (noise-displaced
// sphere, hard strata), so the sphere tracer overstepped - rocks deformed
// with the view angle and whole rocks vanished when grazing rays ran out
// of steps - and the ray-traced shadow / collider used a different,
// coarser mesh than the surface that was drawn.
//
// What stays per pixel here is the joints of the limestone slabs; grain and
// relief come from the rock scan (slot 7).
#ifndef VIBE_ROCK_GLSL
#define VIBE_ROCK_GLSL

// Object space of the formations: unit rock centred at kRockC, y up.
const vec3 kRockC = vec3(0.0, 0.35, 0.0);

float rk_h3(vec3 p) {
    p = fract(p * 0.3183099 + vec3(0.1));
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
float rk_vnoise(vec3 x) {
    vec3 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(rk_h3(i), rk_h3(i + vec3(1, 0, 0)), f.x),
                   mix(rk_h3(i + vec3(0, 1, 0)), rk_h3(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(rk_h3(i + vec3(0, 0, 1)), rk_h3(i + vec3(1, 0, 1)), f.x),
                   mix(rk_h3(i + vec3(0, 1, 1)), rk_h3(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
float rk_fbm(vec3 p, int oct) {
    float a = 0.5, s = 0.0;
    for (int i = 0; i < oct; ++i) { s += a * rk_vnoise(p); p = p * 2.03 + vec3(5.1, 1.7, 9.3); a *= 0.5; }
    return s;
}
float rk_h1(float x) { float p = fract(x * 0.1031); p *= p + 33.33; p *= p + p; return fract(p); }

// (2026-12-28, the owner: "snake trail like spots on those rocks". Cracks were drawn here where a smooth noise passes its middle
// value: the contour lines of a map, which wind and close into loops - a hand wide on a large boulder. The fine relief is the rock
// scan's now, in cube.frag and scatter.frag. Never draw a crack as abs(noise - 0.5).)
//
// The fissures of a limestone pavement: long joints one way, short ones across from joint to joint, as the rock breaks. p: the slab
// from above, object units; returns how far the nearest is.
float rk_joint_at(float k, float seed) { return k + 0.6 * (rk_h1(k + seed) - 0.5); }
float rk_joint_dist(float x, float seed, out float cell) {
    cell = floor(x);
    float lo = rk_joint_at(cell, seed), hi = rk_joint_at(cell + 1.0, seed);
    if (x < lo)       { hi = lo; cell -= 1.0; lo = rk_joint_at(cell, seed); }
    else if (x >= hi) { lo = hi; cell += 1.0; hi = rk_joint_at(cell + 1.0, seed); }
    return min(x - lo, hi - x);
}
float rk_joints(vec2 p, float seed) {
    float c = cos(seed), s = sin(seed), k, j;
    p = vec2(c * p.x - s * p.y, s * p.x + c * p.y);
    p += 0.14 * (vec2(rk_vnoise(vec3(p * 1.6, seed)), rk_vnoise(vec3(p * 1.6, seed + 7.0))) - 0.5);
    float a = rk_joint_dist(p.x / 0.44 + 40.0, seed, k) * 0.44;
    float b = rk_joint_dist(p.y / 0.66 + 40.0 + 5.0 * rk_h1(k + 3.0 * seed), seed + 11.0 * k, j) * 0.66;
    return min(a, b);
}
// Their depth at p (object units, negative = into the rock); e: a pixel; cav: how deep in one the point is (0..1), for the colour.
float rock_grike(vec3 p, float seed, float grike, float e, out float cav) {
    float w = max(0.0015 + 0.0085 * pow(rk_vnoise(p * 3.0 + seed), 2.0), e);          // (here a line, there a gap; never under a pixel)
    float g = (1.0 - smoothstep(0.3 * w, w, rk_joints(p.xz, seed))) * grike;
    cav = g;
    return -1.2 * w * g;
}
// Shading normal: the mesh normal `n` (object space, unit) bent by the gradient of rock_grike (4-tap tetrahedron, step `e`).
vec3 rock_grike_normal(vec3 p, vec3 n, float seed, float grike, float e, out float cav) {
    float c;
    const vec2 k = vec2(1.0, -1.0);
    vec3 g = (k.xyy * rock_grike(p + k.xyy * e, seed, grike, e, c) + k.yyx * rock_grike(p + k.yyx * e, seed, grike, e, c) +
              k.yxy * rock_grike(p + k.yxy * e, seed, grike, e, c) + k.xxx * rock_grike(p + k.xxx * e, seed, grike, e, c)) / (4.0 * e);
    rock_grike(p, seed, grike, e, cav);
    g -= n * dot(g, n);                         // tangential part only
    return normalize(n - g);
}

// ---- Small stones (scatter.vert): radius of the stone along unit
// direction d. A boulder is what is left of a block after it has been
// broken along a handful of planes: the radius is the soft minimum of the
// distances to `kStonePlanes` random planes (soft = worn edges), with a
// little low-frequency swelling. Star-shaped by construction, so a unit
// icosphere pushed out to it is always a valid mesh.
const int kStonePlanes = 7;          // (was 9 at sharpness 11: crisp corners on a 320-triangle stone read as spikes - the owner: "no spikey rocks, much more smooth")
float stone_radius(vec3 d, float seed) {
    const float ks = 5.5;                       // edge sharpness (higher = crisper): worn, rounded edges
    float acc = exp(-ks * 1.25);                // bounding sphere
    for (int i = 0; i < kStonePlanes; ++i) {
        float fi = float(i);
        vec3 n = normalize(vec3(rk_h1(seed + fi * 3.1), rk_h1(seed + fi * 5.7 + 1.3), rk_h1(seed + fi * 7.9 + 2.1)) * 2.0 - 1.0 +
                           vec3(0.0, i < 2 ? 0.9 : 0.0, 0.0));        // the first two lean upward: a top face
        float hgt = 0.68 + 0.28 * rk_h1(seed + fi * 11.3 + 4.0);
        float c = dot(d, n);
        if (c > 0.05) acc += exp(-ks * (hgt / c));
    }
    float r = -log(acc) / ks;
    return r * (1.0 + 0.16 * (rk_fbm(d * 1.5 + seed, 3) - 0.5));
}
#endif
