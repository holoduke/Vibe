// The wet surface uses a Beckmann slope distribution. A luminous disc
// spreads the reflected half vector by half its angular radius, with a
// wider footprint across the view at grazing incidence. Add variances
// before evaluating the normalized lobe so widening also lowers the peak.
// Compiled directly by tests/test_light_vis_rule.cpp.
vec2 fire_reflection_width(vec2 rough, float radiusOverDistance, float nv) {
    float r = min(0.65f, max(radiusOverDistance, 0.0f));
    float variance = 0.125f * r * r;
    float cosine = max(0.08f, nv);
    float across = variance / (cosine * cosine + r * r);
    return vec2(sqrt(rough.x * rough.x + across), sqrt(rough.y * rough.y + variance));
}
