#include "shoreside_meadow.glsl"
// Shape shared by close-up instances and the terrain's distant colour.
// The input radius remains a conservative bound for CPU and GPU culling.
float flower_drift(vec2 delta, float radius, float fringe, float noise) {
    vec2 p = delta / radius;
    float bend = 0.19 * sin(5.2 * p.y) + 0.11 * sin(10.3 * p.y + 1.1);
    float across = p.x - bend + 0.24 * p.y;
    float d = length(vec2(across * 2.45, p.y * 1.23));
    float edge = fringe / radius;
    return (1.0 - smoothstep(1.0 - edge, 1.0, d + noise * edge))
         * (1.0 - smoothstep(0.94, 1.0, dot(p,p)));
}
