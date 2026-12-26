// The coats of the wild animals (2026-12-23): hair on the deer and the hare, feathers on the crow. The mesh carries the coat's
// colours by vertex; this lays the hair over them - broad mottling, locks some centimetres long that lie along the trunk and
// down the legs, single hairs up close - and tilts the surface with the locks, so the light breaks up on them.
// Every size fades where it falls below a pixel. p: the animal at rest, in its file's units. Needs rk_vnoise (rock_sdf.glsl).
#ifndef VIBE_WILD_FUR_GLSL
#define VIBE_WILD_FUR_GLSL
float wf_lay(vec3 q, vec3 dir, float across, float stretch) { return rk_vnoise((q - dir * dot(q, dir) * (1.0 - 1.0 / stretch)) * across); }
void wild_coat(int kind, vec3 p, vec3 wp, float rough, inout vec3 albedo, inout vec3 N) {
    if (rough <= 0.7 && kind != 4) return;      // (eyes, nose, hooves)
    bool deer = kind == 2;
    float shorter = kind == 5 ? 0.30 : 1.0;      // (a dog's coat: short, close, all of one colour)
    float m = deer ? 2.083 : 1.0;
    vec3 q = vec3(abs(p.x) + 3.0, p.yz) * m;
    float px = length(fwidth(p)) * m;
    float h = 0.0;
    if (kind == 4) {
        // feathers: rows of rounded ends, one over the next, each with a paler rim and a soft shaft
        vec2 f = vec2(atan(p.x, p.y - 0.14) * 9.0, p.z * 62.0);
        f.x += 0.5 * mod(floor(f.y), 2.0);
        vec2 c = vec2(fract(f.x) - 0.5, fract(f.y));
        float rim = smoothstep(0.55, 0.95, length(vec2(c.x * 1.5, c.y)));
        float k = 1.0 - smoothstep(0.004, 0.014, px);
        float barb = rk_vnoise(vec3(p.x * 900.0, p.y * 900.0, p.z * 130.0)) - 0.5;
        h = k * (0.0016 * c.y + 0.0005 * barb);
        albedo *= 1.0 + k * (0.42 * rim - 0.12 + 0.30 * barb);
    } else {
        float legs = 1.0 - smoothstep(deer ? 0.62 : 0.07, deer ? 0.80 : 0.12, q.y);
        float neck = smoothstep(deer ? -0.36 : -0.10, deer ? -0.48 : -0.15, q.z);
        vec3 lie = normalize(vec3(0.0, -0.32, 1.0)), up = neck > 0.5 ? normalize(vec3(0.0, 0.75, -0.42)) : vec3(0.0, 1.0, 0.0);
        float turn = max(legs, neck), size = deer ? 1.0 : 1.9;
        float far1 = 1.0 - smoothstep(0.006 / size, 0.024 / size, px), far2 = 1.0 - smoothstep(0.0012, 0.0045, px);
        float locks = mix(wf_lay(q, lie, 62.0 * size, 4.5), wf_lay(q, up, 62.0 * size, 4.5), turn) - 0.5;
        float tufts = mix(wf_lay(q, lie, 150.0 * size, 5.0), wf_lay(q, up, 150.0 * size, 5.0), turn) - 0.5;
        float hairs = far2 > 0.0 ? mix(wf_lay(q, lie, 620.0, 11.0), wf_lay(q, up, 620.0, 11.0), turn) - 0.5 : 0.0;
        float broad = rk_vnoise(q * 7.0 * size) - 0.5;
        // (guard hairs: grey-black tips over a warm ground; the ridge of the back darker)
        float tips = far1 * (0.62 * locks + 0.50 * tufts) + far2 * 0.85 * hairs + 0.26 * broad;
        tips *= shorter;
        if (deer) tips -= 0.22 * (1.0 - smoothstep(0.012, 0.055, abs(p.x) * m)) * smoothstep(0.90, 1.0, q.y);
        float light = dot(albedo, vec3(0.3, 0.6, 0.1));
        albedo = max(albedo * (0.94 + tips), 0.0);
        albedo = mix(albedo, vec3(dot(albedo, vec3(0.3333))), clamp(-0.9 * tips + 0.10, 0.0, 0.45) * smoothstep(0.02, 0.10, light));
        h = shorter * (deer ? 0.0052 : 0.0030) * far1 * (locks + 0.55 * tufts) + 0.0007 * far2 * hairs;
    }
    // the surface tilts with that height
    vec3 dx = dFdx(wp), dy = dFdy(wp), r1 = cross(dy, N), r2 = cross(N, dx);
    float det = dot(dx, r1);
    vec3 g = sign(det) * (dFdx(h) * r1 + dFdy(h) * r2);
    N = normalize(max(abs(det), 1e-12) * N - g);
}
#endif
