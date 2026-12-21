#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_ray_query : require
// RAIN ON THE GPU (2026-12-13; fx.cpp rain_draw, docs/ARCHITECTURE.md "Rain at night"). No vertex
// buffer: every six vertices are one quad worked out from gl_VertexIndex alone.
//   near streaks  [0, n_near)            a 20 x 14 x 20 m box round the eye (as the CPU rain was)
//   far streaks   [n_near, n_near+n_far) a 72 x 40 x 72 m box, from 7 m out to 34 m: the rain seen
//                                        falling through a lamp's cone further down the street
//   splashes      [.., + n_splash)       a drop landing within 14 m: a small crown, then a ring
// Stateless and world-anchored: a streak's place is a hash moved along the fall velocity with time
// and wrapped into the box in WORLD space, so nothing pops as the eye moves. Each streak is lit per
// vertex by the lamps round it (rain_light.glsl), the sky and the sun.
//   pc.color      x time (s, wraps at 600), y rain 0..1, z n_near, w n_far
//   pc.emissive   xyz fall velocity (m/s), w n_splash
//   pc.tex_params x the angle of one pixel (rad), y the exposure (s), z brightness, w 1: debug colours
//   pc.model[3]   xyz how far the rain has fallen (m, integrated per frame in fx.cpp)
//   pc.prev_mvp   the inverse view-projection (a splash finds the ground in the depth picture)

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

#include "depth_conv.glsl"
#include "scene_ubo.glsl"
#define VL_SET 0
#define VL_BINDING 65
#include "light_list.glsl"
layout(set = 0, binding = 1) uniform RayScene { uvec2 sceneDeviceAddress; };
#define topLevelAS accelerationStructureEXT(sceneDeviceAddress)
#define RL_AIR          // (rain_light.glsl: the lamps' light on the drops falls off as in the air)
#define RL_SHADOW 2     // (rain_light.glsl: at most two shadow rays a streak, toward the lamps that cast shadows)
#include "rain_light.glsl"
// A lamp behind a wall lights no rain on this side (2026-12-14): one ray, opaque geometry only (leaves let it by).
float rl_visible(vec3 p, vec3 lp, float lr) {
    vec3 to = lp - p;
    float d = length(to);
    float tmax = d - max(2.6 * lr, 0.15);
    if (tmax <= 0.05) return 1.0;
    rayQueryEXT rq;
    rayQueryInitializeEXT(rq, topLevelAS, gl_RayFlagsTerminateOnFirstHitEXT, 0x01u, p, 0.02, to / d, tmax);
    while (rayQueryProceedEXT(rq)) {}
    return rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionNoneEXT ? 1.0 : 0.0;
}
layout(set = 0, binding = 29) uniform sampler2D u_scene_depth;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vLight;   // the light the drop sends toward the eye (engine units)
layout(location = 2) out vec4 vInfo;    // x alpha, y across (-1..1), z kind (0 streak, 1 crown, 2 ring), w along / ring radius

uint rh(uint x) { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return x; }
float rf(inout uint s) { s = rh(s + 0x9E3779B9u); return float(s & 0xFFFFFFu) / 16777216.0; }

void degenerate() { gl_Position = vec4(0.0, 0.0, -2.0, 1.0); vWorld = vec3(0.0); vLight = vec3(0.0); vInfo = vec4(0.0); }

vec3 sky_sun_drop(vec3 rd) {
    vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
    // (low: a drop seen against the night shows little more than what is round it - it is the lamps that
    //  make rain stand out; in daylight the old streak had sun 0.30 + sky 0.55)
    return sun * 0.18 + scene.sky_color.rgb * 0.22;
}

