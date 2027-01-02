#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"

// Skinned characters (the soldier: the local body, other players, the fallen). The rest-pose
// mesh and its bone indices / weights are static buffers; the pose is a palette of 3x4 matrices
// (model space, rest -> posed) in one storage buffer, written once a frame for every drawn
// character (player_body.cpp: body_push_pose). pc.grass_params.y = this character's first row;
// .z = 1 + its first row of the frame before (0 = none): where the vertex was, for the motion vector.
// Same outputs as cube.vert: the fragment shaders do not know the difference.
// VIBE_SKIN_FAR (cube_skin_far.vert, with people_far.frag): somebody small on the screen. What moves a face by less than a pixel there - the
// face shapes, the features of his own, the simulated cloth - is not in it, nor what its fragment shader does not read.

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
// Second stream, packed as floats in a Vertex: (bone0, bone1, bone2), (bone3, weight0, weight1), (weight2, weight3)
layout(location = 3) in vec3 inSkinA;
layout(location = 4) in vec3 inSkinB;
layout(location = 5) in vec2 inSkinC;

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

#include "scene_ubo.glsl"

layout(set = 0, binding = 33, std430) readonly buffer BonePalette {
    vec4 bone_rows[];          // three rows per bone
};
// THE FACE SHAPES (2026-12-07; people/face_morph.cpp, face_morph.comp): per vertex of a shaped full-detail head three
// vec4 - position delta, normal delta, last frame's position delta - from pc.grass_params.w - 1 (0: not shaped).
layout(set = 0, binding = 77, std430) readonly buffer FaceMorph {
    vec4 face_morph[];
};

// CLOTH THAT IS SIMULATED (people/drape_people.cpp, drape.comp): pc.grass_params.w = 2^23 + a slot. Its header says where the vertices'
// particles are listed and where the particles are: how far from the skinned place and the cloth's normal there, the same last frame and
// the normal it has now.
layout(set = 0, binding = 92, std430) readonly buffer Drape {
    vec4 drape[];
};
vec3 drape_normal(float packed) {
    const vec2 e = unpackSnorm2x16(floatBitsToUint(packed));
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return normalize(n);
}

layout(location = 0) out vec3 vNormal;
layout(location = 1) flat out vec3 vColor;
layout(location = 2) out vec3 vWorldPos;
layout(location = 3) flat out vec4 vEmissive;
layout(location = 4) out vec2 vUv;
layout(location = 5) flat out vec4 vTexParams;
#ifdef VIBE_SKIN_FAR
layout(location = 6) out vec2 vGrown;      // (his beard, his haircut: how much of the skin they cover here)
vec3 vObjectPos, vObjectNormal;
#else
layout(location = 6) out vec3 vObjectPos;
layout(location = 7) out vec3 vObjectNormal;
#endif
layout(location = 8) out vec4 vPrevClip;
layout(location = 9) out vec3 vShellBase;
#ifndef VIBE_SKIN_FAR
layout(location = 10) flat out vec4 vVegInfo;
#endif

// A soft volume in canonical head metres. Transport the normal with the
// first-order inverse transpose of the displacement gradient, including
// the transition at the edge of each volume. Normals carry mouth depth in
// their length, restored separately below.
void sculpt(vec3 p, vec3 centre, vec3 radius, vec3 push, vec3 n, inout vec3 dp, inout vec3 dn) {
    vec3 q = (p - centre) / radius;
    float w = max(1.0 - dot(q, q), 0.0);
    dp += push * (w * w);
    dn += (4.0 * w * dot(push, n)) * (q / radius);
}

#include "face_mix.glsl"

// Three numbers -1 .. 1 of a face's key.
vec3 face_numbers(uint key, uint k) {
    uvec3 h = uvec3(key) ^ (uvec3(0x59d21685u, 0xd94e38c7u, 0x9e3779b9u) * k);
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    return vec3(h & 255u) * (2.0 / 255.0) - 1.0;
}

