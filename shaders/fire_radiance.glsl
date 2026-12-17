#ifndef VIBE_FIRE_RADIANCE_GLSL
#define VIBE_FIRE_RADIANCE_GLSL

// Linear HDR, before exposure and bloom. A compact fit to the visible
// progression from dull soot to incandescent yellow and a hot pale core.
// Both paths supply a dimensionless thermal coordinate, not kelvin.
vec3 fire_radiance(float t) {
    t = clamp(t, 0.0, 1.0);
    vec3 c = mix(vec3(0.52,0.015,0.001), vec3(1.0,0.135,0.006), smoothstep(0.04,0.42,t));
    c = mix(c, vec3(1.0,0.43,0.042), smoothstep(0.39,0.75,t));
    c = mix(c, vec3(1.0,0.80,0.38), smoothstep(0.70,1.0,t));
    return c * (t * sqrt(t));
}

#endif
