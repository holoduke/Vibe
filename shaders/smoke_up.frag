#version 460
// The marched smoke volume (smoke_march.frag) brought up over the lit picture in the FX pass
// (blend ONE, ONE_MINUS_SRC_ALPHA).
//   * marched at HALF the render size: a joint bilateral upsample as gpu_particles_up.frag - the four half-size
//     texels round the pixel, each weighted by the bilinear weight and by how close the depth it was marched
//     against is to this pixel's: no smoke bleeding over the car's edge, no half-size fringe;
//   * marched at the render size itself (2026-12-04): the nine texels round the pixel, the middle one heaviest,
//     weighted by depth the same way. The march's steps are jittered per pixel with a pattern whose every 3 x 3
//     block holds all its values, so this is nine marches' worth of steps for a pixel: without it the jitter's
//     hatch showed wherever the upscaler had no history to average it with - smoke before a car that moves.
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
#include "scene_ubo.glsl"
layout(set = 0, binding = 29) uniform sampler2D u_scene_depth;
#include "smoke_volume.glsl"

layout(location = 0) out vec4 outColor;

float edge_w(float dr, float dp) {
    float rel = abs(min(dr, 1e6) - min(dp, 1e6)) / max(min(dp, 1e6), 1e-3);
    // (a road seen flat changes its depth by a few per cent from texel to texel: that must not count as an edge, or
    //  thin smoke over it shows the texels as blocks; the car's edge is tens of per cent)
    float r4 = rel / 0.05; r4 *= r4; r4 *= r4;
    return 1.0 / (1.0 + r4);
}

void main() {
    ivec2 fp = ivec2(gl_FragCoord.xy);
    ivec2 hs = textureSize(u_sv_half, 0);
    float raw = texelFetch(u_scene_depth, fp, 0).r;
    float dp = dz_std(raw) >= 0.9999999 ? 1e9 : scene.lp_params.x / (dz_std(raw) + scene.lp_params.y);
    vec4 sum = vec4(0.0);
    float wsum = 0.0;
    if (SV.misc.x < 1.5) {
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
            ivec2 h = clamp(fp + ivec2(i, j), ivec2(0), hs - 1);
            // (eighth round: the middle 0.4 of the weight - it was 0.76: the march's jitter showed through the upscaler as a fine
            //  hatch all over the smoke; the detail that matters now is the marbling, wider than a pixel)
            float wb = (i == 0 ? 2.0 : 1.0) * (j == 0 ? 2.0 : 1.0) * (i == 0 && j == 0 ? 2.0 : 1.0);
            // The broad kernel suppresses smoke sampling noise. Keep a
            // luminous filament close to its own sample on full resolution.
            vec4 meta = texelFetch(u_sv_aux,h,0);
            bool centre = i==0 && j==0;
            wb *= mix(1.0,centre ? 2.2 : 0.20,meta.w);
            float w = wb * edge_w(meta.z, dp) + (centre ? 1e-3 : 0.0);
            sum += texelFetch(u_sv_half, h, 0) * w;
            wsum += w;
        }
    } else {
        if (SV.room.w > 0.5) {
            // in a room: a box exactly four texels wide, wherever the pixel lies - the march's 4 x 4 starts cancel out (smoke_march.frag)
            // (a floor seen flat changes its depth by a tenth over those texels: on one plane one over the depth runs straight across the
            //  picture, so a texel counts when it lies where this pixel's plane would be - by its depth alone whole rows fell out, and
            //  the starts left over stood in the smoke as a comb)
            float iz = 1.0 / max(dp, 1e-3); vec2 giz = vec2(dFdx(iz), dFdy(iz)); giz *= min(1.0, 0.06 * iz / max(length(giz), 1e-9));
            vec2 q = gl_FragCoord.xy / SV.misc.x - 0.5; ivec2 c0 = ivec2(floor(q + 0.5));
            for (int j = -2; j <= 2; ++j) for (int i = -2; i <= 2; ++i) {
                ivec2 h = c0 + ivec2(i, j); vec2 r = clamp(2.5 - abs(vec2(h) - q), 0.0, 1.0); float wb = r.x * r.y;
                if (wb <= 0.0) continue;
                h = clamp(h, ivec2(0), hs - 1);
                float zt = texelFetch(u_sv_aux, h, 0).z, on_plane = 1.0 / max(iz + dot(giz, (vec2(h) - q) * SV.misc.x), 1e-9);
                float w = (wb + 1e-4) * (max(edge_w(zt, dp), edge_w(zt, on_plane)) + 1e-5);
                sum += texelFetch(u_sv_half, h, 0) * w; wsum += w;
            }
            outColor = sum / max(wsum, 1e-9);
            if (outColor.a <= 1e-4 && dot(outColor.rgb, vec3(1.0)) <= 1e-5) discard;
            return;
        }
        vec2 hpos = gl_FragCoord.xy / SV.misc.x - 0.5;       // (the marched picture: half the render size)
        ivec2 b = ivec2(floor(hpos));
        vec2 f = hpos - vec2(b);
        for (int i = 0; i < 4; ++i) {
            ivec2 o = ivec2(i & 1, i >> 1);
            ivec2 h = clamp(b + o, ivec2(0), hs - 1);
            float wb = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y);
            vec4 meta = texelFetch(u_sv_aux,h,0);
            // Narrow the hot footprint, retaining the depth veto at silhouettes.
            wb = mix(wb,wb*wb*1.8,0.38*meta.w);
            float w = (wb + 1e-3) * edge_w(meta.z, dp);
            sum += texelFetch(u_sv_half, h, 0) * w;
            wsum += w;
        }
    }
    vec4 c = sum / max(wsum, 1e-6);
    if (c.a <= 1e-4 && dot(c.rgb, vec3(1.0)) <= 1e-5) discard;
    outColor = c;
}
