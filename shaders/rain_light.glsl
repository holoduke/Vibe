// RAIN IN THE LAMPS' LIGHT (2026-12-13; docs/ARCHITECTURE.md "Rain at night"). The local lights
// (street lamps, car lamps, floodlights - the light list, light_list.glsl - and the car beam / torch
// in the scene block's flash slot) as they reach one point, weighted by a lobe:
//   mode 0  a falling drop in the air (rain.vert): the drop sends light on mostly forward, so a
//           streak between the eye and a lamp glows and one beside it is faint (Henyey-Greenstein,
//           g 0.55 - the fog's droplets, froxel_fog.comp - mixed half with an even share).
//   mode 1  the glint of a lamp in a wet surface (terrain_rm_main_gi.glsl, deferred_lighting.frag):
//           an anisotropic Beckmann lobe, rough along the view (the lamp drawn out into a long
//           streak toward the eye) and sharp across it - how a wet road mirrors a lamp at night.
//           aa = (roughness across, roughness along).
// No shadow rays (a lamp behind a wall still shows in the rain round it - kept cheap: per vertex /
// per wet pixel). The light tree is walked as a range query, every leaf in reach shaded exactly
// (at most 16, 96 nodes); without it the grid cell's list; without the list the 24 lamp slots.
// Needs scene_ubo.glsl and light_list.glsl first.
#include "fire_reflection.glsl"

float rl_hg(float c, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (12.566371 * pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), 1.5));
}

// The lobe for light arriving from ld (unit, toward the light) at the point.
float rl_lobe(int mode, vec3 ld, vec3 rd, vec3 n, vec3 v, vec3 ta, vec3 ts, vec2 aa) {
    if (mode == 0) return 0.5 + 0.5 * 12.566371 * rl_hg(dot(rd, ld), 0.55);
    float ndl = dot(n, ld);
    if (ndl <= 0.0) return 0.0;
    vec3  h  = normalize(ld + v);
    float hn = dot(h, n);
    if (hn <= 0.0) return 0.0;
    float hs = dot(h, ts) / aa.x, ht = dot(h, ta) / aa.y;
    float hn2 = hn * hn;
    float D = exp(-(hs * hs + ht * ht) / hn2) / (3.14159265 * aa.x * aa.y * hn2 * hn2);
    float vh = 1.0 - clamp(dot(v, h), 0.0, 1.0);
    float F = 0.02 + 0.98 * vh * vh * vh * vh * vh;
    return min(D * F / (4.0 * max(dot(n, v), 0.08)), 60.0);
}

// The frame of the glint's lobe: ta along the view over the surface, ts across it.
void rl_frame(vec3 n, vec3 v, out vec3 ta, out vec3 ts) {
    ta = v - n * dot(v, n);
    float l = length(ta);
    ta = l > 1e-4 ? ta / l : normalize(cross(n, vec3(1.0, 0.0, 0.0)));
    ts = cross(n, ta);
}

#ifdef RL_SHADOW
// (2026-12-14) A shadow ray toward a lamp that casts shadows, where the light it brings is worth one: the
// includer defines rl_visible(p, light position, the light's radius) - 1 seen, 0 blocked. At most
// RL_SHADOW rays per call of rain_lights (the strongest lamps are met first by the tree only by chance:
// the budget goes to the first ones that bring more than a little light).
float rl_visible(vec3 p, vec3 lp, float lr);
int rl_rays = 0;
#endif

vec3 rl_one(VlLight L, int mode, vec3 p, vec3 rd, vec3 n, vec3 v, vec3 ta, vec3 ts, vec2 aa) {
    int fl = vl_flags(L);
    if ((fl & (VL_FLAG_SKIP | VL_FLAG_SPRITE)) != 0) return vec3(0.0);      // (sprites - lit windows, signs - light no rain)
#ifdef RL_ROAD_FIRE
    // The mesh road uses the flame's fractional visibility from the
    // direct pass. Do not add a second, point-sized reflection here.
    if ((fl & VL_FLAG_FIRE) != 0) return vec3(0.0);
#endif
    vec3 ld; float d;
    vec3 c = vl_at(L, p, ld, d);
    if (dot(c, c) <= 1e-12) return vec3(0.0);
#ifdef RL_AIR
    // In the air (rain.vert): a lamp's light on the drops round it falls off as the inverse square from a few metres
    // out (the lamps' own laws are gentle, made to light the ground evenly: every streak in a 30 m street was lit
    // alike) - 2 x at the lamp, 1 at 4 m, 1/9 at 16 m. A car's dipped beam keeps more of its reach (2026-12-14: the
    // rain in the headlights was hardly seen with the fog's 1 / (1 + d^2/16)): 1 at 12 m.
    if (mode == 0) c *= (fl & VL_FLAG_DIPPED) != 0 ? 2.0 / (1.0 + (d * d) / 144.0) : 2.0 / (1.0 + (d * d) / 16.0);
    // (and the dipped beam's cut-off is not a wall in rain: a fifth of the beam spills above it - the drops over the
    //  beam's top between the car and the eye glow; with the hard cut they were dark)
    if (mode == 0 && (fl & VL_FLAG_DIPPED) != 0) {
        VlLight U = L; U.info.z -= float(VL_FLAG_DIPPED);
        vec3 ldu; float du;
        c = max(c, vl_at(U, p, ldu, du) * (0.2 * 2.0 / (1.0 + (d * d) / 144.0)));
    }
#else
    // (in the air a dipped beam thins as a lamp's light does: froxel_fog.comp)
    if (mode == 0 && (fl & VL_FLAG_DIPPED) != 0) c *= 1.0 / (1.0 + (d * d) / 16.0);
#endif
#ifdef RL_SHADOW
    if ((fl & VL_FLAG_SHADOW) != 0 && rl_rays < RL_SHADOW && dot(c, vec3(0.2126, 0.7152, 0.0722)) > 0.002) {
        ++rl_rays;
        c *= rl_visible(p, L.pos_reach.xyz, (fl & VL_FLAG_FIRE) != 0 ? 0.0 : L.col_size.w);
    }
#endif
    if (mode == 1 && (fl & VL_FLAG_FIRE) != 0)
        aa = fire_reflection_width(aa, L.col_size.w / max(0.05, d), dot(n, v));
    return c * rl_lobe(mode, ld, rd, n, v, ta, ts, aa);
}

