// beach_place.glsl - SHORESIDE'S BEACH (2026-12-06): where the sand of the bay below the residential
// quarter lies, 0..1 at a place (x, z), home coordinates. The bay's GROUND is a `ground slope` of
// levels/city/world/home.places (`place beach`); this is only its sand: the palette's beach reaches about
// 1.5 m over the sea and the bay's dry sand lies up to 3 m over it and on the foot of the bluff.
// CPU twin: engine/beach.h beach::sand (tests `[beach]`) - KEEP THE TWO IN STEP (the box; the CPU has
// no ragged edge). Included by sandstone_region.glsl (after its noise sg_vn), so by everything that
// asks where sand is.
#ifndef BEACH_PLACE_GLSL
#define BEACH_PLACE_GLSL
const vec4 kBeachSandBox = vec4(2009.0, 2616.0, 2175.0, 2804.0);     // min x, min z, max x, max z
#ifdef CLIMATE_SAND
float dry_sand_here(vec2 p);      // (climate_read.glsl: loose sand of the deserts - the same ripples, prints and bare ground)
#endif
float beach_sand(vec2 p) {
#ifdef CLIMATE_SAND
    if (scene.globe_info.x > 0.5) return dry_sand_here(p);
#endif
    if (p.x < kBeachSandBox.x - 9.0 || p.x > kBeachSandBox.z + 9.0 || p.y < kBeachSandBox.y - 9.0 || p.y > kBeachSandBox.w + 9.0) return 0.0;
    float d = max(max(kBeachSandBox.x - p.x, p.x - kBeachSandBox.z), max(kBeachSandBox.y - p.y, p.y - kBeachSandBox.w));
    // The edge noise moves the boundary by at most 4.5 m. The stone
    // intersection samples this several times per ray inside the bay.
    if (d <= -7.5) return 1.0;
    d += 7.0 * (sg_vn(p * (1.0 / 7.0) + vec2(3.1, 8.7)) - 0.5) + 2.0 * (sg_vn(p * (1.0 / 1.3)) - 0.5);      // (a ragged edge: tongues of sand into the bluff's grass)
    return 1.0 - smoothstep(-3.0, 1.5, d);
}
// WHERE PEOPLE WALK on it, 0..1: round the bar's steps, between the rows of beds, on the court, from the stairway and along the
// water. Local metres from the place's origin (engine/beach.h kOriginX / kOriginZ; the things stand where tools/beach/make_beach.py
// puts them). It wears the wind's ripples away, tramples the sand (beach_profile.glsl beach_trodden) and leaves few loose stones.
float beach_lane(vec2 q, vec2 a, vec2 b, float r) {
    vec2 d = b - a;
    return 1.0 - smoothstep(0.35 * r, r, length(q - a - d * clamp(dot(q - a, d) / dot(d, d), 0.0, 1.0)));
}
float beach_use(vec2 p) {
    vec2 q = p - vec2(2018.0, 2667.0);
    if (q.x < -4.0 || q.x > 66.0 || q.y < -46.0 || q.y > 122.0) return 0.0;
    q += 1.6 * (vec2(sg_vn(p * 0.31), sg_vn(p * 0.31 + 19.0)) - 0.5);
    float u = beach_lane(q, vec2(23.5, 9.0), vec2(23.5, 35.0), 4.5);                  // before the bar's deck
    u = max(u, beach_lane(q, vec2(24.0, 22.0), vec2(52.0, 24.0), 3.6));               // from its steps to the sea
    u = max(u, beach_lane(q, vec2(20.0, 0.0), vec2(50.0, -3.0), 3.6));                // from the boardwalk to the sea
    u = max(u, 0.90 * beach_lane(q, vec2(31.0, -1.0), vec2(31.0, 57.0), 4.0));        // between the beds
    u = max(u, 0.65 * beach_lane(q, vec2(38.5, -2.0), vec2(38.5, 58.0), 4.0));
    u = max(u, 0.60 * beach_lane(q, vec2(24.0, -4.0), vec2(31.0, -22.0), 3.0));       // to the court
    u = max(u, 0.45 * beach_lane(q, vec2(47.0, -40.0), vec2(47.0, 112.0), 4.5));      // the walk along the water
    vec2 c = abs(q - vec2(32.0, -30.0)) - vec2(5.0, 9.0);                             // the volleyball court
    return max(u, 1.0 - smoothstep(-0.5, 2.0, max(c.x, c.y)));
}
#endif
