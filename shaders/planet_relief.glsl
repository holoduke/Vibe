// THE LAND OF THE PLANET FROM HIGH UP (2026-12-27): its colour and its slopes at a place of the globe, for the far field of
// compose_planet.glsl. The same text compiles for the game's tools (no swizzles, `f` on the numbers).
// From 10 to 1000 km up what makes land look like land are its valleys: every slope is cut by them, the small ones run into
// the larger, and woods, meadows, scree and snow follow them. Noise has none of that - it made green blobs. The valleys come
// from a landscape that was worn by its own rivers once (assets/planet/relief.png, tools/planet/make_relief.cpp: R height,
// G the size of the river, B A the slope), read here at two scales.
// The includer gives PR_MAP(uv, lod), a tiling read of it.
#ifdef __cplusplus
#define PR_FN inline
#else
#define PR_FN
#endif
const float kReliefKm = 512.f, kReliefTexel = .5f;       // (its size on the ground, and that of one of its 1024 points)

struct PrGround {
    vec3 slope;         // along the ground, planet frame: rise over run (steeper than true, as relief maps are)
    float height;       // 0 the floor of the lowest valley .. 1 the highest summits
    float river;        // the size of the river there, 0 none
    float vale;         // how near the floor of a valley with a river in it
};
// The map laid over the globe from three sides, `P` in tiles of it; `n` the outward way there. -> slope xyz, and height, river, vale.
PR_FN PrGround pr_sheet(vec3 P, vec3 n, float lod) {
    vec3 w = n * n; w = w * w * w; w *= 1.f / (w.x + w.y + w.z);
    PrGround g;
    g.slope = vec3(0.f); g.height = 0.f; g.river = 0.f; g.vale = 0.f;
    for (int k = 0; k < 3; ++k) {
        float v = k == 0 ? w.y : k == 1 ? w.x : w.z;
        if (v < .02f) continue;
        vec2 uv = k == 0 ? vec2(P.x, P.z) : k == 1 ? vec2(P.z, P.y) + .37f : vec2(P.x, P.y) + .71f;
        vec4 m = PR_MAP(uv, lod), wide = PR_MAP(uv, lod + 3.f);
        float a = m.z * 2.f - 1.f, b = m.w * 2.f - 1.f;
        g.slope += v * (k == 0 ? vec3(a, 0.f, b) : k == 1 ? vec3(0.f, b, a) : vec3(a, b, 0.f));
        g.height += v * m.x; g.river += v * m.y; g.vale += v * wide.y;
    }
    return g;
}
// The map as it lies in one part of the globe: every part (`k`, a whole number) has it moved and turned its own way.
PR_FN PrGround pr_part(vec3 p, vec3 G, float k, float lod) {
    const vec3 way = vec3(.8191725f, .6710436f, .5497005f);
    const mat3 A = mat3(.36f, .48f, -.80f, -.80f, .60f, .0f, .48f, .64f, .60f), B = mat3(.60f, .0f, .80f, .64f, .60f, -.48f, -.48f, .80f, .36f);
    float o = fract(k * .25f) * 4.f;
    mat3 m = o < .5f ? A : o < 1.5f ? B : o < 2.5f ? A * B : B * B;
    PrGround g = pr_sheet(m * p + fract(way * k), m * G, lod);
    g.slope = g.slope * m;
    return g;
}
// `P`: the place in km (planet frame), G = P / its length; `place`: any slow pattern, some units from one end to the other: each
// whole step of it is a part of its own, so from orbit no range is seen twice. `highland`: 0..1, where the ranges stand high.
PR_FN PrGround pr_ground(vec3 P, vec3 G, float place, float highland, float pixel_km) {
    const mat3 turn = mat3(.36f, .48f, -.80f, -.80f, .60f, .0f, .48f, .64f, .60f);
    float lod = log2(max(pixel_km / kReliefTexel, 1e-3f));
    float step_ = floor(place), seam = smoothstep(.36f, .64f, place - step_);
    vec3 p = P * (1.f / kReliefKm);
    PrGround g = pr_part(p, G, step_, max(lod, 0.f));
    if (seam > 0.f) {
        PrGround b = pr_part(p, G, step_ + 1.f, max(lod, 0.f));
        g.slope = mix(g.slope, b.slope, seam); g.height = mix(g.height, b.height, seam);
        g.river = mix(g.river, b.river, seam); g.vale = mix(g.vale, b.vale, seam);
    }
    float up = mix(.70f, 1.12f, highland);
    g.height *= up; g.slope *= up * up;
    // The same landscape once more, seven times smaller and turned: the side valleys. Steep where the land is.
    float near_ = 1.f - smoothstep(-.9f, .8f, lod);
    if (near_ > 0.f) {
        PrGround s = pr_sheet(turn * p * 7.13f + .21f, turn * G, max(lod + 2.834f, 0.f));
        float rough = min(.22f + .9f * smoothstep(.30f, .75f, g.height) + .6f * min(length(g.slope), 1.f), 1.f);
        g.slope += (s.slope * turn) * (near_ * 1.1f * rough);
        g.height += (s.height - .42f) * (near_ * .30f * rough);
        g.river = max(g.river, s.river * (.55f * near_));
        g.vale = mix(g.vale, max(g.vale, .8f * s.vale), near_);
    }
    // (close to, a river is a line of water, not the soft stroke the map has)
    g.river = clamp((g.river - .36f * near_) / (1.f - .36f * near_), 0.f, 1.f);
    g.slope -= G * dot(g.slope, G);
    g.slope *= mix(2.4f, 1.f, smoothstep(.0f, .55f, length(g.slope)));      // (low hills drawn steeper than ranges: on a true scale plains show none)
    g.height = clamp(g.height, 0.f, 1.f);
    return g;
}
// How dry the country is, 0 rain forest .. 1 desert. Belts by the latitude as on a turning planet with weather: wet at the
// equator (home), dry at 17 - 30 degrees, green again, cold woods, ice; bent and broken by `zone` (2600 km) and `climate`.
PR_FN float pr_dry(float zone, float climate, float relief, float lat, float sea) {
    float d = (lat - .40f) / .15f, belt = exp(-d * d);
    float dry = .24f + .50f * belt + 1.15f * (zone - .5f) + .62f * (climate - .5f) + .16f * (relief - .5f);
    return clamp(dry + .16f * smoothstep(.05f, .30f, sea) - .10f * (1.f - smoothstep(.0f, .08f, sea)) - .55f * smoothstep(.55f, .72f, lat), 0.f, 1.f);
}
// Its colour. `zone`, `climate`, `relief`, `field`: slow patterns there (2600, 850, 105 and 3 km), about .5 each; `lat` 0..1;
// `sea`: how far inland (world_map's continent value); `winter`: 1 when snow lies.
PR_FN vec3 pr_colour(PrGround g, float zone, float climate, float relief, float field, float lat, float sea, float winter) {
    float steep = length(g.slope);
    float mount = smoothstep(.46f, .74f, g.height + .10f * min(steep, 1.f));
    float dry = pr_dry(zone, climate, relief, lat, sea);
    // Woods on the hills and flanks, open land on the wide floors by the rivers; more of it the drier the country.
    float open_ = smoothstep(.10f, .90f, .5f + 1.5f * (relief - .5f) + .8f * (field - .5f) + 1.7f * (.36f - g.height) + .5f * (g.vale - .2f) - .3f * steep);
    float a = clamp(dry + .42f * (open_ - .5f) - .22f * g.vale * (1.f - smoothstep(.75f, .95f, dry)), 0.f, 1.f);
    vec3 col = mix(vec3(.024f, .052f, .021f), vec3(.044f, .084f, .030f), smoothstep(.0f, .20f, a));
    col = mix(col, vec3(.112f, .146f, .050f), smoothstep(.18f, .38f, a));                  // meadow and open wood
    col = mix(col, vec3(.200f, .172f, .078f), smoothstep(.40f, .56f, a));                  // savanna
    col = mix(col, vec3(.270f, .206f, .118f), smoothstep(.56f, .70f, a));                  // steppe
    // desert: red rock and gravel on the heights, pale sand in the wide basins
    vec3 sand = mix(vec3(.330f, .188f, .098f), vec3(.470f, .372f, .238f), clamp(.45f + 1.3f * (relief - .5f) + .3f * (field - .5f) + .7f * (.40f - g.height), 0.f, 1.f));
    sand = mix(sand, vec3(.190f, .134f, .094f), .65f * smoothstep(.40f, .62f, g.height + .25f * min(steep, 1.f)));
    col = mix(col, sand, smoothstep(.68f, .84f, a));
    // the cold country: dark needle woods, then bare tundra
    float cold = lat + .10f * (climate - .5f) + .04f * (relief - .5f);
    col = mix(col, mix(vec3(.026f, .044f, .028f), vec3(.060f, .072f, .042f), open_), smoothstep(.60f, .72f, cold));
    col = mix(col, vec3(.120f, .108f, .078f), smoothstep(.76f, .84f, cold) * (.55f + .45f * open_));
    vec3 rock = mix(vec3(.112f, .098f, .074f), vec3(.215f, .194f, .162f), clamp(.4f + .9f * (g.height - .6f) + .3f * steep, 0.f, 1.f));
    col = mix(col, rock, mount * .80f);
    // green along the water in dry country, and the water
    col = mix(col, vec3(.046f, .092f, .034f), .75f * smoothstep(.14f, .46f, g.vale) * (1.f - mount) * smoothstep(.45f, .75f, a));
    col = mix(col, vec3(.014f, .034f, .040f), .80f * smoothstep(.50f, .80f, g.river) * smoothstep(.07f, .17f, g.vale));    // (a small one fades: cut off at a size it was dashes)
    float ice = smoothstep(.835f, .925f, cold + .04f * (climate - .5f));
    float line = mix(.80f, .52f, smoothstep(.25f, .75f, lat)) + .10f * smoothstep(.55f, .8f, a);
    float peaks = smoothstep(line, line + .09f, g.height + .05f * (field - .5f) - .06f * min(steep, 1.f)) * .92f;
    float snow = max(ice, mix(peaks, .87f, clamp(winter, 0.f, 1.f)));
    return mix(col, vec3(.79f, .84f, .90f), snow);
}
#undef PR_FN
