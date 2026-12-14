// What a sheet of glass shows (glass.frag, glass_pane.frag). Needs before it: scene_ubo.glsl,
// u_scene_depth (binding 29) and u_scene_copy (binding 38: the lit frame, copied before the glass).

// THROUGH IT. The ray is bent on the way in and back on the way out: it leaves parallel to how
// it came, moved sideways by the pane's thickness x a factor that grows with the angle. The
// scene behind is therefore seen from a point shifted along the pane - drawn here as the
// background looked up a little to the side. (Stronger than a 6 mm pane would give: glass that
// bends nothing reads as a hole.) `extra`: a further shift (a crack's facet). `to_clip` takes
// P's space to clip space; `uv` is the pixel's own place on the screen.
// `k`: how strong the shift is (1 a window; a car's glass from inside much less - glass.frag).
vec4 glass_through_k(vec3 P, vec3 N, vec3 V, mat4 to_clip, vec2 uv, float frag_z, float dist, vec3 extra, float k) {
    vec3 r = refract(-V, N, 1.0 / 1.52);
    vec3 side = (r + V);                                   // the sideways part of the bend
    vec4 cl = to_clip * vec4(P + side * k * (0.10 + 0.012 * min(dist, 30.0)) + extra, 1.0);
    vec2 uv_r = cl.w > 1e-4 ? (cl.xy / cl.w) * 0.5 + 0.5 : uv;
    uv_r = clamp(uv_r, vec2(0.001), vec2(0.999));
    // (not what stands in FRONT of the pane: there the background is taken straight)
    if (dz_std(textureLod(u_scene_depth, uv_r, 0.0).r) < frag_z - 1e-6) uv_r = uv;
    vec4 s = textureLod(u_scene_copy, uv_r, 0.0);
    // (2026-12-14, the bus intro: "thick grey contours around trees against the sky", seen only through a window.) Where
    // the sky lies behind, the copy holds the stand-in sky colour (deferred_lighting.frag: scene.sky_color) and its
    // alpha says how much; the sky fill turns that share into the real sky afterwards - but only on pixels whose OWN
    // depth is the sky (compose.frag SKY_FILL discards the rest). The bent, filtered look-up takes sky into pixels
    // whose own depth is a tree: there the stand-in stayed, a pale grey rim round every silhouette, and its alpha told
    // compose the pixel was part sky. On such a pixel the stand-in's share is the pixel's own object instead, and the
    // pane passes on no sky.
    ivec2 own = clamp(ivec2(gl_FragCoord.xy), ivec2(0), textureSize(u_scene_depth, 0) - 1);
    if (s.a > 0.0 && dz_std(texelFetch(u_scene_depth, own, 0).r) < 0.9999999) {
        vec3 o = texelFetch(u_scene_copy, clamp(own, ivec2(0), textureSize(u_scene_copy, 0) - 1), 0).rgb;
        s = vec4(max(s.rgb - scene.sky_color.rgb * s.a, vec3(0.0)) + o * s.a, 0.0);
    }
    return s;
}
vec4 glass_through(vec3 P, vec3 N, vec3 V, mat4 to_clip, vec2 uv, float frag_z, float dist, vec3 extra) {
    return glass_through_k(P, N, V, to_clip, uv, frag_z, dist, extra, 1.0);
}

// THE SKY THROUGH A PANE (2026-12-13, the bus's red-orange windows): the panes are drawn before the sky
// fill, so where the sky lies behind a pane the frame copy holds only the stand-in sky colour, and
// alpha (sky coverage) tells the sky fill to add (real sky - stand-in) x alpha afterwards. A pane
// must pass on alpha times what of the background gets through it (as the FX do: "multiply it
// down to transmittance"); passed on whole, a dark tinted pane got the full difference added -
// at dawn a red-and-black sky over the bus's privacy glass. k: the through factor per channel.
float glass_sky_keep(vec3 k) { return clamp(dot(k, vec3(0.2126, 0.7152, 0.0722)), 0.0, 1.0); }

// Soda-lime glass is faintly green, more so the longer the path through it.
vec3 glass_absorb(float ndv) {
    return mix(vec3(0.93, 0.965, 0.95), vec3(0.74, 0.87, 0.83), pow(1.0 - ndv, 1.5));
}

