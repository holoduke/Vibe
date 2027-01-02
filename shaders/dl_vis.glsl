// What a lit pixel asks of the traced scene, apart from its bounce light: is the sun blocked (and by
// what hue of leaf, how far off), and how open is the surface (the short occlusion rays, the far ones,
// the open direction). One text for the two places that can trace it:
//   deferred_lighting.frag   in the pixel itself (as it always was)
//   light_vis.comp           the visibility pass before the lighting (2026-12-05; settings lv_tiles /
//                            lv_quarter): the same rays, traced over the screen tiles that hold lit
//                            pixels - and for one pixel of each 2 x 2 a frame at the quarter rate
// The text of the functions is the lighting pass's own, moved here unchanged.
// Before the include: dl_rays.glsl, `pc` (inv_vp), `u_depth`, depth_conv.glsl.
#ifndef DL_VIS_GLSL
#define DL_VIS_GLSL
#include "surface_light.glsl"   // (sl_sun_penumbra: the sun's cone, shared with the raymarched ground)
#include "tower_sun.glsl"
#include "lighting_budget.glsl"
#include "leaf_shadow.glsl"
#include "canopy_reuse.glsl"
#include "people_quality.glsl"

// A lit pixel's surface, as the rays need it.
struct DlSurf {
    vec3  world_pos;
    vec3  wp_safe;        // the ray origin: pulled back toward the eye by the depth's error
    vec3  N;              // the shading normal (G-buffer; in the lighting pass with decals and rain on it)
    vec3  Ng;             // the surface's own normal, from the depth picture
    float cam_dist;
    int   material_id;
    bool  foliage, leafy, bark, pfx;
    uvec3 seed;           // the grain of the shadow / occlusion jitter (world-anchored; per frame under Ray Reconstruction)
    vec2  fragc;          // the pixel's centre, in pixels
};

// Keep the depth stencil in metres relative to the camera. Subtracting
// kilometre-sized positions loses much of a nearby pixel to rounding,
// making even a level floor change its normal as the projection jitters.
vec3 dl_relative(vec2 ndc, float depth) {
    vec4 r = scene.ray_mat * vec4(ndc, depth, 1.0);
    return r.xyz / r.w;
}

DlSurf dl_surface(vec2 uv, vec2 fragc, float z_buf, vec3 rel_pos, vec3 N, int material_id, bool foliage, bool leafy, bool bark, bool pfx) {
    vec2  ndc = uv * 2.0 - 1.0;
    uvec3 seed_stable = uvec3(uint(fragc.x), uint(fragc.y), 0u);
    vec3 world_pos = scene.camera_pos.xyz + rel_pos;
    vec3 view_vec = -rel_pos;
    float cam_dist = length(view_vec);
    vec3 wp_safe = world_pos + (view_vec / max(cam_dist, 1e-3)) *
                   min(0.004 + cam_dist * cam_dist * 1.2e-5, 2.5);
    // The surface's own (geometric) normal, from the depth buffer: the neighbour pixel on the
    // nearer-in-depth side each way. Rays that ask "what is around this surface" (ambient
    // occlusion, bounce light, the sun's shadow) leave from it and fan out round it - not
    // round the normal-mapped N. Round N, on a surface with a strong normal map, part of the
    // fan dips under the real surface and hits it: occlusion that is not there, different
    // for every pixel and every step of the camera - walls and the rocket's concrete
    // flickered in the pattern of their textures while walking, and a thin part seen edge-on
    // (the road's guard rail) shadowed itself or not by rounding.
    vec3 Ng = N;
    g_rq_from_solid = material_id != 3 && !foliage;
    g_rq_off_people = !(material_id == 4 || material_id == 9 || material_id == 10 || material_id == 11 || material_id == 18);
    if (material_id != 3 && !foliage && cam_dist < 90.0) {
        // Keep native depth through unprojection. Converting reversed Z
        // through 1-z rounds away the slope of distant faces.
        ivec2 ip = ivec2(fragc), last = textureSize(u_depth, 0) - 1;
        ivec2 l = max(ip - ivec2(1,0), ivec2(0)), r = min(ip + ivec2(1,0), last);
        ivec2 d = max(ip - ivec2(0,1), ivec2(0)), u = min(ip + ivec2(0,1), last);
        float zl = texelFetch(u_depth, l, 0).r, zr = texelFetch(u_depth, r, 0).r;
        float zd = texelFetch(u_depth, d, 0).r, zu = texelFetch(u_depth, u, 0).r;
        bool rx = ip.x == 0 || (ip.x < last.x && abs(zr - z_buf) < abs(zl - z_buf));
        bool ry = ip.y == 0 || (ip.y < last.y && abs(zu - z_buf) < abs(zd - z_buf));
        vec2 ux = (vec2(rx ? r : l) + 0.5) * scene.viewport.zw;
        vec2 uy = (vec2(ry ? u : d) + 0.5) * scene.viewport.zw;
        vec3 ax = dl_relative(ux * 2.0 - 1.0, rx ? zr : zl);
        vec3 ay = dl_relative(uy * 2.0 - 1.0, ry ? zu : zd);
        vec3  g = cross(ay - rel_pos, ax - rel_pos);
        if (dot(g, g) > 1e-14) {
            g = normalize(g);
            if (dot(g, view_vec) < 0.0) g = -g;
            if (dot(g, N) > 0.2) Ng = g;          // (else an edge: two surfaces in the stencil)
        }
    }

    // DLSS Ray Reconstruction (rt_flags.x bit 1) is a temporal denoiser: it
    // needs white noise that changes every frame. The frozen world grain
    // looked like surface texture to it, so the 1-2 sample shadows
    // came out as a blocky speckle (spiky penumbra edges) that never
    // converged. Per-pixel, per-frame seed there.
    if ((scene.rt_flags.x & 2) != 0 && (pfx || foliage || cam_dist < 24.0))
        seed_stable = uvec3(uint(fragc.x), uint(fragc.y), uint(scene.rt_flags.w));
    else {
        // World-anchored noise seed for shadow / AO jitter. A screen-pixel
        // seed printed the SAME noise pattern on screen whatever the camera
        // did, so the world slid through a fixed grain. Hash the world
        // position on a grid matched to the pixel footprint (power-of-two
        // cell, ~1-2 px) instead: the grain sticks to surfaces like texture.
        vec3 w2 = dl_relative(ndc + vec2(2.0 * scene.viewport.z, 0.0), z_buf);
        float fp = max(distance(w2, rel_pos), 1e-4);
        float lvl = ceil(log2(fp));
        float cell = exp2(lvl);
        ivec3 q = ivec3(floor((world_pos + N * (0.25 * cell)) / cell));
        seed_stable = pcg3d(uvec3(q) + uvec3(0u, 0u, uint(int(lvl) + 64) * 7919u));
        seed_stable.z = 0u;
    }
    DlSurf S;
    S.world_pos = world_pos; S.wp_safe = wp_safe; S.N = N; S.Ng = Ng; S.cam_dist = cam_dist;
    S.material_id = material_id; S.foliage = foliage; S.leafy = leafy; S.bark = bark; S.pfx = pfx;
    S.seed = seed_stable; S.fragc = fragc;
    return S;
}

