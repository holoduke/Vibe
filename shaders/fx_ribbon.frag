#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
#include "tyre_mark.glsl"
// FX ribbons / billboards, premultiplied-alpha output (blend ONE,
// ONE_MINUS_SRC_ALPHA): alpha = 0 output is purely additive (glows).
//   pc.color.x = kind: 0 smoke trail, 1 glow beam (laser / afterburner),
//                      2 radial flash billboard
//   pc.color.y = global intensity, pc.color.z = time (s)

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vTint;
layout(location = 2) in vec2 vUv;
layout(location = 0) out vec4 outColor;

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
layout(set = 0, binding = 29) uniform sampler2D u_scene_depth;
// Light and fog from the froxel fog volume (post_fx.cpp; the setting particle_fog_light).
#include "fx_fog.glsl"
#include "falling_water.glsl"

float h3(vec3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
float vnoise(vec3 x) {
    vec3 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(h3(i), h3(i + vec3(1,0,0)), f.x),
                   mix(h3(i + vec3(0,1,0)), h3(i + vec3(1,1,0)), f.x), f.y),
               mix(mix(h3(i + vec3(0,0,1)), h3(i + vec3(1,0,1)), f.x),
                   mix(h3(i + vec3(0,1,1)), h3(i + vec3(1,1,1)), f.x), f.y), f.z);
}

