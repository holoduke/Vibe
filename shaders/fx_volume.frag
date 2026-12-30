#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
// Raymarched explosion volume (fireball / smoke column / ground dust).
//
// Technique (volumetric explosions as used in games, cf. Dunn,
// "Realistic Volumetric Explosions in Games", GPU Pro 6): a noise-
// displaced sphere density field, marched front-to-back with Beer-Lambert
// transmittance; fire emission from a blackbody temperature ramp, smoke
// lit by the sun with one self-shadow tap per step. Output is
// premultiplied (rgb, 1 - T) so it composites with ONE / 1-SRC_ALPHA.
//
// Push constants:
//   color      = centre.xyz, radius (m)
//   emissive   = age (s), kind (0 fire, 1 smoke, 2 dust, 3 steam, 4 ash), seed, density
//   tex_params = y-squash, heat (0..1), fade (0..1 opacity mult), scroll
//   prev_mvp   = inverse view-projection (scene depth reconstruction)

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vTint;
layout(location = 2) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 inv_vp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

#include "scene_ubo.glsl"

// Prepass depth copy (terrain + castle meshes): bounds the march so the
// fireball is cut by the ground instead of showing through it.
layout(set = 0, binding = 27) uniform sampler2D u_prepass_depth;
// Full scene depth (gun, props, dynamic objects included) - see descriptors.cpp.
layout(set = 0, binding = 29) uniform sampler2D u_scene_depth;
// Light and fog from the froxel fog volume (post_fx.cpp; the setting particle_fog_light).
#include "fx_fog.glsl"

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
float fbm(vec3 p, int oct, float tm) {
    float a = 0.5, s = 0.0, norm = 0.0;
    for (int i = 0; i < 5; ++i) {
        if (i >= oct) break;
        // Boiling: every octave drifts through the noise field over time,
        // finer octaves faster and in a different direction (octave
        // offsets below decorrelate them) -> the volume churns from the
        // inside instead of a texture sliding over a fixed blob.
        p += vec3(0.13, 0.31, -0.19) * tm * (0.35 + 0.45 * float(i));
        // Billow noise (|2n-1|): rounded puffs with creased gaps between
        // them - the cauliflower look of real fireball / smoke surfaces.
        s += a * (1.0 - abs(vnoise(p) * 2.0 - 1.0));
        norm += a;
        p = p * 2.07 + vec3(17.1, 3.7, 9.2);
        a *= 0.5;
    }
    return s / max(norm, 1e-4);
}

// Blackbody-ish ramp, t in 0..1 (~800 K .. ~3000 K): deep red -> orange
// -> yellow -> white, with radiance rising steeply (Stefan-Boltzmann-ish).
vec3 blackbody(float t) {
    t = clamp(t, 0.0, 1.0);
    vec3 c = mix(vec3(0.55, 0.04, 0.0), vec3(1.0, 0.32, 0.03), smoothstep(0.0, 0.4, t));
    c = mix(c, vec3(1.0, 0.72, 0.25), smoothstep(0.35, 0.75, t));
    c = mix(c, vec3(1.0, 0.95, 0.85), smoothstep(0.75, 1.0, t));
    return c * (t * t * t * 38.0 + t * 1.5);
}

int   g_kind;
float g_age, g_seed, g_scroll;

// THE ASH COLUMN's density: sharper edges and deeper creases than steam's, and from near by (g_fine) two octaves more and a surface one can see.
// After each octave it is known how much the rest can still add: most points are empty or solid by the second one, and the others are left out.
float g_fine = 0.0;
float ash(vec3 p, int oct, float tm, float base) {
    float lo = 0.08 + 0.16 * g_fine, hi = 0.94 - 0.30 * g_fine;
    if (base <= lo) return 0.0;
    int n = min(oct, g_fine > 0.0 ? 5 : 3);
    float whole = n < 3 ? 0.75 : 0.875 + (n > 3 ? 0.09375 * g_fine : 0.0), a = 0.5, s = 0.0, left = whole;
    for (int i = 0; i < n; ++i) {
        if (i == 3) a *= g_fine;
        p += vec3(0.13, 0.31, -0.19) * tm * (0.35 + 0.45 * float(i));
        s += a * (1.0 - abs(vnoise(p) * 2.0 - 1.0));
        left -= a;
        if (base - 2.05 * (whole - s - left) / whole <= lo) return 0.0;
        if (base - 2.05 * (whole - s) / whole >= hi) return 1.0;
        p = p * 2.07 + vec3(17.1, 3.7, 9.2);
        a *= 0.5;
    }
    return smoothstep(lo, hi, base - 2.05 * (whole - s) / whole);
}