// All cast heads share the eye line (1.775 m). Keep eye sockets, skull
// and neck joint fixed. The same field moves lips, teeth and beard cards.
vec3 portrait_shift(vec3 p, vec3 shape, inout vec3 n) {
    float side = sign(p.x);
    vec3 d = vec3(0), dn = vec3(0);
    sculpt(p, vec3(side*.059, 1.690,-.067), vec3(.057,.066,.094),
           vec3(side*.008,-.001, .001) * shape.x, n,d,dn);
    sculpt(p, vec3(0, 1.655,-.110), vec3(.060,.049,.075),
           vec3(0,-.005,-.004) * shape.x, n,d,dn);
    sculpt(p, vec3(side*.051, 1.736,-.087), vec3(.050,.034,.060),
           vec3(side*.004,.001,-.004) * shape.y, n,d,dn);
    sculpt(p, vec3(0, 1.738,-.145), vec3(.025,.034,.050),
           vec3(0,.001,-.005) * shape.z, n,d,dn);
    // The rest of the face from the same three bytes: nose, lips, chin, brow and ears each by a number of its own, so two
    // residents on one cast head read as two people. The landmarks lie within 5 mm of each other over the cast. A paired
    // volume (`side`) ends at the midline.
    const uvec3 b = uvec3(round((shape + 1.0) * 127.5));
    const uint key = b.x | b.y << 8 | b.z << 16;
    const vec3 u = face_numbers(key, 1u), v = face_numbers(key, 2u), w = face_numbers(key, 3u);
    sculpt(p, vec3(side*.015, 1.727,-.128), vec3(.015,.018,.030), vec3(side*.0028,0,0) * u.x, n,d,dn);     // nostrils, wide or narrow
    sculpt(p, vec3(0, 1.735,-.145), vec3(.022,.030,.040), vec3(0,-.0045,0) * u.y, n,d,dn);                 // a long nose or a short one
    sculpt(p, vec3(0, 1.757,-.133), vec3(.012,.022,.030), vec3(0,0,-.0030) * u.z, n,d,dn);                 // its bridge
    sculpt(p, vec3(0, 1.690,-.127), vec3(.032,.018,.030), vec3(0,0,-.0032) * v.x, n,d,dn);                 // full or thin lips
    sculpt(p, vec3(side*.024, 1.690,-.118), vec3(.023,.018,.035), vec3(side*.0032,0,0) * v.y, n,d,dn);     // the mouth's width
    sculpt(p, vec3(side*.020, 1.652,-.108), vec3(.020,.030,.045), vec3(side*.0040,0,0) * v.z, n,d,dn);     // a square chin or a pointed one
    sculpt(p, vec3(0, 1.650,-.085), vec3(.085,.055,.100), vec3(0,-.0070,0) * w.x, n,d,dn);                 // a long lower face
    sculpt(p, vec3(side*.030, 1.797,-.118), vec3(.030,.020,.035), vec3(0,0,-.0030) * w.y, n,d,dn);         // the brow's ridge
    sculpt(p, vec3(side*.088, 1.755,.000), vec3(.022,.055,.045), vec3(side*.0050,0,0) * w.z, n,d,dn);      // the ears
    n += dn;
    return d;
}

