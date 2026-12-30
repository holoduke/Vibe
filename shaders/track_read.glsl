// Tracks in snow and sand (post_fx.cpp post_fx_tracks; track_stamp.comp, track_rim.comp): the
// depth pressed in by wheels and walkers and the raised rim beside it, in a 64 m window round
// the player whose corner track_stamp.comp writes into the post-effects block. (depth, rim) m.
#include "post_fx.glsl"
#include "track_near.glsl"
layout(set = 0, binding = 55) uniform sampler2D u_tracks;
layout(set = 0, binding = 72) uniform sampler2DArray u_trk_pool;                          // [marks2 2026-12-05] the soil's wear in the world's tiles (track_coarse.comp)
layout(std430, set = 0, binding = 73) readonly buffer TrkTable { ivec4 e[]; } trk_table;   // ... and which tile is in which layer
layout(std430, set = 0, binding = 59) readonly buffer PfxTrkB { PostFxData d; } pfx_trk;
vec2 track_dr(vec2 p) {
#ifdef VIBE_BAKE
    return vec2(0.0);                // (they change: never baked - rm_bake_fetch leaves them to the pixel)
#else
    if (pfx_trk.d.trk_on < 0.5) return vec2(0.0);
    vec2 q = p - vec2(pfx_trk.d.trk_x, pfx_trk.d.trk_z), uv = q * (1.0 / 64.0);
    if (any(lessThan(uv, vec2(0.004))) || any(greaterThan(uv, vec2(0.996)))) return vec2(0.0);
#ifndef VIBE_SUMMER
    // (in snow, near by: the fine square under the wide one - track_near.glsl)
    if (scene_snow() > 0.052) {
        vec2 nq = q - kTrkNearOff;
        float e = min(min(nq.x, nq.y), kTrkNearSide - max(nq.x, nq.y));
        if (e > 0.1) {
            vec2 fine = textureLod(u_tracks, vec2(nq.x, nq.y + kTrkNearSide) / vec2(kTrkNearSide, 2.0 * kTrkNearSide), 0.0).xy;
            if (e >= 1.6) return fine;
            return mix(textureLod(u_tracks, uv * vec2(1.0, 0.5), 0.0).xy, fine, smoothstep(0.1, 1.6, e));
        }
    }
#endif
    return textureLod(u_tracks, uv * vec2(1.0, 0.5), 0.0).xy;
#endif
}
// [roads 2026-12-05] TYRE TRACKS IN THE SOIL (engine/soil_tracks.h; the wear in .z, its rut's rim in .w - track_rim.comp):
// (the rut's depth in firm soil, the rim beside it) m. The ground presses it in where it is soft (terrain_rm_main_light.glsl,
// after the material: baked or worked out alike).
#include "track_soil.glsl"
// [ruts 2026-12-05] (the wear, the HEIGHT the ruts give the ground here in m): within the fine window the relief the wheels
// feel - the floor of a rut at the old ground, its berm up to the rut's depth over it (track_rim.comp; engine/soil_field.h,
// the same numbers) -; beyond it, from the world's tiles (25 cm, the wear alone) the rut pressed down, for the shading of
// marks far off.
vec2 track_soil(vec2 p) {
#ifdef VIBE_BAKE
    return vec2(0.0);
#else
    if (pfx_trk.d.trk_on < 0.5) return vec2(0.0);
    vec2 uv = (p - vec2(pfx_trk.d.trk_x, pfx_trk.d.trk_z)) * (1.0 / 64.0);
    // (the window's last 8 m hand over to the tiles: the ruts do not end on a line where the window has moved on.
    //  2026-12-08: was 2 m - with the tiles' rut pressed DOWN beyond it, which the displacement cannot draw, the berms
    //  stood up out of flat ground as the window came near: the owner's "displacement ... popping in")
    float e = smoothstep(0.3, 8.0, min(min(uv.x, uv.y), 1.0 - max(uv.x, uv.y)) * 64.0);
    vec2 fine = e > 0.0 ? textureLod(u_tracks, uv * vec2(1.0, 0.5), 0.0).zw : vec2(0.0);
    if (e >= 1.0) return fine;
    // [marks2 2026-12-05] beyond the fine window, the world's tiles (track_coarse.comp: 64 m tiles of 25 cm texels, the wear
    // alone): the marks stay in the world for their fade time; near the fine window's edge the two are blended
    float wc = 0.0;
    ivec2 tl = trk_tile(p);
    int slot = trk_tile_slot(trk_table.e[trk_table_index(tl)], tl);
    if (slot >= 0) wc = trk_tile_wear(u_trk_pool, slot, tl, p);
    // THE TILES' RELIEF (2026-12-08, the owner: "the tire marks in dirt have displacement with a too-close distance cut-off.
    // you see it popping in"). Beyond the fine window the tiles gave the rut as a depth (negative height) - the screen-space
    // displacement only raises the ground, so there it drew nothing and the ruts' berms appeared ~30 m out. Now the tiles
    // give the SAME shape as the fine window (track_rim.comp: kTrkBermGain x max(blur(depth) - depth, 0)): the blur from
    // a ring of four taps 30 cm round the place (the tiles' 25 cm texels, bilinear - about the fine window's 25 cm
    // Gaussian), in the same tile (its edge clamps). Only in a tile that holds marks, so the cost is on tyre marks alone.
    // Out to the displacement's reach (kSsdmReach), where the berms now fade with the displacement itself.
    float rel = 0.0;
    if (slot >= 0 && distance(p, vec2(pfx_trk.d.trk_x, pfx_trk.d.trk_z) + 32.0) < 96.0) {      // (the relief is drawn within 80 m of the eye only)
        const float r = 0.30;
        float w1 = trk_tile_wear(u_trk_pool, slot, tl, p + vec2(r, 0.0)), w2 = trk_tile_wear(u_trk_pool, slot, tl, p - vec2(r, 0.0));
        float w3 = trk_tile_wear(u_trk_pool, slot, tl, p + vec2(0.0, r)), w4 = trk_tile_wear(u_trk_pool, slot, tl, p - vec2(0.0, r));
        float d0 = track_soil_depth(wc);
        float bl = (d0 + track_soil_depth(w1) + track_soil_depth(w2) + track_soil_depth(w3) + track_soil_depth(w4)) * 0.2;
        rel = kTrkBermGain * max(bl - d0, 0.0);
    }
    return mix(vec2(wc, rel), fine, e);
#endif
}
