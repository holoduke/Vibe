#ifndef HASH_PCG_GLSL
#define HASH_PCG_GLSL
// PCG3D hash (Jarzynski & Olano 2020). The previous IGN-of-shifted-pixel
// "rand" made every sample at a pixel a near-copy of its neighbours' (seed
// offsets only shifted the IGN lattice), so shadow / AO jitter was strongly
// correlated and printed a fixed diagonal hatch into soft shadows.
uvec3 pcg3d(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}
float rand(uvec3 seed) {
    return float(pcg3d(seed).x) * (1.0 / 4294967296.0);
}
#endif
