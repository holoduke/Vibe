#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
#include "veg_tree_lod.glsl"
#include "veg_draw.glsl"
#include "veg_slots.glsl"
#include "forest_transition.glsl"
#include "forest_material.glsl"
#include "bark_relief.glsl"   // (kBarkOutlineFar)
#include "veg_void.glsl"      // (veg_spray_void)
#include "value_noise.glsl"   // (tnoise)
// GPU-driven vegetation / rock instances (vegetation.cpp). Draws come from
// vkCmdDrawIndexedIndirect buckets (archetype x LOD) written by
// veg_cull.comp; gl_InstanceIndex (incl. firstInstance) indexes the
// compacted visible list -> instance record. Output interface matches
// cube.vert exactly so cube.frag / cube_gbuf.frag shade it like any
// static mesh (push constants: grass_params = (0, 1, 1, -1) -> mesh mode,
// world triplanar). Per-vertex material id (uv.y) picks colour / texture.

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;      // .x wind weight, .y material

layout(push_constant) uniform PC {
    mat4 mvp;        // view-proj (instances are in world space)
    mat4 model;
    mat4 prev_mvp;   // prev view-proj
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

#include "scene_ubo.glsl"

struct VegInstance { vec4 pos_scale; vec4 rot_arch_phase; };
layout(std430, set = 1, binding = 0) readonly buffer Instances { VegInstance inst[]; };
layout(std430, set = 1, binding = 1) readonly buffer Visible   { uint visible[]; };
layout(std430, set = 1, binding = 3) readonly buffer ArchInfo  { vec4 arch[]; };   // radius, half height, impostor, species
layout(std430, set = 1, binding = 5) readonly buffer Fade      { uint fade[]; };

layout(set = 0, binding = 41) uniform sampler2D u_trail;       // where people and cars have just been (grass_trail.cpp)
layout(set = 0, binding = 43) uniform sampler2D u_trail_h;     // ... and between which heights they stood
layout(set = 0, binding = 45) uniform sampler3D u_wind;        // the wind field round the camera (wind_fluid.cpp)
#include "veg_wind.glsl"
#include "veg_roots.glsl"     // a tree's roots laid on the ground (vr_follow_ground)
#include "climate_read.glsl"  // (rm_dry_lo)

layout(location = 0) out vec3 vNormal;
layout(location = 1) flat out vec3 vColor;
layout(location = 2) out vec3 vWorldPos;
layout(location = 3) flat out vec4 vEmissive;
layout(location = 4) out vec2 vUv;
layout(location = 5) flat out vec4 vTexParams;
layout(location = 6) out vec3 vObjectPos;
layout(location = 7) out vec3 vObjectNormal;
layout(location = 8) out vec4 vPrevClip;
layout(location = 9) out vec3 vShellBase;
layout(location = 10) flat out vec4 vVegInfo;

invariant gl_Position;      // the depth pre-pass and the colour pass must agree to the bit (colour pass tests EQUAL)

// EVERY TREE ITS OWN GREEN (2026-11-29). A wood was one green with a slight drift: every tree a
// little warmer or cooler than the next, nothing more. Real stands differ in three ways, and all
// three come from the tree's own number and from where it stands:
//   * its own brightness - a tree in full leaf beside one that is thin or in a neighbour's shade;
//   * its kind of green - from a dark blue-green to a yellow-green; whole stands lean one way
//     (a 180 m pattern over the land: the same species grow together), each tree a little off it;
//   * now and then (6 in 100) one that is dry or turning: yellowed, a little brown.
// `needles`: conifers keep to the dark, blue end and are never yellow-green.
vec3 veg_tree_tint(float hj, float stand, bool needles) {
    float h2 = fract(hj * 7.31 + 0.17), h3 = fract(hj * 13.73 + 0.61);
    vec3 t = mix(vec3(0.85, 1.05, 0.8), vec3(1.15, 0.95, 1.1), hj);
    t *= mix(0.74, 1.20, h2);
    float k = clamp(stand + (h3 - 0.5) * 0.8, 0.0, 1.0);
    t *= needles ? mix(vec3(0.82, 0.94, 1.08), vec3(1.08, 1.04, 0.86), k)
                 : mix(vec3(0.78, 0.93, 1.10), vec3(1.24, 1.08, 0.60), k);
    if (!needles && h3 > 0.94) t *= vec3(1.30, 1.02, 0.58);
    return t;
}

// A plant's own colour, out of its phase (engine/garden.h phase_of / tone_of - KEEP IN STEP): 0 green, 1 violet, 2 plum, 3 lilac.
int veg_tone(float phase) {
    return phase >= 64.0 ? min(int(phase / 64.0), 3) : (phase < -2.0 && phase > -2.5 ? min(1 + int((-2.0 - phase) / 0.15), 3) : 0);
}

// Keep outdoor sprays broad through the middle ranges. Their priorities
// are compressed to 0..0.78 by eztree.cpp. Both ends of the growth ramp
// stay inside the range and the last mesh keeps a gradual fade.
float tree_ramp(float priority) {
    return min(0.023 + 0.185 * priority, 0.006 + 0.435 * priority);
}

void main() {
    uint slot=veg_physical_slot(uint(gl_InstanceIndex));
    uint ve=visible[slot];
    uint split=pc.model[3].w<0. ? (ve>>21u)&127u : 0u;
    uint instanceID=(ve&0x0FFFFFFFu)^(split<<21u);
    VegInstance I = inst[instanceID];
    uint draw_word = fade[slot];
    float hide = veg_draw_hide(draw_word);
    float detail = veg_draw_detail(draw_word);
    float fd = veg_draw_blend(draw_word);
    int   matRaw = int(inUv.y + 0.5);
    int   mat0 = matRaw;
    vec3  Pl = inPosition, Nl = inNormal;
    float windW = inUv.x;
    vec3  card_uvk = vec3(0.0);
    bool  twig = false;          // a leaf card in winter: its bare twig
    float card_more = 0.0;       // (16 x the sprays along a card's side less one: veg_leaf.glsl veg_card_tile)
    vec3  card_org = vec3(0.0);      // a leaf card: the point it grows from (the pivot of its tumble)
    // Continuous-LOD tree elements (eztree.h). Each carries a priority; it
    // is drawn when priority <= detail and grows from nothing just above
    // that, so branches and leaves fade in and out instead of popping.
    vec4 species = arch[uint(I.rot_arch_phase.y + 0.5)];
    bool outdoor_tree = species.w < 1.5 && I.rot_arch_phase.z >= -0.5;
    if (matRaw == 7 || matRaw >= 9) {            // leaf card
        float q = floor(inUv.x * 0.25);
        float corner = inUv.x - 4.0 * q;
        float prio = q / 1023.0;
        // The fixed 0.03 ramp was as wide as the entire last bucket. Nearly
        // every remaining leaf was still shrinking before the billboard arrived.
        // Each spray keeps its original maximum size.
        float ramp = 0.03 + 0.25 * prio;
        if (outdoor_tree) ramp = tree_ramp(prio);
        else if (I.rot_arch_phase.z >= -0.5) ramp = min(ramp, 0.008 + 0.5 * prio);
        float g = clamp((detail - prio) / ramp, 0.0, 1.0);
        // Fewer leaves -> larger ones, so the crown keeps its cover.
        float comp = inversesqrt(max(detail, 0.03));   // leaf count ~ detail -> area kept
        vec3 origin = inPosition - inNormal;
        float tone = fract(sin(dot(origin, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
        // Winter: the leaf trees stand bare. Every leaf lets go at its own
        // moment as winter comes in (and they come back the same way). (2026-12-31: the bushes with them - but a garden's, and holly, gorse
        // and juniper; engine/veg_rt_slots.h sheds() is the same rule)
        if (species.w > 0.5 && (species.w < 1.5 || (species.w < 2.5 && I.rot_arch_phase.z >= -0.5)) && (matRaw == 7 || (matRaw & 1) == 0 || matRaw == 15))
        {
            // ... and what stays of it is its twig (veg_leaf.glsl veg_twig): it comes out as the last leaf goes.
            // (By the card's own whole number, the same at its four corners to the bit. `tone` is not: it is made of a difference, and corners that
            //  disagreed on "a twig or nothing" left a card with a corner that has no data - blue sparks and long pale stripes against the sky.)
            float own = fract(q * 0.6180339), gone = own * 0.6;
            twig = own < kTwigShare && scene.season.w > gone + 0.3;
            g *= twig ? smoothstep(gone + 0.3, gone + 0.4, scene.season.w) : 1.0 - smoothstep(gone, gone + (own < kTwigShare ? 0.3 : 0.4), scene.season.w);
            if (twig) tone = fract(q * 0.7548777);
        }
        // Two levels of a plant blending: each has its share of the sprays, and a spray grows or shrinks at a moment of its own (veg_leaf.glsl veg_share).
        if (fd > 0.0) {
            float at = 0.75 * fract(tone * 5.31 + 0.2);
            g *= smoothstep(at, at + 0.25, veg_share(float(ve >> 31u), fd));
            fd = 0.0;
        }
        // A leaf the tree's detail leaves out (or that has fallen): its four corners all get
        // g = 0, so the card is a point. Out of the view at once - the wind, the crown's
        // normal and the colours below were worked out for nothing, in both passes.
        if (g <= 0.0) { gl_Position = vec4(2.0, 2.0, dz_buf(2.0), 1.0); return; }
        if (twig) comp = min(comp, 1.5);      // (no crown to keep closed: a twig keeps its size)
        Pl = origin + inNormal * (g * comp);
        card_org = origin;
        // A CARD THAT STANDS FOR FOUR SHOWS FOUR (2026-12-30, "groups of leaves are solid blobs"): a tree further off is drawn with fewer sprays, each of
        // them `comp` times as large - and so were its leaves, half a metre long at 50 m. Such a card now holds 2 x 2, 3 x 3 or 4 x 4 of the same small
        // spray (veg_leaf.glsl veg_card_tile): the leaves keep their size at every distance and the card costs what it did. Every card changes over at
        // a moment of its own (tone), so no tree changes all at once. (A bush or a young tree has small sprays to begin with: never finer than a grown tree's.)
        // (but never finer than the picture can show: a spray under some 10 pixels has leaves smaller than one, and a whole crown of those was a pale
        //  haze. Fewer and larger ones then, by what the PICTURE resolves - so at a lower render scale too the leaves stay leaves. 2027-01-02)
        float spray_px = 1.0 / max(distance(scene.camera_pos.xyz, I.pos_scale.xyz) * 2.0 * scene.viewport.w, 1e-4);
        float sprays = clamp(floor(comp * min(species.y * 2.0 * I.pos_scale.w / 9.0, 1.0) * clamp(spray_px / 10.0, 0.45, 1.0) + 0.25 + 0.5 * fract(tone * 7.13)), 1.0, 4.0);
        card_uvk = vec3(vec2(mod(corner, 2.0), floor(corner * 0.5 + 0.01)) * sprays, (matRaw == 7 ? 0.0 : float(matRaw - 8)) + 0.05 + 0.9 * tone);   // z = atlas cell + tone
        card_uvk.z = floor(card_uvk.z * 64.0) / 64.0 + 0.5 / 64.0;
        card_more = 16.0 * (sprays - 1.0) + (twig ? kVegTwig : 0.0);
        Nl = vec3(0.0, 1.0, 0.0);
        mat0 = 7;
    } else if (matRaw == 8) {                    // branch tube: thins to nothing
        float q = floor(inUv.x);
        float r = inUv.x - q;
        float prio = q / 1023.0;
        float ramp = outdoor_tree ? 0.023 + 0.185 * prio : 0.03 + 0.25 * prio;
        float g = clamp((detail - prio) / ramp, 0.0, 1.0);
        // A twig thinner than a pixel is not drawn: it came out as single dark pixels scattered
        // round the crown against the sky - the grey fringe of every tree from a distance.
        float pxm = distance(scene.camera_pos.xyz, I.pos_scale.xyz) * 2.0 * scene.viewport.w;      // ~metres a pixel
        float diameter = 2.0 * r * I.pos_scale.w / max(pxm, 1e-5);
        bool pine = species.w < 0.5;
        // One just under a pixel is drawn a pixel wide (2026-12-30): a line, not a row of dots - without it the outer sprays hung in the air.
        // (a leaf tree in winter: no leaves to hide the end of a limb, and its twigs hang on the thin ones)
        g *= pine ? smoothstep(0.12, 0.45, diameter) : smoothstep(0.24 - 0.18 * scene.season.w, 0.42 - 0.2 * scene.season.w, diameter);
        float wide = max(1.0, 0.9 / max(diameter, 0.2));
        Pl = inPosition - inNormal * (r * (1.0 - g * wide));
        mat0 = 0;
    }
    // Rock: a real mesh (world_props.cpp builds it from rock_sdf.glsl's
    // shape function). The tag carries the variant so cube.frag can add the
    // fine detail of the same function per pixel.
    float rock_tag = 0.0;
    if (matRaw == 4) {
        windW = 0.0;                              // (its u is a texture coordinate, not a wind weight)
        vec4 air = arch[uint(I.rot_arch_phase.y + 0.5)];
        if (air.z < -0.5) rock_tag = air.z;
    }
    bool needleCard = matRaw >= 9 && (matRaw & 1) != 0 && matRaw != 15;      // (15: cell 7, the shrubs' leaves - veg_needle_cell)
    if (matRaw >= 7) {                           // wind weight from the position in the tree

        float Hl = max(species.y * 2.0, 0.5);
        vec3 anchor = needleCard ? card_org : Pl;
        float hh = clamp(anchor.y / Hl, 0.0, 1.0);
        windW = clamp(0.85 * hh * hh + 0.25 * clamp(length(anchor.xz) / (0.35 * Hl), 0.0, 1.0), 0.0, 1.0);
    }
    float s   = I.pos_scale.w;
    float ysq = I.rot_arch_phase.w > 0.0 ? I.rot_arch_phase.w : 1.0;
    float c = cos(I.rot_arch_phase.x), sn = sin(I.rot_arch_phase.x);
    vec3 lp = Pl * vec3(s, s * ysq, s);
    vec3 ln = Nl / vec3(1.0, ysq, 1.0);
    // (a rock: tilted about its own x by .z - its beds dip with the region's bedding, world_props.cpp;
    //  cube.frag's rock branch undoes it for its object-space detail, rt.cpp traces the same)
    if (rock_tag < -0.5 && I.rot_arch_phase.z != 0.0) {
        float ct = cos(I.rot_arch_phase.z), st = sin(I.rot_arch_phase.z);
        lp = vec3(lp.x, ct * lp.y - st * lp.z, st * lp.y + ct * lp.z);
        ln = vec3(ln.x, ct * ln.y - st * ln.z, st * ln.y + ct * ln.z);
    }
    vec3 wp = vec3(c * lp.x - sn * lp.z, lp.y, sn * lp.x + c * lp.z) + I.pos_scale.xyz;
    bool depth_only = pc.model[1].w > 0.5;
    vec2 air = vec2(0.5);
    if (mat0 == 7 && I.rot_arch_phase.z >= -0.5) {      // a spray that grows in the air between the boughs is left out (veg_void.glsl; not in a clipped garden shrub: phase < 0, garden_world.cpp)
        vec3 root = card_org * vec3(s, s * ysq, s);
        if (veg_spray_void(vec3(c * root.x - sn * root.z, root.y, sn * root.x + c * root.z) + I.pos_scale.xyz, !depth_only, air)) { gl_Position = vec4(2.0, 2.0, dz_buf(2.0), 1.0); return; }
    }
    vec3 N  = normalize(vec3(c * ln.x - sn * ln.z, ln.y, sn * ln.x + c * ln.z));
    // A root (tree_roots.h: material 8 with its ground weight in the fraction, v = 8 + 0.45 (0.02 + 0.98 w)): laid on
    // the ground as it is drawn here (not for a garden's plants, phase < -0.5: a planter's soil is not the ground), and
    // never moved by the wind (2026-12-13: a planter tree's roots swayed - the weight was only cleared for laid roots).
    bool is_root = matRaw == 8 && inUv.y > 8.004;
    if (is_root) windW = 0.0;
    if (is_root && I.rot_arch_phase.z > -0.5) {
        vr_follow_ground(wp, N, clamp(((inUv.y - 8.0) / 0.45 - 0.02) / 0.98, 0.0, 1.0), I.pos_scale.xyz, s, I.rot_arch_phase.z,
                         I.rot_arch_phase.w < -0.5 ? (-I.rot_arch_phase.w - 1.0) * 0.01 - 0.4 : 0.0);      // (tree_roots.h decode_lift)
    }
    // Impostor card (LOD 4, material 5): cylindrical billboard facing the
    // camera. inPosition = (u * half_width, v * height, kind).
    vec2 imp_uv = vec2(0.0);
    vec3 imp_info = vec3(0.0);
    float relief = 0.0;
    if (mat0 == 5) {
        // inPosition = (u, v, the baked sphere's radius), inNormal = (its middle's height, kind, 0).
        // A square facing the camera, on the near side of that sphere (the depth the pixel
        // shader writes is the tree's own, never nearer than the card): veg_leaf.glsl.
        // Far away a tree is drawn larger: it stands for the ones the distance has thinned out
        // round it (veg_stream.cpp), so a far wood keeps its cover. (veg_cull.comp has the same
        // line for its bounds - keep in step. The pixel shader gets the larger size as the tree's.)
        if (species.w < 1.5)
            s *= veg_tree_growth(distance(scene.camera_pos.xyz, I.pos_scale.xyz + vec3(0.0, species.y * s * ysq, 0.0)));
        vec3  mid = I.pos_scale.xyz + vec3(0.0, inNormal.x * s * ysq, 0.0);
        float Rw  = inPosition.z * s * max(ysq, 1.0);
        vec3  toc = scene.camera_pos.xyz - mid;
        float dl  = max(length(toc), 1e-3);
        vec3  f   = toc / dl;
        vec3  rt  = normalize(cross(vec3(0.0, 1.0, 0.0), f) + vec3(1e-6, 0.0, 0.0));
        vec3  up  = cross(f, rt);
        // Ease the front plane back to the centre while the fragment
        // shader fades its depth relief. Projected width stays constant.
        relief = 1.0 - smoothstep(240.0, kVegReliefEnd, dl);
        float fwd = relief * min(Rw, dl * 0.5);
        // (seen from the eye the sphere is a little wider than its radius at that plane)
        float wid = Rw * (dl - fwd) / sqrt(max(dl * dl - Rw * Rw, 0.25 * dl * dl));
        wp = mid + f * fwd + (rt * inPosition.x + up * inPosition.y) * wid;
        N = f;
        imp_uv = vec2(inPosition.x, inPosition.y * 0.5 + 0.5);
        // The optional coverage curve travels in the fractional part
        // of the flat kind, never through an interpolated UV or position.
        imp_info = vec3(floor(species.z) - 1.0, inPosition.z, inNormal.x);
    }

    const vec3 rest_wp = wp;   // pre-sway position: anchors the leaf cut-out pattern
    // Crown-level normals (The Witness' vegetation / cloud shading): each
    // leaf clump is its own little ball, so with its own normals every
    // clump gets a lit top and a dark underside and the crown reads as a
    // pile of balls. Bending the normals toward the direction from the
    // crown centre gives one smooth field across the whole crown - it
    // then shades as a single soft volume, with the clumps as detail.
    if ((mat0 >= 1 && mat0 <= 3) || mat0 == 6 || mat0 == 7) {
        vec4  ai = arch[uint(I.rot_arch_phase.y + 0.5)];
        float H  = ai.y * 2.0 * s * ysq;
        vec3  base = I.pos_scale.xyz;
        vec3  dc;
        if (mat0 == 1 || (mat0 == 7 && veg_needle_cell(card_uvk.z))) {   // conifer: outward from the trunk, a little up
            vec2 o = wp.xz - base.xz;
            dc = normalize(vec3(o.x, 0.45 * length(o) + 0.05, o.y));
        } else {
            dc = normalize(wp - (base + vec3(0.0, H * (mat0 == 3 ? 0.40 : 0.68), 0.0)));
        }
        N = normalize(mix(N, dc, mat0 == 7 ? 0.8 : (mat0 == 1 ? 0.45 : (mat0 == 6 ? 0.4 : 0.6))));
    }
    // Wind: trunk base still, crown sways; per-instance phase. The previous
    // frame's pose (previous wind clock in pc.model[0].w) feeds the motion vector so
    // swaying crowns reproject correctly in TAA.
    float w = windW;
    vec3 wp_prev = wp;
    // (a house plant indoors stands still: its phase is under -2.5 - garden_world.cpp)
    if ((w > 0.001 || (mat0 != 4 && mat0 != 5 && pc.emissive.w > 0.5)) && !(I.rot_arch_phase.z < -2.5 && rock_tag > -0.5)) {
        // The game's foliage motion (veg_wind.glsl): branches, leaves, the wind field, and low
        // plants leaning away from who walks through them.
        float Hw = max(species.y * 2.0 * s * ysq, 0.3);
        bool  lf = matRaw == 7 || matRaw >= 9;
        vec3  ol = card_org * vec3(s, s * ysq, s);
        vec3  pv = vec3(c * ol.x - sn * ol.z, ol.y, sn * ol.x + c * ol.z) + I.pos_scale.xyz;
        vec3 n0 = N;
        vec2 clocks = vec2(scene.grass_rm_params.z, pc.model[0].w);
        uint sector=(card_org.x>=0.?1u:0u)|(card_org.z>=0.?2u:0u)|(card_org.y>1.3*species.y?4u:0u);
        veg_wind(wp, I.pos_scale.xyz, Hw, w, lf, needleCard, pv, I.rot_arch_phase.z, clocks,
                 pc.emissive, !depth_only && clocks.x != clocks.y,
                 pc.model[2].w > .5 && species.w < 2.5, instanceID, sector, n0, wp_prev);
        if (!depth_only && lf && outdoor_tree) {
            // Bow each spray out from its attachment. Keep the larger crown
            // shape underneath and flatten the curl as the mesh thins.
            vec3 offset = rest_wp - pv;
            vec3 tangent = offset - N * dot(offset, N);
            float curl = (needleCard ? 0.18 : 0.30) * detail;
            N = normalize(mix(N, n0, 0.65) + tangent * (curl * inversesqrt(max(dot(offset, offset), 0.015))));
        }
    }

    gl_Position = pc.mvp * vec4(wp, 1.0);
    vWorldPos   = wp;
    vShellBase  = wp;
    vObjectPos  = rest_wp;
    vObjectNormal = (mat0 == 7) ? card_uvk + vec3(0.0, 0.0, card_more) : N;
    vNormal     = N;
    vUv         = vec2(windW, float(mat0));
    // Wind has already been applied. For outdoor foliage pass the rest
    // height in the crown so its colouring stays attached as it moves.
    if (pc.model[2].w > 0.5 && species.w < 2.5 && I.rot_arch_phase.z >= -0.5)
        vUv.x = Pl.y / max(2.0 * species.y, 0.01);
    if (matRaw == 4) vUv = inUv;                  // rocks: (atlas u, 4 + 0.45 * atlas v) - baked rocks only, else (0, 4)
    if (mat0 == 5) {
        vUv = imp_uv;
        vObjectNormal = imp_info;
        vObjectPos = I.pos_scale.xyz;
        vShellBase = vec3(s, ysq, I.rot_arch_phase.x);
    }
    // At the first boundary the trunk is identical, only the roots change.
    // The other boundaries cross-fade all woody geometry, never leaf cards.
    if (split!=0u && mat0==0 && (detail<=.5 || is_root)) {
        uint mesh=(draw_word>>10u)&511u;
        mesh=mesh==0u ? 511u : min(mesh*17u/10u+1u,511u);      // (veg_share)
        fd=wood_interval(wood_cut(split,mesh),mesh);
    }
    else if (fd > 0.0 && outdoor_tree && (ve & 0x80000000u) != 0u && mat0 != 5) fd = veg_share(1.0, fd);      // (its wood, before the card's)
    vVegInfo = vec4(fd, ((ve & 0x80000000u) != 0u ? 1.0 : 0.0) + 2.0 * hide,
                    mat0 == 5 ? inNormal.y + fract(species.z) : rock_tag, mat0 == 5 ? relief : I.rot_arch_phase.z);
    if (rock_tag < -0.5) {      // object-space surface point + the instance transform (per-pixel detail)
        vObjectPos    = Pl;
        vShellBase    = I.pos_scale.xyz;
        vObjectNormal = vec3(s, ysq, I.rot_arch_phase.x);
    }
    // (the depth pass needs the bark's place on the wood only where it cuts the outline with it: bark_relief.glsl)
    vec3 to_eye = scene.camera_pos.xyz - wp;
    if (depth_only && ((scene.rm_perf.flags & 16777216) == 0 || mat0 != 0 || dot(to_eye, to_eye) > kBarkOutlineFar * kBarkOutlineFar)) return;
    if (mat0 == 7) vShellBase = vec3(air, tnoise(I.pos_scale.xz * 0.07 + vec2(3.1, 7.7)));      // what a leaf pixel would work out again and again: the air round its spray, its tree's hue (cube.frag)
    if (matRaw == 8 && inUv.y < 8.0 && pc.model[2].w > 0.5) {
        // forest_bark.h. Interpolate around the wrap without a duplicate
        // vertex at the seam. V follows the arc length of the resting stem.
        vObjectNormal = forest_bark_ring(inUv.y, s*ysq, fract(I.rot_arch_phase.z * 0.6180339));
        vUv.x = 2.0; // bark UVs, distinct from a wind or height weight
    }
    // THE FOOT WEARS THE TRUNK'S BARK (2026-12-23: the foot and the roots had the bark laid on from the world's three sides, the
    // trunk round its stem - the seam showed all round the tree). The same circle and height as the stem's, which starts at the
    // foot; out along the roots the bark turns to run with the root (3 .. 4: cube.frag veg_root_bark).
    if (is_root && pc.model[2].w > 0.5) {
        vObjectNormal = vec3(Pl.xz / max(length(Pl.xz), 1e-3), Pl.y * 0.55 * s * ysq + fract(I.rot_arch_phase.z * 0.6180339));
        vObjectPos = Pl * vec3(s, s * ysq, s);
        vUv.x = 3.0 + smoothstep(0.02, 0.22, (inUv.y - 8.0) / 0.45);
    }

    if (depth_only) return;

    vPrevClip = pc.prev_mvp * vec4(wp_prev, 1.0);
    int mat = mat0;
    // Materials: 0 bark (rock tex, brown), 1 needles, 2 leaves, 3 bush,
    // 4 rock (rock tex). Foliage untextured -> cube.frag procedural tint.
    vec3  col = vec3(0.075, 0.16, 0.08);
    float inner_k = 1.0;
    vec4  tp  = vec4(-1.0, -1.0, 1.0, 0.0);
    if (mat == 0)      { col = vec3(0.95, 0.90, 0.84); tp = vec4(16.0, 16.0, 0.55, 0.0); }   // bark texture
    if (mat == 0 && fract(species.w) > 0.1) col *= vec3(0.98, 1.12, 1.30);      // (a dead tree: the bark is off or grey, the wood silvered by the weather - vegetation.cpp ArchInfo: species + 0.25)
    if (mat == 2)      { col = vec3(0.16, 0.28, 0.07); }
    else if (mat == 3) { col = vec3(0.14, 0.24, 0.08); }
    else if (mat == 7) {            // leaf card: needles darker and bluer than broad leaves
        float tone = fract(card_uvk.z);
        // Darker toward the inside of the crown / bush: leaves there see
        // little sky and almost no direct sun. Analytic, so it is stable
        // where the ray-traced occlusion is too coarse to resolve it.
        {
            float Hc = max(species.y * 2.0 * s * ysq, 0.3);
            vec3  rel = rest_wp - I.pos_scale.xyz;
            float rr;
            if (veg_needle_cell(card_uvk.z)) {          // conifer: distance from the trunk
                float rad = max(0.34 * Hc * (1.0 - clamp(rel.y / Hc, 0.0, 0.95)), 0.25);
                rr = length(rel.xz) / rad;
            } else {                                           // broadleaf / bush: from the crown centre
                float cy = Hc * (species.w > 1.5 ? 0.45 : 0.66);
                rr = length(vec3(rel.x, (rel.y - cy) * 1.25, rel.z)) / max(0.36 * Hc, 0.3);
            }
            float inner = outdoor_tree ? 0.56 + 0.10 * smoothstep(0.03, 0.45, detail) : 0.50;
            inner_k = mix(inner, 1.0, smoothstep(0.15, 0.85, rr));
        }
        col = forest_card_tint(uint(card_uvk.z)) * (0.80 + 0.40 * tone) * inner_k;
    }
    else if (mat == 6) {            // leaf blade (real geometry): each leaf its own tone
        float lv = fract(sin(dot(floor(rest_wp * 2.3), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
        col = vec3(0.17, 0.31, 0.07) * (0.78 + 0.44 * lv);
    }
    else if (mat == 4) { col = vec3(1.4, 1.34, 1.27); tp = vec4(7.0, 7.0, 0.22, 0.0); }
    // Per-instance hue jitter so a forest isn't one green.
    float hj = fract(I.rot_arch_phase.z * 0.6180339);
    bool needles = mat == 1 || (mat == 7 && veg_needle_cell(card_uvk.z)) || (mat0 == 5 && species.w < 0.5);
    vec3 tree_tint = veg_tree_tint(hj, veg_draw_stand(draw_word), needles);
    // (dry country: small leathery leaves, olive to grey - dry_ground.glsl)
    if (rm_dry_on()) tree_tint *= mix(vec3(1.0), needles ? vec3(1.24, 1.00, 0.84) : vec3(1.72, 1.06, 0.98), smoothstep(0.26, 0.62, rm_dry_lo(I.pos_scale.xz)));
    // (a plant with a colour of its own: brighter and darker as every plant, but no green or yellow over it; cube.frag gives the
    //  colour to leaf cards. Blades have it here - flowers up the stalk, grey-green leaves under them: lavender, purple grass)
    int own_tone = species.w < 2.75 ? veg_tone(I.rot_arch_phase.z) : 0;
    if (own_tone > 0) tree_tint = vec3(mix(0.80, 1.18, fract(hj * 7.31 + 0.17)));
    if (own_tone > 0 && mat == 6) {
        vec3 flower = own_tone == 1 ? vec3(0.205, 0.085, 0.36) : (own_tone == 2 ? vec3(0.230, 0.050, 0.120) : vec3(0.390, 0.250, 0.500));
        col = mix(vec3(0.135, 0.175, 0.095), flower, smoothstep(0.30, 0.42, windW)) * (0.60 + 0.55 * clamp(windW * 1.7, 0.0, 1.0));
    }
    if ((mat >= 1 && mat <= 3) || mat == 6 || mat == 7) col *= tree_tint;

    vColor      = col;
    vEmissive   = vec4(0.0);
    // Seasons (cube.frag season_leaf): leaves of broadleaf trees and bushes carry their
    // tree's own number in .a (0.05 .. 0.45; 0 = no seasonal colour: conifers, bark, rocks).
    {
        float kind = species.w;
        // (garden plants - phase under -0.5, garden_world.cpp - are evergreen: no seasonal colour)
        if (!twig && kind > 0.5 && kind < 2.5 && I.rot_arch_phase.z > -0.5 && (matRaw == 2 || matRaw == 3 || matRaw == 5 || matRaw == 7 || (matRaw >= 9 && !needleCard)))      // (gorse, juniper, holly: evergreen bushes)
            vEmissive.a = 0.05 + 0.40 * fract(sin(dot(I.pos_scale.xz, vec2(12.9898, 78.233))) * 43758.5453);
        if (own_tone > 0 && (mat0 == 7 || mat0 == 5 || matRaw == 2 || matRaw == 3)) vEmissive.a = 0.05 + 0.40 * (1.046 + 0.025 * float(own_tone - 1) + 0.02 * hj);      // (garden.h tone_code)
    }
    vTexParams  = tp;
    // The far card: the colour comes from its baked atlas (cube.frag); here only this tree's
    // own hue, the same one its mesh has.
    // (2026-12-03: x (0.86, 0.93, 0.89) - measured: the same wood 400 m off drawn all as thinned meshes
    //  and all as cards, VIBE_VEG_FORCE_LOD=3 / 4, mean linear colour of the crowns 0.055 0.133 0.065
    //  against 0.064 0.143 0.073: the cards were a little lighter and greyer, so the wood changed
    //  tone where the trees hand over to their cards)
    if (mat0 == 5) vColor = tree_tint * vec3(0.86, 0.93, 0.89);
    // VIBE_VEG_LOD_COLOURS (veg_cull.comp): red the whole tree, orange, yellow, green the thinned
    // levels, blue the card; white where two levels blend, magenta a plant fading in or out.
    {
        uint dbg = (ve >> 28) & 7u;
        if (dbg != 0u) {
            const vec3 kc[7] = vec3[7](vec3(1.0, 0.1, 0.1), vec3(1.0, 0.5, 0.05), vec3(0.9, 0.9, 0.1), vec3(0.1, 0.9, 0.1),
                                       vec3(0.15, 0.3, 1.0), vec3(1.0), vec3(1.0, 0.1, 1.0));
            // (self-lit: the colour as it is, whatever the light - cube.frag's emissive branch; darker
            //  toward the inside of the crown so the tree keeps a shape)
            vColor = kc[dbg - 1u] * 0.55 * (mat0 == 0 ? 0.5 : inner_k);
            vEmissive = vec4(0.0, 0.0, 0.0, 1.0);
            vTexParams = vec4(-1.0, -1.0, 1.0, 0.0);
        }
    }
}