// The sun's shadow: `shadow` 0 = in the sun .. 1 = blocked, `sun_tint` the hue the leaves on the way let
// through (luminance 1), and g_sun_blocker_t (dl_rays.glsl) the distance to what blocks it.
// Called only where the caller's rule says the sun can reach (N.L > 0.04, or a leaf).
// `reuse_t` > 0: the blocker distance a visibility pass found for this surface a few frames ago; the wide
// search is left out and that distance sets the penumbra (light_vis.comp, lighting_budget.glsl blocker_reuse_turn).
void dl_sun_trace(DlSurf S, float ndl_raw, bool reuse_clear, float reuse_t, out float shadow, out vec3 sun_tint) {
    vec3  world_pos = S.world_pos, wp_safe = S.wp_safe, N = S.N, Ng = S.Ng;
    float cam_dist = S.cam_dist;
    int   material_id = S.material_id;
    bool  foliage = S.foliage, leafy = S.leafy, bark = S.bark, pfx = S.pfx;
    uvec3 seed_stable = S.seed;
    vec3 L = normalize(scene.sun_direction.xyz);
    uint shadow_mask = (material_id == 3) ? 0x02u : 0x01u;
    bool lp_tint = (scene.lp_flags.x & 4) != 0 && scene.season.w <= 0.02;
    vec3 sun_vis3 = vec3(0.0);
    shadow = 0.0;
    sun_tint = vec3(1.0);
    {
        vec3 ref = abs(L.y) < 0.999 ? vec3(0.0, 1.0, 0.0)
                                     : vec3(1.0, 0.0, 0.0);
        vec3 tan_u = normalize(cross(ref, L));
        vec3 tan_v = cross(L, tan_u);

        // Terrain (material 3) needs an aggressive far-distance bias to
        // clear the rasterised-LOD-vs-BLAS height gap on distant ridges.
        // Same formula cube.frag's forward terrain path uses — without
        // it, kilometre-range mountain ridges false-hit their own BLAS
        // detail and the deferred path reproduces the "dark leaves"
        // splatter the forward fix already addressed. Brushes keep the
        // tight base bias (a few cm) so close-shadow precision survives.
        float bias;
        if (material_id == 3) {
            float far_t = max((cam_dist - 60.0) / 200.0, 0.0);
            float far_bias = min(far_t * far_t * 6.0, 32.0);
            bias = 0.05 + 0.10 * (1.0 - ndl_raw) + far_bias;
        } else {
            bias = 0.005 + 0.02 * (1.0 - ndl_raw);
            // PEOPLE-7: clear of the traced copy (the body's coarsest level of detail: up to 3 cm inside or
            // outside the drawn skin at a cheek, a brow, a nose). (2026-12-08: a copy met from behind is now
            // carried through - g_rq_body_faces, dl_rays.glsl - so the start needs no more than a little clearance;
            // the 3.5 - 6.5 cm before put it inside or past a hand that rests on the hip, which then cast nothing.)
            if (pfx) bias = 0.01 + 0.02 * (1.0 - ndl_raw);
        }
        // Foliage: start the shadow ray well outside the swaying canopy,
        // toward the sun, so it can't hit its own (static) RT copy.
        vec3 origin = foliage ? wp_safe + L * (0.75 + cam_dist * 0.006) + N * 0.15
                              : wp_safe + Ng * (bias + 0.01);
        // A GRAZING SUN (2026-12-11, intro3; the owner: "the lizard doesn't cast shadows"). The clearance along the normal is
        // a height the ray then keeps over the surface all along its way when the sun is low: 3.5 cm at N.L 0.05 - more than
        // the 3 cm lizard on its stone, whose shadow (60 cm long at a 3 degree sun) the stone's pixels then never saw. As the
        // sun grazes, most of it goes along the sun instead: 8 mm stay along the normal, the rest - a little more - toward
        // the sun (a solid receiver met from behind within 30 cm is carried through anyway: g_rq_from_solid).
        if (!foliage && !pfx && material_id != 3) {
            // A normal map changes lighting, not the height of the ray origin.
            float incidence = clamp(dot(Ng,L), 0.0, 1.0);
            float clear = 0.015 + 0.02 * (1.0 - incidence);
            float along = clamp((0.35 - incidence) / 0.30, 0.0, 1.0) * max(clear - 0.008, 0.0);
            origin = wp_safe + Ng * (clear - along) + L * (along * 1.6);
        }
        // Trunks and rocks are solid and barely sway: start at the surface,
        // so twigs, neighbours and the crown right above shade them. (Only
        // near the camera: further out the drawn LOD and the traced shape
        // of a trunk differ by more than this offset.)
        if (bark) {
            vec3 trunk = wp_safe + N * (0.05 + cam_dist * 0.004) + L * 0.04;
            origin = mix(trunk, origin, smoothstep(46.0, 74.0, cam_dist));
        }
        // SKIN_BAND_RAY (2026-12-08 "skinlit"): skin's diffuse reaches past the terminator (people_light.glsl
        // people_skin_wrap), up to N.L -0.2 - and no shadow was asked there (N.L under 0.04): a face in the shade of a
        // wall or a roof kept a red-orange seam of sun along its shaded side. A ray from the surface itself would go
        // through the person's own head; this one asks whether the sun reaches the person at all, from a point a hand's
        // breadth toward it (a body's copy met from behind there is carried through, as on every person's pixel).
        // (hair, 9, since 2026-12-09 "hair2": its multiple scattering reaches past the shell's terminator as well -
        //  people_light.glsl people_hair_sun)
        // THE HARD EDGE DOWN THE NOSE (2026-12-10). From N.L 0.04 up the ray started at the skin - and where the sun grazes the
        // skin (the far side of the nose's ridge, the cheek turning away, a jaw) it meets the body's coarse traced copy, whose
        // flat faces stand out of the drawn skin there: shade from a facet's edge on, while the wrapped diffuse is still at
        // 0.2 - 0.45 of its full strength - a ruled line down the middle of a face lit from the side, on one side of it the
        // sun, on the other nothing. Between N.L 0.04 and 0.32 skin now asks either question, picked per pixel and frame by
        // how far it is turned from the sun (all "does the sun reach the person" at 0.04, all "from the skin" at 0.32): the
        // temporal filter and the skin's blur make a soft terminator of it; a nose's shadow on a cheek that faces the sun
        // stays as sharp as it was. (Hair, 2027-01-02: always from there. Its own head's coarse copy cut the sun on it into hard-edged
        // patches, grey-brown on black hair; its dark side is people_hair_sun's.)
        {
            // (Cloth the same, 2027-01-02: where the sun grazes a shoulder its own traced copy drew black triangles.)
            float band_p = material_id == 4 || (pfx && material_id == 11) ? 1.0 - smoothstep(0.04, 0.32, ndl_raw) : (material_id == 9 || material_id == 10 && ndl_raw <= 0.04 ? 1.0 : 0.0);
            if (band_p > 0.0 && (band_p >= 1.0 || rand(seed_stable + uvec3(7u, 131u, 29u)) < band_p)) origin = wp_safe + N * 0.02 + L * 0.25;
        }
        g_rq_body_faces = pfx;      // (a person's pixel: bodies' copies count by their faces - dl_rays.glsl)
        float base_softness = scene.rt_params.x;
        float kBlockerCone = base_softness * 4.0;
        float towerReach = tower_sun_reach(origin, L);
        float kBlockerTMax = mesh_blocker_reach(cam_dist, towerReach);
        float kShadowTMax = mesh_sun_reach(towerReach);

        // 4-tap blocker search to match cube.frag's coverage (was 2-tap;
        // 2 missed the wall in cone-search through tight openings,
        // letting shadow stay at 0 and full sun leak through). Per-pixel
        // rotation matches cube.frag's seed_base + uvec3(0, 99u, 0u).
        float sum_t = 0.0;
        int hits = 0;
        float probe = leaf_probe_weight(rq_leaf_mode(), cam_dist);
        float solid_sum = 0.0;
        int solid_hits = 0;
        float pp_phi = rand(seed_stable + uvec3(0u, 99u, 0u)) * 6.28318530718;
        float pp_c = cos(pp_phi), pp_s = sin(pp_phi);
        // Under DLSS Ray Reconstruction (rt_flags.x bit 1) the seed changes
        // every frame and RR averages the penumbra estimate over time.
        // (One, whatever the softness - 2026-11-24: the second ray was a third of all the sun's
        // shadow rays, spent on halving the noise of a distance that only sets the penumbra's
        // width; the shadow ray below is traced either way, and RR averages the width as well.)
        bool budget=scene.render_budget.x>.5 && !pfx && material_id!=3;
        int n_block = budget && cam_dist>120. ? 1 : budget && cam_dist>55. ? 2 : 4;
        // Resolve fine leaf cutouts with the original rays nearby. At lower
        // internal resolutions a crown covers fewer pixels at the same distance.
        bool canopy = budget && foliage && rq_leaf_mode() == 3 && (int(scene.render_budget.z) & 1) != 0;
        float range = cam_dist * clamp(1080.0 * scene.viewport.w, 0.75, 1.25);
        if (canopy) n_block = canopy_blockers(n_block, range);
        if ((scene.rt_flags.x & 2) != 0) n_block = 1;
        // A reprojected clear cone can skip the wide search only. The narrow
        // shadow test below still runs with the regular no-blocker range.
        // For a point sun every disk sample is the same ray.
        if (base_softness == 0.0) n_block = 1;
        if (reuse_clear) n_block = 0;
        if (reuse_t > 0.0) { n_block = 0; sum_t = reuse_t; hits = 1; }
        // A single ranging ray at the rim of a nearby awning used to
        // alternate between a close hit and a 50 m fallback. Keep its
        // direction fixed. Visibility still samples the disc every frame.
        if (n_block == 1 && !foliage && !pfx) kBlockerCone = 0.0;
        for (int i = 0; i < n_block; ++i) {
            float r1 = rand(seed_stable + uvec3(uint(i), 91u, 13u));
            float r = sqrt(r1) * kBlockerCone;
            vec2 v = kVogel[i & 31];
            float vx = pp_c * v.x - pp_s * v.y;
            float vy = pp_s * v.x + pp_c * v.y;
            vec3 jitter = (vx * tan_u + vy * tan_v) * r;
            vec3 dir = normalize(L + jitter);
            float t;
            g_rq_leaf_solid = probe >= 1.0;
            bool blk = closest_hit_m(origin, dir, kBlockerTMax, shadow_mask, t, false);
            g_rq_leaf_solid = false;
            if (blk) {
                sum_t += t;
                ++hits;
            }
            if (probe > 0.0 && probe < 1.0 && (blk || g_rq_card_t < kBlockerTMax)) {
                solid_sum += blk ? min(g_rq_card_t, t) : g_rq_card_t;
                ++solid_hits;
            }
        }
        // Blend the two mean distances, including the open-sky fallback.
        // Mixing counts instead would snap when the first gap closes.
        float avg_t = hits > 0 ? sum_t / float(hits) : 50.0;
        if (solid_hits > 0) avg_t = mix(avg_t, solid_sum / float(solid_hits), probe);
        if (hits > 0 || solid_hits > 0) g_sun_blocker_t = avg_t;
        // Always sample shadow rays — even if the 2-tap blocker search
        // missed. Prior versions left shadow=0 in that case (treating
        // "no blocker = no shadow") but in tight interiors the blocker
        // cone occasionally threads a doorway and reports hits=0 even
        // though the wall geometry would block direct sun. Fall through
        // with a default penumbra so shadow sampling still fires; this
        // matches cube.frag's behaviour (it samples shadow_lr texture
        // unconditionally, never gated on a blocker hit).
        {
            // (the cone: surface_light.glsl sl_sun_penumbra - one formula with the ground's rays, terrain_rm_sun.glsl)
            // (THE FAR BLOCKER'S PENUMBRA, "towerlight3" 2026-12-14. The cone is an ANGLE: a constant one already widens the
            //  penumbra in step with the blocker's distance. The curve above widens the angle as well - right for the contact
            //  hardening of a near blocker, but from a blocker 20 - 35 m off it reached 4 - 6x the softness. The intro's
            //  morning sun (7 deg, through the lobby's glass) laid the facade's fins on the lift core 30 m in with penumbrae
            //  1 - 2 m wide: the core a field of one-ray samples, which Ray Reconstruction left as dark blotches with ragged,
            //  speckled edges. Beyond 12 m the cone eases to 1.5x the softness at 30 m - still wider than the sun's disc.)
            float penumbra = sl_sun_penumbra(base_softness, avg_t);

            // Stratified shadow rays — cube.frag's half-rate PCSS:
            // each frame fires only HALF the ray budget alternating via
            // a per-pixel checkerboard + frame parity, then TAA's history
            // blend accumulates the missing samples over two frames so
            // steady-state quality matches full-rate. Without the
            // checkerboard, my deferred fires double the rays cube.frag
            // does per frame, producing slightly different per-pixel
            // shadow values at edges — same average over 2 frames but
            // different at any single frame readback.
            int N_s = max(1, min(int(scene.rt_flags.y), 32));
            ivec2 ip2     = ivec2(S.fragc);
            // Half-set selection is world-anchored too (was (x+y)^frame:
            // the two halves alternated every frame and, without a TAA to
            // merge them under DLSS, the penumbra re-rolled each frame).
            int   parity  = int(seed_stable.y & 1u);
            // Ray Reconstruction: alternate the halves per pixel AND per frame.
            if ((scene.rt_flags.x & 2) != 0) parity = (ip2.x + ip2.y + scene.rt_flags.w) & 1;
            int   N_s_eff = max(1, (N_s + (parity == 0 ? 1 : 0)) / 2);
            N_s = N_s_eff;
            if (budget && cam_dist>70.) N_s=min(N_s,cam_dist>200. ? 1 : 2);
            if (canopy) N_s = canopy_shadows(N_s, range);
            if (base_softness == 0.0) N_s = 1;
            // Ease the extra rays away before each budget cut. Bring the
            // surviving radii to the next pattern on the same interval.
            float two = budget ? smoothstep(56.0, 70.0, cam_dist) : 0.0;
            float one = budget ? smoothstep(165.0, 200.0, cam_dist) : 0.0;
            if (canopy) {
                two = max(two, smoothstep(44.0, 55.0, range));
                one = max(one, smoothstep(125.0, 155.0, range));
            }
            bool close_up = !foliage && !pfx && material_id != 3 && cam_dist < 6.0 && base_softness > 0.0;
            int taken = 0;
            float blocked = 0.0;
            float card_weight = leaf_sun_weight(rq_leaf_mode(), cam_dist);
            float pp_phi_s = rand(seed_stable + uvec3(1u, 99u, 0u)) * 6.28318530718;
            float pp_c_s = cos(pp_phi_s), pp_s_s = sin(pp_phi_s);
            int strata = int(ceil(sqrt(float(N_s))));
            float inv_strata = 1.0 / float(strata);
            for (int sy = 0; sy < strata && taken < N_s; ++sy) {
                for (int sx = 0; sx < strata && taken < N_s; ++sx) {
                    // Interleave the two checkerboard parities over the full
                    // sample set (both used to trace the same first half).
                    int idx = taken * 2 + parity;
                    float r1 = rand(seed_stable + uvec3(uint(idx), 11u, 47u));
                    float radial = taken < 2 && N_s > 2 ? mix(inv_strata, 0.5, two) : inv_strata;
                    if (taken == 0) radial = mix(radial, 1.0, one);
                    float u1 = (float(sx) + r1) * radial;
                    float weight = sun_sample_weight(taken, two, one);
                    float r = sqrt(u1) * penumbra;
                    vec2 v = kVogel[idx & 31];
                    float vx = pp_c_s * v.x - pp_s_s * v.y;
                    float vy = pp_s_s * v.x + pp_c_s * v.y;
                    vec3 jitter = (vx * tan_u + vy * tan_v) * r;
                    vec3 dir = normalize(L + jitter);
                    // In the overlap recover both answers from one query, even with one sun sample.
                    g_rq_leaf_solid = card_weight >= 1.0;
                    g_rq_leaf_tint = lp_tint && !g_rq_leaf_solid;
                    g_rq_T = vec3(1.0);
                    if (any_hit_m(origin, dir, kShadowTMax, shadow_mask)) blocked += weight;
                    else {
                        vec3 through = g_rq_T * leaf_visibility(g_rq_crossed_card, card_weight);
                        blocked += weight * (1.0 - dot(through, vec3(0.2126, 0.7152, 0.0722)));
                        sun_vis3 += through * weight;
                    }
                    g_rq_leaf_tint = false;
                    g_rq_leaf_solid = false;
                    ++taken;
                }
            }
            float total = sun_sample_total(taken, two, one);
            // CLOSE BY AND HALF LIT (2026-12-24): one or two rays a pixel in a crown's dappled shade are salt and pepper on a smooth
            // light thing that moves past it - the bus's white headrests in the intro as the sun came through the trees. Where the
            // first rays disagree, or one ray met something, and only near the eye: eight more.
            if (close_up && (blocked > 0.0 || hits > 0) && blocked < total - (taken > 1 ? 1e-3 : -1.0)) {
                for (int i = 0; i < 8; ++i) {
                    float r = sqrt((float(i) + rand(seed_stable + uvec3(uint(i), 23u, 71u))) / 8.0) * penumbra;
                    vec2 v = kVogel[(i * 3 + 5) & 31];
                    vec3 jitter = ((pp_c_s * v.x - pp_s_s * v.y) * tan_u + (pp_s_s * v.x + pp_c_s * v.y) * tan_v) * r;
                    g_rq_leaf_solid = card_weight >= 1.0;
                    g_rq_leaf_tint = lp_tint && !g_rq_leaf_solid;
                    g_rq_T = vec3(1.0);
                    if (any_hit_m(origin, normalize(L + jitter), kShadowTMax, shadow_mask)) blocked += 1.0;
                    else {
                        vec3 through = g_rq_T * leaf_visibility(g_rq_crossed_card, card_weight);
                        blocked += 1.0 - dot(through, vec3(0.2126, 0.7152, 0.0722));
                        sun_vis3 += through;
                    }
                    g_rq_leaf_tint = false;
                    g_rq_leaf_solid = false;
                    total += 1.0;
                }
            }
            shadow = clamp(blocked / total, 0.0, 1.0);
            // (the light let through, as a hue of luminance 1: white where no leaf was crossed)
            if (shadow < 0.999) sun_tint = (sun_vis3 / total) / (1.0 - shadow);
        }
        g_rq_body_faces = false;
        shadow *= clamp(scene.rt_params.w, 0.0, 1.0);
        sun_tint = mix(vec3(1.0), sun_tint, clamp(scene.rt_params.w, 0.0, 1.0));
    }
}

