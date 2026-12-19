// Metres in the water column. Keep the coastal sediment near the bottom
// instead of keying it to the viewing angle or the distance to the camera.
float sea_shelf(float depth) {
    return 1.0f - smoothstep(0.35f, 5.8f, depth);
}

// Relative to the local extinction coefficient. Red dies out first.
// In the surf suspended sand scatters more of the blue light.
vec3 sea_extinction(float shelf) {
    return mix(vec3(2.16f, 0.88f, 0.76f), vec3(1.86f, 0.90f, 1.04f), shelf);
}

vec3 sea_albedo(vec3 pigment, float shelf) {
    vec3 clear = vec3(0.013f, 0.086f, 0.168f) + pigment * vec3(0.10f, 0.24f, 0.38f);
    vec3 shoal = vec3(0.029f, 0.24f, 0.24f) + pigment * vec3(0.12f, 0.48f, 0.56f);
    return mix(clear, shoal, shelf);
}

// The open sea can be a metre below the inland datum. Scale both sides
// of the wave by the local height spread, with a floor for calm weather.
float sea_wave_lift(float y, float level, float spread) {
    return clamp((y - level) / max(0.16f, 1.8f * spread), -1.0f, 1.0f);
}
