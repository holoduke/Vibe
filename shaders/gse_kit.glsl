// THE EQUIPMENT KIT'S MATERIALS ON MESHES (2026-12-04; cube.frag, after metal_finish.glsl): the launch
// site's instruments and fittings (tools/rocket/gse_kit.py). A mesh part asks for one by its texture
// index (rocket.cpp kMats):
//   -26  THE ATLAS (vk_engine/kit_atlas.cpp: scene set binding 68, a 2D array of its own - not one of
//        the scene's texture slots): the part's uv is the place in the atlas. Colour, a normal map
//        (the frame comes from the uv's screen derivatives - no tangents in the vertex format),
//        roughness, metal, occlusion. Dial faces, nameplates, tags, a flange's bolt circle, weld beads.
//   -27  PAINTED STEEL, from the place in the world (no texture): the part's tint as the paint; chips
//        down to primer and rust, the rain's run-off down upright faces, dust on what faces up, grime
//        on what faces down. Valve bodies, handwheels, actuators, supports.
//   -28  ZINC-PLATED FASTENERS: a metal, a little white bloom, rust in specks. Bolts, nuts, washers, U-bolts.
//   -29  CAST STEEL under paint: the sand's grain in the light, matt. Valve bodies' castings, gland followers.
// Out: the colour and the normal in place; g_kit_rm (roughness, metal) for the G-buffer where x >= 0.
#ifndef VIBE_GSE_KIT_GLSL
#define VIBE_GSE_KIT_GLSL

layout(set = 0, binding = 68) uniform sampler2DArray u_kit;

// -68 cut turf, -69 acrylic court, -70 maple. These three share two more layers.
bool kit_sport(int i) { return i <= -68 && i >= -70; }
bool kit_any(int i) { return (i <= -26 && i >= -29) || kit_sport(i); }

vec2 g_kit_rm = vec2(-1.0);

// (a noise in space out of two flat ones: no 3D lookup, no stretch along an axis)
float kit_n3(vec3 p) {
    return 0.5 * mf_noise(p.xy + p.z * vec2(0.37, 0.61)) + 0.5 * mf_noise(p.yz * 1.07 + p.x * vec2(0.53, 0.29) + 7.3);
}

