// Height and slope with respect to phase. The second harmonic leans the
// crest over the lee face. Keep the two in step for displacement and light.
vec2 beach_crest(float phase) {
    float c = cos(phase), s = sin(phase);
    return vec2(c + 0.34f * s * c, -s + 0.34f * (c * c - s * s));
}

// Two trains of ripples merge or split as the prevailing direction changes.
// xy coordinates in metres, output height and both slopes. The slow bend
// of the ridges contributes negligible slope compared to the crest itself.
vec3 beach_relief(vec2 p, float bend, float fork, float exposure) {
    // Whole cycles per 16 m keep the phases aligned on the 6400 m tile.
    const vec2 a = vec2(70.f, 23.f) * 0.39269908f, b = vec2(56.f, 29.f) * 0.39269908f;
    vec2 h = beach_crest(dot(p, a) + bend);
    vec2 k = beach_crest(dot(p, b) + 0.8f * bend);
    return 0.0045f * exposure * mix(vec3(h.x, h.y * a), vec3(k.x, k.y * b), fork);
}

// Dampness above the last reach of the sea. Water wicks up through the
// sand, even where the sheet of water left by the wave has drained away.
float beach_damp(float above, float width, float pockets) {
    float reach = width * (1.35f + 0.4f * pockets);
    return 1.0f - smoothstep(0.0f, max(reach, 0.001f), above);
}