// Ambient occlusion: the short rays near the eye, the far ones beyond 18 m, and what the bent cone is
// made of (the sum of the open directions and of all directions, with their weights).
void dl_ao_trace(DlSurf S, out float ao, out vec3 ao_open, out vec3 ao_all, out float ao_n_open, out float ao_n_all) {
    vec3  world_pos = S.world_pos, wp_safe = S.wp_safe, N = S.N, Ng = S.Ng;
    float cam_dist = S.cam_dist;
    int   material_id = S.material_id;
    bool  foliage = S.foliage, leafy = S.leafy, bark = S.bark, pfx = S.pfx;
    uvec3 seed_stable = S.seed;
    ao = 1.0;
    int ao_mode = scene.rt_flags2.w;
    // cube.frag gates AO on BOTH ao_mode AND rt_flags.z (ao_samples).
    // With ao_samples=0 in the user's settings forward skips the AO ray
    // queries entirely and keeps ao=1.0. My deferred was firing them
    // anyway, producing a 0.4-0.7 ao multiplier that darkened ambient
    // ~50% in indoor pixels — visible as deferred-brighter elsewhere
    // because the LACK of darkening was the issue. Wait, opposite: my
    // AO was darkening pixels forward DOESN'T darken, making deferred
    // dimmer. ...let me just match the gate.
    // Contact AO (~10 cm rays) is sub-pixel past a few tens of metres, but
    // its per-pixel random taps turned distant terrain into a field of
    // dark 2x2 blocks that crawled with every sub-pixel camera move (the
    // "flicker in the distance"); far terrain rays also false-hit the BLAS
    // detail that sits above the rasterised LOD surface. Fade it out by
    // 45 m and skip the rays entirely beyond.
    bool canopy = foliage && !pfx && (int(scene.render_budget.z) & 1) != 0 && rq_leaf_mode() == 3;
    float ao_range = cam_dist * clamp(1080.0 * scene.viewport.w, 0.75, 1.25);
    float ao_w = 1.0 - smoothstep(18.0, 45.0, cam_dist);
    ao_open = vec3(0.0), ao_all = vec3(0.0);      // (the bent cone, below)
    ao_n_open = 0.0, ao_n_all = 0.0;
    if (ao_mode > 0 && scene.rt_flags.z > 0 && ao_w > 0.01) {
        // 2-tap "fast" AO as default; full mode could expand to 4-8 taps.
        int n_taps = (ao_mode == 1 || (canopy && ao_w < 0.25)) ? 2 : 4;
        // Ray Reconstruction: per-frame taps are averaged over time - 2
        // give the same mean as 4.
        float ao_radius = max(0.05, scene.rt_params.y);
        // PEOPLE-3: a body shades itself over a hand's breadth and more - under the chin, in the armpit,
        // between an arm and the chest, between the legs
        // (2026-12-07: with people's capsules on - scene.people_info.w, people_caps.glsl - the capsules give that shade, smooth
        //  and for everybody; these two fixed rays, a hit or a miss each against the traced copy, made a body three
        //  tones in hard-edged patches that moved with the pose. Left to them: the creases, at the plain reach.)
        if (pfx) ao_radius = max(ao_radius, scene.people_info.w > 0.5 ? 0.10 : 0.35);
        float hits = 0.0;
        vec3 t_u = abs(Ng.y) < 0.999 ? normalize(cross(vec3(0,1,0), Ng))
                                      : vec3(1,0,0);
        vec3 t_v = cross(Ng, t_u);
        // Terrain: lift the origin over the BLAS-vs-raster height gap.
        float lift = (material_id == 3) ? mix(0.02, 0.25, clamp(cam_dist / 45.0, 0.0, 1.0))
                                        : (pfx ? 0.04 : 0.01);      // (PEOPLE-7: clear of the traced copy)
        vec3 origin = wp_safe + Ng * (bark && cam_dist < 60.0 ? 0.07 + cam_dist * 0.004 : foliage ? 0.35 : lift);
        // Azimuths stratified around the circle with ONE random rotation
        // per pixel (was independent random phi per tap: 4 taps could all
        // land on one side, the main source of salt-and-pepper AO).
        // FIXED directions, the same for every pixel and every frame (as the terrain's sky probe
        // has them): the answer is then a function of the place alone. With a random turn per
        // pixel a surface that is partly occluded - or grazes its own traced copy - changed
        // its shade with every step of the camera: walls flickered while walking.
        const float kAoR2[4] = float[4](0.30, 0.62, 0.45, 0.78);
        for (int i = 0; i < n_taps; ++i) {
            float r1 = (float(i) + 0.37) / float(n_taps);
            float r2 = kAoR2[i & 3];
            float phi = r1 * 6.28318530718;
            float ct = sqrt(r2);              // cosine-weighted hemisphere
            float st = sqrt(1.0 - r2);
            vec3 dir = normalize(
                t_u * (cos(phi) * st) + t_v * (sin(phi) * st) + Ng * ct);
            float weight = leaf_probe_weight(rq_leaf_mode(), cam_dist);
            g_rq_leaf_solid = weight >= 1.0;
            bool ao_hit = any_hit(origin, dir, ao_radius);
            float visibility = ao_hit ? 0.0 : leaf_visibility(g_rq_crossed_card, weight);
            hits += 1.0 - visibility;
            ao_open += dir * (ao_w * visibility);
            ao_all += dir * ao_w;
            g_rq_leaf_solid = false;
        }
        ao_n_open += (float(n_taps) - hits) * ao_w;
        ao_n_all  += float(n_taps) * ao_w;
        ao = mix(1.0, 1.0 - (hits / float(n_taps)), ao_w);
    }
    // Far ambient occlusion (scene.lp_flags bit 2; the reference game's screen-space AO, whose
    // radius grows with distance: 2 x (0.1 + d / 32) m). The rays above stop at 45 m; past
    // 18 m these take over, four of them, out to 600 m, so that mid and far objects sit on
    // the ground and in each other's shade. The turn of the four is the world-anchored grain
    // of the surface (seed_stable) - steady on a surface, per frame under Ray Reconstruction.
    // Not on the ground (material 3: its own baked cavity and horizon terms; its far rays met
    // the traced detail above the drawn LOD).
    if ((scene.lp_flags.x & 2) != 0 && ao_mode > 0 && scene.rt_flags.z > 0 && material_id != 3 &&
        cam_dist > 18.0 && cam_dist < 600.0) {
        float far_w = smoothstep(18.0, 45.0, cam_dist) * (1.0 - smoothstep(450.0, 600.0, cam_dist));
        float far_r = min(2.0 * (0.1 + cam_dist / 32.0), 24.0);
        vec3 t_u = abs(Ng.y) < 0.999 ? normalize(cross(vec3(0,1,0), Ng)) : vec3(1,0,0);
        vec3 t_v = cross(Ng, t_u);
        vec3 origin = wp_safe + Ng * (foliage ? 0.35 + cam_dist * 0.004 : 0.02 + cam_dist * 0.002);
        float rot = rand(seed_stable + uvec3(5u, 61u, 17u)) * 6.28318530718;
        // (2026-12-29: Ray Reconstruction averages over the frames, and beyond 24 m seed_stable stands still on the surface - a wall partly
        //  under a cornice kept a blotched pattern of 0 .. 4 hits for good. What is built gets a turn of its own each frame.)
        if ((scene.rt_flags.x & 2) != 0 && !S.foliage && !S.leafy)
            rot = 6.28318530718 * fract(52.9829189 * fract(dot(S.fragc + float(scene.rt_flags.w & 63) * 5.588238, vec2(0.06711056, 0.00583715))));
        float far_hits = 0.0;
        const float kAoR2[4] = float[4](0.30, 0.62, 0.45, 0.78);
        int farSamples = canopy_far_samples(scene.render_budget.x > .5, canopy, cam_dist, ao_range);
        for (int i=0;i<farSamples;++i) {
            float phi=rot+(float(i)+.37)*(6.28318530718/float(farSamples));
            float r2 = kAoR2[i];
            float ct = sqrt(r2), st = sqrt(1.0 - r2);
            vec3 dir = normalize(t_u * (cos(phi) * st) + t_v * (sin(phi) * st) + Ng * ct);
            g_rq_leaf_solid = true;                 // ("is anything that way": a card is solid)
            bool fh = any_hit(origin, dir, far_r);
            g_rq_leaf_solid = false;
            float sampleWeight=4./float(farSamples);
            if (fh) far_hits+=sampleWeight; else ao_open+=dir*far_w*sampleWeight;
            ao_all+=dir*far_w*sampleWeight;
        }
        ao_n_open += (4.0 - far_hits) * far_w;
        ao_n_all  += 4.0 * far_w;
        ao *= mix(1.0, 1.0 - far_hits * 0.25, far_w);
    }
}

