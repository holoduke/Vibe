// WHAT A MIRROR SEES (2026-12-22). A reflection ray's hit knew its instance's one colour and its texture's MEAN colour
// (deferred_lighting.frag lp_hit_albedo): right for bounce light, wrong in a mirror - a painting was a flat brown, a person
// a grey figure. For a mirror's hits this file reads the triangle itself: the vertices' texture coordinates (and normals)
// through buffer addresses, and with them the real picture, and for a person the skin, clothes and hair of who it is.
//
// The table (engine/hit_geometry.h, filled by render/rt.cpp with the frame's instances): rows of uvec4.
//   row 0          first dynamic instance's custom index, how many have an entry
//   row 2 + 2 i    vertex buffer address, index buffer address (0: nothing known - the mean colour as before)
//   row 3 + 2 i    kind (1 a mesh part by its uv, 2 a mesh part by its place, 3 a person), uv scale (float), look row, 0
//   look rows      a person's six colours (people.glsl's look block)
// Included by dl_rays.glsl's users that define VIBE_HIT_SURFACES, after lp_mats and u_lp_albedo.
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer HitTable { uvec4 row[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer HitIndices { uint i[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer HitVertices { float v[]; };      // (pos 3, normal 3, uv 2)

const int kHitSkinSlot = 55, kHitSoldierSlot = 19;      // (people.glsl kPeopleMhSlot; vk_engine.h kTexSoldier)

vec3 hit_tex(int slot, vec2 uv, float lod_uv) {      // (lod_uv: log2 of the uv a pixel covers)
    vec2 s = vec2(textureSize(u_lp_albedo[nonuniformEXT(slot)], 0));
    return textureLod(u_lp_albedo[nonuniformEXT(slot)], uv, max(lod_uv + log2(max(s.x, s.y)), 0.0)).rgb;
}

#include "people_shoes.glsl"

// A person's colour: people.glsl people_mh_surface, the plain part of it (no prints, belts, freckles).
vec3 hit_person(vec2 vuv, HitTable t, uint look, float lod_uv) {
    int  region = int(floor(vuv.x * 0.25));
    vec2 uv = vec2(vuv.x - 4.0 * float(region), vuv.y);
    vec4 L0 = uintBitsToFloat(t.row[look]), L1 = uintBitsToFloat(t.row[look + 1u]), L2 = uintBitsToFloat(t.row[look + 2u]),
         L3 = uintBitsToFloat(t.row[look + 3u]), L4 = uintBitsToFloat(t.row[look + 4u]);
    if (region < 16) {      // (the soldier's atlas)
        vec3 c = hit_tex(kHitSoldierSlot, uv, lod_uv);
        return region == 1 ? c * 2.0 * L0.rgb : region == 3 ? c * 2.0 * L3.rgb : region == 4 ? c * 2.0 * L4.rgb : c;
    }
    int part = region - 16;
    if (part == 9) return L1.rgb * 0.85;      // (the hair's shell)
    const vec2 tile = vec2(2048.0, 1024.0);
    // (the atlases stream: the picture may be without its largest levels - people.glsl mh_atlas_size; levels below count from the whole)
    vec2 as = vec2(textureSize(u_lp_albedo[kHitSkinSlot], 0));
    float gone = log2(8192.0 / as.x);
    as *= 8192.0 / as.x;
    int  id = int(L0.a + 0.5), cols = max(int(as.x / tile.x), 1);
    vec2 corner = vec2(float(id % cols), float(id / cols));
    vec2 s = tile / as;
    if (part <= 1) {
        float lod = clamp(lod_uv + log2(tile.x), 0.0, 6.0);
        vec3 c = textureLod(u_lp_albedo[kHitSkinSlot], (corner + clamp(uv, 0.002, 0.998)) * s, max(lod - gone, 0.0)).rgb;
        float lt = clamp((dot(c, vec3(0.2126, 0.7152, 0.0722)) - 0.02) / 0.10, 0.0, 1.0);
        return c * (1.0 + 1.2 * pow(1.0 - lt, 1.5));
    }
    vec2 ws = vec2(textureSize(u_lp_albedo[kHitSkinSlot + 1], 0));
    uv.y *= ws.x / ws.y;
    vec4 c = textureLod(u_lp_albedo[kHitSkinSlot + 1], uv, clamp(lod_uv + log2(ws.x), 0.0, 7.0));      // (ws: as it is now)
    if (part == 4) return c.r * 2.0 * L1.rgb;
    if (part == 5 || part == 8) {      // (brow and lash cards are solid to a ray: the face's own tone where there is no hair)
        vec3 skin = textureLod(u_lp_albedo[kHitSkinSlot], (corner + vec2(0.25, 0.5)) * s, max(7.0 - gone, 0.0)).rgb;
        return mix(skin, L1.rgb, c.a * 0.75);
    }
    if (part == 2 || part == 3 || part == 12) {
        vec3 dye = part == 2 ? L3.rgb : part == 3 ? L4.rgb : L2.rgb;
        return mix(c.rgb, c.r * 2.0 * dye, c.a);
    }
    if (part == 11) return people_shoe_dye(c.rgb, uintBitsToFloat(t.row[look + 5u]).a);
    return c.rgb;
}

// The colour of the last closest hit as a mirror `path` metres of sight away shows it, in place of the colour in the table
// (`tint` x the texture's mean); its smooth normal in g_rq_ng. False: not known.
bool g_hit_person = false;      // (the last one was somebody: they move, refl_dn.comp keeps their picture short)
bool hit_surface(vec3 tint, int slot, vec3 rd, float path, out vec3 rgb) {
    rgb = tint;
    g_hit_person = false;
    if (all(equal(hitGeometry, uvec2(0))) || g_rq_inst < 0 || !g_rq_ng_ok) return false;
    HitTable t = HitTable(hitGeometry);
    uvec4 head = t.row[0];
    uint i = uint(g_rq_inst) - head.x;
    if (uint(g_rq_inst) < head.x || i >= head.y) return false;
    uvec4 at = t.row[2u + 2u * i], how = t.row[3u + 2u * i];
    if (how.x == 0u || all(equal(at.xy, uvec2(0))) || all(equal(at.zw, uvec2(0)))) return false;
    HitIndices ib = HitIndices(at.zw);
    HitVertices vb = HitVertices(at.xy);
    uint p = uint(g_rq_prim) * 3u;
    uvec3 o = uvec3(ib.i[p], ib.i[p + 1u], ib.i[p + 2u]) * 8u;
    vec3 b = vec3(1.0 - g_rq_bary.x - g_rq_bary.y, g_rq_bary);
#define HIT_V3(k, a) vec3(vb.v[o[k] + a], vb.v[o[k] + a + 1u], vb.v[o[k] + a + 2u])
#define HIT_V2(k, a) vec2(vb.v[o[k] + a], vb.v[o[k] + a + 1u])
    vec2 u0 = HIT_V2(0, 6u), u1 = HIT_V2(1, 6u), u2 = HIT_V2(2, 6u);
    vec3 E1 = g_rq_e1, E2 = g_rq_e2;
    // The vertices' normals, carried from the shape at rest to the triangle as it is now (a person's is posed): each
    // written in the rest triangle's own edges and normal.
    {
        vec3 p0 = HIT_V3(0, 0u), e1 = HIT_V3(1, 0u) - p0, e2 = HIT_V3(2, 0u) - p0, g = cross(e1, e2);
        vec3 n = b.x * HIT_V3(0, 3u) + b.y * HIT_V3(1, 3u) + b.z * HIT_V3(2, 3u);
        float gg = dot(g, g);
        if (gg > 1e-20 && dot(n, n) > 0.01) {
            vec3 G = cross(E1, E2);
            float a1 = dot(cross(n, e2), g) / gg, a2 = dot(cross(e1, n), g) / gg, a3 = dot(n, g) / sqrt(gg);
            vec3 w = a1 * E1 + a2 * E2 + a3 * G / max(length(G), 1e-12);
            if (dot(w, w) > 1e-8) {
                w = normalize(w);
                if (dot(w, g_rq_ng) < 0.0) w = -w;
                g_rq_ng = normalize(w + g_rq_ng * max(0.05 - dot(w, -rd), 0.0));      // (never turned away from the ray)
            }
        }
    }
    float world = length(cross(E1, E2));      // (twice the areas)
    float pixel = path * 1.2 / float(textureSize(u_depth, 0).y);      // (a render pixel's width there, m)
    vec2 d1 = u1 - u0, d2 = u2 - u0;
    float lod_uv = 0.5 * log2(max(abs(d1.x * d2.y - d1.y * d2.x), 1e-12) / max(world, 1e-12)) + log2(max(pixel, 1e-6)) - 0.5;
    vec2 uv = b.x * u0 + b.y * u1 + b.z * u2;
    if (how.x == 3u) {
        g_hit_person = true;
        rgb = clamp(hit_person(uv, t, how.z, lod_uv), vec3(0.0), vec3(0.95));
        return true;
    }
    if (slot < 0 || slot >= LP_TEX_COUNT) return false;
    float k = uintBitsToFloat(how.y);
    if (how.x == 2u) {      // (laid on by its place in the world, along the axis it faces most)
        vec3 a = abs(g_rq_ng), w = g_rq_at;
        uv = a.y >= max(a.x, a.z) ? w.xz : a.x > a.z ? w.zy : w.xy;
        lod_uv = log2(max(pixel, 1e-6)) - 0.5;
    } else if (slot == 36 || (slot == 38 && uv.x >= 512.0)) {
        return false;      // (the sheet of moving displays, a painted pattern: cube.frag's own rules)
    }
    rgb = tint * hit_tex(slot, uv * k, lod_uv + log2(max(k, 1e-4)));
    return true;
}
#undef HIT_V3
#undef HIT_V2