void kit_surface(int idx, vec3 wp, vec2 uv, inout vec3 N, inout vec3 albedo) {
    if (idx == -26 || kit_sport(idx)) {
        vec4 c, n;
        if (idx == -26) {
            c = texture(u_kit, vec3(uv, 0.0));
            n = texture(u_kit, vec3(uv, 1.0));
        } else {
            vec4 base = idx == -68 ? vec4(.30,.49,.21,.9) :
                        idx == -69 ? vec4(.81,.81,.81,.79) : vec4(.78,.60,.39,.33);
            if (textureSize(u_kit, 0).z < 4) {
                albedo *= pow(base.rgb, vec3(2.2));
                g_kit_rm = vec2(base.a, 0);
                return;
            }
            // Repeat within one padded cell. Take derivatives before wrapping to keep the
            // grain continuous across joins, limiting the largest footprint to the gutter.
            vec2 size = idx == -68 ? vec2(1024) : vec2(1024, 512);
            vec2 origin = idx == -68 ? vec2(0) : vec2(1024, idx == -69 ? 0 : 512);
            vec2 scale = (size - 64.0) / vec2(2048, 1024);
            vec2 tc = (origin + 32.0) / vec2(2048, 1024) + fract(uv) * scale;
            vec2 dx = dFdx(uv) * scale, dy = dFdy(uv) * scale;
            float footprint = max(length(dx), length(dy));
            float limit = min(1.0, 0.012 / max(footprint, 1e-6));
            c = textureGrad(u_kit, vec3(tc, 2.0), dx * limit, dy * limit);
            n = textureGrad(u_kit, vec3(tc, 3.0), dx * limit, dy * limit);
            float farMix = smoothstep(0.012, 0.055, footprint);
            c = mix(c, base, farMix);
            if (idx == -68) {
                // The mower runs across the pitch. Keep the nap and patchy
                // wear visible when the individual blades get too small.
                vec2 field=uv*3.4;
                vec3 along=dFdy(wp)*dFdx(uv.x)-dFdx(wp)*dFdy(uv.x);
                bool training=abs(along.x)>abs(along.z);
                float halfLength=training?26.:48.;
                float band=floor((field.y+halfLength)*(training?12./52.:1./6.));
                vec3 view=normalize(scene.camera_pos.xyz-wp);
                float nap=(2.*mod(band,2.)-1.)*(training?view.x:-view.z);
                float patchy=mf_noise(wp.xz*.78)*.57+mf_noise(wp.xz*4.4)*.43;
                float dry=.65*mf_noise(wp.xz*.19)+.35*patchy;
                vec2 mouth=vec2(field.x,halfLength-abs(field.y));
                float goal=length(mouth*vec2(.62,1.));
                float spot=length(mouth-vec2(0,training?6.:11.));
                float wear=max(1.-smoothstep(.15,3.8,goal),1.-smoothstep(.22,1.25,spot));
                wear=max(wear,.62*(1.-smoothstep(.3,2.1,length(field))));
                float churn=smoothstep(.35,1.08,wear+1.15*(patchy-.5));
                c.rgb *= vec3(.96,.945,1.04)*(.89+.21*dry+.065*nap);
                c.rgb += vec3(.061,.017,.002)*smoothstep(.54,.91,dry);
                c.rgb=mix(c.rgb,vec3(.46,.376,.215)*(.72+.48*patchy),churn*.78);
                n.xy+=.035*vec2(patchy-.5,nap);
            }
            n = mix(n, vec4(.5,.5,0,1), farMix);
        }
        albedo *= pow(c.rgb, vec3(2.2)) * mix(0.55, 1.0, n.a);
        g_kit_rm = vec2(clamp(c.a, 0.05, 1.0), step(0.5, n.b));
        // the normal map, in the frame of the uv as it lies on the surface
        vec3 dpx = dFdx(wp), dpy = dFdy(wp);
        vec2 dux = dFdx(uv), duy = dFdy(uv);
        vec3 tu = dpx * duy.y - dpy * dux.y;
        vec3 tv = dpy * dux.x - dpx * duy.x;
        tu -= N * dot(tu, N); tv -= N * dot(tv, N);
        float lu = length(tu), lv = length(tv);
        if (lu > 1e-12 && lv > 1e-12) {
            float sgn = (dux.x * duy.y - dux.y * duy.x) < 0.0 ? -1.0 : 1.0;
            vec2 d = (n.xy - 0.5) * 2.0;
            N = normalize(N + (tu / lu * d.x + tv / lv * d.y) * sgn * 1.2);
        }
        return;
    }
    float side = 1.0 - abs(N.y);
    if (idx == -27) {
        // chips: small, in patches; primer at the rim of a chip, rust in its middle
        float patches = smoothstep(0.50, 0.72, kit_n3(wp * 5.0));
        float chip_n = kit_n3(wp * 70.0);
        float chip = smoothstep(0.71, 0.75, chip_n) * patches;
        float rust = smoothstep(0.77, 0.84, chip_n) * patches;
        // the rain's run-off: thin dark lines down upright faces, from the same places every time
        float run = smoothstep(0.62, 0.90, mf_noise(vec2(dot(wp.xz, vec2(0.71, 0.70)) * 55.0, wp.y * 1.6))) * side;
        float dust = smoothstep(0.55, 0.95, N.y) * (0.35 + 0.45 * kit_n3(wp * 3.0));
        float grime = smoothstep(-0.35, -0.95, N.y) * (0.4 + 0.4 * kit_n3(wp * 9.0));
        vec3 paint = albedo * (0.93 + 0.14 * kit_n3(wp * 1.7));
        paint = mix(paint, paint * vec3(0.60, 0.56, 0.50), run * 0.45);
        paint = mix(paint, vec3(0.30, 0.27, 0.23), dust * 0.38);
        paint = mix(paint, paint * 0.42, grime * 0.6);
        paint = mix(paint, vec3(0.52, 0.50, 0.46), chip * 0.85);                 // primer
        paint = mix(paint, vec3(0.20, 0.085, 0.035), rust);                     // rust
        albedo = paint;
        g_kit_rm = vec2(mix(mix(0.34, 0.62, max(dust, grime)), 0.82, max(chip, rust)), 0.0);
        return;
    }
    if (idx == -28) {
        float bloom = smoothstep(0.45, 0.80, kit_n3(wp * 160.0));
        float rust = smoothstep(0.80, 0.88, kit_n3(wp * 95.0 + 3.1)) * smoothstep(0.45, 0.65, kit_n3(wp * 11.0));
        albedo = mix(albedo * (0.90 + 0.20 * bloom), vec3(0.23, 0.10, 0.045), rust);
        g_kit_rm = vec2(mix(0.30 + 0.22 * bloom, 0.85, rust), rust > 0.5 ? 0.0 : 1.0);
        return;
    }
    // -29: a casting
    float g = kit_n3(wp * 260.0), g2 = kit_n3(wp * 90.0);
    albedo *= 0.86 + 0.20 * g + 0.10 * g2;
    float grime = smoothstep(-0.2, -0.95, N.y) * 0.5 + smoothstep(0.6, 0.95, N.y) * 0.25 * kit_n3(wp * 4.0);
    albedo = mix(albedo, albedo * 0.5, grime);
    g_kit_rm = vec2(0.58 + 0.25 * g, 0.0);
}
#endif