// Density in unit-sphere space u (|u| = 1 at the volume radius).
float density(vec3 u, int oct) {
    float r = length(u);
    if (r > 1.0) return 0.0;
    // STEAM (kind 3, the power station): no carved ball - the density falls off softly from the middle to the rim
    // and the billows only ruffle it, so a column of overlapping volumes reads as one body with soft edges. Cheap:
    // no domain warp, and the caller asks for three octaves (a tower's fourteen volumes overlap on the screen).
    if (g_kind == 4) return ash(u * 2.9 + vec3(g_seed, g_seed * 0.7, -g_seed), oct, g_scroll, (1.0 - r) * 2.65 + 0.19);
    if (g_kind >= 3) {
        float ns = fbm(u * 2.9 + vec3(g_seed, g_seed * 0.7, -g_seed), min(oct, 3), g_scroll);
        return 0.8 * smoothstep(0.0, 1.0, (1.0 - r) * 2.4 - (1.0 - ns) * 1.5 + 0.25);
    }
    float freq = (g_kind == 0) ? 3.4 : (g_kind == 1 ? 2.8 : 3.6);
    vec3 q = u * freq + vec3(g_seed, g_seed * 0.7, -g_seed);
    // Coherent expansion: as the puff grows, features grow with it (sample
    // space shrinks slowly) so billows roll outward rather than shimmer.
    q *= 1.0 / (1.0 + 0.04 * g_scroll);
    // Domain warp: bends the puffs so they don't sit on a grid.
    // Time-varying domain warp: the big swirls themselves evolve.
    vec3 wq = q * 0.5 + vec3(0.0, 0.0, g_scroll * 0.22);
    q += (vec3(vnoise(wq + 3.1), vnoise(wq + 7.7), vnoise(wq + 1.3)) - 0.5) * 1.8;
    float n = fbm(q, oct, g_scroll);
    // Puffy edge: the billow field carves the sphere boundary so the
    // silhouette is lumpy, not a ball.
    float edge = (g_kind == 2) ? 1.9 : 2.3;
    // Old smoke frays: the noise eats deeper into the volume with age.
    if (g_kind == 1) edge += 0.6 + clamp(g_age * 0.12, 0.0, 1.2);   // ragged from birth, frays further
    float d = (1.0 - r) * 3.0 - (1.0 - n) * edge + 0.55;
    // Dust is a ring (torus-ish): thin out the middle, it's pushed outward.
    if (g_kind == 2) d -= (1.0 - smoothstep(0.2, 0.7, length(u.xz))) * 3.2;
    return smoothstep(0.0, 0.28, d);
}