vec3 rain_lights(int mode, vec3 p, vec3 rd, vec3 n, vec3 v, vec2 aa) {
#ifdef RL_SHADOW
    rl_rays = 0;
#endif
    vec3 sum = vec3(0.0);
    vec3 ta = vec3(1.0, 0.0, 0.0), ts = vec3(0.0, 0.0, 1.0);
    if (mode == 1) rl_frame(n, v, ta, ts);
    if (vl_on()) {
        if (vl_tree()) {
            int code = vl_reg[vl_region()].head3.y;
            int leaves = 0;
            for (int visits = 0; code != VL_MAX_LIGHTS && visits < 96 && leaves < 16; ++visits) {
                if (code < 0) {
                    int leaf = -code - 1;
                    code = vl_ref(uint(leaf));
                    sum += rl_one(vl_light(leaf), mode, p, rd, n, v, ta, ts, aa);
                    ++leaves;
                    continue;
                }
                VlNode N = vl_node(code);
                float rch = N.bmax_reach.w;
                code = vl_box_d2(p, N.bmin_lum.xyz, N.bmax_reach.xyz) >= rch * rch ? N.kids.w : N.kids.x;
            }
        } else {
            uint first, count;
            if (vl_cell(p, first, count))
                for (uint k = 0u; k < min(count, 16u); ++k)
                    sum += rl_one(vl_light(vl_ref(first + k)), mode, p, rd, n, v, ta, ts, aa);
        }
    } else {
        int lamp_n = int(scene.lamp_info.y + 0.5);
        for (int i = 0; i < min(lamp_n, 24); ++i) {
            float li = abs(scene.lamp_lights[i].w);
            if (li < 1e-3) continue;
            vec3 to = scene.lamp_lights[i].xyz - p;
            float d = length(to);
            if (d >= 34.0) continue;
            float f = 1.0 - d / 34.0; f = f * f * f * f * f;
            sum += vec3(1.0, 0.62, 0.28) * (li * f) * rl_lobe(mode, to / max(d, 1e-3), rd, n, v, ta, ts, aa);
        }
    }
    // the car's beam / the torch (the flash slot: not in the list)
    {
        vec3 tl; float dist;
        vec3 fl = flashlight_at(p, tl, dist);
        if (fl.r + fl.g + fl.b > 1e-5)
            sum += fl * (mode == 0 ? smoothstep(0.6, 3.0, dist) : 1.0) * rl_lobe(mode, tl, rd, n, v, ta, ts, aa);
    }
    return sum;
}

// The flash of the moment (a muzzle flash, a blast: scene.muzzle_pos) and the tracers' glow lights,
// for a drop in the air - all round, unshadowed (as fx_fog.glsl fxf_flash).
vec3 rain_flash_lights(vec3 p) {
    vec3 sum = vec3(0.0);
    if (scene.muzzle_pos.w > 0.0) {
        float d = distance(p, scene.muzzle_pos.xyz);
        float R = max(scene.muzzle_color.w, 0.1);
        if (d < R) { float att = 1.0 - d / R; att *= att; sum += scene.muzzle_color.rgb * min(scene.muzzle_pos.w * att, 3.0); }
    }
    int cnt = int(scene.ripple_info.w + 0.5);
    for (int i = 0; i < min(cnt, 8); ++i) {
        float r = scene.fx_lights[i].w;
        float d = distance(scene.fx_lights[i].xyz, p);
        if (d >= r) continue;
        float f = 1.0 - d / r;
        sum += scene.fx_light_col[i].rgb * (f * f);
    }
    return sum;
}