void main() {
    int   kind  = int(pc.color.x + 0.5);
    float inten = pc.color.y;
    if (pc.color.w > 0.5) {
        // Mirrored draw (reflection in the water): keep it only where the
        // visible surface is the water plane, dimmed like a reflection and
        // broken up a little by the ripples.
        float zs = dz_std(texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r);
        if (zs >= 0.9999999) discard;
        vec2 suv = gl_FragCoord.xy * scene.viewport.zw;
        vec4 wp  = pc.prev_mvp * vec4(suv * 2.0 - 1.0, zs, 1.0);
        vec3 sp  = wp.xyz / wp.w;
        float sd = distance(sp, scene.camera_pos.xyz);
        if (abs(sp.y - scene.water_params.y) > 0.12 + 0.004 * sd) discard;
        float rip = 0.75 + 0.25 * sin(sp.x * 3.1 + pc.color.z * 1.7) * sin(sp.z * 2.7 - pc.color.z * 1.3);
        inten *= 0.55 * rip;
    }
    float time  = pc.color.z;
    if (kind == 0) {
        // Smoke / vapour trail: soft gaussian cross-section, broken up by
        // drifting noise so it reads as billowing vapour, lit by sun + sky.
        // The cross-section falls to nothing at the strip's border (it used to end there at a
        // tenth of its strength: on a trail hundreds of metres wide that drew an outline
        // against the sky). The border itself is eaten away by the noise - large billows,
        // smaller ones on them - so the edge of the smoke is a ragged cloud, not a line.
        float y2   = vUv.y * vUv.y;
        float prof = (1.0 - y2) * (1.0 - y2) * exp(-y2 * 1.1);
        vec3  q = vWorld * 0.22 + vec3(0.0, time * 0.25, time * 0.1);
        float n = vnoise(q * 0.21) * 0.45 + vnoise(q) * 0.36 + vnoise(q * 2.7) * 0.19;
        float a = vUv.x * prof * smoothstep(0.10, 0.85, n * 0.9 + 0.75 * prof);
        // Soft where it meets the ground or anything else: fades out over the last metres
        // in front of the surface behind it (a flat strip cut the terrain along a hard line).
        {
            float zs = dz_std(texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r);
            float d_scene = 0.05 / max(1.0 - zs, 1e-7), d_here = 0.05 / max(1.0 - dz_std(gl_FragCoord.z), 1e-7);
            a *= smoothstep(0.0, 3.0 + 0.03 * d_here, d_scene - d_here);
        }
        vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
        // (the sun's visibility and the lamps' light from the fog volume; its own fog: fx_fog.glsl)
        float fvis; vec3 flocal;
        vec3 rdv = normalize(vWorld - scene.camera_pos.xyz);
        fxf_light(vWorld, rdv, fvis, flocal);
        vec3 lit = vTint * (sun * 0.75 * fvis + scene.sky_color.rgb * 0.55 + 0.05 + flocal * 0.75);
        a = clamp(a * inten, 0.0, 1.0);
        outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
    } else if (kind == 19) {
        // AN AIRCRAFT'S VAPOUR TRAIL (fx.cpp VAPOUR TRAILS). vTint = (age s, share of its life, the parcel's place along the trail), so the billows
        // stay with the air they are in. A round body of ice crystals: lit from the sun's side, bright toward the sun (they scatter forwards), its
        // edge smooth when young, then puffs with bites between them; it dries up from the thin places.
        float age = vTint.x, u = vTint.y, s = vTint.z, y = vUv.y;
        float old = smoothstep(0.0, 5.0, age), torn = 0.45 + 0.55 * old;
        float n0 = vnoise(vec3(s * 0.23, y * 0.9, 3.0 + 0.10 * age));
        float n1 = vnoise(vec3(s * 0.72, y * 2.1 + n0, 7.0 + 0.22 * age));
        float n2 = vnoise(vec3(s * 2.1, y * 5.2 - n1, 11.0 + 0.45 * age));
        float n = mix(n0 * 0.18 + n1 * 0.40 + n2 * 0.42, n0 * 0.46 + n1 * 0.34 + n2 * 0.20, old);      // (small puffs first, they grow)
        float r = abs(y + torn * 0.36 * (n1 - 0.5));
        float edge = 1.0 - torn * 0.80 * (1.0 - n);
        float body = 1.0 - smoothstep(0.0, edge, r);
        float thick = sqrt(max(1.0 - r * r / max(edge * edge, 1e-3), 0.0));
        float dry = smoothstep(0.30, 1.0, u);
        float a = vUv.x * body * mix(1.0, 0.30 + 1.05 * n, torn) * smoothstep(dry * 0.72 - 0.16, dry * 0.72 + 0.12, n);
        {
            float zs = dz_std(texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r);
            float d_scene = 0.05 / max(1.0 - zs, 1e-7), d_here = 0.05 / max(1.0 - dz_std(gl_FragCoord.z), 1e-7);
            a *= smoothstep(0.0, 2.0 + 0.02 * d_here, d_scene - d_here);
        }
        vec3 rdv = normalize(vWorld - scene.camera_pos.xyz), L = normalize(scene.sun_direction.xyz);
        vec3 across = dFdx(vWorld) * dFdx(y) + dFdy(vWorld) * dFdy(y);
        across = dot(across, across) > 1e-12 ? normalize(across) : vec3(0.0, 1.0, 0.0);
        vec3 nrm = normalize(across * clamp(y + 0.5 * (n1 - 0.5), -0.95, 0.95) - rdv * max(thick, 0.15));
        float wrap = clamp(dot(nrm, L) * 0.6 + 0.4, 0.0, 1.0), mu = max(dot(rdv, L), 0.0);
        float fwd = 0.55 * pow(mu, 5.0) + 1.3 * pow(mu, 48.0);
        float fvis; vec3 flocal;
        fxf_light(vWorld, rdv, fvis, flocal);
        vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
        vec3 lit = vec3(0.97, 0.985, 1.0) * (sun * fvis * (0.22 + 0.62 * wrap + fwd * (1.0 - 0.6 * a)) + scene.sky_color.rgb * mix(0.42, 0.66, 0.5 + 0.5 * nrm.y) + flocal * 0.4);
        a = clamp(a * inten, 0.0, 1.0);
        outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
    } else if (kind == 1) {
        // Glow beam: white-hot core + coloured halo, additive.
        float v = vUv.y;
        float core = exp(-v * v * 26.0);
        float halo = exp(-v * v * 3.0);
        // Strongly saturated tints (red AA tracers) keep a coloured core.
        vec3  corec = (vTint.g < 0.1) ? vec3(1.0, 0.35, 0.25) : vec3(1.0, 0.95, 1.0);
        vec3  c = vTint * (halo * 1.4) + corec * core * 3.2;
        outColor = vec4(c * vUv.x * inten, 0.0);
    } else if (kind == 17) {
        // Coordinates travel with the engine, including when its position is rescaled in orbit.
        float u = vUv.x, x = vUv.y, vacuum = vTint.y;
        float flow = u * 13.0 - time * 5.2;
        float eddy = vnoise(vec3(x * 3.2,flow,time * 1.8)) - .5;
        float detail = vnoise(vec3(x * 8.0 + eddy,flow*2.35,time * 3.1)) - .5;
        float mixAir = smoothstep(.02,.62,u);
        float r = abs(x + (.035 + .38 * mixAir) * (eddy + .45 * detail));
        float edge = 1.0 - smoothstep(.66,1.0,abs(x));
        float hot = exp(-5.3*r*r) * (1.0 - smoothstep(.08,.70,u));
        float cells = cos(49.0*u - 13.0*u*u + eddy*1.6);
        float core = exp(-13.0*r*r) * (1.0 - smoothstep(.0,.42,u)) * (1.0 + .22*cells);
        float shear = exp(-3.3*r*r) * (1.0 - smoothstep(.16,1.0,u + .21*eddy + .09*detail));
        vec3 gas = mix(vec3(1,.26,.045),vec3(.39,.50,1),vacuum) * shear * (.68 + .57*eddy + .31*detail);
        gas += vec3(1.0,.62,.27)*hot*(1.15+.28*eddy) + vec3(.83,.91,1.0)*core*2.0;
        outColor = vec4(gas * edge * inten * vTint.x * (1.0-.55*vacuum),0.0);
    } else if (kind == 20) {
        // A GUN'S FLASH (player/gun_fx.cpp gunfx_draw): burning gas, torn and uneven, not a disc. vTint = (how much of it is left 1..0, its seed,
        // 0 a tongue along its strip: uv.x from its root to its tip / 1 the burst at the muzzle: uv the quad's corners). It goes out from
        // its thin places inward.
        float left = vTint.x, seed = vTint.y, heat;
        if (vTint.z < 0.5) {
            float s = vUv.x, n = vnoise(vec3(s * 4.0 - seed, vUv.y * 1.7, seed * 7.0)), m = vnoise(vec3(s * 11.0 - seed * 3.0, vUv.y * 5.0, seed * 13.0));
            float y = vUv.y + 0.5 * (n - 0.5) * s;
            float body = mix(0.24, 0.86, smoothstep(0.0, 0.26, s)) * pow(max(1.0 - s, 0.0), 0.72);
            heat = 1.0 - abs(y) / max(body, 0.02) - (0.9 * (0.55 - n) + 0.7 * (0.5 - m)) * (0.25 + s);
            heat *= 1.05 - 0.55 * s;
        } else {
            float rr = length(vUv);
            vec2 d = vUv / max(rr, 1e-3);
            float n = vnoise(vec3(d * 1.9 + 7.0, seed * 5.0)), m = vnoise(vec3(d * 5.3 + 3.0, seed * 11.0 + rr * 2.0));
            heat = 1.0 - rr / (0.30 + 0.62 * n * n + 0.34 * m);
        }
        heat -= 0.62 * (1.0 - left);
        float a = smoothstep(0.02, 0.30, heat);
        vec3 c = mix(vec3(1.15, 0.27, 0.05), vec3(2.6, 1.25, 0.42), smoothstep(0.06, 0.40, heat));
        c = mix(c, vec3(5.2, 4.2, 2.9), smoothstep(0.42, 0.78, heat));
        outColor = vec4(c * (a * inten * (0.35 + 0.65 * left)), 0.0);
    } else if (kind == 21) {
        // THE SMOKE A SHOT LEAVES BEFORE THE MUZZLE (player/gun_fx.cpp): a thin wandering wisp along its strip. vTint = (share of its life,
        // its seed, how dense). It was two round puffs, lit yellow by the flash: balls that hung in the air.
        float s = vUv.x, u = vTint.x, seed = vTint.y;
        float c = vUv.y + 1.25 * (vnoise(vec3(s * 2.4 - u, seed * 5.0, u * 1.5)) - 0.5);
        vec3 q = vec3(s * 3.4 - u * 1.3, c * 1.3, seed * 9.0 + u);
        float n = vnoise(q) * 0.52 + vnoise(q * 2.7 + 3.1) * 0.31 + vnoise(q * 6.3 + 7.7) * 0.17;
        float body = exp(-c * c * (7.0 - 3.5 * u)) * (1.0 - smoothstep(0.70, 1.0, abs(vUv.y)));
        float a = body * smoothstep(0.0, 0.16, s) * (1.0 - smoothstep(0.50, 1.0, s)) * smoothstep(0.30 + 0.22 * u, 0.78, n + 0.22 * body);
        a *= smoothstep(0.0, 0.10, u) * pow(1.0 - u, 1.4) * vTint.z;
        float d_scene = 0.05 / max(1.0 - dz_std(texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r), 1e-7), d_here = 0.05 / max(1.0 - dz_std(gl_FragCoord.z), 1e-7);
        a = clamp(a * smoothstep(0.0, 0.20, d_scene - d_here) * smoothstep(0.25, 0.80, d_here) * inten, 0.0, 1.0);
        vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
        float fvis; vec3 flocal;
        fxf_light(vWorld, normalize(vWorld - scene.camera_pos.xyz), fvis, flocal);
        vec3 lit = vec3(0.60, 0.61, 0.63) * (sun * 0.60 * fvis + scene.sky_color.rgb * 0.55 + 0.02 + flocal * 0.4 / (1.0 + max(flocal.r, max(flocal.g, flocal.b))));
        outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
    } else if (kind == 9) {
        // A jet's afterburner (airfield.cpp airfield_jet_fx): a soft-edged translucent body with a
        // thin bright core, additive; capped so the glare pass takes only a little of it (the plain
        // glow beam's x3.2 core made a round ball of the whole plume).
        float v = vUv.y;
        float body = exp(-v * v * 3.2) * (1.0 - smoothstep(0.75, 1.0, abs(v)));
        float core = exp(-v * v * 28.0);
        vec3  c = vTint * body * 0.85 + mix(vTint, vec3(1.0, 0.95, 0.9), 0.55) * core * 0.75;
        outColor = vec4(min(c * vUv.x * inten, vec3(2.0)), 0.0);
    } else if (kind == 13) {
        // A puff of a jet's flame (airfield.cpp airfield_jet_fx): a round soft blob turned to the eye,
        // additive - the plume is a dense chain of them along the engine's axis, so it is a solid body from
        // every side (ribbons along the axis, seen from behind, turned edge-on and zig-zagged). vTint: the
        // colour times its strength; uv: the quad's corners. Hotter, whiter in its middle.
        float r2 = dot(vUv, vUv);
        float body = exp(-r2 * 3.0) * (1.0 - smoothstep(0.7, 1.0, sqrt(r2)));
        float core = exp(-r2 * 12.0);
        vec3  c = vTint * body + mix(vTint, vec3(length(vTint)) * vec3(1.0, 0.94, 0.86), 0.5) * core * 0.6;
        outColor = vec4(min(c * inten, vec3(3.0)), 0.0);
    } else if (kind == 15) {
        // A BEAM OF LIGHT IN THE AIR (levels/city/code/beach.cpp beach_party_fx: the beach bar's moving heads and washes):
        // a card along the lamp's cone, turned to the eye, additive. Soft across (no core line: it is lit haze,
        // not a laser), a little uneven along it as the haze drifts, and it fades out over the last decimetres in
        // front of whatever it meets - people, the floor, a post - and close to the eye, so it never shows an edge.
        float v = vUv.y;
        float body = exp(-v * v * 2.6) * (1.0 - smoothstep(0.6, 1.0, abs(v)));
        float haze = 0.72 + 0.56 * vnoise(vWorld * 1.3 + vec3(time * 0.22, -time * 0.1, time * 0.17));
        float zs = dz_std(texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r);
        float d_scene = 0.05 / max(1.0 - zs, 1e-7), d_here = 0.05 / max(1.0 - dz_std(gl_FragCoord.z), 1e-7);
        float soft = smoothstep(0.0, 0.6, d_scene - d_here) * smoothstep(0.3, 1.6, d_here);
        outColor = vec4(min(vTint * (body * haze * soft * vUv.x * inten), vec3(1.6)), 0.0);
    } else if (kind == 14 && vTint.z < 1.5) {
        // A rolling cushion of air and water at the foot of the fall.
        // Broad boils drift out and break into smaller flecks toward the tail.
        float down = vUv.y, across = vTint.y;
        vec2 st = vec2(vTint.x * 2.8, across * 2.3);
        float a0 = vnoise(vec3(st - vec2(time * 2.1, 0), time*.63));
        float a1 = vnoise(vec3(st*2.9 - vec2(time * 5.4, a0*1.6), time*1.25));
        float grain = vnoise(vec3(st*9.2 - vec2(time*11.0, a1*2.0), time*2.4));
        float foam = a0*.50 + a1*.32 + grain*.18;
        // (2026-12-22: open water between the boils - it was one white band)
        float coverage = smoothstep(.16,.50,foam + .40 - down*.86);
        coverage *= smoothstep(.0,.13,down) * (1.-smoothstep(.72,1.,down));
        coverage *= smoothstep(.0,.09,min(vUv.x,1.-vUv.x));
        vec3 V = normalize(scene.camera_pos.xyz-vWorld);
        // (into the water where that stands as high as the foam: by its height over it - it was cut off along the line)
        float zs = dz_std(texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r);
        float over = (0.05 / max(1.0 - zs, 1e-7) - 0.05 / max(1.0 - dz_std(gl_FragCoord.z), 1e-7)) * max(abs(V.y), .15);
        coverage *= smoothstep(.0,.05,over + (foam-.5)*.03);
        float vis; vec3 local;
        fxf_light(vWorld,-V,vis,local);
        vec3 lit = scene.sun_color.rgb * scene.sun_color.a * vis * .31 + scene.sky_color.rgb*.49 + local*.21;
        lit *= mix(vec3(.44,.62,.65),vec3(.99,1.,1.),smoothstep(.22,.77,foam));
        float a = clamp(coverage * inten * (.77 + .21 * grain),0.,1.);
        // (looked at along the water the eye goes through more of it: a pane of milk glass stood on the pool there, 2026-12-31)
        vec3  Ng = cross(dFdx(vWorld), dFdy(vWorld));
        a = 1. - pow(1. - min(a, .985), 1. / clamp(abs(dot(Ng, V)) / max(length(Ng), 1e-9), .22, 1.));
        outColor = vec4(fxf_fog(lit*a,a,distance(vWorld,scene.camera_pos.xyz)),a);
    } else if (kind == 14 && vTint.z > 1.5 && vTint.z < 2.5) {
        // A splash at a fall's foot (water_spray.cpp, after the reference's splash sheets): a crown of white
        // water thrown up where the curtain plunges. vTint = (age 0..1, seed, 2), uv = (-1..1 across, 0..1
        // up). Its top bursts up fast and sinks back; the sheet tears into drops from the top down as it ages.
        float k = vTint.x, sd = vTint.y, x = vUv.x, y = vUv.y;
        float hx = (1.0 - x * x) * (0.5 + 0.5 * vnoise(vec3(x * 3.2, sd, 1.0)));
        // (off a breaking wave, tint.z 2.3: no crown but a ragged row of spouts of every height along the crest - one
        //  arch read as a white tent on the water)
        bool surf = vTint.z > 2.15;
        hx = (1.0 - x * x * x * x) * (0.10 + 0.62 * pow(vnoise(vec3(x * 4.6, sd, 2.0)), 1.6) + 0.42 * pow(vnoise(vec3(x * 12.0, sd + 5.0, 2.0)), 2.0));
        float top = hx * smoothstep(0.0, 0.3, k) * (1.0 - 0.45 * smoothstep(0.45, 1.0, k));
        float body = 1.0 - smoothstep(top - 0.18, top + 0.02, y);
        // (2026-12-28: off a wave the spouts stood straight up side by side, a comb. They lean apart from the foot now, bend, and are
        //  torn into beads as small upward as across)
        float bx = x;
        if (surf) {
            bx = x / (0.50 + 0.62 * y) + 0.42 * (vnoise(vec3(x * 2.3, y * 2.6 - k, sd + 3.0)) - 0.5);
            hx = (1.0 - smoothstep(0.30, 1.0, abs(bx))) * (0.16 + 0.62 * vnoise(vec3(bx * 2.4, sd, 2.0)) + 0.34 * pow(vnoise(vec3(bx * 6.5, sd + 5.0, 2.0)), 1.5));
            top = hx * smoothstep(0.0, 0.3, k) * (1.0 - 0.45 * smoothstep(0.45, 1.0, k));
            body = 1.0 - smoothstep(top - 0.42, top + 0.06, y);
        }
        float n = vnoise(vec3(bx * 7.0, y * 6.0 - k * 3.0, sd)) * 0.6 + vnoise(vec3(bx * 17.0, y * 14.0 - k * 6.0, sd + 4.0)) * 0.4;
        float keep = 0.75 - 0.55 * smoothstep(0.25, 1.0, k) - 0.25 * y / max(top, 0.05);      // (whole at the base, in drops higher and later)
        // (2026-12-22: at a fall's foot too - its crowns were smooth arches side by side, a strip of cotton wool under
        //  every fall. Spouts of every height now, torn to drops at their tops, the water seen between them)
        float a;
        {      // (finer drops, thin at the top, and no hard foot where it leaves the foam)
            float dr = surf ? 0.5 * vnoise(vec3(bx * 22.0, y * 20.0 - k * 7.0, sd + 9.0)) + 0.5 * vnoise(vec3(bx * 47.0, y * 43.0 - k * 15.0, sd + 9.0)) : vnoise(vec3(x * 34.0, y * 20.0 - k * 5.0, sd + 9.0));
            a = body * smoothstep(0.34, 0.66, 0.55 * n + 0.45 * dr + 0.30 * keep) * (1.0 - smoothstep(0.45, 1.0, k)) * (1.0 - smoothstep(0.6, 1.0, abs(x)))
              * (1.0 - 0.55 * y / max(top, 0.05)) * smoothstep(0.0, surf ? 0.24 : 0.10, y);
        }
        {
            float zs = dz_std(texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r);
            float d_scene = 0.05 / max(1.0 - zs, 1e-7), d_here = 0.05 / max(1.0 - dz_std(gl_FragCoord.z), 1e-7);
            a *= smoothstep(0.0, 0.35, d_scene - d_here);
        }
        vec3 V = normalize(scene.camera_pos.xyz - vWorld);
        float mu = dot(-V, normalize(scene.sun_direction.xyz));
        float fvis; vec3 flocal;
        fxf_light(vWorld, -V, fvis, flocal);
        vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
        vec3 lit = vec3(0.93, 0.96, 0.98) * (sun * (0.28 + 0.25 * max(mu, 0.0)) * fvis + scene.sky_color.rgb * 0.55 + flocal * 0.25 + 0.02);
        a = clamp(a * (surf ? 0.85 : 0.70) * inten, 0.0, 1.0);
        outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
    } else if (kind == 14) {
        // A WATERFALL'S SHEET (water_spray.cpp water_fall_curtains, 2026-11-29 rebuilt): the falling water itself,
        // thrown off its lip at v0 = 2 m/s. vTint = (seconds since the lip - 0 on the roll-over, metres across,
        // 3 + 0.9 x the flow's angle / 2 pi), uv = (metres to the nearer side, -0.3 .. 0 the roll-over on the water, 0..1 down).
        //  - the normal from the throw's curve: along it (v0 dir, -g t), across it the flow's side - smooth over
        //    the triangles, turned to the eye (the sheet is seen from both sides);
        //  - the pattern in the time since the lip (falling_water.glsl);
        //  - glassy green water for the first ~0.15 s over the lip, torn to white froth below; solid, ragged at
        //    its sides, rolling in over the water above the lip, sinking softly into the pool.
        bool  small = vTint.z >= 4.0;                    // (a step under 1.2 m: wc::sheet, tint.z = 4 + ..)
        float v0 = small ? 1.4 : 2.0;
        float tt = vTint.x, t = max(tt, 0.0), lat = vTint.y;      // (tt < 0 on the bend before the lip: the strands' clock, which keeps running there)
        float ang = (vTint.z - (small ? 4.0 : 3.0)) / 0.9 * 6.2831853;
        vec3  D = vec3(cos(ang), 0.0, sin(ang)), S = vec3(-D.z, 0.0, D.x);
        vec3  T = normalize(D * v0 + vec3(0.0, -9.81 * t, 0.0));
        vec3  N = normalize(cross(S, T));
        vec3  V = normalize(scene.camera_pos.xyz - vWorld);
        float px = distance(scene.camera_pos.xyz, vWorld) * 2.0 * scene.viewport.w;
        // THE PATTERN (2026-12-25): falling_water.glsl, the chutes' too - clumps and rags of water, no threads.
        FallWater fw = fall_water(lat, tt, time, v0 + 9.81 * t, px);
        float flow = fall_flow(lat, ang * 3.0, time);
        vec2  look = fall_look(fw, flow, small ? 2.0 * t : t);
        // (torn to air: 0 on the lip, 1 a seventh of a second down - the clumps first, a tongue later than a veil)
        float air = smoothstep(small ? 0.06 : 0.0, small ? 0.34 : mix(0.14, 0.30, flow), t + (fw.body - 0.45) * 0.16);
        // (glassy water shines by its slopes; white water scatters the light in itself: lit by them as well, the whole fall was satin)
        // (turned to the eye as the sheet is, before its strands bend it: seen flat along the bend a strand's side turned away and
        //  was flipped over whole - dark slits with hard edges in the clear water, 2026-12-31)
        // (which side of it is seen, going over from one to the other: it is thin white water, lit nearly as much from behind. Turned over
        //  whole along the line where it is seen edge-on, the far end of a low step was a dark grey plate, 2026-12-31)
        float turned = dot(N, V) < 0.0 ? -1.0 : 1.0, front = smoothstep(-0.35, 0.35, dot(N, V));
        N *= turned;
        N = normalize(N + (T * clamp(fw.slope.y * 0.10, -0.5, 0.5) - S * clamp(fw.slope.x * 0.35, -0.6, 0.6)) * mix(1.0, 0.25, air));
        N = normalize(N + V * max(0.08 - dot(N, V), 0.0));
        float white = air * mix(0.45, 1.0, look.x);
        // (solid on the bend - the clear water there showed what lies under it - and rags of water with air between below)
        // (a low step's is whole all the way: it falls too short to tear. Its thin places are clear water, `white`; as holes they showed the
        //  pool behind it, dark corners that came and went - 2026-12-31)
        float a = mix(1.0, look.x, small ? 0.08 : smoothstep(0.02, 0.20, t));
        a *= fall_edge(vUv.x, t, fw.body, lat, time - tt);      // (vUv.x: metres to the sheet's nearer side)
        // (rolling in over the water - v = -0.1 per metre before the lip: fading in from 3 m, slowly at first, solid from
        //  0.6 m before it, the clumps ahead of the rest)
        { float fi = smoothstep(-0.3, -0.06, vUv.y + (fw.body - 0.45) * 0.10); a *= fi * fi; }
        {
            float zs = dz_std(texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r);
            float d_scene = 0.05 / max(1.0 - zs, 1e-7), d_here = 0.05 / max(1.0 - dz_std(gl_FragCoord.z), 1e-7);
            a *= mix(1.0, smoothstep(0.0, 0.25, d_scene - d_here), smoothstep(0.55, 0.85, vUv.y));      // (sinking into the pool only: higher up a rock just behind the sheet showed through it)
        }
        vec3  L = normalize(scene.sun_direction.xyz);
        float fvis; vec3 flocal;
        fxf_light(vWorld, -V, fvis, flocal);
        vec3  sun = scene.sun_color.rgb * scene.sun_color.a * fvis;
        float NL = dot(N, L) * turned;      // (over 0: the sun is on its outer side)
        float sunny = max(NL, 0.0) * mix(0.80, 1.0, front) + max(-NL, 0.0) * (1.0 - front);
        // the froth: as the water's own foam is lit (terrain_rm_main_water.glsl), a little sun through it from behind
        vec3  froth = mix(vec3(0.70, 0.75, 0.78), vec3(0.92, 0.94, 0.96), white) *
                      (sun * (sunny * 0.85 + 0.12) * 0.62 + scene.sky_color.rgb * 0.45 * (0.65 + 0.35 * min(abs(N.y), 1.0)) + flocal * 0.3);
        froth += sun * 0.10 * mix(max(NL, 0.0), max(-NL, 0.0), front) * pow(max(dot(-V, L), 0.0), 4.0);
        // the glassy water over the lip: its dark green body and the sky in it
        float NV = clamp(dot(N, V), 0.0, 1.0);
        float F = 0.04 + 0.96 * pow(1.0 - NV, 5.0);
        // (2026-11-29: it was a mirror here - Fresnel sky and a sharp sun - and where the sheet folds over a stone its
        //  normal turns edge-on to the eye and the mirror went chrome. Now lit as the froth is, a dark green body with
        //  only a little sky in it: no angle makes it a mirror.)
        vec3  glass = vec3(0.16, 0.27, 0.25) * (sun * (sunny * 0.85 + 0.12) * 0.62 + scene.sky_color.rgb * 0.45 + flocal * 0.3)
                    + min(F, 0.25) * scene.sky_color.rgb * 0.3;
        // (the glassy water on the bend streams too: lighter where it is thick, a little froth in it already)
        glass *= 0.75 + 0.55 * smoothstep(0.25, 0.65, fw.body);
        glass += froth * 0.30 * smoothstep(0.52, 0.80, fw.body);
        vec3  lit = mix(glass, froth * mix(1.0, look.y * 1.12, air), clamp(white, 0.0, 1.0));
        a = clamp(a * inten, 0.0, 1.0);
        outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
        // (debug view VIBE_RM_SKIP=268435456: the sheet solid, red on the bend, green to blue down the fall)
        if ((int(scene.globe_info.w) & 268435456) != 0)
            outColor = vec4(vUv.y < 0.0 ? vec3(1.0, 0.0, 0.0) : mix(vec3(0.0, 1.0, 0.0), vec3(0.0, 0.0, 1.0), vUv.y), 1.0);
    } else if (kind == 6) {
        // Match the projected tread, including the lateral smear in tint.x.
        float side = abs(vUv.y);
        float detail = smoothstep(1.3, 5., 1. / max(.001, fwidth(vUv.y)));
        float grain = vnoise(vec3(vWorld.x * 17., vUv.y * 11., vWorld.z * 17.));
        float streak = vnoise(vec3(vWorld.x * 1.7, vUv.y * 7., vWorld.z * 1.7));
        float density = vUv.x * tyre_edge(side, detail, grain) * tyre_ribs(side, detail, vTint.x);
        density *= .70 + .60 * streak + detail * .56 * (grain - .5);
        float a = 1. - exp2(-1.81 * density * inten);
        outColor = vec4(vec3(0.010, 0.010, 0.011) * a, a);
    } else if (kind == 4) {

        // Water droplet streak: a bright bead (droplets act as tiny lenses:
        // they show the sky and a sun glint), soft across, tapering back.
        float a = vUv.x * exp(-vUv.y * vUv.y * 3.5);
        vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
        vec3 lit = sun * 0.30 + scene.sky_color.rgb * 0.55 + 0.02;
        a = clamp(a * inten, 0.0, 1.0) * 0.8;
        outColor = vec4(lit * a, a);
    } else if (kind == 5) {
        // Spray mist puff (uv in [-1,1]^2): soft ball eroded by noise so the
        // edge is ragged; forward-scattering white, lit by sun + sky.
        float r2 = dot(vUv, vUv);
        if (r2 > 1.0) discard;
        vec3  q = vWorld * 2.6 + vec3(vTint.z, -time * 1.3, vTint.z * 0.37);
        float n = vnoise(q) * 0.6 + vnoise(q * 2.9) * 0.4;
        float a = vTint.x * exp(-r2 * 2.4) * smoothstep(0.15, 0.7, n + 0.55 * (1.0 - r2));
        a *= 1.0 - smoothstep(0.7, 1.0, r2);
        vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
        float fvis; vec3 flocal;
        fxf_light(vWorld, normalize(vWorld - scene.camera_pos.xyz), fvis, flocal);
        vec3 lit = vec3(0.95, 0.97, 1.0) * (sun * 0.20 * fvis + scene.sky_color.rgb * 0.42 + 0.02 + flocal * 0.2) * vTint.y;
        a = clamp(a * inten, 0.0, 1.0);
        outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
    } else if (kind == 8) {
        // Spray mist over a fall, a rock, a breaking crest (water_spray.cpp; uv in [-1,1]^2, tint =
        // alpha, brightness, seed): a soft thin sheet of droplets. It scatters the sun forward -
        // looking toward the sun through it, it glows (a Henyey-Greenstein lobe, g 0.6, with a
        // little back-scatter) - and the sky's light all round.
        float r2 = dot(vUv, vUv);
        if (r2 > 1.0) discard;
        vec3  q = vWorld * 1.7 + vec3(vTint.z, -time * 0.9, vTint.z * 0.61);
        float n = vnoise(q) * 0.55 + vnoise(q * 2.7) * 0.30 + vnoise(q * 6.3) * 0.15;
        float a = vTint.x * exp(-r2 * 2.0) * smoothstep(0.25, 0.75, n + 0.45 * (1.0 - r2));
        a *= 1.0 - smoothstep(0.75, 1.0, r2);
        vec3  rdv = normalize(vWorld - scene.camera_pos.xyz);
        float mu = dot(rdv, normalize(scene.sun_direction.xyz));
        float g = 0.6;
        float hg = (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * mu, 1.5) * 0.25 + 0.12;
        float fvis; vec3 flocal;
        fxf_light(vWorld, rdv, fvis, flocal);
        vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
        vec3 lit = vec3(0.96, 0.98, 1.0) * (sun * hg * fvis + scene.sky_color.rgb * 0.40 + flocal * 0.2) * vTint.y;
        a = clamp(a * inten, 0.0, 1.0);
        outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
    } else if (kind == 7) {
        // Blood (npc_hits.cpp, drawn by fx.cpp; uv in [-1,1]^2). vTint.y says what it is: 0.5 a thin red
        // mist; 1 a flying droplet; 2 .. 9 a splat or pool lying on what it hit (2 + its stretch);
        // >= 10 the trail of a splat that ran down a wall (10 + length / width). vTint.x alpha, z seed
        // (+ how dry it is, in the fraction, for what lies).
        // 2026-12-01 ("low res ... like a fluid"): the droplets are lit spheres and what lies is a wet
        // liquid surface - its thickness as a bump (a meniscus round the edge), the sun's highlight and
        // the sky's reflection in it while it is wet, drying dull - instead of flat-shaded discs.
        vec3  V = normalize(scene.camera_pos.xyz - vWorld);
        vec3  L = normalize(scene.sun_direction.xyz);
        float fvis; vec3 flocal;
        fxf_light(vWorld, -V, fvis, flocal);
        vec3  sun = scene.sun_color.rgb * scene.sun_color.a;
        vec3  sunv = sun * fvis;
        // (the quad's own frame in the world from the screen derivatives: dP/du, dP/dv)
        vec3  dpx = dFdx(vWorld), dpy = dFdy(vWorld);
        vec2  dux = dFdx(vUv), duy = dFdy(vUv);
        float det = dux.x * duy.y - duy.x * dux.y;
        vec3  Tu = (dpx * duy.y - dpy * dux.y) / (abs(det) > 1e-12 ? det : 1e-12);
        vec3  Tv = (dpy * dux.x - dpx * duy.x) / (abs(det) > 1e-12 ? det : 1e-12);
        // the wet surface's light: a little diffuse body colour, a sharp sun highlight, the sky at grazing angles
        #define BLOOD_SHADE(N_, alb_, wet_) { \
            vec3  H_ = normalize(L + V); \
            float NL_ = max(dot(N_, L), 0.0), NV_ = clamp(dot(N_, V), 0.0, 1.0); \
            float F_ = 0.03 + 0.97 * pow(1.0 - NV_, 5.0); \
            float sp_ = pow(max(dot(N_, H_), 0.0), mix(24.0, 600.0, wet_)) * mix(0.2, 14.0, wet_); \
            lit = alb_ * (sunv * (NL_ * 0.75 + 0.08) + scene.sky_color.rgb * 0.40 + flocal * 0.6 + 0.02) \
                + (sunv * sp_ * NL_ + scene.sky_color.rgb * F_ * 0.55 + flocal * F_ * 0.3) * wet_; }
        vec3 lit = vec3(0.0);
        if (vTint.y >= 2.0) {
            float seed = floor(vTint.z), dry = fract(vTint.z);
            vec2  p = vUv;
            float m, rim = 0.0, n;
            if (vTint.y >= 10.0) {
                // A TRAIL down a wall: a thin line, wavering, a bead where it stopped (+u)
                float k = vTint.y - 10.0;                       // (half length / half width)
                float uw = p.x * k;                             // (along, in widths; 0 at the middle)
                n = vnoise(vec3(uw * 0.35, seed, 1.0));
                float endw = k - 1.0;                           // (the bead's middle, in widths)
                float w = (0.45 + 0.25 * n) * (0.75 + 0.25 * smoothstep(-k, endw, uw));
                float line = (uw < endw) ? 1.0 - smoothstep(w * 0.7, w, abs(p.y + (n - 0.5) * 0.25)) : 0.0;
                float bead = 1.0 - smoothstep(0.75, 0.98, length(vec2(uw - endw, p.y)));
                m = max(line, bead);
                rim = 1.0 - smoothstep(0.2, 0.6, m);
            } else {
                // A SPLAT (2026-11-28, "more realistic blood spatters"): the quad is drawn out along the
                // way the drop was going (fx.cpp: y = 2 + that stretch). A slanting drop leaves a
                // teardrop - the round body where it struck, a tail that tapers the way it went (+u) -
                // and droplets thrown round it; a straight one a round splash with a crown of droplets.
                float stretch = vTint.y - 2.0;
                float tail_k = smoothstep(1.3, 2.6, stretch);
                n = vnoise(vec3(p * 3.1, seed)) * 0.6 + vnoise(vec3(p * 8.3, seed + 3.0)) * 0.4;
                float fine = vnoise(vec3(p * 23.0, seed + 7.0));
                vec2  q = p - vec2(-0.28 * tail_k, 0.0);
                float br = length(q) / 0.6 + (n - 0.5) * 0.35 + (fine - 0.5) * 0.05;     // (the body: 1 at its edge)
                float aa = max(fwidth(br), 1e-4);
                float body = 1.0 - smoothstep(1.0 - aa * 1.5, 1.0, br);
                float w = 0.30 * clamp(1.0 - (p.x + 0.05) / 0.95, 0.0, 1.0) * tail_k;
                float ty = abs(p.y + (n - 0.5) * 0.06);
                float tail = p.x > -0.1 ? 1.0 - smoothstep(w - max(fwidth(ty), 1e-4) * 1.5, w, ty) : 0.0;
                // the droplets: in a 6 x 6 grid over the quad, one in a cell now and then, outside the body
                vec2  gc = floor((p * 0.5 + 0.5) * 6.0);
                float hh = fract(sin(dot(gc + seed, vec2(12.9898, 78.233))) * 43758.5453);
                vec2  cc = (gc + 0.25 + 0.5 * vec2(fract(hh * 7.1), fract(hh * 13.7))) / 6.0 * 2.0 - 1.0;
                float sr = 0.025 + 0.05 * fract(hh * 31.3);
                float ds = length(p - cc);
                float sat = (hh < 0.30 && br > 1.05) ? 1.0 - smoothstep(sr - max(fwidth(ds), 1e-4) * 1.5, sr, ds) : 0.0;
                m = max(max(body, tail), sat);
                rim = smoothstep(0.65, 0.97, br) * body;
            }
            // the surface: the plane, bent by the liquid's thickness (a bead's height ~6 % of its
            // radius in the middle, falling to nothing at the edge: the meniscus catches the light)
            vec3  Np = normalize(cross(dpx, dpy));
            if (dot(Np, V) < 0.0) Np = -Np;
            float wet = 1.0 - smoothstep(0.05, 0.9, dry);
            float hw = (m * m * (3.0 - 2.0 * m)) * 0.06 * min(length(Tu), length(Tv)) * (0.3 + 0.7 * wet);
            vec3  R1 = cross(dpy, Np), R2 = cross(Np, dpx);
            float dd = dot(dpx, R1);
            vec3  sg = sign(dd) * (dFdx(hw) * R1 + dFdy(hw) * R2);
            vec3  N = normalize(abs(dd) * Np - sg);
            if (m < 0.01) discard;                              // (after the derivatives: they need the whole pixel quad)
            vec3  fresh = vec3(0.165, 0.006, 0.005), dried = vec3(0.10, 0.022, 0.016);
            vec3  alb = mix(fresh, dried, smoothstep(0.0, 1.0, dry)) * (1.0 - 0.45 * rim) * (0.85 + 0.3 * n);
            BLOOD_SHADE(N, alb, wet)
            float a = clamp(vTint.x * m * inten, 0.0, 1.0);
            outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
        } else if (vTint.y > 1.25) {
            vec3 N = normalize(cross(dpx,dpy));
            if (dot(N,V) < 0.0) N = -N;
            float seed = fract(vTint.z * 1.618);
            vec3 alb = mix(vec3(0.055,0.006,0.005),vec3(0.28,0.045,0.024),seed);
            if (seed > 0.88) alb = mix(vec3(0.33,0.26,0.19),vec3(0.20,0.02,0.015),smoothstep(0.35,0.75,vnoise(vWorld*160.0+vTint.z)));      // (a splinter of bone, bloodied)
            else if (seed > 0.76) alb = vec3(0.21,0.075,0.055);
            BLOOD_SHADE(N, alb, 0.42)
            float a = clamp(inten * vTint.x,0.0,1.0);
            outColor = vec4(fxf_fog(lit*a,a,distance(vWorld,scene.camera_pos.xyz)),a);
        } else if (vTint.y > 0.75) {
            // A DROPLET: a sphere (an ellipsoid when drawn out along its motion), its normal from where on the
            // quad this is; red light through it from the sun behind; a sharp edge, smoothed over one pixel.
            float r2 = dot(vUv, vUv);
            float r = sqrt(r2);
            float aa = max(fwidth(r), 1e-4);
            if (r > 1.0 + aa) discard;
            vec3  nu = normalize(Tu), nv = normalize(Tv);
            vec3  N = normalize(vUv.x * nu + vUv.y * nv + sqrt(max(1.0 - r2, 0.0)) * V);
            vec3  alb = vec3(0.26, 0.006, 0.005);
            BLOOD_SHADE(N, alb, 0.48)
            lit += sunv * vec3(0.55, 0.03, 0.02) * pow(max(dot(-V, L), 0.0), 6.0) * (1.0 - r2);      // (the sun through it)
            float a = clamp(vTint.x * (1.0 - smoothstep(1.0 - aa, 1.0 + aa, r)) * inten, 0.0, 1.0);
            outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
        } else {
            // the mist: a soft disc with a ragged edge
            float r2 = dot(vUv, vUv);
            if (r2 > 1.0) discard;
            // (torn into wisps: until 2026-12-22 it was a disc with a frayed rim, and read as a red ball)
            float n = vnoise(vec3(vUv * 2.1, vTint.z)) * 0.45 + vnoise(vec3(vUv * 5.3, vTint.z + 3.0)) * 0.33 + vnoise(vec3(vUv * 12.7, vTint.z + 9.0)) * 0.22;
            float dens = clamp((1.0 - r2) * 0.85 + (n - 0.62) * 4.2, 0.0, 1.0) * smoothstep(1.0, 0.72, r2);
            float a = vTint.x * dens;
            lit = vec3(0.20, 0.006, 0.005) * (sunv * 0.55 + scene.sky_color.rgb * 0.45 + flocal * 0.5 + 0.03);
            a = clamp(a * inten, 0.0, 1.0);
            outColor = vec4(fxf_fog(lit * a, a, distance(vWorld, scene.camera_pos.xyz)), a);
        }
        #undef BLOOD_SHADE
    } else if (kind == 3) {
        // Cloth flag: flat normal from screen derivatives, two-sided
        // Lambert + sun shining THROUGH the cloth when back-lit (thin
        // fabric translucency) + sky fill. Procedural heraldry.
        vec3 Nf = normalize(cross(dFdx(vWorld), dFdy(vWorld)));
        vec3 V  = normalize(scene.camera_pos.xyz - vWorld);
        if (dot(Nf, V) < 0.0) Nf = -Nf;
        vec3 L  = normalize(scene.sun_direction.xyz);
        float ndl = dot(Nf, L);
        vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
        int design = int(vTint.x + 0.5);
        vec2 uv = vUv;
        vec3 base, accent;
        if (design == 0) { base = vec3(0.42, 0.03, 0.03); accent = vec3(0.85, 0.62, 0.12); }
        else             { base = vec3(0.04, 0.10, 0.36); accent = vec3(0.86, 0.84, 0.78); }
        vec3 alb = base;
        if (design == 4 || design == 5) {
            // Nine cells, reinforcement tapes over the load-bearing ribs,
            // double chevron and contrasting tips for orientation in a turn.
            float cell = uv.x * 9.0;
            float x = abs(uv.x*2.0 - 1.0);
            float v = uv.y - .51*x;
            float seam = min(fract(cell),1.0-fract(cell));
            float aa = max(fwidth(cell),.006);
            vec3 ink = vec3(.015,.043,.080), teal = vec3(.018,.28,.34);
            vec3 ivory = vec3(.91,.86,.72), orange = vec3(.97,.17,.029);
            alb = mix(ink,teal,smoothstep(.03,.06,v));
            alb = mix(alb,ivory,1.0-smoothstep(.053,.068,abs(v-.19)));
            alb = mix(alb,ink,smoothstep(.26,.28,v));
            alb = mix(alb,orange,1.0-smoothstep(.022,.035,abs(v-.33)));
            alb = mix(alb,orange,smoothstep(.766,.785,x));
            alb = mix(alb,ink,smoothstep(.94,.96,uv.y));
            alb *= (.82+.18*smoothstep(.0,.32,seam)) * (1.0-.36*(1.0-smoothstep(.005,.022+aa,seam)));
            // Ripstop reinforcement and two rows of stitching. Suppress
            // unresolved threads as soon as the fabric turns edge-on.
            vec2 thread=uv*vec2(180.,65.);
            vec2 footprint=fwidth(thread);
            vec2 crossing=abs(fract(thread+.5)-.5);
            vec2 weave=(1.-smoothstep(vec2(.02),vec2(.075)+footprint,crossing))*
                       (1.-smoothstep(vec2(.21),vec2(.65),footprint));
            alb*=1.-.104*max(weave.x,weave.y);
            float stitch=(1.-smoothstep(.004,.01+aa,abs(seam-.037)))*
                         (1.-smoothstep(.009,.058,aa))*(.6+.4*sin(uv.y*490.));
            alb=mix(alb,ivory,.34*stitch);
            // Pinched folds at the nose and brake hem follow the fabric UVs.
            float gather=exp(-uv.y*21.)+exp(-(1.-uv.y)*13.);
            alb*=1.+.097*gather*sin(cell*31.416+2.*sin(uv.y*23.))*(1.-smoothstep(.035,.12,aa));
            base = alb;
        } else if (design == 6) {
            alb = vec3(.009,.013,.018);
        } else if (design == 8 || design == 9) {
            alb = design == 9 ? vec3(.91,.15,.025) : vec3(.053,.047,.042);
        } else if (design == 7) {
            alb = vec3(.91,.15,.025);
        } else if (design == 2) {
            // Parachute canopy: alternating orange / off-white gores, darker
            // seams along the radial tapes and the hem (uv.x = gore, uv.y = crown->skirt).
            float gore = fract(uv.x * 8.0);
            alb = mix(vec3(0.80, 0.78, 0.72), vec3(0.85, 0.30, 0.05), step(0.5, gore));
            float seam = 1.0 - smoothstep(0.0, 0.035, min(fract(uv.x * 16.0), 1.0 - fract(uv.x * 16.0)));
            alb *= 1.0 - 0.35 * seam;
            alb *= 1.0 - 0.3 * smoothstep(0.94, 1.0, uv.y);
            alb *= 1.0 - 0.35 * (1.0 - smoothstep(0.0, 0.03, uv.y));      // vent band
            // Inside of the canopy (seen from below): shaded, cloth lit from behind.
            if (!gl_FrontFacing) alb *= 0.62;
            base = alb;
        } else if (design == 3) {
            alb = vec3(0.10, 0.09, 0.08);          // suspension line
        } else if (design == 0) {
            // Gold cross (Nordic offset) + fly-end swallowtail fringe.
            float cx = step(abs(uv.x - 0.36), 0.07), cy = step(abs(uv.y - 0.5), 0.09);
            alb = mix(alb, accent, max(cx, cy));
        } else {
            // Bend + diamond charge.
            float bend = step(abs((uv.x - uv.y * 1.6) + 0.3), 0.12);
            float dia  = step(abs(uv.x - 0.6) * 1.6 + abs(uv.y - 0.5), 0.22);
            alb = mix(alb, accent, max(bend, dia));
        }
        // Woven-fabric grain + soft dirt toward the fly end.
        float weave = 0.9 + 0.1 * sin(uv.x * 420.0) * sin(uv.y * 260.0);
        if (design < 4) alb *= weave * (design >= 2 ? 1.0 : mix(1.0, 0.8, uv.x * uv.x));
        vec3 lit = alb * (sun * max(ndl, 0.0) * 1.05 +
                          sun * max(-ndl, 0.0) * 0.45 * (0.6 + 0.4 * base) +   // translucency
                          scene.sky_color.rgb * 0.45 + 0.03);
        if (design==4 || design==5) {
            vec3 V=normalize(scene.camera_pos.xyz-vWorld);
            float rim=pow(clamp(1.-abs(dot(Nf,V)),0.,1.),3.);
            lit+=rim*(scene.sky_color.rgb*.082+sun*.048*max(ndl,0.));
        }
        float coverage = design == 8 || design == 9 ? .84*(1.0-smoothstep(.04,.52,abs(uv.x-.5))) : 1.0;
        outColor = vec4(lit*coverage, coverage);
    } else {
        // Radial flash billboard (uv in [-1,1]^2), additive.
        float r2 = dot(vUv, vUv);
        float f = (exp(-r2 * 5.0) + 0.35 * exp(-r2 * 1.4)) * (1.0 - smoothstep(0.55, 1.0, sqrt(r2)));
        outColor = vec4(vTint * f * inten, 0.0);
    }
}
