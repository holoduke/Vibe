// The long wind waves in the distance use a triangular lattice. Each
// vertex owns one sample of the live wave field, shared across every
// triangle meeting there. Both sides of an edge see the same two samples.
struct SeaPatch {
    vec2 cell;
    float stepSign;
    vec3 weights;
};

SeaPatch sea_patch(vec2 p) {
    vec2 lattice = vec2(p.x - 0.577350269f * p.y, 1.154700538f * p.y);
    SeaPatch patchData;
    patchData.cell = floor(lattice);
    vec2 f = lattice - patchData.cell;
    patchData.stepSign = 1.0f;
    if (f.x + f.y > 1.0f) {
        f = 1.0f - f;
        patchData.cell += vec2(1.0f);
        patchData.stepSign = -1.0f;
    }
    // Unit sum of squares keeps wave energy constant in the blend.
    vec3 b = vec3(max(0.0f, 1.0f - f.x - f.y), f.x, f.y);
    patchData.weights = normalize(b * b * (3.0f - 2.0f * b));
    return patchData;
}

vec2 sea_patch_vertex(SeaPatch data, int corner) {
    return data.cell + data.stepSign * vec2(corner == 1 ? 1.0f : 0.0f, corner == 2 ? 1.0f : 0.0f);
}

vec2 sea_patch_centre(vec2 cell) {
    return vec2(cell.x + 0.5f * cell.y, 0.866025404f * cell.y);
}

// Stable phase, heading and wavelength for a vertex. Unsigned arithmetic
// keeps the same result at negative chart coordinates and across GPUs.
vec4 sea_patch_key(vec2 cell, uint seed) {
    uint v = uint(int(cell.x)) * 0x9e3779b9u + uint(int(cell.y)) * 0x85ebca6bu + seed;
    uint s = v * 747796405u + 2891336453u;
    uint h = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    h ^= h >> 22u;
    return vec4(float(h & 255u), float((h >> 8u) & 255u),
                float((h >> 16u) & 255u), float(h >> 24u)) / 255.0f;
}

float sea_patch_fade(float dist) {
    return smoothstep(60.0f, 220.0f, dist);
}
