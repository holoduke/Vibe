// Shared by the riverbed in world_map.glsl and the current in terrain_rm_water.glsl.
// The scene's table comes from the CPU terrain data in engine/river_table.h.
#ifndef VIBE_RIVER_LINE_GLSL
#define VIBE_RIVER_LINE_GLSL

// Terrain and water have to choose the same bank at the stone bridge and
// the same side of each bend. The terrain only needs the longitudinal
// coordinate. The surface also needs a tangent and a lateral coordinate.
struct RiverChannel {
    float pool, d2, along, side;
    float weight, longitudinal, lateral;
    vec2 tangent;
};

void river_group(vec2 q, int c, bool flow, inout RiverChannel r) {
    vec4 b = WM_RIVER.box[c];
    if (q.x < b.x || q.y < b.y || q.x > b.z || q.y > b.w) return;
    for (int i = c * 5; i < c * 5 + 5; ++i) {
        vec2 a = WM_RIVER.point[i].xy, ab = WM_RIVER.point[i + 1].xy - a;
        vec2 rel = q - a;
        float u = clamp(dot(rel, ab) / dot(ab, ab), 0.0, 1.0);
        vec2 dv = q - (a + ab * u);
        float e2 = dot(dv, dv);
        float s = WM_RIVER.point[i].z + u * length(ab);
        if (e2 < r.d2) {
            r.d2 = e2;
            r.along = s;
            r.side = ab.x * rel.y - ab.y * rel.x >= 0.0 ? 1.0 : -1.0;
        }
        // Blend across the bend. The pattern frame is narrower than
        // the tangent so a distant reach cannot pull the foam sideways.
        float w = 1.0 / (1.0 + e2 * (1.0 / 400.0));
        float w4 = w * w * w * w;
        r.weight += w4;
        r.longitudinal += w4 * s;
        if (flow) {
            vec2 dir = normalize(ab);
            r.tangent += dir * (w * w);
            r.lateral += w4 * (dir.x * rel.y - dir.y * rel.x);
        }
    }
}

RiverChannel river_channel(vec2 wp, bool flow) {
    // At the stone bridge the pool lies 6 m farther across the valley
    // and is 4 m wider on each side so water stands under both arches.
    float pool = 1.0 - smoothstep(22.0, 55.0, distance(wp, vec2(43.4, 297.4)));
    vec2 q = wp + 12.0 * vec2(sin(wp.y * 0.043 + 1.3), sin(wp.x * 0.037 + 0.4))
                + 5.0 * vec2(sin(wp.y * 0.113), sin(wp.x * 0.097 + 2.0));
    q -= pool * 6.0 * vec2(0.719, 0.695);
    RiverChannel r = RiverChannel(pool, 1e12, 0.0, 1.0, 1e-9, 0.0, 0.0, vec2(1e-4, 0.0));
    for (int c = 0; c < 5; ++c) river_group(q, c, flow, r);
    return r;
}
#endif