// ON IT: the sky and the ground mirrored (no sun).
vec3 glass_mirror(vec3 R) {
    vec3 sky = scene.sky_color.rgb;
    return R.y > 0.0 ? sky * mix(0.75, 1.15, smoothstep(0.0, 0.6, R.y))
                     : mix(sky * 0.55, scene.ambient.rgb * 0.5 + sky * 0.18, smoothstep(0.0, 0.35, -R.y));
}

// The sun's own light (0 at night).
vec3 glass_sunlight() {
    vec3 sun_dir = normalize(scene.sun_direction.xyz);
    return scene.sun_color.rgb * scene.sun_color.a * step(0.0, sun_dir.y);
}

// The sun's glint in a mirror direction R: a tight spot and a wide glow.
vec3 glass_glint(vec3 R, float tight, float tight_gain, float wide, float wide_gain) {
    float sd = max(dot(R, normalize(scene.sun_direction.xyz)), 0.0);
    return glass_sunlight() * (pow(sd, tight) * tight_gain + pow(sd, wide) * wide_gain);
}

// (2026-11-27, "windows should have slightly more reflection"): 7.5 % head-on - a double-glazed
// window has four faces that each give back 4 % (the first two dominate) - rising to a mirror at
// a grazing angle.
float glass_fresnel(float ndv) { return 0.075 + 0.925 * pow(1.0 - ndv, 5.0); }

// ON IT, from what is on the screen: the mirrored line of sight marched through the depth
// buffer in world space, each step projected by `vp` (world -> clip), up to ~70 m. Where a step
// goes from in front of what is drawn to behind it, the crossing is refined by halving; it is a
// hit when, there, the ray lies behind the surface by less than a surface's thickness - else the
// ray passed BEHIND something (a post, a lamp) and the march goes on. xy: where on the screen the
// lit scene is taken (the frame copy), z: how sure (0 = nothing found: off the screen, the sky, or
// it went behind the eye - then the caller's fallback shows).
//
// NO STREAKS (2026-12-14, the tower apartment's windows on the FSR path: black vertical streaks,
// worst at night). The march had one fixed run of step lengths for every pixel, and judged "hit
// or hidden" by how far the coarse STEP had gone behind the depth (`> step x 1.5 + 0.25`): whether
// a pixel's ray counted a post as a hit or gave up on it depended on where that fixed run of
// steps happened to fall, so neighbouring pixels flipped between the scene and the fallback in
// bands - the contours of the step run, drawn down the glass as streaks (Ray Reconstruction
// smoothed them; FSR keeps them). A jittered start broke the bands into grain. Now: (1) the
// test is made at the refined crossing, where the step's length no longer enters - hit or not
// follows the geometry; (2) passing behind something no longer ends the march (the ray finds
// what is beyond, as the eye would); (3) a step covers at most ~16 pixels on the screen, so a
// thin post is not jumped over by some pixels and met by their neighbours; (4) the hit's weight
// eases out with how far behind the surface the ray lies, instead of switching.
vec3 glass_ssr(vec3 P, vec3 R, mat4 vp) {
    const vec2 px = vec2(textureSize(u_scene_depth, 0));
    vec4 c0 = vp * vec4(P, 1.0);
    vec2 s_prev = c0.xy / max(c0.w, 1e-4) * 0.5 + 0.5;
    float t = 0.06, prev = 0.0;
    bool was_front = true;
    for (int i = 0; i < 40; ++i) {
        vec4 c = vp * vec4(P + R * t, 1.0);
        if (c.w < 0.08) break;                                         // (behind the eye)
        vec2 s = c.xy / c.w * 0.5 + 0.5;
        float pl = length((s - s_prev) * px);
        if (pl > 16.0) {                                               // (at most ~16 px a step)
            t = prev + (t - prev) * (16.0 / pl);
            c = vp * vec4(P + R * t, 1.0);
            if (c.w < 0.08) break;
            s = c.xy / c.w * 0.5 + 0.5;
        }
        if (s.x < 0.0 || s.y < 0.0 || s.x > 1.0 || s.y > 1.0) break;
        float zs = dz_std(textureLod(u_scene_depth, s, 0.0).r);
        float ds = scene.lp_params.x / (zs + scene.lp_params.y);       // view depth of what is drawn there
        bool behind = c.w > ds + 0.02 && ds > 0.05;
        if (behind && was_front) {
            float lo = prev, hi = t;
            for (int k = 0; k < 6; ++k) {
                float m = 0.5 * (lo + hi);
                vec4 cm = vp * vec4(P + R * m, 1.0);
                vec2 sm = cm.xy / cm.w * 0.5 + 0.5;
                float dm = scene.lp_params.x / (dz_std(textureLod(u_scene_depth, sm, 0.0).r) + scene.lp_params.y);
                if (cm.w > dm) hi = m; else lo = m;
            }
            vec4 ch = vp * vec4(P + R * hi, 1.0);
            vec2 sh = ch.xy / ch.w * 0.5 + 0.5;
            float dh = scene.lp_params.x / (dz_std(textureLod(u_scene_depth, sh, 0.0).r) + scene.lp_params.y);
            float under = ch.w - dh;                                   // how far behind the surface, at the crossing
            float thick = 0.30 + 0.02 * dh;
            if (under < thick) {
                vec2 e = min(sh, 1.0 - sh);
                float conf = smoothstep(0.0, 0.08, min(e.x, e.y)) * (1.0 - smoothstep(40.0, 70.0, hi))
                           * (1.0 - smoothstep(0.5 * thick, thick, under));
                return vec3(clamp(sh, vec2(0.001), vec2(0.999)), conf);
            }
        }
        was_front = !behind;
        prev = t; s_prev = s;
        t = t * 1.22 + 0.05;
    }
    return vec3(0.0);
}

