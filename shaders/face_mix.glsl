// A FACE FROM MANY (engine/face_mix.h, docs/systems/characters.md): the moves of one person's mixed face - a quadratic B-spline
// over a box round the head, its left half; 3 x 10 bits a texel. The palette's row 93 of who has one: x = 1 + his field's first texel; the way
// from the head his haircut was made for to his own comes right after it.
// A spline, because its slope has no steps: the slope turns the normals.
#ifndef FACE_MIX_BINDING
#define FACE_MIX_BINDING 91      // (the scene's; skin_rt.comp has a set of its own)
#endif
layout(set = 0, binding = FACE_MIX_BINDING, std430) readonly buffer FaceMix {
    uint face_mix[];
};
struct FieldBox { ivec3 n; vec3 lo, hi; float range; };      // (engine/face_mix.h kFaceBox, kHairBox: the same numbers)
const FieldBox kFaceBox = FieldBox(ivec3(16, 44, 28), vec3(0.0, 1.580, -0.175), vec3(0.100, 1.900, 0.065), 0.016 / 511.0);
const FieldBox kHairBox = FieldBox(ivec3(10, 30, 20), vec3(0.0, 1.440, -0.190), vec3(0.180, 2.020, 0.190), 0.060 / 511.0);
const FieldBox kBodyBox = FieldBox(ivec3(16, 42, 16), vec3(0.0, 0.050, -0.320), vec3(0.600, 1.690, 0.280), 0.090 / 511.0);      // (engine/body_type.h; row 93's y: 1 + its first texel)

// The move at a place of the head (metres of the cast's files); n: the normal there, turned along, as long as it was.
vec3 field_shift(const FieldBox B, int first, vec3 p, inout vec3 n) {
    const float side = p.x < 0.0 ? -1.0 : 1.0;
    const vec3 cells = vec3(B.n - 1) / (B.hi - B.lo);
    const vec3 t = clamp((vec3(abs(p.x), p.yz) - B.lo) * cells, vec3(0.0), vec3(B.n - 1));
    const ivec3 i = ivec3(t + 0.5);
    const vec3 u = t - vec3(i), a = 0.5 - u, b = 0.5 + u;
    const vec3 w[3] = vec3[3](0.5 * a * a, 0.75 - u * u, 0.5 * b * b), s[3] = vec3[3](-a, -2.0 * u, b);      // weights, their slopes
    vec3 d = vec3(0.0), dx = vec3(0.0), dy = vec3(0.0), dz = vec3(0.0);
    for (int z = 0; z < 3; ++z) {
        const int Z = clamp(i.z + z - 1, 0, B.n.z - 1) * B.n.y;
        for (int y = 0; y < 3; ++y) {
            const int row = first + (Z + clamp(i.y + y - 1, 0, B.n.y - 1)) * B.n.x;
            vec3 v = vec3(0.0), vx = vec3(0.0);
            for (int x = 0; x < 3; ++x) {
                const int X = i.x + x - 1;
                const int k = int(face_mix[row + min(abs(X), B.n.x - 1)]);
                const vec3 c = vec3(bitfieldExtract(k, 0, 10), bitfieldExtract(k, 10, 10), bitfieldExtract(k, 20, 10)) * vec3(X < 0 ? -1.0 : 1.0, 1.0, 1.0);
                v += c * w[x].x; vx += c * s[x].x;
            }
            d  += v  * (w[y].y * w[z].z);
            dx += vx * (w[y].y * w[z].z);
            dy += v  * (s[y].y * w[z].z);
            dz += v  * (w[y].y * s[z].z);
        }
    }
    dx *= B.range * cells.x; dy *= B.range * cells.y; dz *= B.range * cells.z;
    const vec3 X = vec3(1, 0, 0) + dx, Y = vec3(0, 1, 0) + dy, Z = vec3(0, 0, 1) + dz;
    const vec3 m = n * vec3(side, 1, 1), q = cross(Y, Z) * m.x + cross(Z, X) * m.y + cross(X, Y) * m.z;      // (the cofactors: a normal stays square to its skin)
    const float l = dot(q, q);
    if (l > 1e-10) n = q * vec3(side, 1, 1) * (length(n) * inversesqrt(l));
    return d * vec3(side, 1, 1) * B.range;
}
vec3 face_mix_shift(int first, vec3 p, inout vec3 n) {
    if (p.y < 1.585 || p.y > 1.862 || p.z > -0.005) return vec3(0.0);      // (the field is nothing there)
    return field_shift(kFaceBox, first, p, n);
}
