// Fraction of sky covered within a pixel of the high ice sheet. The
// weather opens gaps as well as thinning the strands left between them.
float cirrus_opacity(float amount, float sheet, float fibres) {
    float a = clamp(amount, 0.0f, 1.0f);
    float edge = 0.41f - 0.29f * a;
    float mass = sheet + 0.72f * (fibres - 0.5f);
    return smoothstep(edge, edge + 0.32f, mass) * smoothstep(0.0f, 0.30f, a)
         * (0.28f + 0.24f * a);
}

// Extinction per metre above the valley floor. The regular height fog
// already grows in storms. Limit the additional layer independently so
// it never closes up the view along the road.
float valley_extinction(float density, float falloff, float h, float dist,
                        float bank, float wind, float wet) {
    float shelter = 1.0f - smoothstep(3.0f, 16.0f, wind);
    float strength = mix(0.30f, 0.56f + 0.16f * wet, shelter);
    float layer = exp(-max(h, 0.0f) * falloff * 0.18f)
                * (1.0f - smoothstep(105.0f, 170.0f, h));
    return min(density * strength, 0.00052f) * layer * smoothstep(18.0f, 85.0f, dist)
         * mix(0.55f, 1.25f, smoothstep(0.20f, 0.74f, bank));
}
