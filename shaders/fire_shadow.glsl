// The luminous centre moves with the flame. Keep the samples fixed relative
// to it so the shadow moves with the fire, including without temporal AA.
// The two receivers supply their usual ray mask through FIRE_OCCLUDED.
float fire_visibility(vec3 origin, vec3 centre, float radius, float viewDistance) {
    vec3 delta = centre - origin;
    float d = length(delta);
    if (d <= 0.06) return 1.0;
    vec3 axis = delta / d;
    // The light has no fixture. Stopping several radii short lets it shine
    // straight through a bonnet or a wall close to the source.
    float r = min(radius, 0.45 * d) * (1.0 - smoothstep(18.0, 32.0, viewDistance))
                                 * (1.0 - smoothstep(7.0, 11.0, d));
    if (r < 0.025 || vl_still())
        return FIRE_OCCLUDED(origin, axis, d - 0.05) ? 0.0 : 1.0;

    vec3 side = normalize(cross(axis, abs(axis.y) < 0.99 ? vec3(0,1,0) : vec3(1,0,0)));
    vec3 up = cross(side, axis);
    // Test the core and three outer points first. Spend the other rays
    // only on mixed visibility, mostly along the edge of a vehicle.
    const vec2 taps[13] = vec2[13](
        vec2(0), vec2(0.10,0.82), vec2(0.66,-0.50), vec2(-0.76,-0.32),
        vec2(-0.10,-0.82), vec2(-0.66,0.50), vec2(0.76,0.32),
        vec2(0.43,0.13), vec2(-0.43,-0.13), vec2(0.10,-0.44),
        vec2(-0.10,0.44), vec2(-0.33,0.31), vec2(0.33,-0.31));
    int visible = 0;
    for (int i = 0; i < 13; ++i) {
        vec3 ray = delta + r * (side * taps[i].x + up * taps[i].y);
        float span = length(ray);
        if (!FIRE_OCCLUDED(origin, ray / span, span - 0.05)) ++visible;
        if (i == 3 && (visible == 0 || visible == 4)) return float(visible) * 0.25;
    }
    return float(visible) / 13.0;
}
#undef FIRE_OCCLUDED
