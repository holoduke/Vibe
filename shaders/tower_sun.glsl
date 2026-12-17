#ifndef TOWER_SUN_GLSL
#define TOWER_SUN_GLSL
// The tower is 300 m tall. A ray capped at 100 or 200 m loses the upper
// floors even at midday. Only extend rays that can reach the tower, and
// still query its actual mesh so the taper and openings cast correctly.
// sun is normalized. The small extra margin includes the solar disc.
float tower_sun_reach(vec3 origin, vec3 sun) {
    vec2 axis = scene.tower_info.xy;
    vec2 delta = axis - origin.xz;
    float d2 = dot(delta, delta);
    if (d2 > 2400.0*2400.0 || all(equal(axis,vec2(0.0))) || sun.y <= 0.0) return 0.0;
    float top = min(2500.0, max(0.0, 400.0 - origin.y) / max(sun.y, .001));
    float flat2 = max(dot(sun.xz,sun.xz), 1e-6);
    float t = clamp(dot(delta, sun.xz) / flat2, 0.0, top);
    vec2 miss = delta - sun.xz*t;
    float radius = 39.0 + t*.025;
    if (dot(miss, miss) > radius*radius) return 0.0;
    return min(top, t + radius*inversesqrt(flat2));
}
#endif