void main() {
    vec3  C   = pc.color.xyz;
    float Rad = pc.color.w;
    g_age   = pc.emissive.x;
    g_kind  = int(pc.emissive.y + 0.5);
    g_seed  = pc.emissive.z;
    float dens_scale = pc.emissive.w;
    float squash = pc.tex_params.x;
    float heat   = pc.tex_params.y;
    float fade   = pc.tex_params.z;
    g_scroll     = pc.tex_params.w;

    vec3 ro = scene.camera_pos.xyz;
    vec3 rd = normalize(vWorld - ro);
    vec3 S  = vec3(Rad, Rad * squash, Rad);
    // Ray in unit-sphere space (t stays world distance along rd).
    vec3 o = (ro - C) / S;
    vec3 d = rd / S;
    float a = dot(d, d), b = dot(o, d), c = dot(o, o) - 1.0;
    float disc = b * b - a * c;
    if (disc <= 0.0) discard;
    float sq = sqrt(disc);
    float t0 = max((-b - sq) / a, 0.0);
    float t1 = (-b + sq) / a;
    // Clip against the full opaque scene (the prepass copy lacked the gun,
    // props and dynamic objects: smoke painted over them from inside).
    vec2  suv = gl_FragCoord.xy * scene.viewport.zw;
    float z_buf = texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r;
    if (dz_std(z_buf) < 0.9999999) {
        vec4 wp = pc.inv_vp * vec4(suv * 2.0 - 1.0, z_buf, 1.0);
        float ts = distance(wp.xyz / wp.w, ro);
        t1 = min(t1, ts);
    }
    if (t1 <= t0) discard;

    // Lighting terms.
    vec3  L    = normalize(scene.sun_direction.xyz);
    vec3  Lu   = normalize(L / S) ;           // sun dir in unit space (approx)
    vec3  sun  = scene.sun_color.rgb * scene.sun_color.a;
    // The fog volume's light at the middle of the volume: the sun's visibility there (in the
    // shade of a building or a wood the smoke goes dark) and the lamps' light (fx_fog.glsl).
    float fvis; vec3 flocal;
    fxf_light(ro + rd * (0.5 * (t0 + t1)), rd, fvis, flocal);
    if (g_kind < 3) sun *= fvis;
    vec3  sky  = scene.sky_color.rgb;
    vec3  albedo = (g_kind == 4) ? vec3(.34,.305,.282)           // ash
                 : (g_kind == 3) ? vec3(0.93, 0.94, 0.95)       // steam (the power station's cooling towers: places/power_station.cpp)
                 : (g_kind == 2) ? vec3(0.55, 0.47, 0.36)       // dust
                 : (g_kind == 1) ? vec3(0.24, 0.225, 0.21)       // soot smoke
                 :                 vec3(0.22, 0.18, 0.16);      // fireball soot
    // Forward-scattering phase (Henyey-Greenstein g = 0.35): smoke glows
    // when back-lit by the sun.
    float mu = dot(rd, L);
    float g = 0.35;
    float hg = (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * mu, 1.5) * 0.25;

    // (steam: 14 steps - its density is smooth, and the step's jitter is taken up by the temporal resolve;
    //  measured at the gate looking up at both columns: 3.3 ms of the fx pass with 40 steps and the smoke's density)
    //  The ash column from near by, within some six of a volume's radii: more steps and the finest billows (the crater's floor and rim))
    int N = (g_kind >= 3) ? 14 : 40;
    if (g_kind == 4) { g_fine = Rad > 8.0 ? 1.0 - smoothstep(3.5, 7.0, length(ro - C) / Rad) : 0.0; N += int(6.0 * g_fine); }
    float span = t1 - t0;
    float dt = span / float(N);
    // Interleaved-gradient-noise jitter, frame-stable: a per-frame offset
    // made drifting smoke shimmer under TAA history rejection.
    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy +
                       vec2(0.0), vec2(0.06711056, 0.00583715))));
    // On the ash column, neighbouring rays cross the same long billow.
    // Keep samples near the midpoint to avoid a visible screen-space grain.
    float t = t0 + dt * (g_kind == 4 ? mix(.5,ign,.22) : ign);
    float T = 1.0;
    vec3  acc = vec3(0.0);
    // Extinction per metre at density 1, scaled so a volume reads solid
    // at its core but wispy at the edges regardless of its size.
    float sigma = dens_scale * 6.0 / Rad;
    for (int i = 0; i < N; ++i) {
        if (t > t1 || T < (g_kind == 4 ? 0.03 : 0.01)) break;
        vec3 p = ro + rd * t;
        vec3 u = (p - C) / S;
        float rho = density(u, 5);
        if (rho > 0.002) {
            // Self-shadow toward the sun: one coarse density tap.
            // Two taps toward the sun -> defined billows (lit tops, dark
            // creases); "powder" darkens thin sunward edges (Schneider 2015).
            float rs = (g_kind >= 3) ? 2.0 * density(u + Lu * 0.3, 2) : density(u + Lu * 0.16, 2) + density(u + Lu * 0.42, 2);
            float sh = exp(-rs * 2.4);
            float powder = 1.0 - exp(-rho * 5.0);
            float skyw = 0.28 + 0.4 * clamp(u.y * 0.5 + 0.5, 0.0, 1.0);
            if (g_kind == 3) { sh = 0.40 + 0.60 * sh; powder = 0.70 + 0.30 * powder; skyw += 0.22; }      // (steam: white water drops scatter the light on through it - its shaded side is pale grey, not soot)
            // (steam, 2026-12-25, the owner: "smoke of nuclear power center is suddently super white": light goes through a thick white
            //  cloud many times over and comes out much the same every way; the smoke's phase made it 2.2 times as bright toward the sun)
            float ph = (g_kind == 3) ? 0.82 + hg * 0.45 : 0.7 + hg * 2.0;
            vec3 lit = albedo * (sun * (sh * mix(0.55, 1.0, powder) * ph) +
                                 sky * skyw + 0.015 + flocal);
            // (steam at night: only what the dark sky gives - g_age carries how much it is night for kind 3)
            //  Its billows show as light: the denser middle of a billow a little brighter than its thin rim.
            if (g_kind == 3) lit *= (0.64 + 0.2 * smoothstep(0.1, 0.7, rho)) * mix(1.0, 0.32, clamp(g_age, 0.0, 1.0));      // (0.64: at the smoke's own strength a sunlit white cloud is far over the picture's white - the local tone mapping then presses the whole column to one flat grey)
            // ... and never past the picture's white: a noon sun is some three times the evening's, and its billows went flat.
            if (g_kind == 3) { float l = dot(lit, vec3(0.2126, 0.7152, 0.0722)), top = 1.9; lit *= top * (1.0 - exp(-l / top)) / max(l, 1e-4); }
            vec3 emit = vec3(0.0);
            if (g_kind >= 3) {
                if (g_kind == 4) lit *= mix(.86,.24,clamp(g_age,0.,1.));
                // Reflected vent light is strongest on the underside.
                // Cooling-tower steam supplies zero incident heat.
                emit=vec3(1.,.165,.025)*heat*(1.-smoothstep(-.82,.78,u.y));
            } else if (heat > 0.001) {
                // Hotter toward the core; billow tops cool first.
                float core = clamp(1.0 - length(u) * 1.05 + rho * 0.6, 0.0, 1.0);
                float temp = heat * core * (0.75 + 0.5 * vnoise(u * 5.0 + g_age * 2.0));
                emit = blackbody(temp);
            }
            float ext = rho * sigma * dt;
            float Ts  = exp(-ext);
            acc += T * (1.0 - Ts) * (lit + emit);
            T *= Ts;
        }
        t += dt;
    }
    float alpha = (1.0 - T) * fade;
    // (its own fog, not that of the surface behind it: fx_fog.glsl)
    // (steam: NOT the fog volume's fog. That volume is made for what stands in it near the ground; asked about a cloud
    //  150 - 600 m up it answered with a long path of haze - the whole column came out one flat grey-brown whatever its
    //  light was (2026-12-07: brightening the steam changed only its foot). Its own distance haze instead: toward the
    //  sky's colour over some kilometres, as far land goes.)
    // (under a closed deck its light is the deck's: it stood white as at noon before a dark rain sky, 2026-12-27)
    if (g_kind >= 3) {
        float under = mix(1.0, 0.40, smoothstep(0.80, 1.0, scene.sky_sh[3].a));
        float hz = 1.0 - exp(-0.5 * (t0 + t1) / 9000.0);
        outColor = vec4(mix(acc * fade, scene.sky_color.rgb * (0.9 * alpha), hz) * under, alpha);
        // (and what the weather puts in the air over a clear day's hides it, as it does the land it stands on: ground_haze.glsl's
        //  measure - in fog and rain the towers were gone and their steam stood there)
        float far = 0.5 * (t0 + t1);
        outColor *= exp(-(min(far, 1500.0) + 0.3 * max(far - 1500.0, 0.0)) * 0.0002 * (clamp(scene.atmo_params.z, 1.0, 40.0) - 1.0));
        return;
    }
    outColor = vec4(fxf_fog(acc * fade, alpha, 0.5 * (t0 + t1)), alpha);
}
