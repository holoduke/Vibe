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