void main() {
    int vid = gl_VertexIndex;
    int idx = vid / 6, corner = vid - idx * 6;
    // corners of the quad: (0,1,2) (0,2,3)
    int c4 = corner == 0 ? 0 : corner == 1 ? 1 : corner == 2 ? 2 : corner == 3 ? 0 : corner == 4 ? 2 : 3;
    float t = pc.color.x;
    int n_near = int(pc.color.z), n_far = int(pc.color.w), n_spl = int(pc.emissive.w);
    vec3 eye = scene.camera_pos.xyz;
    vec3 fall = pc.emissive.xyz;
    vec3 fdir = normalize(fall);
    float px = pc.tex_params.x;

    if (idx < n_near + n_far) {
        bool far_l = idx >= n_near;
        bool snow = pc.grass_params.x > 0.5;
        uint s = uint(idx) * 747796405u + (far_l ? 2891336453u : 12345u);
        // (2026-12-14: the far box 96 x 48 x 96, seen to 46 m - the rain in a lamp's cone 20 - 40 m down the street)
        vec3 box = far_l ? vec3(96.0, 48.0, 96.0) : vec3(20.0, 14.0, 20.0);
        vec3 b = vec3(rf(s), rf(s), rf(s));
        float spd = 0.85 + 0.3 * rf(s);
        vec3 w = b * box + pc.model[3].xyz * spd;      // (the fall so far, integrated in fx.cpp - not fall x time: a gust moved the whole field)
        vec3 rel = w - eye;
        rel -= box * floor(rel / box + 0.5);
        vec3 p = eye + rel;
        if (snow) p += vec3(sin(t * 1.3 + b.x * 40.0), 0.0, cos(t * 1.1 + b.z * 40.0)) * 0.10;     // (a flake flutters)
        float dist = length(p - eye);
        float a;
        if (far_l) a = smoothstep(7.0, 10.0, dist) * (1.0 - smoothstep(36.0, 46.0, dist));
        else       a = (1.0 - smoothstep(7.5, 10.0, dist)) * smoothstep(0.6, 1.2, dist);
        if (a <= 0.0) { degenerate(); return; }
        // the streak: as long as the drop falls in the exposure; at least a pixel wide (fainter when thinner)
        float len = length(fall) * spd * pc.tex_params.y * (snow ? 1.0 : mix(0.50,0.83,b.y));
        float wd0 = snow ? 0.013 : mix(0.0011,0.0031,b.x) * (far_l ? 1.4 : 1.0);
        float wd = max(wd0, dist * px * (snow ? 1.05 : 0.70));
        a *= clamp((snow ? 0.007 : wd0) / wd, snow ? (far_l ? 0.45 : 0.30) : (far_l ? 0.19 : 0.16), 1.0) * (snow ? 1.0 : far_l ? 0.9 : 0.45);
        vec3 side = normalize(cross(fdir, eye - p)) * wd;
        vec3 p0 = p - fdir * len;
        bool tail = (c4 == 0 || c4 == 1);
        float across = (c4 == 0 || c4 == 3) ? -1.0 : 1.0;
        vec3 q = (tail ? p0 : p) + side * across;
        // the light it sends to the eye: lamps (forward-scattering, shadowed: RL_SHADOW), the flashes, the sky and
        // the sun - worked out once at the streak's middle (the same for its four corners)
        vec3 pm = 0.5 * (p + p0);
        vec3 rd = normalize(pm - eye);
        vec3 amb = snow ? scene.sun_color.rgb * scene.sun_color.a * 0.30 + scene.sky_color.rgb * 0.55 : sky_sun_drop(rd);
        vec3 lamps = rain_lights(0, pm, rd, vec3(0.0), -rd, vec2(0.0)) * 0.6 + rain_flash_lights(pm) * 0.25;
        // (a far streak is a pixel wide and fainter for it: in a lamp's light it is given that back - 5 x - so
        //  the rain in a cone down the street reads; in the dark it stays as it was)
        if (far_l) lamps *= 5.0;
        vec3 L = lamps + amb;
        if (pc.tex_params.w > 0.5) L = vec3(dot(lamps, vec3(0.33)) * 4.0, dot(amb, vec3(0.33)) * 4.0, 0.0);      // (VIBE_RAIN_DEBUG: red the lamps, green the sky)
        vWorld = q;
        vLight = L * pc.tex_params.z;
        vInfo = vec4(a, across, 0.0, tail ? 0.0 : 1.0);
        gl_Position = pc.mvp * vec4(q, 1.0);
        return;
    }

    // ---- a splash ----
    int j = idx - n_near - n_far;
    if (j >= n_spl) { degenerate(); return; }
    uint s = uint(j) * 2654435761u + 97u;
    const float T = 0.6, life = 0.45;         // (2026-12-14: rings a little longer - the puddles' ripples)
    float ph = rf(s);
    float cyc = floor(t / T + ph);
    float tl = (t / T + ph - cyc) * T;          // seconds since it landed
    if (tl > life) { degenerate(); return; }
    uint s2 = rh(uint(j) * 0x9E3779B1u ^ uint(int(cyc)) * 0x85EBCA77u);
    // where it lands: a hashed spot in a 28 m square wrapped round the eye (world-anchored for its life)
    vec2 box2 = vec2(28.0);
    vec2 wxz = vec2(rf(s2), rf(s2)) * box2;
    vec2 relx = wxz - eye.xz;
    relx -= box2 * floor(relx / box2 + 0.5);
    if (length(relx) > 14.0) { degenerate(); return; }
    // the ground there: the depth picture along the ray toward that spot at about the feet's height
    vec3 guess = vec3(eye.x + relx.x, eye.y - 1.65, eye.z + relx.y);
    vec4 cg = pc.mvp * vec4(guess, 1.0);
    if (cg.w <= 0.05) { degenerate(); return; }
    vec2 uv = cg.xy / cg.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.002))) || any(greaterThan(uv, vec2(0.998)))) { degenerate(); return; }
    float zb = textureLod(u_scene_depth, uv, 0.0).r;
    if (dz_std(zb) >= 0.9999) { degenerate(); return; }
    vec4 wp = pc.prev_mvp * vec4(uv * 2.0 - 1.0, zb, 1.0);
    vec3 p = wp.xyz / wp.w;
    if (length(p.xz - guess.xz) > 1.2) { degenerate(); return; }
    // only on what faces up (the slope from two more taps)
    vec2 du = vec2(3.0 * scene.viewport.z, 0.0), dv = vec2(0.0, 3.0 * scene.viewport.w);
    vec4 wa = pc.prev_mvp * vec4((uv + du) * 2.0 - 1.0, textureLod(u_scene_depth, uv + du, 0.0).r, 1.0);
    vec4 wb = pc.prev_mvp * vec4((uv + dv) * 2.0 - 1.0, textureLod(u_scene_depth, uv + dv, 0.0).r, 1.0);
    vec3 nrm = cross(wa.xyz / wa.w - p, wb.xyz / wb.w - p);
    float nl = length(nrm);
    if (nl < 1e-8) { degenerate(); return; }
    nrm /= nl; if (nrm.y < 0.0) nrm = -nrm;
    if (nrm.y < 0.75) { degenerate(); return; }
    float dist = distance(p, eye);
    float fade = 1.0 - smoothstep(10.0, 14.0, dist);
    float sz = 0.6 + 0.8 * rf(s2);
    // A bonnet can throw a small spray, but never a spreading puddle
    // ring. The film and beads on a painted part move with that part.
    if (car_wet_at(p) >= 0.0) {
        if (tl >= .10) { degenerate(); return; }
        sz *= .28;
    }
    vec3 to_eye = normalize(eye - p);
    float across = (c4 == 0 || c4 == 3) ? -1.0 : 1.0;
    float up = (c4 == 0 || c4 == 1) ? -1.0 : 1.0;
    vec3 q; float kind; float a;
    if (tl < 0.10) {
        // the crown: an upright fan of droplets facing the eye, 4 - 12 cm (2026-12-14: twice the size - they did not read)
        vec3 sd = normalize(cross(vec3(0.0, 1.0, 0.0), to_eye));
        float h = 0.09 * sz * (0.5 + 5.0 * tl);
        float wdt = max(0.06 * sz, dist * px * 1.5);
        q = p + sd * (across * wdt) + vec3(0.0, (up * 0.5 + 0.5) * max(h, dist * px * 2.0) + 0.004, 0.0);
        kind = 1.0;
        a = fade * clamp(0.06 * sz / wdt, 0.35, 1.0) * (1.0 - tl / 0.10);
    } else {
        // the ring: spreading on the wet surface (in a puddle it is the ripple), fading
        float k = (tl - 0.10) / (life - 0.10);
        float R = (0.04 + 0.16 * k) * sz;
        R = max(R, dist * px * 2.0);
        vec3 t1 = normalize(cross(nrm, vec3(0.0, 0.0, 1.0)));
        vec3 t2 = cross(nrm, t1);
        q = p + nrm * 0.006 + (t1 * across + t2 * up) * R;
        kind = 2.0;
        a = fade * (1.0 - k) * (1.0 - k);
    }
    // (lit at the point it landed - the same for the quad's corners; a crown x 2: a splash is a burst of beads)
    vec3 pl = p + nrm * 0.03;
    vec3 rd = normalize(pl - eye);
    vec3 L;
    if (kind < 1.5) L = rain_lights(0, pl, rd, vec3(0.0), -rd, vec2(0.0)) * 1.2 + rain_flash_lights(pl) * 0.25 + sky_sun_drop(rd);
    else            L = rain_lights(1, pl, rd, nrm, -rd, vec2(0.12, 0.30)) * 0.7 + rain_flash_lights(p) * 0.1 + scene.sky_color.rgb * 0.30;
    vWorld = q;
    vLight = L * pc.tex_params.z;
    vInfo = vec4(a, across, kind, kind < 1.5 ? up : up);
    // (the ring: x / y across it come in vInfo.y and vInfo.w as -1..1)
    gl_Position = pc.mvp * vec4(q, 1.0);
}