void main() {
    const int base = int(pc.grass_params.y + 0.5);
    const float bone[4] = float[4](inSkinA.x, inSkinA.y, inSkinA.z, inSkinB.x);
    const float weight[4] = float[4](inSkinB.y, inSkinB.z, inSkinC.x, inSkinC.y);
    vec4 rest = vec4(inPosition, 1.0);
    vec3 rest_n = inNormal;
    // (inside the mouth: the normal is stored 1 + 4 c long, c how deep - make_people.py mouth_cavity; carried to people.glsl
    //  as vObjectNormal's length - its other readers normalise it)
    const float cavity = clamp((length(inNormal) - 1.0) * 0.25, 0.0, 1.0);
    vec4 rest_prev = rest;          // (last frame's rest pose: a shaped face moved in it - the motion vectors)
#ifdef VIBE_SKIN_FAR
    const int fm = -1;
    const bool draped = false;
#else
    int fm = int(pc.grass_params.w + 0.5) - 1;
    // A SHAPED METAHUMAN'S FACIAL HAIR (2026-12-08, stage 5; state/face_morph.h "FACIAL HAIR"): pc.grass_params.w =
    // 2^22 + region + 16 x table. The table (at the buffer's start, as u32) holds the hair file's first facial-hair vertex,
    // then per such vertex the two head vertices it follows and how far (engine/face_morph_data.h FaceBind): it takes the
    // head's deltas there, from the head's region of this frame (kBindVec4 + region x kMaxVerts x 3 - keep in step).
    uint fh = 0xFFFFFFFFu;
    const bool draped = pc.grass_params.w > 8388607.5;
    if (draped) fm = -1;
    else if (pc.grass_params.w > 4194303.5) {
        const uint v = uint(pc.grass_params.w - 4194304.0 + 0.5), tb = v >> 4u;
        const uint first = floatBitsToUint(face_morph[tb >> 2u][tb & 3u]);
        fm = -1;
        if (uint(gl_VertexIndex) >= first) {
            const uint e = tb + 1u + uint(gl_VertexIndex) - first;
            fh = floatBitsToUint(face_morph[e >> 2u][e & 3u]);
            if (fh != 0xFFFFFFFFu) fm = 65536 + int(v & 15u) * (24576 * 3);
        }
    }
    if (fm >= 0 && fh != 0xFFFFFFFFu) {
        // a card: mix(its own skin vertex's delta, its root's) - the normal stays (the cards are lit by the head's shell)
        const int b0 = fm + int(fh & 16383u) * 3, b1 = fm + int((fh >> 14u) & 16383u) * 3;
        const float t = float(fh >> 28u) / 15.0;
        rest.xyz += mix(face_morph[b0].xyz, face_morph[b1].xyz, t);
        rest_prev.xyz += mix(face_morph[b0 + 2].xyz, face_morph[b1 + 2].xyz, t);
    } else if (fm >= 0) {
        // a shaped face: its deltas, in the drawn mesh's metres (face_morph.comp), then skinned as everything else.
        // The hand-made pushes below are left out for it: the shapes have the expression.
        const int b = fm + gl_VertexIndex * 3;
        rest.xyz += face_morph[b].xyz;
        rest_n += face_morph[b + 1].xyz;
        rest_prev.xyz += face_morph[b + 2].xyz;
    }
#endif
    // Add the same identity delta alongside both frames' expressions before
    // skinning. Use the immutable position to avoid sliding on a smile.
    // MH skin, hair, eyes and teeth only. Other skinned models have no look rows.
    if (pc.tex_params.y == -8.0 && ((inUv.x >= 64.0 && inUv.x < 68.0) || (inUv.x >= 80.0 && inUv.x < 104.0))) {
        const int look = base + 62 * 3;    // kPeopleLookRow
        const float scale = bone_rows[look + 4].w;
#ifndef VIBE_SKIN_FAR
        const vec3 shape = bone_rows[look].xyz;
        if (inPosition.y > 1.59 * scale && inPosition.y < 1.82 * scale && any(notEqual(shape, vec3(0)))) {
            vec3 delta = portrait_shift(inPosition / scale, shape, rest_n) * scale;
            rest.xyz += delta;
            rest_prev.xyz += delta;
        }
#endif
        // A FACE FROM MANY (2027-01-01, engine/face_mix.h): the nose, the jaw and mouth, the cheeks and brow of other heads.
        const int mixed = int(bone_rows[base + 93 * 3].x + 0.5) - 1;
        if (mixed >= 0) {
            vec3 at = inPosition / scale, delta = vec3(0.0);
            if (pc.color.a > 1.5) { delta = field_shift(kHairBox, mixed + kFaceBox.n.x * kFaceBox.n.y * kFaceBox.n.z, at, rest_n); at += delta; }      // (somebody else's haircut, onto this head)
#ifndef VIBE_SKIN_FAR
            delta += face_mix_shift(mixed, at, rest_n);
#endif
            delta *= scale;
            rest.xyz += delta;
            rest_prev.xyz += delta;
        }
    }
    // MORE FLESH OR LESS (engine/body_type.h): the skin, and the clothes and the hair over it, by the same field.
    if (pc.tex_params.y == -8.0 && inUv.x >= 64.0) {
        const int shaped = int(bone_rows[base + 93 * 3].y + 0.5) - 1;
        const float scale = bone_rows[base + 62 * 3 + 4].w;
        if (shaped >= 0 && inPosition.y < 1.69 * scale) {
            const vec3 delta = field_shift(kBodyBox, shaped, inPosition / scale, rest_n) * scale;
            rest.xyz += delta;
            rest_prev.xyz += delta;
        }
    }
    // THE TOPS OF THE SHOULDERS belong to the head's file. Under a shirt (row 93's z: from where on it covers them, people/stances.cpp)
    // they went with other joints than its yoke and came through it: there they lie 3 cm deeper.
    if (pc.tex_params.y == -8.0 && inUv.x >= 64.0 && inUv.x < 68.0) {
        // (and the nape, under a collar: w, up to what height there is cloth over it)
        const float from = bone_rows[base + 93 * 3].z, collar = bone_rows[base + 93 * 3].w;
        const float scale = bone_rows[base + 62 * 3 + 4].w;
        if ((from > 0.0 || collar > 0.0) && inPosition.y < 1.64 * scale) {
            const vec3 at = inPosition / scale;
            float deep = from > 0.0 && at.y < 1.62 ? smoothstep(from + 0.004, from + 0.030, abs(at.x)) : 0.0;
            if (collar > 0.0) deep = max(deep, smoothstep(0.0, 0.020, collar - at.y) * smoothstep(0.02, 0.05, at.z));
            const vec3 delta = normalize(inNormal) * (-0.030 * scale * deep);
            rest.xyz += delta;
            rest_prev.xyz += delta;
        }
    }
    // Legacy expression and hair pushes retain their original reference scale.
    const float kBodyScale = 0.904;
    rest.xyz /= kBodyScale;
    // (A woman's build was the men's outfits reshaped here until 2026-11-30; women are bodies of
    //  their own now, on joints of their own - make_people.py BUILDS, player_body.cpp body_push_pose.)
    // THE FACE'S EXPRESSION (2026-11-29; pc.grass_params.x negative: npc_world.cpp face_toward packs
    // it). The mouth, the cheeks and the brows' inner ends, reshaped in the head's rest pose round
    // landmarks every face shares (make_people.py puts all heads on one neck; metres, y up, the
    // face toward -z): the mouth's corners at (+-0.027, 1.699, -0.158), the cheeks, the wings of
    // the nose, the upper lip, the brows' inner ends at (+-0.014, 1.795, -0.165). Each is a soft
    // push that dies away within two or three centimetres. Jaw, lids and brows' height are bones.
    if (fm < 0 && pc.grass_params.x < -0.5 && rest.y > 1.62 && rest.y < 1.86 && rest.z < -0.085) {
        float v = -pc.grass_params.x - 1.0;
        float f0 = mod(v, 64.0), f1 = mod(floor(v / 64.0), 64.0), f2 = mod(floor(v / 4096.0), 64.0), f3 = floor(v / 262144.0);
        float smile = f0 / 31.5 - 1.0, wide = f1 / 31.5 - 1.0, furrow = f2 / 31.5 - 1.0;
        float cheek = mod(f3, 8.0) / 7.0, nose = floor(f3 / 8.0) / 7.0;
        float sx = rest.x < 0.0 ? -1.0 : 1.0, ax = abs(rest.x);
        vec3 q = vec3(ax, rest.y, rest.z), d = vec3(0.0);                 // (d.x: outward)
        {   // the mouth's corners: up and back for a smile, down for its opposite; out or in
            vec3 c = q - vec3(0.027, 1.699, -0.158);
            float g = exp(-dot(c, c) / (0.021 * 0.021));
            d += g * vec3(0.0055 * max(smile, 0.0) + 0.0075 * wide, 0.0095 * max(smile, 0.0) + 0.0075 * min(smile, 0.0), 0.0045 * abs(smile) - 0.0030 * min(wide, 0.0));
            // pursed: the lips' middle comes forward
            vec3 m = q - vec3(0.0, 1.699, -0.169);
            d.z -= exp(-dot(m, m) / (0.016 * 0.016)) * 0.0045 * max(-wide, 0.0);
        }
        {   // the cheeks: lifted (and the lower lid with them)
            vec3 c = q - vec3(0.047, 1.742, -0.150);
            d += exp(-dot(c, c) / (0.026 * 0.026)) * cheek * vec3(0.0015, 0.0060, -0.0030);
        }
        {   // the nose's wings and the upper lip: drawn up
            vec3 c = q - vec3(0.016, 1.741, -0.168);
            d.y += exp(-dot(c, c) / (0.015 * 0.015)) * nose * 0.0045;
            vec3 u = q - vec3(0.0, 1.709, -0.172);
            d.y += exp(-dot(u, u) / (0.018 * 0.018)) * nose * 0.0040;
        }
        {   // the brows' inner ends: down and together (anger), or up (worry, grief)
            vec3 c = q - vec3(0.014, 1.795, -0.165);
            float g = exp(-dot(c, c) / (0.017 * 0.017));
            d += g * vec3(-0.0055 * max(furrow, 0.0), -0.0080 * max(furrow, 0.0) - 0.0090 * min(furrow, 0.0), 0.0);
        }
        rest.xyz += vec3(sx * d.x, d.y, d.z);
    }
    // PEOPLE2-3: HAIR CARDS LIT AS ONE HEAD OF HAIR (2026-12-07, round two: "dark gaps at the crown between the card
    // layers, streaky hair"). A card's own normal is a flat triangle's at any angle to the head - each card, each layer
    // a tone of its own, the ones seen from behind facing INTO the head (nearly black: the drawn side is not turned),
    // and the strand highlight a different band on every card. The normal a card is lit with is now mostly the head's
    // shell's: out from the skull (an ellipsoid round the head's rest place, model metres - the heads all sit on one
    // neck, make_people.py) and, for long hair below it, out from an upright line down the back - a fifth of the card's
    // own left in for some variation. Region 5 (u in 20..24); VIBE_OLD_PEOPLE_LIGHT=1 (people_info.y 0.25): as before.
    // (2026-12-08: a MetaHuman's hair cards too - region 20, people.glsl people_mh_surface; its head is on the soldier's scale)
    const bool mh_hair = inUv.x >= 80.0 && inUv.x < 84.0;
    if (((inUv.x >= 20.0 && inUv.x < 24.0) || mh_hair) && scene.people_info.y < 0.125) {
        const vec3  q = rest.xyz;                                         // (model metres here)
        const vec3  c = vec3(0.0, clamp(q.y, 1.30, 1.775), -0.045);
        const vec3  e = (q - c) / vec3(0.095 * 0.095, 0.11 * 0.11, 0.11 * 0.11);
        if (dot(e, e) > 1e-8) {
            const vec3 shell = normalize(e);
            rest_n = normalize(mix(dot(rest_n, shell) < 0.0 ? -rest_n : rest_n, shell, 0.8));
        }
    }
    rest.xyz *= kBodyScale;
    if (fm < 0) rest_prev = rest;
    // Current and previous poses share influences, including zero weights.
    const bool has_prev = pc.grass_params.z > 0.5;
    const int pbase = int(pc.grass_params.z - 0.5);
    vec3 p = vec3(0.0), n = vec3(0.0), p_prev = vec3(0.0);
    for (int k = 0; k < 4; ++k) {
        const float w = weight[k];
        if (w <= 0.0) continue;
        const int offset = int(bone[k] + 0.5) * 3;
        const int r = base + offset;
        const vec4 r0 = bone_rows[r], r1 = bone_rows[r + 1], r2 = bone_rows[r + 2];
        p += vec3(dot(r0, rest), dot(r1, rest), dot(r2, rest)) * w;
        n += vec3(dot(r0.xyz, rest_n), dot(r1.xyz, rest_n), dot(r2.xyz, rest_n)) * w;
        if (has_prev) {
            const int pr = pbase + offset;
            p_prev += vec3(dot(bone_rows[pr], rest_prev), dot(bone_rows[pr + 1], rest_prev), dot(bone_rows[pr + 2], rest_prev)) * w;
        }
    }
    n = normalize(n);
    if (!has_prev) p_prev = p;
    if (draped) {
        const uvec4 at = floatBitsToUint(drape[int(pc.grass_params.w - 8388608.0 + 0.5)]);
        const uint v = uint(gl_VertexIndex), two = floatBitsToUint(drape[at.x + (v >> 3u)][(v >> 1u) & 3u]);
        const uint k = (v & 1u) == 0u ? two & 0xFFFFu : two >> 16u;
        if (k != 0u) {
            const vec4 a = drape[at.y + 2u * (k - 1u)], b = drape[at.y + 2u * (k - 1u) + 1u];
            const vec3 n0 = drape_normal(a.w), n1 = drape_normal(b.w), h = n0 + n1;
            p += a.xyz;
            p_prev += has_prev ? b.xyz : a.xyz;
            n = normalize(n - h * (dot(n, h) / max(1.0 + dot(n0, n1), 0.05)) + n1 * (2.0 * dot(n, n0)));      // (turned as the cloth turned there)
        }
    }

    gl_Position = pc.mvp * vec4(p, 1.0);
    const vec4 wp = pc.model * vec4(p, 1.0);
    vWorldPos = wp.xyz;
    vShellBase = rest.xyz;          // (2026-12-14, agent "belt": a skinned person's REST position, model metres - cube.frag reads vShellBase only for
                                    //  tree impostors; people.glsl lays its belts and bands on it, so they ride the skinned cloth, people_rest_pos)
    vNormal = mat3(pc.model) * n;
    // A GARMENT'S INSIDE is drawn too (pipelines_setup.cpp, people.glsl people_surface): under a loose hem one saw the street
    // through the person. Many garments also carry patches lying inside out on the cloth (pockets, plackets, turned-up
    // cuffs), so what faces away counts 3 cm further off: any cloth or skin close behind it wins, and an inside is seen
    // only where nothing else is. Only the depth moves, never the picture.
    // (2027-01-02: and what is sewn on the cloth - a button strip, a pocket, a button: cloth_lines.h, a normal 5 long, a button's 8 - counts 5 mm nearer, a button 9: it lies
    //  two millimetres up, and over a round belly the wider triangles of the shirt came through it)
    const float region = floor(inUv.x * 0.25);
    if (region == 18.0 || region == 19.0 || region == 26.0 || region == 28.0) {
        const vec3 ray = normalize(wp.xyz - scene.camera_pos.xyz);
        const float away = smoothstep(0.0, 0.2, dot(normalize(vNormal), ray));
        const vec4 back = pc.mvp * vec4(p + transpose(mat3(pc.model)) * ray * (0.03 * away - 0.00125 * clamp(length(inNormal) - 1.0, 0.0, 7.0)), 1.0);
        gl_Position.z = back.z / back.w * gl_Position.w;
    }
    // (2027-01-02: and SKIN UNDER CLOTH counts 7 mm further off, 18 round the neck - its lowest part is the head's file and stands up to 11 mm out of a collar or a strap
    //  somewhere, which was a skin-coloured hole. The neck and the trunk, in the pose the file is in: not the face, not the forearms and hands, which hold things)
    else if (rest.y < 1.59 && (region == 16.0 || region == 17.0)) {
        const float side = max(smoothstep(0.045, 0.065, abs(rest.x)), smoothstep(-0.02, 0.02, rest.z));      // (higher up beside the neck and behind it; in front are the chin and the mouth)
        const float top = mix(1.49, 1.55, side), under = (1.0 - smoothstep(top, top + 0.04, rest.y)) * (1.0 - smoothstep(0.38, 0.44, abs(rest.x)));
        if (under > 0.0) {
            const vec4 back = pc.mvp * vec4(p + transpose(mat3(pc.model)) * normalize(wp.xyz - scene.camera_pos.xyz) * (under * mix(0.007, 0.018, smoothstep(1.28, 1.36, rest.y) * (1.0 - smoothstep(0.13, 0.17, abs(rest.x))))), 1.0);
            gl_Position.z = back.z / back.w * gl_Position.w;
        }
    }
    vColor = pc.color.rgb;
    vEmissive = pc.emissive;
    vUv = inUv;
    vTexParams = pc.tex_params;
    // Some hats and chin straps are part of the outfit draw. The positive
    // value is 1 + the head joint only when that gear has to disappear.
    if (pc.tex_params.y == -8.0 && pc.grass_params.x > 0.5) {
        // A strap blends into the jaw. Include those smaller weights and
        // the crown above the eyes, even when it follows facial joints.
        bool gear = inPosition.y > 1.57 && abs(inPosition.x) < 0.21;
        for (int k = 0; k < 4; ++k)
            if (weight[k] > 0.05 && abs(bone[k] + 1.0 - pc.grass_params.x) < 0.5)
                gear = true;
        if (gear) vTexParams.w = -0.49;
    }
#ifdef VIBE_SKIN_FAR
    vGrown = vec2(0.0);
#else
    vObjectPos = p;
    vObjectNormal = n * (1.0 + 4.0 * cavity);
#endif
    // HAIR ON A HEAD'S SKIN (people.glsl people_mh_surface, which has no use for the place): how much hair is painted here that
    // is not his, how much of the scalp his haircut covers, and his beard of the cheek. Whose they are stands in the
    // fraction of look row 0's w: (1 + the beard's identity) + 64 (1 + the haircut's), in 1/8192.
    if (pc.tex_params.y == -8.0 && region == 16.0) {
        const float tile = bone_rows[base + 62 * 3].w;
        const int id = int(tile + 0.5), worn = int((tile - float(id)) * 8192.0 + 0.5), beard = worn & 63, cut = worn >> 6;
        const vec2 at = vec2(inUv.x - 64.0, inUv.y);
#ifdef VIBE_SKIN_FAR
        vGrown = vec2(cut > 0 ? hair_grown(1, cut - 1, at) : 0.0, beard > 0 ? hair_grown(0, beard - 1, at) : 0.0);
#else
        vObjectPos = vec3(0.0);
        if (cut > 0) vObjectPos.xy = vec2(hair_grown(2, id, at), hair_grown(1, cut - 1, at));
        if (beard > 0) { vObjectPos.z = hair_grown(0, beard - 1, at); vObjectPos.x = max(vObjectPos.x, hair_grown(3, id, at)); }
#endif
    }
#ifndef VIBE_SKIN_FAR
    vVegInfo = vec4(0.0);
#endif
    vPrevClip = pc.prev_mvp * vec4(p_prev, 1.0);
}
