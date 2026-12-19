// Keep the root anchored. The tread folds the stem along the ground, leaving short stubble
// in the centre and progressively longer bent tips at the margins. Offset is relative to the root.
vec3 crushed_stem(vec3 offset, vec3 up, vec2 push) {
    float h = max(0.0, dot(offset, up));
    vec3 along = vec3(push.x, 0.0, push.y);
    along -= up * dot(along, up);
    along *= inversesqrt(max(0.001, dot(along, along)));
    return offset + h * (0.68 * along - 0.91 * up);
}
