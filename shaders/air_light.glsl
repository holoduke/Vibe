// air_light.glsl - THE LIGHT IN THE AIR OVER A CITY AT NIGHT (2026-12-30; a place's `air` lines, engine/place_package.h; scene.air_light, filled
// by package_stream.cpp pkg_air_light). Hundreds of lamps and signs light the haze they stand in: the sky behind the towers is not black, a
// tower a street further on is paler than the one before it, and a dark pane has something to mirror. Without it every unlit wall of the city
// was the same black as the sky, and its towers had no outline.
//
// Up to four domes: the middle and the radius (scene.air_light[2i]), the colour and the height ([2i + 1]). In the dome's own measure - lengths by
// its radius, heights by its height - the light a metre of air gives is (1 + r^2)^(-3/2), which has a sum along a ray in closed form: no
// steps, no texture, and it is as smooth as the sky. The colour is what a look through the very middle adds. Needs scene_ubo.glsl, or AIR_LIGHT
// defined as another place that holds the eight vectors (compose.frag: lfx.air).
#ifndef VIBE_AIR_LIGHT_GLSL
#define VIBE_AIR_LIGHT_GLSL
#ifndef AIR_LIGHT
#define AIR_LIGHT scene.air_light
#endif
// The light the air between P and the point t metres along rd adds.
vec3 air_light(vec3 P, vec3 rd, float t) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        vec4 at = AIR_LIGHT[2 * i], c = AIR_LIGHT[2 * i + 1];
        if (c.w <= 0.0) break;
        vec3  k = 1.0 / vec3(at.w, c.w, at.w);
        vec3  o = (P - at.xyz) * k, d = rd * k;
        float m = length(d);                    // (how fast the ray runs in the dome's measure)
        d /= m;
        float b = dot(o, d), q = max(1.0 + dot(o, o) - b * b, 1.0), e = t * m + b;
        sum += c.rgb * (0.5 / q * (e * inversesqrt(q + e * e) - b * inversesqrt(q + b * b)));
    }
    return sum;
}
bool air_light_on() { return AIR_LIGHT[1].w > 0.0; }
#endif