// A room seen in its own window (the eye indoors): what is behind the eye is not on the screen,
// but a room is much the same all round - its own picture turned about the middle of the screen,
// softened. Dark outside, this is what the glass shows (as in life, a window at night is a
// mirror of the room); by day the bright view through it outshines it.
vec3 glass_room(vec2 uv) {
    vec2 m = vec2(1.0 - uv.x, uv.y);
    vec3 a = vec3(0.0);
    a += textureLod(u_scene_copy, clamp(m, vec2(0.001), vec2(0.999)), 0.0).rgb * 0.36;
    a += textureLod(u_scene_copy, clamp(m + vec2( 0.035, 0.0), vec2(0.001), vec2(0.999)), 0.0).rgb * 0.16;
    a += textureLod(u_scene_copy, clamp(m + vec2(-0.035, 0.0), vec2(0.001), vec2(0.999)), 0.0).rgb * 0.16;
    a += textureLod(u_scene_copy, clamp(m + vec2(0.0,  0.05), vec2(0.001), vec2(0.999)), 0.0).rgb * 0.16;
    a += textureLod(u_scene_copy, clamp(m + vec2(0.0, -0.05), vec2(0.001), vec2(0.999)), 0.0).rgb * 0.16;
    return a * 0.9;
}

// What the pane mirrors: the scene on the screen where the mirrored ray finds it, else the
// room (eye indoors: `indoor` 1) or the sky and the ground (outdoors), and - outdoors - the sun.
// (scene.lp_params: this frame's projection, filled every frame by light_port.cpp.)
vec3 glass_reflection(vec3 P, vec3 R, mat4 vp, vec2 uv, float indoor) {
    vec3 hit = glass_ssr(P, R, vp);
    // A PICTURE ENLARGED IS NO MIRROR IMAGE (2026-12-10, the mall's vault: blocky patches in every pane). A pane
    // overhead mirrors the floor far down the hall, which the screen holds at a grazing angle - a row or two of
    // pixels for metres of floor. The mirrored ray finds those few pixels, or steps behind a planter or a sign
    // and gives up, from one of them to the next: enlarged eight times in the pane that was blocks of hall and
    // blocks of the fallback. Where a pane's pixel takes less than about half a pixel's step on the screen the
    // screen has not got what the pane would show: the fallback (the room, the sky) takes over, evenly.
    vec2 hpx = hit.xy * vec2(textureSize(u_scene_copy, 0));
    float hstep = min(length(dFdx(hpx)), length(dFdy(hpx)));
    vec4 ssr = vec4(textureLod(u_scene_copy, hit.xy, 0.0).rgb, hit.z * smoothstep(0.2, 0.6, hstep));
    vec3 fall = mix(glass_mirror(R) + glass_glint(R, 900.0, 60.0, 24.0, 0.12), glass_room(uv), clamp(indoor, 0.0, 1.0));
    return mix(fall, ssr.rgb, ssr.a);
}
