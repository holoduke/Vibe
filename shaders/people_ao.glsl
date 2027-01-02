// PEOPLE'S FINE OCCLUSION (2026-12-07, round two of the owner's "the lighting on the people is not nice ... faces flat
// in shade ... not enough detail"). The shade a face, a hand or a garment gives ITSELF at the scale of centimetres -
// the eye sockets, the sides of the nose, under the lower lip, the ear's folds, the hair line, a collar on the neck,
// the folds of a sleeve, the inside of a hand round a cup - in shade, where the sun's shadow says nothing, is what
// gives a face its form. Nothing had it: the traced occlusion rays run against the coarse copy of the body (1.2 cm in,
// 10 cm long since round one), the capsules (people_caps.glsl) are limbs, not faces.
// Here: from the depth picture round the pixel, as the drawn surface is (an alchemy-style screen-space estimate): 6-12
// taps in a disc of kPaoRadius metres about the pixel on screen, each the cosine-weighted share of the hemisphere over
// (P, N) its point takes, faded out past the radius (what stands well in front of the face is not its own cavity).
// The disc turns every frame (the temporal filter averages it). People's pixels only (deferred_lighting.frag); the
// result is a visibility 0..1 that multiplies the light of the place on them (the ambient, the sky, the bounce) and
// the reflection of it - not the sun or the lamps, which have shadows of their own.
// Needs u_depth, pc.inv_vp, scene.lp_vp, scene (viewport, camera_pos, rt_flags), dz_std / dz_buf.
#ifndef VIBE_PEOPLE_AO_GLSL
#define VIBE_PEOPLE_AO_GLSL

const float kPaoRadius = 0.09;     // m: an eye socket, the nose's side, a collar; not a limb (the capsules are)
#include "people_quality.glsl"

// Use the current projection, including during cuts, zooms and turns.
float people_radius_px(float z) {
    vec3 row = vec3(scene.lp_vp[0].y, scene.lp_vp[1].y, scene.lp_vp[2].y);
    return kPaoRadius * 0.5 * scene.viewport.y * length(row) / max(lp_view_depth(z), 0.05);
}

float pao_ign(vec2 px, float salt) { return fract(52.9829189 * fract(dot(px + salt, vec2(0.06711056, 0.00583715)))); }

// The visibility of the place's light at P (normal N, screen uv), 0..1; 1 where the disc is under 2 pixels.
// strength: how much of the estimate is taken (1 = all).
float people_fine_ao(vec3 P, vec3 N, vec3 Nflat, vec2 uv, float strength, float rpx) {
    int taps = people_ao_count(rpx);
    if (taps == 0) return 1.0;
    strength *= smoothstep(2.0, 4.0, rpx);
    rpx = min(rpx, 96.0);          // (closer than ~15 cm a disc of 96 pixels is plenty)
    float f   = float(scene.rt_flags.w & 63);
    float rot = 6.2831853 * pao_ign(gl_FragCoord.xy, f * 5.588238);
    float jit = pao_ign(gl_FragCoord.xy + 17.0, f * 3.141 + 7.0);
    float occ = 0.0;
    for (int i = 0; i < taps; ++i) {
        float t = (float(i) + jit) / float(taps);
        float a = rot + float(i) * 2.3999632;
        vec2  suv = uv + vec2(cos(a), sin(a)) * (rpx * t) / scene.viewport.xy;
        if (any(lessThan(suv, vec2(0.0))) || any(greaterThan(suv, vec2(1.0)))) continue;
        // Reconstruct from the actual depth texel centre. Using a fractional
        // location with a nearest depth fakes a crease even on flat cloth.
        ivec2 q = min(ivec2(suv * scene.viewport.xy), textureSize(u_depth,0)-1);
        if (all(equal(q, ivec2(gl_FragCoord.xy)))) continue;
        suv = (vec2(q) + 0.5) * scene.viewport.zw;
        float z_buf = texelFetch(u_depth, q, 0).r;
        if (dz_std(z_buf) >= 0.9999999) continue;
        vec4  w4 = pc.inv_vp * vec4(suv * 2.0 - 1.0, z_buf, 1.0);
        vec3  v  = w4.xyz / w4.w - P;
        float l2 = dot(v, v);
        if (l2 < 1e-8 || l2 >= (kPaoRadius*1.3)*(kPaoRadius*1.3)) continue;
        float l = sqrt(l2);
        // (cosine-weighted: what rises over the surface's plane near the pixel; the plane itself and a slight
        //  curve - a cheek - give nothing: bias 0.12)
        // (Nflat: the plane of the triangle itself. What lies in it is the same bit of cloth, whatever the round normal says.)
        float c = min(dot(v, N), dot(v, Nflat)) / l;
        occ += max(c - 0.12, 0.0) * (1.0 - smoothstep(kPaoRadius * 0.7, kPaoRadius * 1.3, l));
    }
    occ *= 3.6 / float(taps);
    return clamp(1.0 - strength * occ, 0.0, 1.0);
}

// Put the first samples near the receiver, where noses, brows and collars
// are smaller than a uniform world-shadow step. Keep the original reach.
float people_contact(vec3 p, vec3 L, float len, float jitter, float detail, int taps, out vec2 hit) {
    hit = vec2(-1);
    vec4 start = scene.lp_vp * vec4(p,1);
    vec4 ray = scene.lp_vp * vec4(L * len,0);
    if (start.w <= .06) return 0.0;
    if (start.w + ray.w < .06) ray *= (.06-start.w) / ray.w;
    float floorWidth = mix(.02 + .004*start.w, .009 + .002*start.w, detail);
    float inv = 1.0 / float(taps);
    float best = 0.0;
    for (int i=0; i<taps; ++i) {
        float u = (float(i) + jitter) * inv;
        float t = mix(u, u*u, detail * .85);
        vec4 c = start + t * ray;
        vec2 uv = c.xy / c.w * .5 + .5;
        if (any(lessThanEqual(uv,vec2(0))) || any(greaterThanEqual(uv,vec2(1)))) break;
        ivec2 q = min(ivec2(uv * scene.viewport.xy), textureSize(u_depth,0)-1);
        if (all(equal(q,ivec2(gl_FragCoord.xy)))) continue;
        float zs = dz_std(texelFetch(u_depth,q,0).r);
        if (zs >= .9999999) continue;
        float delta = c.w - lp_view_depth(zs);
        float spacing = inv * mix(1.0, 2.0*u + inv, detail * .85);
        float width = max(floorWidth, abs(ray.w) * 1.5 * spacing);
        // Match the world march at the end of the fade without a second trace.
        float bias = .002 + .0005 * c.w;
        if (delta <= bias || delta >= width) continue;
        float soft = smoothstep(bias, 2.0*bias, delta) *
                     (1.0 - smoothstep(.65*width, width, delta)) *
                     (1.0 - smoothstep(.75,1.0,t));
        float confidence = mix(min((1.0-t)*4.0,1.0), soft, detail);
        if (confidence > best) {
            best = confidence;
            hit = (vec2(q)+.5)*scene.viewport.zw;
            if (best >= .999) break;
        }
    }
    return best;
}
#endif