// THE GROUND UNDER A CAR (2026-12-14, the owner: "in the shade a parked car's road is as light as next to it").
// In shade the light of a floor is the sky's and the bounce's, and none of their rays met a car: the occlusion rays
// within 18 m reach only ao_radius (0.1 m; a car's floor is 0.2 - 0.4 m up), the bounce rays (mask 0x04) and their
// cache (cells of 0.5 m and up) leave a standing car out (its body is 0x03: rt.cpp). Up-facing surfaces within 45 m
// (paving, a road, a floor; not the ground, 3, nor leaves or people) send four rays of 1.5 m, mask 0x02 (cars standing
// and moving, crates, bags, walls - not the ground's BLAS), in the far occlusion rays' directions, fading out 18 - 45 m
// where those take over. VIBE_NO_NEAR_OCC=1 (rm_perf bit 524288): off.
// Traced by the visibility pass, a quarter of the pixels a frame, joined up by light_vis_join.comp (2026-12-26: every
// lit floor pixel sent the four itself, 0.6 - 0.8 ms of the lighting pass; the shade is a soft one, metres wide).
float dl_near_share(DlSurf S, bool person) {      // (how much of it counts here; 0: no rays)
    if ((scene.rm_perf.flags & 524288) != 0 || scene.rt_flags2.w <= 0 || scene.rt_flags.z <= 0 || S.material_id == 3 ||
        S.foliage || S.leafy || person || S.pfx) return 0.0;
    return smoothstep(0.55, 0.8, S.Ng.y) * (1.0 - smoothstep(18.0, 45.0, S.cam_dist));
}
float dl_near_occ(DlSurf S, bool person) {
    float up_k = dl_near_share(S, person);
    if (up_k <= 0.0) return 1.0;
    vec3 t_u = abs(S.Ng.y) < 0.999 ? normalize(cross(vec3(0.0, 1.0, 0.0), S.Ng)) : vec3(1.0, 0.0, 0.0);
    vec3 t_v = cross(S.Ng, t_u);
    vec3 no_o = S.wp_safe + S.Ng * (0.03 + S.cam_dist * 0.002);
    // (the turn of the four: interleaved gradient noise over the pixel AND the frame, so that the temporal filter averages
    //  4 x many directions; a fixed turn per pixel left a still grain of 0 .. 4 hits in the shaded band without Ray
    //  Reconstruction)
    vec2  rp = S.fragc + float(scene.rt_flags.w & 63) * 5.588238;
    float rot = 6.28318530718 * fract(52.9829189 * fract(dot(rp, vec2(0.06711056, 0.00583715))));
    const float kNoR2[4] = float[4](0.30, 0.62, 0.45, 0.78);
    float hits = 0.0;
    g_rq_leaf_solid = true;                 // (as the far occlusion rays: "is anything that way", a card is solid)
    DL_ONE_COPY for (int i = 0; i < 4; ++i) {
        float phi = rot + (float(i) + 0.37) * (6.28318530718 / 4.0);
        float ct = sqrt(kNoR2[i]), st = sqrt(1.0 - kNoR2[i]);
        vec3 nd = normalize(t_u * (cos(phi) * st) + t_v * (sin(phi) * st) + S.Ng * ct);
        if (any_hit_m(no_o, nd, 1.5, 0x02u)) hits += 1.0;
    }
    g_rq_leaf_solid = false;
    return mix(1.0, 1.0 - 0.25 * hits, up_k);
}

// The bent cone's turn: the mean open direction against the mean of all the rays' directions (so that a
// fully open surface keeps its normal whatever the fixed directions are). Zero: no turn. The lighting
// pass bends its normal by 1.5 x this (scene.lp_flags bit 2).
vec3 dl_bent_delta(vec3 ao_open, vec3 ao_all, float ao_n_open, float ao_n_all) {
    if ((scene.lp_flags.x & 2) != 0 && ao_n_open > 1e-3 && ao_n_open < ao_n_all - 1e-3)
        return ao_open / ao_n_open - ao_all / max(ao_n_all, 1e-3);
    return vec3(0.0);
}

#endif
