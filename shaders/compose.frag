#version 460
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#include "depth_conv.glsl"
#include "finite.glsl"
#include "river_table.glsl"
// A PLAIN PICTURE (2027-01-01): built with COMPOSE_PLAIN for the frames that have the eye in the air and under 100 m, a dry lens, no rainbow
// and no ice halo (frame.cpp asks for each). All that only those show is left out: half the program, 80 registers for 128, the same picture.
#ifdef COMPOSE_PLAIN
const bool kPlain = true;
#else
const bool kPlain = false;
#endif

// Compose pass:
//   1. Sample HDR history (post-TAA, post-à-trous).
//   2. If this pixel had no geometry (depth ≈ 1.0), replace its color with a
//      procedural sky: gradient horizon→zenith, plus a sun halo + sharp sun
//      disc when the view ray points near the sun direction. Bloom natur-
//      ally glares the bright disc into a lens-flare-feel halo.
//   3. Spiral-tap bloom on the (possibly sky-augmented) HDR.
//   4. ACES Fitted tonemap → sRGB encode → swapchain.

layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D history_color;
layout(set = 0, binding = 1) uniform sampler2D history_depth;
// Equirectangular LDR sky panorama (sRGB sampler → linear in shader).
layout(set = 0, binding = 2) uniform sampler2D u_skybox;
// Adapted log2 scene luminance from shaders/exposure.comp.
layout(std430, set = 0, binding = 4) readonly buffer Exposure {
    float log_avg; float valid; float cur_log; float pad;
    vec4 planet;         // xy: the camera's place on the map (km), z: water level (m), w: snow on the ground 0..1 (written by the CPU every frame)
    vec4 hl0;            // the landscape's height layers (m): sand->grass start, end, grass->dirt start, end
    vec4 hl1;            // dirt->rock start, end, rock->snow start, end
    vec4 misc;           // x: top of the local cloud layer (m), y: render pixel width at 1 m
    vec4 misc2;          // x: base of the local cloud layer (m), y: the hour angle (radians, 0 at noon): how far the sky has turned (stars); z, w and sun_land.w: the second site's place on the planet (unit vector x, y, z; all 0 = none)
    vec4 sun_land;       // rgb: the sunlight on the landscape (scene.sun_color.rgb x intensity)
    // The globe (engine/globe.h): the frame at the camera's ground point - the planet-frame
    // directions of the view's east (x), up (y) and south (z) - and the landscape FBM's lattice
    // at that point (world_map.glsl wm_shape3).
    vec4 gf0; vec4 gf1; vec4 gf2;
    ivec4 gcell[12];
    vec4  gfrac[12];
    vec4 solar;        // xyz real sun in the camera chart, w rotation of the home meridian
    vec4 daylight;     // rgb sunlight before local attenuation, w conversion to sky illuminance
    vec4 skylight;     // daytime sky fill before local twilight and weather
    // The per-frame parameters that do not fit the push constants (both blocks are full at 256
    // bytes; until 2026-12-19 the grade rode in pc.viewport.xy six bits a value and the sky's
    // motion in three fields the sky fill does not use). Written with the rest (frame.cpp).
    vec4 grade;        // x: white balance -1 cool .. +1 warm, y: saturation 0 .. 2, z: vibrance 0 .. 1, w: frame number mod 64 (grain, dither)
    vec4 grade2;       // x: split toning 0 .. 1, y: film grain 0 .. 1, z: vignette 0 .. 1, w: contrast 0 .. 2 (film_contrast)
    vec4 sky_prev0; vec4 sky_prev1; vec4 sky_prev2; vec4 sky_prev3;   // last frame's view-projection, columns 0 .. 2, the two frames' sub-pixel offsets taken out (the sky's motion: sky fill); 3: this frame's eye through it (a cloud at a distance)
    RiverTable river;
} u_exposure;
// Mip 0 of the bloom chain (Karis-prefiltered downsample → upsample). The
// engine runs run_bloom_chain between TAA and compose; we sample it here at
// the same resolution as history_color and add it back additively. Replaces
// the per-pixel spiral_bloom that used to live in this shader.
layout(set = 0, binding = 3) uniform sampler2D u_bloom;

layout(push_constant) uniform ComposePC {
    vec4 viewport;       // x: w, y: h, z: 1/w, w: 1/h
    vec4 bloom_params;   // x: strength, y: threshold, z: radius_px, w: enabled
    vec4 sun_dir;        // xyz: normalized toward-sun
    vec4 sun_color;      // rgb + intensity in .a
    vec4 sky_color;      // rgb
    // Lens flare (Chapman-style screen-space):
    //   x: strength      (0..2, multiplier on the additive contribution)
    //   y: threshold     (HDR luminance below which a pixel doesn't seed flare)
    //   z: ghost dispersal (0..1, spacing between ghosts along the light axis)
    //   w: halo width    (0..0.5, distance from center of the halo ring)
    vec4 flare_params;
    // x: ghost count (int packed in float), y: chromatic aberration strength,
    // z: enabled (>0.5), w: spare
    vec4 flare_params2;
    // Screen-space sun position (xy: uv if z > 0; z: visibility 0/1 — 0 means
    // sun is behind the camera; w: spare). Used to gate lens flare so only
    // the sun seeds it — emissive lanterns and any other bright pixel won't.
    vec4 sun_screen;
    // Post-TAA unsharp mask. x: strength (0=off, ~0.5 typical, >1 punchy);
    // y..w: spare. The compose pass runs a 5-tap (center + 4 cardinal)
    // unsharp filter on history_color to recover detail that taa.frag's
    // 5x5 cross-bilateral à-trous blurred away. Cheap (5 extra texelFetches).
    vec4 sharpen_params;
    // Brush size indicator. xy = brush world XZ, z = radius (m),
    // w = enabled (>0.5 draws the ring). compose reconstructs the
    // pixel's world XZ from depth + inv_view_proj and tints near the
    // ring band so the radius shows on whatever surface the brush hit.
    vec4 brush_indicator;
    mat4 inv_view_proj;  // for view-ray reconstruction
    vec4 atmo;           // x sky mode (1 physical, 2 + 0.4*cover with clouds), y intensity, z camera radius (km), w AP max km
    vec4 tone;           // x tonemap mode: 0 ACES fitted, 1 AgX, 2 Khronos PBR Neutral
} pc;

#include "atmosphere.glsl"
// Physical atmosphere (atmosphere.comp, GENERAL layout).
layout(set = 0, binding = 5) uniform sampler2D u_atmo_trans;
layout(set = 0, binding = 6) uniform sampler2D u_atmo_sky;
layout(set = 0, binding = 7) uniform sampler3D u_atmo_ap;
// Volumetric cloud layer (clouds.comp, premultiplied: rgb in-scatter, a = coverage).
layout(set = 0, binding = 8) uniform sampler2D u_clouds;
layout(set = 0, binding = 16) uniform sampler2D u_cloud_near;    // 1 / the clouds' distance along the view's axis (clouds.comp)
// Froxel volumetric fog, integrated (rgb in-scatter, a transmittance).
layout(set = 0, binding = 17) uniform sampler2D u_relief;       // the planet's land from high up: planet_relief.glsl
layout(set = 0, binding = 19) uniform sampler2D u_mountains;    // home's mountains (engine/home_mountains.h)
layout(set = 0, binding = 18) uniform sampler2D u_cloud_shade;  // the clouds' shadows (scene_ubo.glsl cloud_shadow)
layout(set = 0, binding = 9) uniform sampler3D u_fog;
// Post-processing parameters + the metered exposure (vk_engine/post_fx.cpp, shaders/post_fx.glsl).
#include "post_fx.glsl"
layout(std430, set = 0, binding = 10) readonly buffer PostFxB { PostFxData d; } pfx;
// Local tone mapping: the guided fit (a, b) of the fused luma against the luma, low resolution (ltm_guide.comp).
layout(set = 0, binding = 11) uniform sampler2D u_ltm;
#include "tonemap.glsl"
#include "compose_hdr.glsl"
// Camera weather, heat and the moon (vk_engine/lens_fx.cpp, shaders/lens_fx.comp): the water
// on the lens (r thickness), the heat-shimmer offsets (uv), and their block.
layout(set = 0, binding = 15) uniform sampler2D u_land_hit;      // the terrain's hit record: y = 3: ground, x metres away (terrain_rm_main_hit.glsl)
layout(set = 0, binding = 12) uniform sampler2D u_lens;
layout(set = 0, binding = 13) uniform sampler2D u_shimmer;
layout(std430, set = 0, binding = 14) readonly buffer LensFx {
    vec4 moon_dir;     // xyz toward the moon, w radiance scale (0 = not drawn)
    vec4 sun_true;     // xyz toward the real sun, w 1 = pc.sun_dir is not the sun (no sun disc there)
    vec4 moon_misc;    // x angular radius (rad), y earthshine share
    vec4 lens;         // x rain on the lens shown, y shimmer drawn, z time (s), w frame
    vec4 rain;
    vec4 cam;
    mat4 inv_vp;
    vec4 sh_info;
    vec4 src[32];
    vec4 plume[34];    // the volcano's smoke (render/lens_fx.cpp): [2i] from the eye, w radius; [2i+1] x density, y fade
    vec4 land_hit;     // xy the part of u_land_hit that is filled (texels), z the frame's stamp in it (water_overlay.glsl)
    vec4 cloud_shade;  // xy the camera's place in the clouds' shadow map (m), z how dark they are
    uvec4 far_cards;   // xy the address of the places seen from far away (far_sectors.glsl); 0: none in sight
    vec4 ice;          // x the ring of ice crystals round a winter sun (weather_forecast.h ice_halo)
    vec4 air[8];       // the light in the air over a city at night (air_light.glsl)
} lfx;
#define AIR_LIGHT lfx.air
#include "air_light.glsl"
#include "water_overlay.glsl"
// That light before something this pass lays over the picture along dir - a cloud, the far land: it hangs nearer than either. Without it a
// cloud over the horizon was a black cut-out in the glow, and the far edge of the land a black line.
vec3 air_before(vec3 dir) { return air_light_on() ? air_light(lfx.cam.xyz, dir, 1.0e5) : vec3(0.0); }

// What the volcano's smoke lets through along `dir` (0 .. 1): fx_volume.frag's ash without its noise. The far haze is laid
// over the finished picture, smoke and all: without this the horizon shone through the column (the owner, 2026-12-26).
float plume_open(vec3 dir) {
    float T = 1.0;
    for (int i = 0; i < int(lfx.plume[1].w); ++i) {
        vec4 q = lfx.plume[2 * i];
        vec3 S = vec3(q.w, 1.22 * q.w, q.w), o = -q.xyz / S, d = dir / S;
        float a = dot(d, d), b = dot(o, d), k = b * b - a * (dot(o, o) - 1.0);
        if (k <= 0.0) continue;
        float t0 = max((-b - sqrt(k)) / a, 0.0), t1 = (-b + sqrt(k)) / a, tau = 0.0;
        if (t1 <= t0) continue;
        for (int j = 0; j < 5; ++j) tau += smoothstep(0.08, 0.94, 2.65 * (1.0 - length(o + d * mix(t0, t1, (float(j) + 0.5) * 0.2))) - 0.34);      // (the noise carries it out to 0.85 of the radius: with its mean, 0.72, the line stood in both edges)
        T *= 1.0 - lfx.plume[2 * i + 1].y * (1.0 - exp(-tau * 0.2 * (t1 - t0) * 6.0 * lfx.plume[2 * i + 1].x / q.w));
    }
    return T;
}

vec3 atmo_sun_illum() {
    // x pi: the engine folds 1/pi into its sun intensity (diffuse =
    // albedo * E * N.L), Hillaire LUTs are per unit PHYSICAL illuminance.
    return pc.sun_color.rgb * pc.sun_color.a * pc.atmo.y * 3.14159265;
}
// How much of the aerial-perspective volume an object gets on top of the ground haze it already has
// (ground_haze.glsl): none near the ground - one haze there - all of it from 4 km up, where the
// ground haze has thinned to the clear air and the volume is the real atmosphere (aerial_scale eases
// to 1 over the same heights: atmosphere.cpp).
float aerial_obj_w() { return smoothstep(0.3, 4.0, pc.atmo.z - 6360.0); }
// Sky radiance from the sky-view LUT + a transmittance-tinted sun disc.
#include "compose_far_sectors.glsl"
#include "compose_planet.glsl"

// ---- The moon: a sphere lit by the sun ------------------------------
// Where it stands and where the real sun stands come from environment.cpp (lens_fx.cpp hands
// them over), so the phase is the geometry's: the sunlit half of a ball seen from here. The
// surface scatters as dust does (Lommel-Seeliger: an evenly bright full disc, a soft
// terminator), a little darker toward the limb; the dark part gets earthshine (most at new
// moon, when the earth seen from the moon is full); the maria are darker patches in the
// disc's own frame. Through the atmosphere's transmittance (redder low down); the clouds and
// the fog are laid over it by the caller as over the rest of the sky.
float moon_maria(vec2 q) {
    const vec4 m[7] = vec4[7](vec4(-0.30, 0.42, 0.28, 0.9), vec4(0.14, 0.40, 0.18, 0.8), vec4(0.30, 0.12, 0.22, 0.8),
                              vec4(0.66, 0.30, 0.12, 0.9), vec4(0.48, -0.18, 0.16, 0.7), vec4(-0.16, -0.40, 0.18, 0.6),
                              vec4(-0.58, 0.05, 0.34, 0.7));
    float s = 0.0;
    for (int i = 0; i < 7; ++i) { vec2 d = q - m[i].xy; s += m[i].w * exp(-dot(d, d) / (m[i].z * m[i].z)); }
    float n = sin(q.x * 23.0 + 1.3) * sin(q.y * 19.0 - 0.7) * 0.5 + sin(q.x * 51.0 - q.y * 37.0) * 0.25;
    return clamp(s + 0.12 * n, 0.0, 1.0);
}
vec3 atmo_moon(vec3 dir) {
    float k = lfx.moon_dir.w;
    if (k <= 0.0 || dir.y < -0.02) return vec3(0.0);
    vec3 M = normalize(lfx.moon_dir.xyz);
    float r = lfx.moon_misc.x;
    if (dot(dir, M) < cos(r * 1.15)) return vec3(0.0);
    vec3 rt = normalize(cross(M, abs(M.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    vec3 up = cross(rt, M);
    vec2 q = vec2(dot(dir, rt), dot(dir, up)) / r;
    float q2 = dot(q, q);
    float edge = 1.0 - smoothstep(0.90, 1.0, sqrt(q2));
    if (edge <= 0.0) return vec3(0.0);
    vec3 n = q.x * rt + q.y * up - sqrt(max(1.0 - q2, 0.0)) * M;      // the sphere's normal (toward us)
    vec3 S = normalize(lfx.sun_true.xyz);
    float mu0 = dot(n, S), mu = max(dot(n, -dir), 0.0);
    float lit = mu0 > 0.0 ? 2.0 * mu0 / (mu0 + mu + 1e-3) : 0.0;
    lit *= 0.78 + 0.22 * mu;                                            // (limb darkening)
    float earth = lfx.moon_misc.y * 0.5 * (1.0 + dot(S, M)) * (0.4 + 0.6 * mu);
    float alb = 1.0 - 0.42 * moon_maria(q);
    vec3 ts = textureLod(u_atmo_trans, trans_uv(pc.atmo.z, dir.y), 0.0).rgb;
    return vec3(1.0, 0.97, 0.92) * (alb * (lit + earth) * edge * k) * ts;
}

// The blue air between the eye and the planet along a ray that goes down (dir.y < 0), as light added; mu: how squarely it
// meets the ground. The planet's far field and the real landscape before it get the same.
vec3 planet_veil(vec3 dir, out float mu) {
    const float Rg = 6360.0;
    float r = pc.atmo.z, bq = r * dir.y, space = smoothstep(40.0, 110.0, r - Rg);
    vec3 sun = normalize(pc.sun_dir.xyz);
    // Use the surface normal below the limb and the closest point
    // on a grazing ray above it. Both have the same colour, solar
    // elevation and optical depth at the tangent.
    float disc_km2 = bq*bq - (r-Rg)*(r+Rg);
    float chord = sqrt(max(disc_km2,0.));
    mu = chord / Rg;
    vec3 normal = normalize(vec3(0.,r,0.) - dir*(bq+chord));
    float solar = dot(normal,u_exposure.solar.xyz);
    float height = max(sqrt(max(r*r-bq*bq,0.))-Rg,0.);
    float column = inversesqrt(mu*mu+.0081) * exp(-height/12.) * (1.-exp(-(r-Rg)/8.));
    vec3 air = mix(vec3(.18,.39,1.),vec3(.35,.63,1.),smoothstep(3.,11.,column));
    float dusk = 1.-smoothstep(.0,.125,abs(solar+.018));
    air = mix(air,vec3(1.,.34,.105),dusk*(.64*space)*exp(-height/9.));
    // The air above a sunlit coast stays bright even if the
    // ground beneath the camera is in darkness.
    // (it goes out as dusk does, a thousandfold within ten degrees, redder on the way: the eye opens for the dark, and air that
    //  only halved at sunset lit the land blue-white under a black sky)
    // (by the real sun, as the sky is: pc.sun_dir is a glow 16 degrees up once it has set. skylight.w 1: the moon lights the sky)
    float low = u_exposure.skylight.w > .5 ? dot(normal,sun) : solar, dip = 11. * max(.13 - low, 0.);
    vec3 local = atmo_sun_illum() * (smoothstep(-.19,.22,low) * exp(-dip*dip)) * mix(vec3(1.18,.74,.52),vec3(1.),smoothstep(-.03,.20,low));
    vec3 daylight = planet_illum() * smoothstep(-.14,.20,solar);
    vec3 veil = air * mix(local,daylight,planet_orbit(r-Rg)) * (.0095 * column);
    // A thin airglow keeps the unlit limb visible against space.
    veil += vec3(.0015,.0048,.0095) * column * space * (1.-smoothstep(-.16,.0,solar));
    return veil;
}
// `pl`: the planet in that direction (planet_surface: 77 000 instructions a call, the driver pastes every call in - so main()
// asks for it once, at planet_once). Nothing for a direction above the horizon.
vec3 atmo_sky_on(vec3 dir, vec4 pl) {
    vec3 sun = normalize(pc.sun_dir.xyz);
    float elev = asin(clamp(dir.y, -1.0, 1.0));
    vec2 dxz = dir.xz, sxz = sun.xz;
    float az = 0.0;
    if (dot(dxz, dxz) > 1e-8 && dot(sxz, sxz) > 1e-8)
        az = acos(clamp(dot(normalize(dxz), normalize(sxz)), -1.0, 1.0));
    vec3 L = textureLod(u_atmo_sky, skyview_uv(elev, az), 0.0).rgb;
    // Sun disc (0.27 deg radius, soft limb), dimmed by the atmosphere and
    // hidden below the horizon.
    float c = dot(dir, sun);
    float disc = smoothstep(0.99996, 0.999985, c);
    // (only when the light is the sun: at night pc.sun_dir is the moon or the glow under the
    //  horizon - the moon is drawn as itself below)
    if (disc > 0.0 && dir.y > -0.02 && lfx.sun_true.w < 0.5) {
        vec3 ts = textureLod(u_atmo_trans, trans_uv(pc.atmo.z, dir.y), 0.0).rgb;
        L += ts * disc * 60.0;
    }
    vec3 sky = L * atmo_sun_illum() + atmo_moon(dir);
    // From high up: the planet below (0 at ground level - nothing changes there).
    // Above the atmosphere the sky-view LUT no longer applies (it is made for a
    // camera inside the air): space is black, the air is a thin blue shell
    // seen from outside - a veil over the day side and a glow along the limb.
    float space = smoothstep(40.0, 110.0, pc.atmo.z - 6360.0);
    // (rays that reach the ground get the same treatment from a few km up: the LUT's
    // below-horizon value is a generic lit ground under haze, which hid the surface)
    if (space > 0.0 || pl.a > 0.0) {
        const float Rg = 6360.0;
        float r = pc.atmo.z;
        float bq = r * dir.y;
        vec3 veil = vec3(0.0);
        if (bq < 0.) {
            float mu;
            veil = planet_veil(dir, mu);
            pl.a *= planet_horizon(mu,r-Rg,space);
        }
        sky = mix(sky, veil, max(space,pl.a));
    }
    if (pl.a > 0.0) sky += pl.rgb * pl.a;
    // Outside the atmosphere the real sun can be below the local
    // horizontal and still clear the planet. Occlude it at the limb.
    if (space > 0.) {
        float c_sun = dot(dir,u_exposure.solar.xyz);
        float clearance = dir.y - planet_skyline(pc.atmo.z,6360.);
        sky += planet_illum() * (60. * space * smoothstep(.99996,.999985,c_sun) *
                                smoothstep(0.,max(.0001,u_exposure.misc.y),clearance));
    }
    return sky;
}
vec3 atmo_sky(vec3 dir) { return atmo_sky_on(dir, planet_surface(dir, normalize(pc.sun_dir.xyz))); }

// ---- Stars ----------------------------------------------------------
// Drawn in the final (output-resolution) pass, never through the upscaler:
// a star is about one screen pixel wide whatever the resolution. Each star
// lives in a cell of an octahedral map of the upper hemisphere (three
// layers: a thousand bright ones, some fifteen thousand medium, tens of
// thousands faint - denser along the Milky Way band); its disc is a
// Gaussian of the ANGLE to the star, with the pixel's angular size as the
// radius, so it stays a crisp point and keeps its brightness when the
// resolution changes. Twinkle grows toward the horizon.
vec3 st_hash3(vec2 p) {
    return fract(sin(vec3(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)), dot(p, vec2(419.2, 371.9)))) * 43758.5453);
}
vec3 st_oct_dir(vec2 e) { return normalize(vec3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y)); }
// px = angular size of a pixel (rad), t = clock (s), cover = cloud cover 0..1.
// `ldir`: the view direction here (for the horizon and the air's dimming); `dir`: the same
// direction in the sky's own frame (star_sky_dir) - where on the star map it points.
// The stars are fixed to the sky, not to the place the camera stands. A view direction is
// first carried into the planet's frame (the globe frame at the camera: travelling round the
// planet turns the sky overhead, and on the far side other stars are up), then turned back
// about the celestial pole by the hour angle - the sky wheels through the night with the
// clock, at the rate the sun and the moon cross it (environment.cpp).
vec3 star_sky_dir(vec3 ldir) {
    mat3 gF = mat3(u_exposure.gf0.xyz, u_exposure.gf1.xyz, u_exposure.gf2.xyz);
    vec3 pd = gF * ldir;
    float yaw = u_exposure.solar.w;
    vec3 P = vec3(-.681998*sin(yaw), .731354, -.681998*cos(yaw));
    float H = u_exposure.misc2.y;
    float c = cos(H), s = sin(H);
    return normalize(pd * c + cross(P, pd) * s + P * (dot(P, pd) * (1.0 - c)));
}
vec3 star_field(vec3 ldir, vec3 dir, float px, float t, float cover, float y_rel) {
    // (below the REAL horizon only - see the end of this function)
    if (ldir.y < -0.01 - sqrt(max(1.0 - (6360.0 * 6360.0) / (pc.atmo.z * pc.atmo.z), 0.0))) return vec3(0.0);
    // The star map covers the upper half of the sky. Below the horizontal (seen from high up: the
    // space between it and the planet's rim) the lower half gets its own stars from the same map,
    // mirrored and re-seeded - there was a ring without stars around the planet.
    float hemi = (dir.y < 0.0) ? 1.0 : 0.0;
    vec3 dq = vec3(dir.x, abs(dir.y), dir.z);
    vec3 ad = abs(dir);
    vec2 e = dir.xz / (ad.x + ad.y + ad.z);
    const vec3 pole = vec3(0.4170, 0.5097, -0.7526);            // normal of the Milky Way plane
    float off = dot(dir, pole);
    float band = exp(-off * off * 14.0);
    vec3 sum = vec3(0.0);
    for (int L = 0; L < 3; ++L) {
        float N = (L == 0) ? 48.0 : (L == 1 ? 150.0 : 420.0);
        vec2 id = floor(e * N);
        vec3 h = st_hash3(id + float(L) * 71.0 + hemi * 133.0);
        float dens = (L == 0) ? 0.25 : (L == 1 ? 0.35 : 0.16 + 0.50 * band);
        if (h.x > dens) continue;
        vec3 h2 = st_hash3(id * 1.37 + 17.0 + float(L) * 3.0 + hemi * 57.0);
        vec3 sd = st_oct_dir((id + 0.2 + 0.6 * h.yz) / N);
        float d = length(dq - sd);
        float m = h2.x;
        float flux = (L == 0) ? mix(0.55, 3.2, m * m * m) : (L == 1 ? mix(0.10, 0.60, m * m) : mix(0.015, 0.13, m * m));
        // Thin cloud / haze swallows the faint ones first.
        flux = max(flux - cover * cover * 0.22, 0.0);
        if (flux <= 0.0) continue;
        float r = px * ((L == 0) ? 0.95 : 0.78);
        float core = exp(-d * d / (r * r));
        float glow = (L == 0) ? 0.06 * m * exp(-d / (px * 3.0)) : 0.0;
        float low = 1.0 - clamp(ldir.y * 2.5, 0.0, 1.0);
        float tw = 1.0 + (0.10 + 0.45 * low) * sin(t * (4.0 + 9.0 * h2.y) + h2.z * 40.0);
        vec3 tint = mix(vec3(1.0, 0.76, 0.58), vec3(0.68, 0.81, 1.0), h2.y);
        sum += mix(vec3(1.0), tint, 0.7) * (flux * tw * (core + glow));
    }
    // The band's unresolved glow.
    sum += vec3(0.50, 0.58, 0.78) * (band * band * 0.0035);
    // Extinction: dimmer near the horizon, but visible right down to it.
    // (measured from the real horizon: from high up it lies well below the horizontal, and with a
    // fixed cut at the horizontal there was a ring without stars around the planet)
    return sum * mix(0.40, 1.0, smoothstep(0.0, 0.35, y_rel)) * smoothstep(0.0, 0.015, y_rel);
}
// The air under a closed deck (2026-12-27). The atmosphere's tables know no clouds: from a hill or an aircraft in the rain the
// far land stood in the haze of a sunny day, a white band under a dark sky with black land before it. 1 open sky, down to
// what comes through the deck; `L` goes grey with it. From the cloud base up it is the open air again.
float deck_shade() {
    if (pc.atmo.x <= 1.5) return 0.0;
    float cover = clamp((pc.atmo.x - 2.0) / 0.4, 0.0, 1.0), alt = (pc.atmo.z - 6360.0) * 1000.0;
    return smoothstep(0.78, 0.96, cover) * (1.0 - smoothstep(u_exposure.misc2.x - 100.0, u_exposure.misc2.x + 900.0, alt));
}
vec3 under_deck(vec3 L, float shade) {
    return mix(L, mix(L, vec3(dot(L, vec3(0.2126, 0.7152, 0.0722))) * vec3(0.95, 1.0, 1.06), 0.75) * 0.30, shade);
}
// Aerial perspective at world distance d_km: rgb in-scatter (unit sun),
// a = transmittance. Slices are quadratic in distance (atmosphere.comp).
vec4 atmo_aerial(vec2 uv, float d_km) {
    float s = sqrt(clamp(d_km / pc.atmo.w, 0.0, 1.0));
    float w = s * 32.0 - 1.0;
    if (w < 0.0) {
        vec4 a0 = textureLod(u_atmo_ap, vec3(uv, 0.5 / 32.0), 0.0);
        float f = clamp(s * 32.0, 0.0, 1.0);
        return vec4(a0.rgb * f, mix(1.0, a0.a, f));
    }
    return textureLod(u_atmo_ap, vec3(uv, (w + 0.5) / 32.0), 0.0);
}

// (the tone curves - AgX with its look, PBR Neutral, ACES fitted - are in tonemap.glsl)

// Exact piecewise sRGB OETF (the old pow(1/2.2) lifted near-black:
// linear 0.01 -> 0.123 instead of 0.0998, which washed out shadows).
vec3 to_srgb(vec3 x) {
    x = clamp(x, 0.0, 1.0);
    vec3 lo = x * 12.92;
    vec3 hi = 1.055 * pow(x, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), x));
}
float lum(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// Synthetic "feature buffer" for the sun. The bloom mip chain doesn't see the
// sun: bloom_chain runs before compose, and the procedural sky (which paints
// the sun's bright disc onto background pixels) only happens inside compose.
// So sampling u_bloom returns zero at the sun's location — flare ended up
// only catching emissive geometry like lanterns.
//
// Building a synthetic sun spot from sun_screen gives the algorithm exactly
// what it needs (a bright source at the sun's screen position) AND makes
// lens flare sun-only by construction: nothing else writes into this
// function's output, so lanterns / muzzle flash / sparks can never seed
// ghosts.
// Per-ghost color tint LUT. Real lenses produce an alternating warm/cool
// palette as different anti-reflective coatings reflect different
// wavelengths preferentially. The Chapman article uses a 1D texture for
// this; we just hardcode a plausible 8-entry sequence.
vec3 ghost_tint(int idx) {
    if (idx == 0) return vec3(1.00, 0.85, 0.55);  // warm orange
    if (idx == 1) return vec3(0.55, 0.80, 1.10);  // cool blue
    if (idx == 2) return vec3(1.05, 0.70, 0.80);  // pink
    if (idx == 3) return vec3(0.70, 1.05, 0.85);  // green
    if (idx == 4) return vec3(1.10, 0.95, 0.65);  // yellow
    if (idx == 5) return vec3(0.65, 0.75, 1.05);  // pale blue
    if (idx == 6) return vec3(0.95, 0.85, 1.05);  // lavender
    return vec3(1.00, 0.90, 0.75);                // soft white
}

// Soft circular ghost. Uses anisotropic-along-axis radii (bigger across
// than along the optical axis would be more accurate, but for this scene
// a circular Gaussian reads well). Per-channel offset gives chromatic
// fringes. Returns the brightness per RGB channel at this output pixel.
vec3 ghost_blob(vec2 uv, vec2 center, vec2 axis_norm,
                float radius, float aberration) {
    float inv_r2 = 1.0 / max(radius * radius, 1e-6);
    vec2 d = uv - center;
    // Squared-distance reject — most pixels are far from any ghost
    // center; their exp() is below noise (~1e-4). Skip the 3 transcendentals
    // when the green channel's normalised distance² > 8 (exp(-8) ≈ 3e-4).
    if (dot(d, d) * inv_r2 > 8.0) return vec3(0.0);
    vec2 ab = axis_norm * aberration;
    float dr2 = dot(d + ab, d + ab);
    float dg2 = dot(d,      d);
    float db2 = dot(d - ab, d - ab);
    // Vectorize the three chromatic exp() into one vec3 call — the
    // compiler emits a single SIMD exp instruction on most GPUs.
    // (2026-11-29: a Gaussian blob read as a patch of FOG on whatever it fell on - over a tree's
    //  crown the leaves looked smeared. A real ghost is the image of the aperture: a disc with
    //  a clean edge, faint inside and a little brighter toward its rim - seen as glass, not as
    //  haze.)
    vec3 t = vec3(dr2, dg2, db2) * inv_r2;
    return (1.0 - smoothstep(0.55, 1.0, t)) * (0.28 + 0.40 * t * t);
}


// Pseudo-lens-flare (John Chapman, 2017). Screen-space, no optical model:
//
//   1. Reflect uv around screen center → bright sources end up on the
//      opposite side of the image.
//   2. March along that reflected vector toward (and past) the center,
//      sampling the (luminance-thresholded) HDR history at each step. Each
//      step is a "ghost" — a faded, scaled, possibly inverted-color copy
//      of every bright source on the matching axis.
//   3. Add a halo: one extra sample at a fixed offset along the same axis,
//      gives the bright ring around the center.
//   4. Chromatic aberration on every sample, biased toward the center —
//      that's what makes flares look prismatic.
// 0..1 visibility of the sun: 1 = fully visible, 0 = fully occluded by
// geometry. Samples history_depth in a 5-tap cross around sun_screen — if
// any of the taps reads near the far plane (depth ≈ 1), at least part of the
// sun's disc is unblocked. Without this the flare keeps showing when the
// player walks behind a wall / pillar with the sun on the far side.
float sun_visibility() {
    if (pc.sun_screen.z < 0.5) return 0.0;
    vec2 c = pc.sun_screen.xy;
    if (c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0) return 0.0;
    const float kFar = 0.9999999;
    // 5 taps in a small cross — covers the sun's apparent disc on screen
    // for typical FOVs. Each tap counts as "sun visible there" if its
    // depth is beyond kFar (no geometry occluding).
    float vis = 0.0;
    const float r = 0.012;
    // Clamp UVs so the cross taps near screen edges don't sample past the
    // [0,1] range and pick up CLAMP_TO_EDGE results that read as "sky"
    // (depth ≈ 1.0) → false-positive flare visibility at corners.
    vis += float(dz_std(texture(history_depth, c).r)                                            >= kFar);
    vis += float(dz_std(texture(history_depth, clamp(c + vec2( r, 0), vec2(0.0), vec2(1.0))).r) >= kFar);
    vis += float(dz_std(texture(history_depth, clamp(c + vec2(-r, 0), vec2(0.0), vec2(1.0))).r) >= kFar);
    vis += float(dz_std(texture(history_depth, clamp(c + vec2(0,  r), vec2(0.0), vec2(1.0))).r) >= kFar);
    vis += float(dz_std(texture(history_depth, clamp(c + vec2(0, -r), vec2(0.0), vec2(1.0))).r) >= kFar);
    // A cloud in front of the sun takes the glare, shafts and flare with it.
    float cl = pc.atmo.x > 1.5 ? textureLod(u_clouds, c, 0.0).a : 0.0;
    return vis * 0.2 * (1.0 - 0.85 * smoothstep(0.15, 0.85, cl));  // 0/5 .. 5/5
}

// Direct-render lens flare: ghosts are placed at known positions on screen
// (along the line from the sun's mirror through the screen center) and
// each is drawn as a per-channel Gaussian blob with its own size and color
// tint. No feature-buffer sampling — eliminates the "merging-into-one-blob"
// and "tiny-dot" failure modes of the indirect approach by giving each
// ghost direct control over its on-screen radius.
vec3 lens_flare(vec2 uv) {
    if (pc.flare_params2.z < 0.5) return vec3(0.0);
    if (pc.sun_screen.z < 0.5)    return vec3(0.0);
    float vis = sun_visibility();
    if (vis <= 0.0) return vec3(0.0);

    float strength  = pc.flare_params.x;
    float dispersal = pc.flare_params.z;
    float halo_w    = pc.flare_params.w;
    int   ghost_n   = clamp(int(pc.flare_params2.x), 1, 8);
    float aberr     = pc.flare_params2.y;

    vec2 sun_uv = pc.sun_screen.xy;
    // The optical axis on screen runs through the sun and the image center.
    // Ghosts appear OPPOSITE the sun (flipped around center), then fall in
    // toward and past center. axis_dir points from the sun's mirror toward
    // center.
    vec2 mirror   = vec2(1.0) - sun_uv;
    vec2 to_centr = vec2(0.5) - mirror;
    float axis_len = max(length(to_centr), 1e-4);
    vec2 axis_dir = to_centr / axis_len;

    // Bright color we'll modulate per ghost. Sun's HDR color works directly.
    vec3 sun_hot = pc.sun_color.rgb * pc.sun_color.a;

    vec3 ghosts = vec3(0.0);
    for (int i = 0; i < ghost_n; ++i) {
        // Ghost i sits along the axis from `mirror` toward center+beyond.
        // Negative dispersal would put it behind the mirror; we step
        // forward toward center.
        vec2 g_pos = mirror + to_centr * dispersal * float(i);
        // Skip ghosts that walk off-screen — they look broken when half-
        // clipped at an edge.
        if (g_pos.x < -0.05 || g_pos.x > 1.05 ||
            g_pos.y < -0.05 || g_pos.y > 1.05) continue;

        // Radius grows modestly per ghost, tracking the article's reference.
        // 0.030 ≈ 38 px on a 1280×720 screen — a clear soft disc.
        float radius = 0.030 + 0.014 * float(i);
        // Intensity falls off both with ghost index (later ghosts are
        // dimmer in real lenses) and with on-screen distance from center
        // (corner ghosts are dim, central ghosts are punchy).
        float index_fade = 1.0 / (1.0 + 0.5 * float(i));
        float edge_fade  = 1.0 - smoothstep(0.0, 0.8,
                                             length(g_pos - 0.5) * 2.0);
        // Chromatic fringe: R/G/B sampled at small offsets along the axis.
        // The amount of aberration grows slightly per ghost so the outer
        // ghosts read as more "rainbowed" than the punchy ones near the sun.
        vec3 rgb_w = ghost_blob(uv, g_pos, axis_dir, radius,
                                aberr * (1.0 + 0.5 * float(i)));

        ghosts += sun_hot * ghost_tint(i) * rgb_w * index_fade * edge_fade;
    }

    // Halo ring: a single soft disc at fixed distance from `mirror` along
    // axis_dir. Per-channel chromatic offset gives the rainbow-edged ring.
    vec3 halo_rgb = vec3(0.0);
    if (halo_w > 0.001) {
        vec2 halo_pos = mirror + axis_dir * halo_w;
        if (halo_pos.x > -0.05 && halo_pos.x < 1.05 &&
            halo_pos.y > -0.05 && halo_pos.y < 1.05) {
            float halo_r = 0.06;
            vec3 hw = ghost_blob(uv, halo_pos, axis_dir, halo_r, aberr * 1.5);
            float halo_edge = 1.0 - smoothstep(0.0, 0.9,
                                                length(halo_pos - 0.5) * 2.0);
            halo_rgb = sun_hot * vec3(1.0, 0.9, 0.85) * hw * 0.6 * halo_edge;
        }
    }

    return (ghosts + halo_rgb) * strength * vis * 0.4;
}

// Equirect → UV. Inverse of the loader's UV → direction mapping:
//   longitude (yaw) = atan2(dir.x, dir.z) ∈ [-π, π]   → u ∈ [0, 1]
//   latitude  (pitch) = asin(dir.y)        ∈ [-π/2, π/2] → v ∈ [0, 1] (flipped)
vec2 equirect_uv(vec3 dir) {
    float lon = atan(dir.x, dir.z);
    float lat = asin(clamp(dir.y, -1.0, 1.0));
    return vec2(lon / (2.0 * 3.14159265) + 0.5,
                0.5 - lat / 3.14159265);
}

// Sky from a loaded equirect panorama. The skybox texture format determines
// the path the engine took on the C++ side: an HDR EXR keeps real sun
// radiance, an LDR JPG clamps it. We detect at runtime by sampling — if any
// channel exceeds 1 the source must be HDR (sRGB JPGs always decode ≤1).
//
// On HDR, the sun pixel is bright enough to feed the bloom mip chain on
// its own and the procedural disc/halo overlay would double up. On LDR we
// keep the overlay so the sun reads as bright after ACES squishes it.
vec3 sample_sky(vec3 dir) {
    vec2 uv = equirect_uv(normalize(dir));
    vec3 sky = texture(u_skybox, uv).rgb;
    // Per-image flag (was a per-pixel >1.5 test: HDR sky regions below 1.5
    // took the LDR lift / halo / 40x disc path -> contour lines, double sun).
    bool is_hdr = pc.flare_params2.w >= 1.0;   // (the fraction carries the star strength)

    if (!is_hdr) {
        // LDR lift so the sky doesn't look flat once ACES squashes the scene.
        sky *= 1.4;
    }

    vec3 L = normalize(pc.sun_dir.xyz);
    float sd = max(dot(normalize(dir), L), 0.0);
    // Procedural overlay scales down hard when the source is already HDR —
    // a faint shimmer at the matched sun direction, not a full disc.
    float overlay = is_hdr ? 0.10 : 1.0;
    // pow(sd,32) = ((sd^2)^2)^2)^2)^2 ; pow(sd,8) = ((sd^2)^2)^2 — 5 squarings
    // total instead of two exp/log pairs. sd is the same input so the chain
    // shares the lower powers.
    float sd2  = sd * sd;
    float sd4  = sd2 * sd2;
    float sd8  = sd4 * sd4;
    float sd16 = sd8 * sd8;
    float sd32 = sd16 * sd16;
    float halo = sd32 * 0.5 + sd8 * 0.10;
    sky += pc.sun_color.rgb * pc.sun_color.a * halo * overlay;
    float disc = smoothstep(0.99975, 0.99995, sd);
    sky += pc.sun_color.rgb * pc.sun_color.a * disc * (is_hdr ? 1.0 : 40.0);

    return sky;
}

// Reconstruct the world-space view ray for this pixel.
//
// Important: NO `ndc.y *= -1` here. The engine's projection matrix already has
// `proj[1][1] *= -1` (Vulkan Y-flip), and inv_view_proj inverts that. An extra
// flip would double-invert and mirror the sky vertically — which is the bug
// you saw where the sun "moved down" when you looked up.
//
// (TAA's reprojection has a flip on both sides — world is "wrong" but the
// round-trip cancels — so it works there. Sky doesn't round-trip; it uses
// the raw world direction, so the flip must be omitted here.)
#include "compose_upscale.glsl"

vec3 view_ray(vec2 uv) {
    vec4 ndc_far  = vec4(uv * 2.0 - 1.0, dz_buf(1.0), 1.0);
    vec4 ndc_near = vec4(uv * 2.0 - 1.0, dz_buf(0.0), 1.0);
    vec4 world_far_h  = pc.inv_view_proj * ndc_far;
    vec4 world_near_h = pc.inv_view_proj * ndc_near;
    vec3 world_far    = world_far_h.xyz  / world_far_h.w;
    vec3 world_near   = world_near_h.xyz / world_near_h.w;
    return normalize(world_far - world_near);
}

// Path from the near plane to NDC depth d at screen uv, in metres.
vec3 eye_path(vec2 uv, float d) {
    vec4 wp = pc.inv_view_proj * vec4(uv * 2.0 - 1.0, dz_buf(d), 1.0);
    vec4 ep = pc.inv_view_proj * vec4(uv * 2.0 - 1.0, dz_buf(0.0), 1.0);
    return wp.xyz / wp.w - ep.xyz / ep.w;
}

float eye_dist(vec2 uv, float d) {
    return length(eye_path(uv, d));
}

// Froxel fog (in-scatter rgb, transmittance a) between the eye and dm
// metres along the pixel ray. Depth-aware upsample of the 160x90 grid: a
// froxel column whose centre ray hits geometry NEARER than dm carries fog
// from inside / behind that object (sun rays from there are blocked ->
// unlit fog); it is weighted out so it can't darken neighbours.
vec4 fog_at(vec2 uvp, float dm) {
    float s = sqrt(dm / pc.tone.y) * 64.0 - 1.0;   // slice k stores [0, d(k+1)]
    float wz = (max(s, 0.0) + 0.5) / 64.0;
    if (lfx.sh_info.z > 0.5) {          // (test: plain trilinear - VIBE_FOG_PLAIN_UPSAMPLE=1, lens_fx.cpp)
        vec4 fq = textureLod(u_fog, vec3(uvp, wz), 0.0);
        return (s < 0.0) ? mix(vec4(0.0, 0.0, 0.0, 1.0), fq, clamp(s + 1.0, 0.0, 1.0)) : fq;
    }
    vec3 fdim = vec3(textureSize(u_fog, 0));
    vec2 fp = uvp * fdim.xy - 0.5;
    vec2 f0 = floor(fp), ff = fp - f0;
    ivec2 dsz = textureSize(history_depth, 0);
    // A froxel column whose centre ray hits geometry NEARER than this pixel's depth carries,
    // beyond that hit, fog from inside / behind the object (lit by nothing: the object shades
    // it) - it must not be used for a pixel whose ray passes the object. The 2x2 columns round
    // the pixel first; where none of them sees as far as the pixel (the background just beside
    // a silhouette), the 4x4 block round it, the nearer columns weighing more; where none of
    // those either, each column's fog only up to its own hit (what lies in front of the
    // object). Before 2026-11-26 the hidden columns were averaged in that case: a dark outline
    // round everything in front of brightly lit fog (the lamps' and car beams' halos).
    vec4 acc = vec4(0.0); float wsum = 0.0;
    vec4 acc_c = vec4(0.0); float wsum_c = 0.0;
    for (int k = 0; k < 4; ++k) {
        vec2 o = vec2(k & 1, k >> 1);
        vec2 cuv = clamp((f0 + o + 0.5) / fdim.xy, vec2(0.0), vec2(1.0));
        float cd = dz_std(texelFetch(history_depth, clamp(ivec2(cuv * vec2(dsz)), ivec2(0), dsz - 1), 0).r);
        float cdist = (cd < 0.9999999) ? eye_dist(cuv, cd) : 1e9;
        float bw = (o.x > 0.5 ? ff.x : 1.0 - ff.x) * (o.y > 0.5 ? ff.y : 1.0 - ff.y);
        if (cdist >= dm * 0.85 - 1.0) {
            acc += textureLod(u_fog, vec3(cuv, wz), 0.0) * bw;
            wsum += bw;
        } else {
            float sc = sqrt(min(cdist, dm) / pc.tone.y) * 64.0 - 1.0;
            vec4 v = textureLod(u_fog, vec3(cuv, (max(sc, 0.0) + 0.5) / 64.0), 0.0);
            if (sc < 0.0) v = mix(vec4(0.0, 0.0, 0.0, 1.0), v, clamp(sc + 1.0, 0.0, 1.0));
            acc_c += v * (bw + 1e-4);
            wsum_c += bw + 1e-4;
        }
    }
    vec4 fs;
    if (wsum > 0.02) {
        fs = acc / wsum;
    } else {
        vec4 acc2 = vec4(0.0); float w2 = 0.0;
        for (int j = -1; j <= 2; ++j)
            for (int i = -1; i <= 2; ++i) {
                if (i >= 0 && i <= 1 && j >= 0 && j <= 1) continue;     // (the 2x2 above)
                vec2 cuv = clamp((f0 + vec2(i, j) + 0.5) / fdim.xy, vec2(0.0), vec2(1.0));
                float cd = dz_std(texelFetch(history_depth, clamp(ivec2(cuv * vec2(dsz)), ivec2(0), dsz - 1), 0).r);
                float cdist = (cd < 0.9999999) ? eye_dist(cuv, cd) : 1e9;
                if (cdist < dm * 0.85 - 1.0) continue;
                vec2 dd = vec2(i, j) - ff;
                float w = exp(-dot(dd, dd));
                acc2 += textureLod(u_fog, vec3(cuv, wz), 0.0) * w;
                w2 += w;
            }
        if (w2 > 1e-4) fs = (acc + acc2) / (wsum + w2);
        else if (wsum_c > 0.0) return (wsum > 1e-6) ? (acc + acc_c) / (wsum + wsum_c) : acc_c / wsum_c;
        else fs = textureLod(u_fog, vec3(uvp, wz), 0.0);
    }
    return (s < 0.0) ? mix(vec4(0.0, 0.0, 0.0, 1.0), fs, clamp(s + 1.0, 0.0, 1.0)) : fs;
}

#include "underwater.glsl"      // the light under water, the line where the surface cuts the lens
float uw_caustic(vec2 uv, float t) { return uw_lines(uv, t, 4, 8.0); }

// THE CLOUDS' EDGE MADE CRISP (2026-12-25). The layer has a quarter to half of the picture's points a side: read with a plain
// filter its rim is a ramp several pixels wide. Steepen that ramp - away from the mean of the four neighbours, never past what
// they show: no halo, and an isolated bright or dark ray is brought back among them. The soft shading inside a cloud gets a
// little of it, a veil without an edge nothing. RGB stays premultiplied.
vec4 sky_cloud(vec2 uv) {
    vec4 c = textureLod(u_clouds, uv, 0.0);
    vec2 h = 1.0 / vec2(textureSize(u_clouds, 0));
    if (any(lessThan(uv, h)) || any(greaterThan(uv, 1.0-h))) return c;
    vec4 l = textureLodOffset(u_clouds, uv, 0.0, ivec2(-1,0));
    vec4 r = textureLodOffset(u_clouds, uv, 0.0, ivec2( 1,0));
    vec4 u = textureLodOffset(u_clouds, uv, 0.0, ivec2(0,-1));
    vec4 d = textureLodOffset(u_clouds, uv, 0.0, ivec2(0, 1));
    vec4 lo = min(min(l,r),min(u,d)), hi = max(max(l,r),max(u,d));
    float edge = smoothstep(.10,.45,hi.a-lo.a);
    float body = .5*smoothstep(.5,.9,lo.a);
    // (the difference from the mean is all but nothing halfway up the ramp: there the ramp itself is made steeper)
    vec4 wide = c + 2.2*(c - .25*(l+r+u+d));
    float mid = .5*(lo.a+hi.a), span = max(hi.a-lo.a,1e-3);
    float steep = clamp((c.a-mid)*2.0 + mid, lo.a, hi.a);
    vec4 ramp = mix(lo, hi, (steep-lo.a)/span);
    vec4 crisp = clamp(mix(wide, ramp, .6*edge), lo, hi);
    return mix(c, crisp, max(edge,body));
}

vec3 scene_sky_on(vec3 dir, vec2 uv, vec4 pl) {
    if (pc.atmo.x < 0.5) return sample_sky(dir);
    vec3 sky = atmo_sky_on(dir, pl);
    if (pc.atmo.x > 1.5) {
        vec4 cl = sky_cloud(uv);
        sky = sky * (1.0 - cl.a) + cl.rgb;
    }
    return sky;
}
vec3 scene_sky(vec3 dir, vec2 uv) { return scene_sky_on(dir, uv, pc.atmo.x < 0.5 ? vec4(0.0) : planet_surface(dir, normalize(pc.sun_dir.xyz))); }

// Share the distance fade across the pre-upscale and late passes. Nearby
// silhouettes should not receive the full column of scattered sunlight.
vec3 sun_shafts(vec2 uv, float depth, float phase) {
    vec2 delta = uv - pc.sun_screen.xy;
    // A clamped sample outside the screen used to repeat the last
    // visible strip of sky for the entire rest of the light path.
    // Fade as the solar disc leaves the image. Full scattering in
    // open air is already integrated by the volumetric fog pass.
    vec2 border = min(pc.sun_screen.xy, 1.0 - pc.sun_screen.xy);
    float visibility = smoothstep(-.075, .035, min(border.x, border.y));
    if (visibility <= 0.0) return vec3(0.0);
    if (pc.atmo.x > 1.5) {
        float cloud = clamp(textureLod(u_clouds, clamp(pc.sun_screen.xy, 0.0, 1.0), 0.0).a, 0.0, 1.0);
        visibility *= 1.0 - cloud;
    }
    const int taps = 24;
    const float decay = 0.94;
    vec2 step_uv = delta / float(taps);
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))) + 0.61803399 * phase);
    vec2 q = uv + step_uv * (1.0 - jitter);
    float w = 1.0, occ = 0.0;
    for (int i = 0; i < taps; ++i) {
        q -= step_uv;
        if (any(lessThan(q, vec2(0.0))) || any(greaterThan(q, vec2(1.0)))) break;
        if (dz_std(textureLod(history_depth, q, 0.0).r) >= 0.9999999) occ += w;
        w *= decay;
    }
    const float norm = (1.0 - pow(decay, float(taps))) / (1.0 - decay);
    vec3 ray = eye_path(uv, depth);
    float dist = length(ray);
    float cosTheta = clamp(dot(ray, pc.sun_dir.xyz) / max(dist, 1e-4), 0.0, 1.0);
    float forward = 1.0 / (1.0 + 14.0 * (1.0 - cosTheta));
    float path = 1.0 - exp(-dist / 140.0);
    float scatter = shaft_scatter(occ / norm, pc.tone.y > 0.0);
    return pc.sun_color.rgb * pc.sun_color.a * pc.sun_dir.w *
           (visibility * forward * path * scatter);
}

// FOG BEFORE THE SKY (2026-12-25): the haze on things (ground_haze.glsl) goes to the colour of the air, but the sky and its
// clouds stood clear behind them - trees faded to white against a dark deck. In fog the air stands before the sky
// too: a bank some way up, thin overhead in a morning mist, closed under a grey sky. moon_misc.w below 0
// (environment.cpp fog_veil): whole part 8192 x how much, the rest 0.98 x how overcast. A deck's rain is a thin one, up to
// the clouds. rgb the air's light along fd, a what it lets through of what is behind; `closed`: only as far as the deck is.
float fog_closed() { return lfx.moon_misc.w < 0.0 ? smoothstep(0.80, 1.0, fract(-lfx.moon_misc.w) / 0.98) : 0.0; }
vec4 fog_before(vec3 fd) {
    float pk = -lfx.moon_misc.w, v = floor(pk) / 8192.0, ov = fract(pk) / 0.98, closed = fog_closed();
    float up = max(fd.y, 0.0);
    // (inside the deck there is no rain's air before the cloud: a pale half of the picture under a dark one)
    v *= 1.0 - smoothstep(mix(150.0, u_exposure.misc2.x - 450.0, closed), mix(900.0, u_exposure.misc2.x + 550.0, closed), (pc.atmo.z - 6360.0) * 1000.0);
    // (In rain under a closed deck the way to the horizon is a hundred kilometres of falling water, and nothing is left of what
    //  is behind it: the land out there was a shade darker than the sky over it, a ruled line from left to right.)
    float T = exp(-mix(0.10, 1.5, ov * ov) * v / (up + mix(0.05, 0.007, closed * smoothstep(0.0, 0.06, v))));
    vec2  sh = normalize(pc.sun_dir.xz + vec2(1e-5, 0.0)), fh = normalize(fd.xz + vec2(1e-5, 0.0));
    float faz = max(acos(clamp(dot(sh, fh), -1.0, 1.0)), 0.70);      // (not the glow round the sun: ground_haze_air)
    vec3  fa = textureLod(u_atmo_sky, skyview_uv(clamp(up * (1.0 - ov), 0.025, 0.30), faz), 0.0).rgb * atmo_sun_illum();      // (under a deck as pale overhead as at the horizon)
    fa = mix(fa, vec3(dot(fa, vec3(0.2126, 0.7152, 0.0722))) * mix(vec3(1.0), vec3(0.92, 0.96, 1.04), ov), mix(0.25, 0.85, ov)) * mix(1.0, 0.30, smoothstep(0.0, 0.35, closed));      // (as ground_haze_colour; dark before there is much of it: the sky grew lighter as the rain began)
    return vec4(fa * (1.0 - T), T);
}
// The sky along fd with that air before it: every sky that goes into the picture or is taken out of it at an edge.
vec3 sky_in_fog(vec3 sky, vec3 fd) {
    if (lfx.moon_misc.w >= 0.0 || pc.atmo.x <= 0.5) return sky;
    vec4 air4 = fog_before(fd);
    return sky * air4.a + air4.rgb;
}
#ifdef SKY_FILL
// Sky fill (render resolution, before DLSS). Blend state: colour +=
// src * dst.alpha (dst.alpha = this pixel's sky coverage x FX transmittance,
// written by deferred lighting / FX at the same jittered positions as the
// colour), alpha untouched. Adds (real sky - placeholder) so the scene
// colour holds the finished sky and DLSS upscales it with the geometry -
// no post-upscale reconstruction at silhouettes (the dark rim).
layout(location = 1) out vec2 outSkyMotion;
void main() {
    float d = dz_std(texelFetch(history_depth, ivec2(gl_FragCoord.xy), 0).r);
    if (d < 0.9999999) discard;
    vec2 uv = gl_FragCoord.xy * pc.viewport.zw;
    vec3 dir = view_ray(uv);
    // Where this piece of sky was on screen last frame (the camera turned):
    // last frame's view-projection applied to the direction (its columns 0..2,
    // in the per-frame block: u_exposure.sky_prev*).
    {
        vec4 pclip = u_exposure.sky_prev0 * dir.x + u_exposure.sky_prev1 * dir.y + u_exposure.sky_prev2 * dir.z;
        // A cloud is somewhere: flying past it, it moves on the screen like land does (told "infinitely far", the upscaler and
        // the generated frames put it where it was - the clouds jerked at speed). Thin veils keep the sky's motion.
        if (pc.atmo.x > 1.5) {
            float near_ = textureLod(u_cloud_near, uv, 0.0).r * dot(dir, view_ray(vec2(0.5)));
            pclip += u_exposure.sky_prev3 * (near_ * smoothstep(0.04, 0.25, textureLod(u_clouds, uv, 0.0).a));
        }
        outSkyMotion = pclip.w > 1e-6 ? uv - (pclip.xy / pclip.w * 0.5 + 0.5) : vec2(0.0);
    }
    vec3 sky_rad = sky_in_fog(scene_sky(dir, uv), dir);
    vec3 X = (pc.sky_color.w > 0.5) ? pc.sky_color.rgb : vec3(0.55, 0.72, 0.95);
    outColor = vec4(sky_rad - X, 0.0);
}
#elif defined(CLOUDS_OVER)
// The cloud layer in front of the land, at render resolution before the
// upscaler (premultiplied blend: colour = cloud + land x (1 - alpha)). Only
// where clouds.comp rendered them over geometry: camera above the layer's
// base, far geometry (not the weapon in the hand, not the sky - the sky fill
// has done that).
// The cloud's own motion goes with it: with the sea's, far below it, the upscaler and the generated frames put a cloud where it
// was not, and it jerked in flight.
layout(location = 1) out vec4 outCloudMotion;       // (a: how much of it replaces the land's)
void main() {
    float alt_m = (pc.atmo.z - 6360.0) * 1000.0;
    float depth = dz_std(texelFetch(history_depth, ivec2(gl_FragCoord.xy), 0).r);
    // (from below the layer too: clouds.comp marches them in front of land that stands above the cloud base)
    if (depth <= 0.9995 || depth >= 0.9999999) discard;
    vec2 cuv = gl_FragCoord.xy * pc.viewport.zw;
    // From below the layer only land that stands up into it has cloud in front (clouds.comp's own rule).
    // The layer is half-resolution and read with a filter: without this test the sky's cloud beside a far
    // tree, post or ridge was laid over that object's edge pixels - a white haze round it against the sky,
    // a layer texel wide (4 screen pixels in a small window).
    if (alt_m < u_exposure.misc2.x) {
        vec3 dir = view_ray(cuv);
        float t = eye_dist(cuv, depth);
        float land_alt = alt_m + dir.y * t + t * t * (1.0 - dir.y * dir.y) / (2.0 * 6.36e6);
        if (land_alt < u_exposure.misc2.x + 20.0) discard;
    }
    vec4 cl = alt_m < u_exposure.misc2.x ? textureLod(u_clouds, cuv, 0.0) : sky_cloud(cuv);
    if (cl.a <= 0.0) discard;
    if (fog_closed() > 0.0) { vec4 air4 = fog_before(view_ray(cuv)); cl.rgb = mix(cl.rgb, cl.rgb * air4.a + air4.rgb * cl.a, fog_closed()); }      // (the far edge of a deck, seen under it through its rain)
    cl.rgb += air_before(view_ray(cuv)) * cl.a;
    outColor = cl;
    {
        vec3 dir = view_ray(cuv);
        float near_ = textureLod(u_cloud_near, cuv, 0.0).r * dot(dir, view_ray(vec2(0.5)));
        vec4 pclip = u_exposure.sky_prev0 * dir.x + u_exposure.sky_prev1 * dir.y + u_exposure.sky_prev2 * dir.z + u_exposure.sky_prev3 * near_;
        outCloudMotion = pclip.w > 1e-6 ? vec4(cuv - (pclip.xy / pclip.w * 0.5 + 0.5), 0.0, smoothstep(0.25, 0.6, cl.a)) : vec4(0.0);
    }
}
#elif defined(SUN_SHAFTS)
// Sun shafts at render resolution, before the upscaler (additive). The same
// accumulation as in the full compose below; the geometry test is exact here
// (this pixel's own depth) and the upscaler resolves the outline over time.
// pc.flare_params.x = frame number (the tap offset changes every frame so the
// 24 taps average out to a smooth ray instead of a fixed grain).
void main() {
    float depth = dz_std(texelFetch(history_depth, ivec2(gl_FragCoord.xy), 0).r);
    if (depth >= 0.9999999 || pc.sun_dir.w <= 0.001 || pc.sun_screen.z < 0.5) discard;
    outColor = vec4(sun_shafts(gl_FragCoord.xy * pc.viewport.zw, depth, pc.flare_params.x), 0.0);
}
#else
void main() {
    ivec2 ip = ivec2(gl_FragCoord.xy);
    // texelFetch indexes by integer texel coords, not UVs. When the
    // history image is at render_extent (LR) and compose runs at
    // swapchain (HR), texelFetch(history_color, ip) reads beyond the
    // LR texture for HR pixels past the LR size — producing the
    // "image is LR-pixel-sized in the top-left of the HR window"
    // artifact at non-100% render scale. Use bilinear sampling at
    // the proper HR UV instead — this also upscales the LR data to
    // fill the full window.
    vec2 sample_uv = gl_FragCoord.xy * pc.viewport.zw;
    // Camera under water (brush_indicator.w = -1: x = eye depth below the
    // surface (m), y = time, z = turbidity). The image swims a little:
    // slow refraction wobble, stronger toward the screen edge.
    // THE WATER LINE (2026-12-25; underwater.glsl THE LENS): under or over the surface is asked for each pixel, x is negative
    // while the eye is over it. uw_line: the film of water that climbs the glass along the line, uw_edge the light on its rim.
    bool uw = !kPlain && pc.brush_indicator.w < -0.5;
    float uw_h = 0.0, uw_line = 0.0, uw_edge = 0.0;
    if (uw) {
        // (the eye itself, where all sight lines meet, as the water's own pass has it: the near plane's point here, 5 cm on, put the ripples a hand aside, and between
        //  the two lines stood neither water nor air - dark wedges along the line, 2026-12-31)
        vec4  le = pc.inv_view_proj * vec4(0.0, 0.0, 1.0, 0.0);
        vec3  ld = view_ray(sample_uv);
        vec2  ls = uw_unpack_slope(lfx.sh_info.w), lx = le.xz / le.w;
        float up = -pc.brush_indicator.x, ut = pc.brush_indicator.y;
        uw_h = uw_lens_height(up, lx, ld, ls, ut);
        if (abs(up) < 0.6) {
            // (in shares of the picture's height: the film is as wide as a meniscus on a lens a hand across)
            vec2  px = vec2(pc.viewport.z, pc.viewport.w) * 2.0;
            vec2  gh = vec2(uw_lens_height(up, lx, view_ray(sample_uv + vec2(px.x, 0.0)), ls, ut), uw_lens_height(up, lx, view_ray(sample_uv + vec2(0.0, px.y)), ls, ut)) - uw_h;
            vec2  g = gh / (px * vec2(pc.viewport.x / pc.viewport.y, 1.0));
            float sd = uw_h / max(length(g), 1e-4);                          // (signed distance from the line, over it +)
            float w = 0.012;
            uw_line = (1.0 - smoothstep(0.0, w, sd)) * step(0.0, sd) + (1.0 - smoothstep(0.0, 0.35 * w, -sd)) * step(sd, 0.0);
            uw_edge = exp(-pow((sd - 0.55 * w) / (0.16 * w), 2.0));
            // (the film is a thin lens: it shows what lies beyond the line, upside down and squeezed)
            vec2  gn = g / max(length(g), 1e-4);
            float bend = 0.050 * uw_line * uw_line * (sd >= 0.0 ? 1.0 : -0.6);
            sample_uv = clamp(sample_uv + gn * bend * vec2(pc.viewport.y / pc.viewport.x, 1.0), vec2(0.002), vec2(0.998));
        }
        uw = uw_h < 0.0;
    }
    if (uw) {
        float ut = pc.brush_indicator.y;
        vec2 q = sample_uv * vec2(pc.viewport.w / pc.viewport.z, 1.0);
        vec2 wob = vec2(sin(q.y * 9.0 + ut * 1.7) + 0.5 * sin(q.y * 23.0 - ut * 2.3),
                        cos(q.x * 8.0 + ut * 1.3) + 0.5 * cos(q.x * 19.0 + ut * 2.1));
        vec2 cq = sample_uv - 0.5;
        sample_uv = clamp(sample_uv + wob * smoothstep(0.0, 0.25, -uw_h) * (0.0016 + 0.006 * dot(cq, cq)), vec2(0.002), vec2(0.998));
    }
    // Rain on the lens and heat shimmer (lens_fx.cpp): the picture is looked up through the
    // water's surface on the glass (its slope bends the view) and through the hot air's offsets.
    // The highlight and the drops' dark rims are added further down (after the fog).
    float lens_spec = 0.0, lens_rim = 0.0;
    if (!kPlain && !uw && lfx.lens.x > 0.5) {
        vec2 luv = gl_FragCoord.xy * pc.viewport.zw;
        vec2 lt = 1.0 / vec2(textureSize(u_lens, 0));
        float h0 = textureLod(u_lens, luv, 0.0).r;
        if (h0 > 0.02) {
            vec2 sl = vec2(textureLod(u_lens, luv + vec2(lt.x, 0.0), 0.0).r - textureLod(u_lens, luv - vec2(lt.x, 0.0), 0.0).r,
                           textureLod(u_lens, luv + vec2(0.0, lt.y), 0.0).r - textureLod(u_lens, luv - vec2(0.0, lt.y), 0.0).r) * 0.5;
            // (a full drop is a strong lens: what lies behind it is seen shifted by about its size)
            vec2 loff = -sl * 0.22;
            loff *= min(1.0, 0.035 / max(length(loff), 1e-5));
            sample_uv = clamp(sample_uv + loff - vec2(0.0, 0.006) * min(h0, 1.0), vec2(0.001), vec2(0.999));
            vec3 ln = normalize(vec3(-sl * 7.0, 1.0));
            lens_spec = pow(max(dot(ln, normalize(vec3(-0.30, -0.55, 0.78))), 0.0), 16.0) * smoothstep(0.05, 0.3, h0);
            lens_rim = clamp(length(sl) * 5.0, 0.0, 1.0) * smoothstep(0.02, 0.2, h0);
        }
    }
    if (!uw && lfx.lens.y > 0.5)      // (in the plain picture too: every road shimmers on a summer's afternoon)
        sample_uv = clamp(sample_uv + textureLod(u_shimmer, gl_FragCoord.xy * pc.viewport.zw, 0.0).rg, vec2(0.001), vec2(0.999));
    // With no post colour pass, compose can be the first display-sized
    // consumer of internal TAA. Optical distortion still reconstructs a
    // native image at fractional coordinates on the non-FSR paths.
    bool taau = pc.tone.x >= 32.0;
    bool filled = !taau && pc.tone.x > 15.5;
    vec2 src_size = vec2(textureSize(history_color, 0));
    bool native_size = all(lessThan(abs(src_size * pc.viewport.zw - 1.0), vec2(1e-5)));
    bool refract_native = !filled && native_size && (uw || max(lfx.lens.x, lfx.lens.y) > 0.5);
    vec4 source = display_sample(history_color, sample_uv, pc.viewport.zw, refract_native);
    vec3 hdr = source.rgb;
    // Chromatic aberration REMOVED. Tried it as cinematic polish but
    // produced three real artifacts the user immediately noticed:
    // (a) purple haze on object silhouettes against the sun,
    // (b) purple fringe inside shadows at lit/shadow edges,
    // (c) compounded with the sun glare to make looking-into-sun nasty.
    // All three are the standard CA failure mode: at high-contrast
    // edges R+B shift the same direction while G stays put → purple
    // (red+blue) fringe on one side. Vignette below stays, it's clean.
    float depth = dz_std(texture(history_depth, sample_uv).r);

    // Sky: per-texel classification of the 4 bilinear taps instead of a
    // bilinearly-filtered depth test. Filtered depth at a silhouette is
    // "not quite far", so edge pixels used to keep the plain clear colour
    // (a dark rim around everything against the sky, worse at < 100 %
    // render scale). Now each sky tap contributes (sky - clear) * T with
    // its bilinear weight, so the clear colour mixed into the edge is
    // replaced by real sky exactly in proportion.
        // FX (smoke / fireballs / contrails) were blended over the sky
        // pixels on top of the scene clear colour, leaving the remaining
        // sky transmittance in alpha: swap that clear colour for the real
        // sky. T = 1 (no FX) reproduces the plain sky exactly.
        // Same (bilinear) filter for colour and alpha here - EASU sharpening
        // on the colour alone drew a dark rim around smoke silhouettes.
    // Silhouette split: sky fraction of this pixel (bilinear weight of the
    // sky taps), its sky radiance part, and the depth of the non-sky taps.
    // Aerial perspective + fog act on the object part at the OBJECT depth
    // and on the sky part as sky - applying them at the filtered "almost
    // far" depth extinguished the sky share of every edge pixel twice
    // (the sky radiance already contains the atmosphere): a dark rim
    // around everything in front of the sky, worst looking into the sun.
    float edge_w = (depth >= 0.9999999) ? 1.0 : 0.0;
    // THE PLANET BEHIND THIS PIXEL, ONCE (planet_once): the sky, the wrap round a far edge and the far fade all look along
    // the pixel's own ray. Only where one of them can want it: sky among the depth taps, or land that far off.
    vec3 px_dir = view_ray(gl_FragCoord.xy * pc.viewport.zw);
    vec4 px_planet = vec4(0.0);
    {
        vec4 dg = dz_std(textureGather(history_depth, sample_uv, 0));
        float dg_far = max(max(dg.x, dg.y), max(dg.z, dg.w)), up_m = (pc.atmo.z - 6360.0) * 1000.0;
        // (the far fade's own reach, a little early: `range` below, and the long range's `gone`)
        float fade_m = 0.45 * clamp(1500.0 + up_m * 100.0, 1500.0, 80000.0) * (1.0 - smoothstep(25000.0, 60000.0, up_m));
        bool fades = dg_far > 0.9995 && up_m > fade_m * -px_dir.y;
        if (!kPlain && pc.atmo.x > 0.5 && px_dir.y < 0.0 && (fades || dg_far >= 0.9999999))
            px_planet = planet_surface(px_dir, normalize(pc.sun_dir.xyz));
    }
    vec3  edge_sky = vec3(0.0);
    float obj_depth = depth;
    float sky_w;
    vec4 center_depth = dz_std(textureGather(history_depth, sample_uv, 0));
    {
        vec2 dsz = vec2(textureSize(history_depth, 0));
        vec2 pp  = sample_uv * dsz - 0.5;
        vec2 f   = fract(pp);
        vec4 dg  = center_depth;   // (i0,j1)(i1,j1)(i1,j0)(i0,j0)

        vec4 bw  = vec4((1.0 - f.x) * f.y, f.x * f.y, f.x * (1.0 - f.y), (1.0 - f.x) * (1.0 - f.y));
        vec4 sky_m = vec4(greaterThanEqual(dg, vec4(0.9999999)));
        sky_w = dot(bw, sky_m);
        if (filled) {
            // FSR 3 output with the sky already in it (sky-fill pass before the upscaler).
            // FSR carries no coverage in alpha, and the depth taps are the jittered low-
            // resolution ones - so nothing is rebuilt or split here: the colour stands as
            // it is. A pixel is sky only where all four taps are; any other is treated as
            // the object in it (haze and fog at that object's depth).
            edge_w = (sky_w >= 0.999) ? 1.0 : 0.0;
            if (edge_w < 1.0) {
                float ow = dot(bw, 1.0 - sky_m);
                obj_depth = (ow > 1e-4) ? dot(bw * (1.0 - sky_m), dg) / ow : 0.9999;
            }
        } else if (!taau && pc.tone.x > 7.5) {
            // DLSS output: alpha is the upscaled sky COVERAGE x FX
            // transmittance (deferred writes geometry alpha 0), aligned
            // with the colour by construction. The depth taps come from
            // the JITTERED render-res depth - classifying silhouettes with
            // them put sky on roof pixels (dark rim) and missed it on sky
            // pixels (light rim), shifting every frame.
            float a = clamp(source.a, 0.0, 1.0);
            if (a > 0.002) {
                hdr = refract_native ? textureLod(history_color, sample_uv, 0.0).rgb : source.rgb;
                // DLSS already contains the sky. Only a mixed edge needs
                // its radiance again to separate fog from the background.
                if (sky_w < 0.999) {
                    vec3 dir = view_ray(gl_FragCoord.xy * pc.viewport.zw);
                    vec3 sky_rad = sky_in_fog(scene_sky_on(dir, sample_uv, px_planet), dir);
                    edge_w = a;
                    edge_sky = sky_rad * a;
                }
            } else {
                edge_w = 0.0;             // DLSS says geometry (whatever the depth taps say)
            }
            if (edge_w < 1.0) {
                float ow = dot(bw, 1.0 - sky_m);
                obj_depth = (ow > 1e-4) ? dot(bw * (1.0 - sky_m), dg) / ow : 0.9999;
            }
        } else if (sky_w > 0.0) {
            vec2 uv = gl_FragCoord.xy * pc.viewport.zw;
            vec3 dir = view_ray(uv);
            // Both TAA and TAAU store zero transmission on geometry.
            // Post effects can change the colour grid relative to depth.
            if (refract_native || (!native_size && source.a <= 0.0)) source = textureLod(history_color, sample_uv, 0.0);
            float T = clamp(source.a, 0.0, sky_w);
            vec3 kClear = (pc.sky_color.w > 0.5) ? pc.sky_color.rgb : vec3(0.55, 0.72, 0.95);   // what deferred left in sky pixels
            // Bilinear colour whenever a sky tap is involved: T uses the
            // bilinear weights, so only a bilinear base cancels the clear
            // colour exactly (EASU weights left light / dark edge dots).
            vec3 base = source.rgb;
            vec3 sky_rad = sky_in_fog(scene_sky_on(dir, sample_uv, px_planet), dir);
            hdr = base + (sky_rad - kClear) * T;
            if (sky_w < 0.999) {
                edge_w = sky_w;
                edge_sky = sky_rad * T;
                float ow = dot(bw, 1.0 - sky_m);
                obj_depth = dot(bw * (1.0 - sky_m), dg) / max(ow, 1e-6);
            }
        }
    }
    // FSR1 RCAS — robust contrast-adaptive sharpening on the EASU-
    // upscaled colour. Sharpens texture detail without ringing on
    // edges. Sharpness slider [0..2] is clamped to RCAS's [0..1]
    // range with a 0.5 mid-point so the existing UI defaults still
    // make sense.
    // Runs on the RAW colour, before aerial perspective / fog: the 4
    // neighbours are read raw from history, so sharpening a fogged centre
    // against unfogged neighbours drew a dark outline along every edge
    // in haze (worst looking into the sun).
    if (depth < 0.9999999 && pc.sharpen_params.x > 0.0) {
        vec2 hr_step = pc.viewport.zw;
        vec2 uN = sample_uv + vec2(0.0,  hr_step.y), uS = sample_uv - vec2(0.0, hr_step.y);
        vec2 uE = sample_uv + vec2(hr_step.x, 0.0),  uW = sample_uv - vec2(hr_step.x, 0.0);
        // Never sharpen against the sky: the history holds the CLEAR
        // colour there (the real sky is reconstructed above, per pixel),
        // so the negative lobe pulled every silhouette pixel toward black
        // - the dark contour against the sky, worst while moving.
        vec4 g4 = max(max(dz_std(textureGather(history_depth, uN, 0)), dz_std(textureGather(history_depth, uS, 0))),
                      max(dz_std(textureGather(history_depth, uE, 0)), dz_std(textureGather(history_depth, uW, 0))));
        g4 = max(g4, center_depth);
        float dmax = max(max(g4.x, g4.y), max(g4.z, g4.w));
        if (dmax < 0.9999999) {
            vec3 sN = texture(history_color, uN).rgb;
            vec3 sS = texture(history_color, uS).rgb;
            vec3 sE = texture(history_color, uE).rgb;
            vec3 sW = texture(history_color, uW).rgb;
            float sharpness = clamp(pc.sharpen_params.x * 0.5, 0.0, 1.0);
            hdr = fsr1_rcas(hdr, sN, sS, sE, sW, sharpness);
        }
    }

    // THE SKY WRAPS ROUND A FAR EDGE (2026-12-25, the owner: "edges of mountains against sky. are there tricks to make it less sharp").
    // Through kilometres of air and a lens a bright sky spills over the rim of what stands before it; without that a dark
    // ridge is a paper cut-out, however well its edge is smoothed. The outermost pixels of what is far take some of the sky beside
    // them: two rings of four taps, their radius by the picture's height, nothing nearer than 250 m. The sky keeps its own colour.
    if (!uw && depth > 0.9997 && edge_w < 0.999) {
        float wrap_far = smoothstep(250.0, 900.0, eye_dist(gl_FragCoord.xy * pc.viewport.zw, min(obj_depth, 0.99999)));
        if (wrap_far > 0.0) {
            float px = pc.viewport.y / 1080.0;
            bool has_sky = filled || (!taau && pc.tone.x > 7.5);      // (the picture holds the sky itself; else only the clear colour)
            vec3 sky_sum = vec3(0.0);
            float n_sky = 0.0;
            for (int i = 0; i < 8; ++i) {
                const vec2 kDir[4] = vec2[4](vec2(0.0, -1.0), vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(-1.0, 0.0));
                vec2 dir = kDir[i & 3];
                if (i > 3) dir = vec2(dir.x - dir.y, dir.x + dir.y) * 0.7071;
                float w = i > 3 ? 0.6 : 1.0;
                vec2 q = sample_uv + dir * (i > 3 ? 4.0 : 1.8) * px * pc.viewport.zw;
                if (any(lessThan(q, vec2(0.0))) || any(greaterThan(q, vec2(1.0)))) continue;
                if (dz_std(textureLod(history_depth, q, 0.0).r) < 0.9999999) continue;
                n_sky += w;
                if (has_sky) sky_sum += w * textureLod(history_color, q, 0.0).rgb;
            }
            if (n_sky > 0.0) {
                vec3 sky_c = has_sky ? sky_sum / n_sky : sky_in_fog(scene_sky_on(px_dir, sample_uv, px_planet), px_dir);
                // (no more than twice as bright as a plain sky: the sun's own disc behind a ridge is not smeared over it)
                hdr = mix(hdr, sky_c, wrap_far * min(0.75 * n_sky / 6.4, 0.42));
            }
        }
    }

    // Object / sky parts of this pixel (pure sky: all sky; pure object:
    // all object).
    vec3 hdr_sky = (edge_w >= 1.0) ? hdr : edge_sky;
    vec3 hdr_obj = (edge_w >= 1.0) ? vec3(0.0) : hdr - edge_sky;
    float obj_w  = 1.0 - edge_w;
    float planet_w = 0.0;
    float ltm_strength = pfx.d.ltm.x;

    // Aerial perspective (physical sky): in-scatter + extinction between
    // the camera and every geometry pixel - the distance haze that ties
    // far mountains / forests into the sky colour. Object part only, at
    // the object's own depth (the sky radiance already contains it).
    vec2 uvp = gl_FragCoord.xy * pc.viewport.zw;
    float obj_dist = (obj_w > 0.0) ? eye_dist(uvp, obj_depth) : 0.0;
    // (AN OBJECT UNDER WATER, 2026-12-30: the picture there is the water's surface, laid over the object by deferred_lighting.frag water_over, while
    //  the depth is the object's. Under the horizon that is several times as far, and the foot of a rock in the sea wore the haze of all that
    //  way: a pale patch with its outline on the water. The air ends at the surface.)
    if (obj_dist > 1.0) {
        float mark = texelFetch(u_land_hit, ivec2(uvp * lfx.land_hit.xy), 0).y;
        if (mark < -0.5) { uint n = water_overlay_bits(mark); if ((n & 15u) == uint(lfx.land_hit.z)) obj_dist = min(obj_dist, float(n >> 12) * 0.1); }
    }
    if (!kPlain && !uw && pc.atmo.x > 0.5 && obj_w > 0.0) {      // (nothing under 300 m: aerial_obj_w)
        // (no further than the terrain's depth reaches on the ground, ~1.2 km: above 1 km altitude the
        // far plane moves out and the same clamped depth meant three times the distance - the land
        // turned bluer in a step there)
        // (2026-11-30: a far landmark - a tower 10 km off - takes the same capped haze as the mountains behind it.
        //  By its real distance it was gone altogether at the haze the player has set, lit windows and all, while
        //  the mountains at the same distance stood clear: the two are seen side by side and must agree.)
        // (ONE HAZE, 2026-12-01: near the ground every object already has its haze - ground_haze.glsl, in the
        //  deferred pass and the raymarched ground, which carries this volume's share now. Laid on again here it
        //  counted the same air twice. It eases in from 300 m up, where the ground haze thins: aerial_obj_w.)
        vec4 ap = mix(vec4(0.0, 0.0, 0.0, 1.0), atmo_aerial(uvp, min(obj_dist, 1200.0) * 0.001), aerial_obj_w());
        // (THE CLOUD IN FRONT HAS ITS OWN AIR, 2026-12-27: from the cloud base up the clouds over the land are in the picture
        //  already, and the land's kilometre of haze was laid on them too. Inside a cloud the lower half of the picture was
        //  blue and the upper half grey, with the horizon as a hard line through it. Only what is seen past the cloud takes it.)
        if (pc.atmo.x > 1.5 && obj_depth > 0.9995 && (pc.atmo.z - 6360.0) * 1000.0 > u_exposure.misc2.x)
            ap = mix(ap, vec4(0.0, 0.0, 0.0, 1.0), clamp(sky_cloud(uvp).a, 0.0, 1.0));
        hdr_obj = hdr_obj * ap.a + under_deck(ap.rgb * atmo_sun_illum(), deck_shade()) * obj_w;
    }
    // From the air: the raymarched landscape hands over to the planet's far
    // field behind it by a cross-fade over the outer half of its range
    // (terrain_rm_heightfield.glsl rm_far_limit - keep the two in step), so
    // there is no edge where it ends. The distance is that of the ground
    // under this pixel's ray, which is what the far march hits.
    {
        float alt_m = (pc.atmo.z - 6360.0) * 1000.0;
        // Not for an object in the air in front of the land (the rocket, seen from beside it): a
        // pixel with a real depth (not the far ground's clamped one) that lies well short of
        // where its ray first reaches the ground.
        bool in_air = obj_depth < 0.99998 && view_ray(uvp).y < -1e-4 &&
                      obj_dist < 0.6 * max(alt_m - 220.0, 0.0) / max(-view_ray(uvp).y, 1e-4);
        in_air = in_air || (obj_depth < 0.99998 && view_ray(uvp).y >= -1e-4 && alt_m > 3000.0);
        // THE SAME BLUE AIR AS THE PLANET (2026-12-27): on the way down from orbit the real land came in without it - between 60 and
        // 15 km up a dark green patch with a black sea and a hard edge in the pale blue planet round it. Before the clouds over
        // it, not on them (they stand above most of that air).
        if (!kPlain && !uw && !in_air && obj_w > 0.0 && obj_depth > 0.9995 && pc.atmo.x > 0.5 && alt_m > 1500.0 && view_ray(uvp).y < -1e-4) {
            float mu_;
            vec3 blue = planet_veil(view_ray(uvp), mu_) * smoothstep(1500.0, 6000.0, alt_m) * obj_w;
            if (pc.atmo.x > 1.5 && alt_m > u_exposure.misc2.x) blue *= 1.0 - sky_cloud(uvp).a;
            hdr_obj += blue;
        }
        // THE LONG RANGE (2026-12-23, the owner: "the horizon is seen through the mountains"). The fade below goes by where a ray
        // could first meet the PLAIN; the range stands in front of that, so its slopes under the eye's level faded into the
        // horizon behind it while its summits stood. Its pixels go by the distance the march found (it reaches 32 km:
        // terrain_rm_main_hit.glsl), below and above the eye's level alike.
        float on_range = 0.0;
        // SOMETHING BUILT THAT STANDS BEFORE THE FAR LAND (2026-12-26, the owner: "horizon is seen through the skyscraper"): its depth is
        // its own (the ground's stops at 0.999989, dz_cap), so it is as far as it is, not as far as its ray would meet the plain.
        // (by the part of the record that is filled, not by its size: it is as large as the largest picture so far, and after a
        //  step down in resolution the distances came from another place - far land without its blue in a straight-edged block)
        vec4 land0 = texelFetch(u_land_hit, ivec2(uvp * lfx.land_hit.xy), 0);
        bool built = obj_w > 0.0 && abs(obj_depth - 0.999989) > 4e-7 && !(land0.y == 3.0 && abs(obj_dist - land0.x) < 0.04 * land0.x);
        if (!uw && !built && obj_w > 0.0 && obj_depth > 0.9995 && u_exposure.gf1.y > 0.9999) {
            vec4 land = land0;
            vec3 dir = view_ray(uvp);
            vec2 at = 6360000.0 * u_exposure.gf1.xz + land.x * (dir.x * u_exposure.gf0.xz + dir.z * u_exposure.gf2.xz);     // (home metres)
            if (land.y == 3.0 && at.x < -5000.0 && at.x > -22100.0 && abs(at.y) < 65700.0) {
                // (2026-12-23, evening, the owner: "from altitude, over the new ridge, a large rectangular plane in the distance, white". All
                //  the land of the range's box went into the white band over the horizon past 22 km, its flat ground and views from
                //  above too. Now only what stands up out of the plain is the range; it goes where the march ends at this height,
                //  as the plain beside it does; and seen from above it goes into the far land under it)
                on_range = smoothstep(-5000.0, -5900.0, at.x) * smoothstep(130.0, 330.0, alt_m + land.x * dir.y);
                float reach = clamp(1500.0 + alt_m * 100.0, 1500.0, 80000.0) * (1.0 - smoothstep(25000.0, 60000.0, alt_m));
                float gone = on_range * smoothstep(max(22000.0, 0.45 * reach), max(31000.0, 0.92 * reach), land.x);
                if (gone > 0.0) gone *= plume_open(dir);
                if (gone > 0.0 && pc.atmo.x > 0.5) {
                    vec3 over = atmo_sky_on(normalize(vec3(dir.x, max(dir.y, 0.004), dir.z)), vec4(0.0));
                    if (dir.y < 0.0 && alt_m > 220.0) over = mix(over, atmo_sky_on(dir, px_planet), smoothstep(220.0, 700.0, alt_m));
                    // (What it goes into is what the plain beside it goes into below: under the deck's shade, with the clouds over it.
                    //  Without them the far end of the range was a dark gap with a comb's edge in a closed deck seen from above,
                    //  and a pale patch on a clear day)
                    over = under_deck(over, deck_shade());
                    if (pc.atmo.x > 1.5 && alt_m > u_exposure.misc2.x) {
                        vec4 cl = sky_cloud(uvp);
                        over = over * (1.0 - cl.a) + cl.rgb;
                    }
                    if (fog_closed() > 0.0) { vec4 air4 = fog_before(dir); over = mix(over, over * air4.a + air4.rgb, fog_closed()); }      // (and the rain's air, as the plain)
                    over += air_before(dir);
                    ltm_strength *= 1.0 - gone * (1.0 - smoothstep(1.05, 1.85, land.x / max(reach, 1.0))) * smoothstep(220.0, 1200.0, alt_m);
                    hdr_obj = mix(hdr_obj, over * obj_w, gone);
                    planet_w = gone * obj_w;
                }
            }
        }
        if (!kPlain && !uw && !in_air && on_range < 1.0 && pc.atmo.x > 0.5 && alt_m > 100.0 && alt_m < 60000.0 && obj_depth > 0.9995) {
            vec3 pdir = view_ray(uvp);
            if (pdir.y < -1e-4) {
                float fl = clamp(1500.0 + alt_m * 100.0, 1500.0, 80000.0) * (1.0 - smoothstep(25000.0, 60000.0, alt_m));
                // The distance at which this ray can FIRST meet land: where it passes below the
                // highest ground there is (terrainMaxHeight, ~200 m). Not where it meets the plain:
                // from low down a nearby mountain against the horizon lies on a ray that reaches the
                // plain tens of km away, and was faded out as if it were that far (a white band
                // for a distance between 100 and 300 m up).
                float tp = max(alt_m - 220.0, 0.0) / (-pdir.y);
                float range = tp / max(fl, 1.);
                if (built) range = min(range, obj_dist / max(fl, 1.0));
                float wf = smoothstep(0.45, 0.92, range) * (1.0 - on_range);
                if (wf > 0.0) wf *= plume_open(pdir);
                // At eye level the 220 m plain can be beyond the horizon
                // while Bruna is right in front of it. Keep the local hit
                // along rays crossing the cone before the far fade begins.
                // Project the camera's planet frame onto the home tangent
                // plane so a distant chart cannot inherit this exception.
                if (wf>0. && obj_w>0. && u_exposure.gf1.y>.9999 && alt_m<2100.) {
                    vec2 summit=vec2(-3064.635,2984.268)-6360000.*u_exposure.gf1.xz;
                    vec2 ray=pdir.x*u_exposure.gf0.xz+pdir.z*u_exposure.gf2.xz;
                    // A stored depth is a lower bound even where the terrain
                    // caps it. Leave the distant horizon behind the rim alone.
                    float first=min(.98*obj_dist,.45*fl);
                    float t=clamp(dot(summit,ray)/max(.001,dot(ray,ray)),first,.45*fl);
                    float h=alt_m+t*pdir.y;
                    float radius=560.+2.65*clamp(1021.-h,0.,810.);
                    float flank=1.-smoothstep(radius,radius+320.,length(summit-t*ray));
                    wf*=1.-flank*(1.-smoothstep(1050.,1150.,h))*(1.-smoothstep(1700.,2100.,alt_m));
                }
                // The local exposure map was metered before this blend. On
                // one side it saw dark terrain, on the other the bright
                // atmosphere. Use the common global curve across the join
                // and restore local contrast gradually on either side.
                float join = wf * (1.-smoothstep(1.05,1.85,range)) * smoothstep(220.,1200.,alt_m);
                // (with a cloud before both sides there is no join to see: inside a dark deck the band without local contrast was
                //  itself the line along the horizon)
                if (join > 0. && pc.atmo.x > 1.5 && alt_m > u_exposure.misc2.x) join *= 1. - clamp(textureLod(u_clouds, uvp, 0.).a, 0., 1.);
                ltm_strength *= 1.-join;
                // At the last terrain texel, upscaled coverage can say
                // pure sky while one depth tap still belongs to the dark
                // terrain underneath. Resolve both shares with the same
                // radiance there. Leave silhouettes in front of it alone.
                float nearest = min(min(center_depth.x,center_depth.y),min(center_depth.z,center_depth.w));
                // (The upscaler spreads the last row of dark sea over its neighbours, where every tap of this pixel says sky:
                //  a dashed dark line along the horizon from high up. Look a pixel further.)
                if (edge_w > 0. && alt_m > 1200. && nearest >= .9999999) {
                    vec2 one = 1.6 / vec2(textureSize(history_depth, 0));
                    nearest = min(dz_std(textureLod(history_depth, sample_uv + vec2(0., one.y), 0.).r),
                                  dz_std(textureLod(history_depth, sample_uv - vec2(0., one.y), 0.).r));
                }
                bool rim = edge_w > 0. && nearest >= .99998 && nearest < .9999999 && alt_m > 1200.;
                if (wf > 0.0 && (obj_w > 0. || rim)) {
                    // Into the far field's LAND, and only as far as that has come in (100 - 220 m: on the
                    // ground the landscape ends as it always did). Not into atmo_sky() while it is coming
                    // in: the rest of that is the sky model's below-horizon value, a bright white - the
                    // distance washed out to a white band between 100 and 300 m.
                    vec3 tgt;
                    if (alt_m < 700.) {
                        vec4 plc = px_planet;
                        wf *= plc.a;
                        tgt = plc.rgb;
                        if (plc.a >= .999) tgt = mix(plc.rgb,atmo_sky_on(pdir, px_planet),smoothstep(220.,700.,alt_m));
                    } else {
                        tgt = atmo_sky_on(pdir, px_planet);
                    }
                    tgt = under_deck(tgt, deck_shade());
                    // The near side of the terrain fade already contains
                    // clouds. Carry them on the far side at the same UV.
                    if (pc.atmo.x > 1.5 && alt_m > u_exposure.misc2.x) {
                        vec4 cl = sky_cloud(uvp);
                        tgt = tgt * (1.0 - cl.a) + cl.rgb;
                    }
                    // (and in the rain behind the same air as the land before it and the sky over it)
                    if (fog_closed() > 0.0) { vec4 air4 = fog_before(pdir); tgt = mix(tgt, tgt * air4.a + air4.rgb, fog_closed()); }
                    tgt += air_before(pdir);
                    hdr_obj = mix(hdr_obj, tgt * obj_w, wf);
                    if (rim) hdr_sky = mix(hdr_sky,tgt * edge_w,wf);
                    planet_w = max(planet_w, wf * obj_w);
                }
            }
        }
        // (The volumetric clouds in front of the land are in the colour already: the CLOUDS_OVER
        // pass before the upscaler.)
    }

    vec3 sky_held = hdr_sky;      // (the sky as the picture brought it, before the stars and the moon)
    // Stars, at output resolution, on the sky share of the pixel: only where
    // the sky itself is dark (night, not the twilight glow), hidden by the
    // clouds in front of them and thinned by the overall cloud cover.
    if (!uw && pc.atmo.x > 0.5 && edge_w > 0.0) {
        float star_k = fract(pc.flare_params2.w) / 0.45;
        if (star_k > 0.002) {
            vec3 sdir = view_ray(uvp);
            // Test the geometric horizon first. The planet already fills
            // those pixels, and sampling the sky there shades it again.
            float y_rel = sdir.y - planet_skyline(pc.atmo.z,6360.);
            float sky_l = y_rel > 0. ? dot(atmo_sky_on(sdir, vec4(0.0)), vec3(0.2126, 0.7152, 0.0722)) : 1.;
            float night_k = 1.0 - smoothstep(0.004, 0.05, sky_l);
            if (night_k > 0.0) {
                float cla = pc.atmo.x > 1.5 ? textureLod(u_clouds, sample_uv, 0.0).a : 0.0;
                float px = length(view_ray(uvp + vec2(pc.viewport.z, 0.0)) - sdir);
                float cover = clamp((pc.atmo.x - 2.0) / 0.4, 0.0, 1.0);
                float tclock = fract(pc.sky_color.w) / 0.49 * 64.0;
                vec3 st = star_field(sdir, star_sky_dir(sdir), px, tclock, cover, y_rel);
                hdr_sky += st * (0.11 * star_k * night_k * edge_w * (1.0 - cla) * (1.0 - cla));
            }
        }
    }

    // Froxel volumetric fog (sun shafts / ground fog), after the aerial
    // perspective (fog is the nearer medium): object part to its depth,
    // sky part over the full fog range.
    if (!uw && pc.tone.y > 0.0) {
        if (obj_w > 0.0) {
            vec4 fo = fog_at(uvp, min(obj_dist, pc.tone.y));
            hdr_obj = hdr_obj * fo.a + fo.rgb * obj_w;
        }
        if (edge_w > 0.0) {
            vec4 fsk = fog_at(uvp, pc.tone.y);
            hdr_sky = hdr_sky * fsk.a + fsk.rgb * edge_w;
            // (2026-12-11, a story scene's low sun - lens_fx.cpp moon_misc.z, `look sun_disc`: the disc through the haze.
            //  The froxel haze is one medium out to its far end and took the low sun's disc whole - a glow and no sun. Real
            //  haze in front of a sun 3 degrees up leaves a reddened disc that can be looked at: that share of the disc
            //  atmo_sky drew is given back here, after the haze, with its limb darkened.)
            if (lfx.moon_misc.z > 0.0 && pc.atmo.x > 0.5 && lfx.sun_true.w < 0.5) {
                vec3  sdir = normalize(pc.sun_dir.xyz);
                float c = dot(view_ray(uvp), sdir);
                float disc = smoothstep(0.99996, 0.999985, c);
                if (disc > 0.0) {
                    float mu = clamp((c - 0.99996) / (1.0 - 0.99996), 0.0, 1.0);          // (0 at the limb, 1 in the middle)
                    vec3  ts = textureLod(u_atmo_trans, trans_uv(pc.atmo.z, max(sdir.y, 0.0)), 0.0).rgb;
                    hdr_sky += ts * (disc * (0.55 + 0.45 * sqrt(mu)) * 60.0 * (1.0 - fsk.a) * lfx.moon_misc.z * edge_w) * atmo_sun_illum();
                }
            }
        }
    }
    // (fog_before: the fog and the rain's air before the sky)
    if (lfx.moon_misc.w < 0.0 && !uw && pc.atmo.x > 0.5) {
        vec4 air4 = fog_before(view_ray(uvp));
        // (the sky itself has this air already, sky_in_fog: only the stars and the moon, added since, go behind it)
        hdr_sky = sky_held + (hdr_sky - sky_held) * air4.a;
    }
    hdr = hdr_obj + hdr_sky;
    // A RAINBOW (2026-12-25; weather_forecast.h rainbow, amount in moon_misc.w): 42 degrees round the point opposite the sun,
    // red outside, the sky brighter within it; the second one at 51 with its colours turned about. In the air: it stands
    // before far land and not before what is near.
    if (!kPlain && lfx.moon_misc.w > 0.002 && !uw) {
        float ang = degrees(acos(clamp(-dot(view_ray(uvp), normalize(lfx.sun_true.xyz)), -1.0, 1.0)));
        if (ang < 56.0) {
            float far_k = depth < 0.9999999 ? smoothstep(120.0, 1400.0, eye_dist(sample_uv, depth)) : 1.0;
            vec3 b1 = exp(-pow((vec3(ang) - vec3(42.1, 41.35, 40.6)) / 0.62, vec3(2.0)));
            vec3 b2 = exp(-pow((vec3(ang) - vec3(50.5, 51.8, 53.1)) / 1.05, vec3(2.0))) * 0.28;
            float within = 0.10 * smoothstep(41.0, 38.5, ang) * smoothstep(8.0, 38.0, ang);
            vec3 sunl = pc.sun_color.rgb * pc.sun_color.a;
            hdr += sunl * (b1 + b2 + within) * (0.095 * lfx.moon_misc.w * far_k);
        }
    }
    // THE ICE HALO (2026-12-29; the amount: weather_forecast.h ice_halo): plate crystals in cold air bend the sun by 22 degrees and no
    // less: a ring with a sharp red inner edge that fades outward, the sky within it a shade darker, and a brighter spot on either
    // side at the sun's own height - the sun dogs -, a little further out the higher the sun stands. Before far land as well as the sky.
    if (!kPlain && lfx.ice.x > 0.002 && !uw) {
        vec3 vr = view_ray(uvp), sr = normalize(lfx.sun_true.xyz);
        float cs = dot(vr, sr);
        if (cs > 0.82 && cs < 0.945) {      // 19 .. 35 degrees
            float ang = degrees(acos(clamp(cs, -1.0, 1.0)));
            float far_k = depth < 0.9999999 ? 0.6 * smoothstep(300.0, 3000.0, eye_dist(sample_uv, depth)) : 1.0;
            vec3 past = vec3(ang) - vec3(21.7, 22.05, 22.4);
            vec3 ring = smoothstep(vec3(-0.35), vec3(0.30), past) * exp(-max(past, vec3(0.0)) / 1.9);
            float hs = asin(clamp(sr.y, -1.0, 1.0)), hv = asin(clamp(vr.y, -1.0, 1.0));
            float az = degrees(acos(clamp(dot(normalize(vr.xz), normalize(sr.xz)), -1.0, 1.0)));
            vec3 out_ = vec3(az * cos(hs)) - (vec3(21.9, 22.4, 22.9) + 6.0 * hs * hs);
            float level = degrees(hv - hs);
            vec3 dogs = smoothstep(vec3(-0.5), vec3(0.25), out_) * exp(-max(out_, vec3(0.0)) / 2.4) * exp(-level * level / 1.1) * smoothstep(1.05, 0.55, hs);
            float dim = smoothstep(19.0, 21.0, ang) * (1.0 - smoothstep(21.0, 21.9, ang));
            hdr *= 1.0 - 0.05 * dim * lfx.ice.x * far_k;
            hdr += pc.sun_color.rgb * pc.sun_color.a * (ring * 0.10 + dogs * 0.45) * (lfx.ice.x * far_k * smoothstep(-0.01, 0.03, vr.y + 0.02));
        }
    }
    // Rain on the lens: the drops' rims bend light away (darker), their tops catch a highlight.
    if (lens_spec + lens_rim > 0.0) {
        float hl = dot(hdr, vec3(0.2126, 0.7152, 0.0722));
        hdr = hdr * (1.0 - 0.45 * lens_rim) + vec3(lens_spec) * (1.5 * hl + 0.03);
    }

    // ---- Underwater ----
    // Water takes red within a few metres, green and blue more slowly, and scatters the daylight that comes down through
    // the surface toward the eye: near things keep their colours, far ones sink into blue-green that is bright toward the
    // surface and the sun and dark toward the deep (underwater.glsl uw_veil). On top: the waves' caustics on what faces up,
    // shafts of light in the water, specks drifting in it.
    if (uw) {
        float ut    = pc.brush_indicator.y;
        float turb  = max(pc.brush_indicator.z, 0.05);
        vec4  eh    = pc.inv_view_proj * vec4(uvp * 2.0 - 1.0, dz_buf(0.0), 1.0);
        vec3  eye   = eh.xyz / eh.w;
        vec3  dir   = view_ray(uvp);
        float water_y = eye.y + pc.brush_indicator.x;
        float cam_d = max(-uw_h, 0.0);                             // (this pixel's own depth: its place on the lens)
        float dist  = (depth < 0.9999999) ? eye_dist(sample_uv, depth) : 1e9;
        float t_surf = (dir.y > 1e-3) ? max(cam_d, 0.02) / dir.y : 1e9;      // where the ray leaves still water
        float dw = min(dist, depth < 0.9999999 ? 400.0 : min(t_surf, 400.0));
        vec3  sun = normalize(pc.sun_dir.xyz), usun = uw_sun_dir(sun);
        float sun_up = clamp(sun.y * 1.6, 0.0, 1.0);
        vec3  sunc = pc.sun_color.rgb * pc.sun_color.a;
        vec3  sig = uw_sigma(turb);
        vec2  sun_slope = usun.xz / usun.y;
        if (depth < 0.9999999) {
            vec3  P  = eye + dir * dist;
            float pd = max(water_y - P.y, 0.0);                    // depth of the surface point
            if (dist < 45.0) {
                vec3  nn = cross(dFdx(P), dFdy(P));
                float up = clamp(abs(nn.y) / max(length(nn), 1e-9) * 1.3 - 0.15, 0.55, 1.0);      // (the light comes from above)
                vec2  cq = P.xz + sun_slope * pd;
                // (two nets of lines that drift over each other; softer the deeper - the waves' focus spreads)
                float c  = uw_caustic(cq * 0.42, ut * 0.9 + 23.0) + 0.6 * uw_lines(cq * 0.23 + 3.1, ut * 0.6, 3, mix(7.0, 3.5, clamp(pd / 12.0, 0.0, 1.0)));
                float ck = sun_up * up * exp(-pd * 0.10) * exp(-dist * 0.045) * smoothstep(0.10, 0.60, pd);
                hdr *= 1.0 + (c * 2.1 - 0.35) * ck;
            }
            hdr *= exp(-sig * kUwDown * pd * 0.45) * mix(1.0, 1.65, smoothstep(0.3, 3.0, pd));      // daylight filtered on the way down; the eye opens to it
        } else if (dir.y > 0.0) {
            // THE SURFACE A HAND'S BREADTH OVER THE LENS (2026-12-31). As the lens goes under, the surface is nearer than the nearest thing that is drawn, and what
            // stood there was a sky nobody had painted: black for a tenth of a second. It is what the surface is from below: the
            // mirror of the depths, and straight overhead the window to the sky.
            hdr = mix(uw_veil(normalize(vec3(dir.x, -max(dir.y, 0.04), dir.z)), 200.0, 0.0, sun, sunc, pc.sky_color.rgb, turb), pc.sky_color.rgb, smoothstep(0.60, 0.74, dir.y));
        }
        // (an edge pixel holds a near thing and the far water behind it, as the upscaled colour does: the four depths round it are
        //  mixed by what the water lets through - one depth alone drew a pale outline round everything near)
        {
            vec2  ff = fract(sample_uv * vec2(textureSize(history_depth, 0)) - 0.5);
            vec4  bw4 = vec4((1.0 - ff.x) * ff.y, ff.x * ff.y, ff.x * (1.0 - ff.y), (1.0 - ff.x) * (1.0 - ff.y)), T4;
            float far_d = min(t_surf, 400.0);
            // (past some 50 m a thing is gone for good: what is left of its outline against the open water behind it - two parts in a hundred -
            //  drew a ruled line where the far floor ends)
            for (int i = 0; i < 4; ++i) T4[i] = exp(-sig.g * (center_depth[i] < 0.9999999 ? min(eye_dist(sample_uv, center_depth[i]), 400.0) : far_d));
            dw = -log(max(dot(bw4, T4), 1e-9)) / sig.g;
            dw *= 1.0 + pow(min(dw, 200.0) / 48.0, 4.0);
        }
        vec3 veil = uw_veil(dir, dw, cam_d, sun, sunc, pc.sky_color.rgb, turb);
        // Light shafts: the caustics' soft pattern carried down along the sun's way through the water, brightest looking
        // toward the sun. 14 steps, longer with distance.
        if (sun_up > 0.02 && turb < 3.5) {
            float smax = min(dw, 26.0), acc = 0.0, wsum = 0.0;
            float jit = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
            for (int k = 0; k < 14; ++k) {
                float u0 = (float(k) + 0.35 + 0.3 * jit) / 14.0, sk = smax * u0 * (0.3 + 0.7 * u0);
                vec3  q  = eye + dir * sk;
                float qd = max(water_y - q.y, 0.0);
                vec2  qx = q.xz + sun_slope * qd;
                float wk = (0.3 + 1.4 * u0) * exp(-qd * 0.07 - sk * 0.055);
                acc += wk * uw_lines(qx * 0.085, ut * 0.35 + 7.0, 3, 2.6);
                wsum += wk;
            }
            acc /= max(wsum, 1e-4);
            float toward = max(dot(dir, usun), 0.0);
            veil *= 1.0 + (acc - 0.33) * (0.75 + 1.5 * toward * toward) * sun_up * clamp(smax / 5.0, 0.0, 1.0);
        }
        hdr = hdr * exp(-sig * dw) + max(veil, vec3(0.0));
        // SUSPENDED SEDIMENT (2026-12-01, "marine snow"; brush_indicator.w -2 = off: VIBE_NO_SEA_LIFE):
        // motes fixed in the water, drifting with it and sinking slowly. The view ray crosses slabs
        // 0.45 m apart across the axis it runs most along (world-fixed planes, so the motes keep their
        // place as the eye moves); in each slab a cell of 0.32 m holds a mote by a hash.
        // (2026-12-25: flakes, not white dots - under a millimetre, soft, some brighter; those close to the glass are out of
        //  focus: wide and faint.)
        if (pc.brush_indicator.w > -1.5) {
            vec3  drift = vec3(0.25 * sin(0.21 * ut), -0.012 * ut, 0.25 * cos(0.17 * ut + 1.0)) + vec3(0.06 * sin(0.9 * ut), 0.03 * sin(0.7 * ut + 2.0), 0.06 * cos(1.1 * ut));
            vec3  ad = abs(dir);
            int   ax = ad.x > ad.y ? (ad.x > ad.z ? 0 : 2) : (ad.y > ad.z ? 1 : 2);
            float dax = dir[ax];
            vec3  e0 = eye - drift;
            const float S = 0.45, C = 0.32;
            float first = dax > 0.0 ? (floor(e0[ax] / S) + 1.0) * S : (ceil(e0[ax] / S) - 1.0) * S;
            float pix = max(length(fwidth(dir)), 1e-5);                       // (the angle a pixel spans)
            float mote = 0.0;
            float hg = 0.6 + 2.2 * pow(max(dot(dir, usun), 0.0), 3.0);         // (forward scattering: brighter looking toward the sun)
            for (int i = 0; i < 14; ++i) {
                float plane = first + sign(dax) * S * float(i);
                float tt = (plane - e0[ax]) / dax;
                if (tt > dw || tt <= 0.10) { if (tt > dw) break; continue; }
                vec3  q = e0 + dir * tt;
                if (q.y + drift.y > water_y - 0.03) break;                       // (out of the water)
                vec2  uv2 = ax == 0 ? q.yz : (ax == 1 ? q.xz : q.xy);
                vec2  cid = floor(uv2 / C);
                vec3  hsh = fract(sin(vec3(dot(cid, vec2(127.1, 311.7)), dot(cid, vec2(269.5, 183.3)), dot(cid, vec2(419.2, 371.9))) + plane * 17.13) * 43758.5453);
                if (hsh.z > 0.55) continue;
                vec2  mp = (cid + 0.15 + 0.7 * hsh.xy) * C;
                float sz = hsh.z / 0.55;
                float r  = 0.0004 + 0.0011 * sz * sz * sz;
                float bl = 0.0022 * max(1.2 - tt, 0.0) + pix * tt * 0.75;       // (blur: out of focus near the glass, the pixel's footprint)
                vec2  dd = uv2 - mp;
                float an = hsh.x * 6.28;                                         // (a flake is longer one way)
                dd = vec2(dot(dd, vec2(cos(an), sin(an))) * 0.6, dot(dd, vec2(-sin(an), cos(an))));
                float s2 = r * r + bl * bl;
                mote += exp(-dot(dd, dd) / s2) * min(r * r / s2 * 1.6, 1.0) * exp(-0.12 * tt) * (0.5 + sz);
            }
            vec3 mlight = (sunc * 0.20 * sun_up * hg + pc.sky_color.rgb * 0.22) * exp(-sig * kUwDown * cam_d) * vec3(0.78, 0.95, 0.90);
            hdr += mlight * clamp(mote, 0.0, 1.0);
        }
        vec2 vq = uvp - 0.5;
        hdr *= 1.0 - 0.35 * dot(vq, vq);
    }
    // The film of water along the line: a little darker than what it shows, a thin bright rim where it catches the sky.
    if (uw_line > 0.0) {
        hdr *= 1.0 - 0.38 * uw_line;
        hdr += (pc.sky_color.rgb * 0.5 + pc.sun_color.rgb * pc.sun_color.a * 0.10 * clamp(pc.sun_dir.y * 1.6, 0.0, 1.0)) * vec3(0.85, 1.0, 1.0) * (0.55 * uw_edge);
    }

    // Screen-space sun shafts (crepuscular rays). 24 fixed taps along
    // the line from this pixel toward the sun's screen position; each
    // tap contributes the sun colour iff the tap is a sky pixel (depth
    // sentinel ≥ 0.99999). Geometry occluders along the line silhouette
    // the rays — the classic god-ray look. Cheap: 24 sky-gated depth
    // fetches, one cloud sample. Gated on the user's sun_shaft
    // intensity slider (pc.sun_dir.w) and the sun being in front of the
    // camera (pc.sun_screen.z > 0.5 — same flag the lens-flare uses).
    // Runs BEFORE bloom so the brightened shaft pixels pick up bloom's
    // soft halo for free.
    // Gate on current pixel NOT being sky — without this the shaft
    // accumulation piles full sun-color on top of the sun itself when
    // the user looks into it (every tap is sky, occ saturates to 1).
    // Shafts are a "light streaks through silhouettes onto geometry"
    // effect; the sky already has its own sun disc + bloom + halo.
    // (2026-12-25: not under water - they are the air's, and laid on what is solid only they drew a line along the horizon down there)
    if (!uw && pc.sun_dir.w > 0.001 && pc.sun_screen.z > 0.5 && depth < 0.9999999) {
        vec3 shaft_col = sun_shafts(gl_FragCoord.xy * pc.viewport.zw, depth, 0.0);
        // Only the geometry fraction receives shafts at sky silhouettes.
        shaft_col *= smoothstep(0.15, 0.85, 1.0 - sky_w);
        hdr += shaft_col;
    }

    const vec3 luma709 = vec3(0.2126, 0.7152, 0.0722);
    float before_glow = dot(hdr, luma709);
    // Bloom and lens flare apply on every pixel — including sky. Bloom is
    // one texture() fetch (no more 24-tap spiral); lens-flare early-outs on
    // "sun behind camera" so most non-flare frames exit cheap. Gating on
    // `!is_sky` here used to save fetches on the old shader, but it also
    // hard-cut the lantern's bloom at sky edges — looked like bloom was
    // drawn on the wall and stopped at the sky.
    if (pc.bloom_params.w > 0.5) {
        // No `+ 0.5`: gl_FragCoord.xy is already the pixel center (X.5, Y.5),
        // so `gl_FragCoord.xy * inv_size` is the pixel-center UV. The earlier
        // `+0.5` introduced a half-pixel offset that made bloom appear shifted
        // to the bottom-right of bright sources (= "objects' bloom looks
        // off-set top-left"). Linear sampling on the half-res bloom mip
        // upsamples cleanly with the correct UV.
        vec2 bloom_uv = gl_FragCoord.xy * pc.viewport.zw;
        vec3 bloom = texture(u_bloom, bloom_uv).rgb;
        // Bloom uses additive blending across 7 mip-up passes — each
        // pass adds another mip's contribution to the destination, so
        // the largest mip reads can sum to ~6 × (mip_count) per channel
        // (with the bloom-down cap at 6). Compose's `hdr += bloom *
        // strength` would then add ~8 per channel screen-wide on top
        // of the (TAA-bounded ≤16) hdr — ACES rolls that off to a
        // sky-tinted near-white wash that alternates with the normal
        // frame as RT GI samples land bright vs dim. Cap the bloom
        // contribution per pixel so the additive chain has a hard
        // ceiling regardless of how the chain accumulated.
        // (finite.glsl: min() hands a NaN back as the cap on some drivers - a glow - so by its bits)
        bloom = finite_clamp(bloom, 4.0);
        hdr += bloom * pc.bloom_params.x;
        hdr += film_halation(bloom, before_glow) * (0.55 * pc.bloom_params.x);
    }
    // Lens flare is gated at call-site too: even though lens_flare's
    // first line returns early when disabled, hoisting the test out of
    // the function avoids any driver inlining quirks and makes the
    // disabled-path absolutely free (no function-call setup, no register
    // pressure for the unused locals).
    if (pc.flare_params2.z >= 0.5 && pc.sun_screen.z >= 0.5) {
        vec2 flare_uv = gl_FragCoord.xy * pc.viewport.zw;
        hdr += lens_flare(flare_uv);
    }

    ltm_strength *= local_tone_weight(before_glow, dot(hdr, luma709));
    // (from space the picture is lit evenly, and the local contrast only made the middle of every large cloud bank grey, its edge white)
    ltm_strength *= 1.0 - 0.9 * smoothstep(15.0, 250.0, pc.atmo.z - 6360.0);
    if (uw) ltm_strength = 0.0;      // (under water the open water has the sky's depth and got the sky's gain: a line along the horizon. Its contrast is even as it is)

    // Auto-exposure (eye adaptation). The smallest bloom mip is
    // textureLod-sampled at uv=(0.5, 0.5) — that pixel is roughly the
    // average of the bright-source signal across the screen, which
    // correlates with overall scene brightness (interiors low, open
    // sky high). Compute exposure = pow(target / avg, k) and scale hdr
    // before tonemap. Bloom and lens flare ride along since they're
    // already added; bright-outdoor bloom thus blooms HARDER once the
    // exposure has lifted to compensate for indoor darkness.
    //
    // sharpen_params.y carries auto_exposure_strength (0 = off, 1 =
    // full adaptation). 0.5 default is enough to get the "step out
    // into sun and squint" effect without flattening contrast.
    // (2026-11-26: the metering is a 256-bin histogram in exposure.comp - percentiles, sky
    // weighted 1 : 4, the dark-scene curve and the indoor term; see post_fx.cpp. The old
    // centre-weighted average and its 0.7 - 1.6 clamp are gone. Strength 0 = off: only the
    // manual compensation applies.)
    if (pfx.d.valid > 0.5) hdr = night_eyes(hdr, pfx.d.avg * pfx.d.expo.w, pfx.d.expo.w, pfx.d.fog3.w);
    hdr *= pfx_exposure(pfx.d);

    // NaN / inf guard — any single corrupt pixel before tonemap (e.g. a
    // path-traced bounce that happened to land on a sun-disk halo and
    // compounded to inf) propagates through bloom, eventually painting
    // the whole frame and triggering surface flicker. Clamp finite
    // values defensively.
    hdr = finite_clamp(hdr, 64.0);       // (by its bits - finite.glsl)

    int tm = int(pc.tone.x + 0.5) & 7;
    vec3 mapped = tone_curve(hdr, tm, pfx.d.look.x, pfx_look_L(pfx.d), pfx.d.look.y);
    // Under trees, preserve the separation between shaded foliage and sun flecks.
    // Back off local exposure fusion only in the low midtones of nearby surfaces.
    float wood = 0.0;
    if (pfx.d.ltm2.z > 0.001 && !uw) {
        float y = dot(mapped, luma709);
        wood = pfx.d.ltm2.z * obj_w * (1.0 - smoothstep(24.0, 76.0, obj_dist))
             * smoothstep(0.001, 0.014, y) * (1.0 - smoothstep(0.035, 0.19, y));
        ltm_strength *= 1.0 - 0.30 * wood;
    }
    // Local tone mapping (exposure fusion, ltm_*.comp): the low-resolution guided fit of the
    // fused luma against this luma gives the gain for this pixel (post_fx.glsl).
    // (2026-11-30) The fit's coefficients are AVERAGED over a window before use - the guided
    // filter's second step (mean a, mean b), which was missing: neighbouring low-resolution
    // texels can fit very different slopes, and bilinear blending of those alone showed as
    // hard-edged rectangles of gain wherever the picture is bright and flat (lamp halos in fog
    // at night). Four bilinear taps one texel out on the diagonals = a 4x4 tent mean; the
    // slope is kept >= 0 (a negative one would invert local contrast).
    if (ltm_strength > 0.0 && pfx.d.ltm2.y > 0.5) {
        // (2026-12-07, the edge-aware path: ltm_base.comp) the gain of the 4 x 4 nearest low-resolution texels, each by a tent
        // two texels wide and by how near its luma is to this pixel's - a sky pixel beside a dark roof takes the sky's gain.
        // (2 x 2 was too few: where all four held some of the edge, a sky pixel took their gain - darker squares by the twigs)
        vec2 lsz = vec2(textureSize(u_ltm, 0));
        vec2 st = gl_FragCoord.xy * pc.viewport.zw * lsz - 0.5;
        ivec2 i0 = ivec2(floor(st)) - 1; vec2 fr = st - vec2(i0);
        // (the pixel's brightness as the tone mapping's texels saw it - the history, exposed, in stops (ltm_base.comp) - not the
        //  colour here, which compose has hazed, bloomed and flared since: by that the texels were matched wrongly, in blocks)
        vec3 lsrc = (native_size && !uw && max(lfx.lens.x, lfx.lens.y) <= 0.5)
                  ? source.rgb : textureLod(history_color, gl_FragCoord.xy * pc.viewport.zw, 0.0).rgb;
        if (pfx.d.expo3.z < 0.5 && depth >= 0.9999999) lsrc = vec3(pfx.d.expo3.y);      // (ltm_lum.comp: the sky not in the history)
        float lp = log2(max(dot(clamp(lsrc, vec3(0.0), vec3(64.0)), vec3(0.2126, 0.7152, 0.0722)) * pfx_exposure(pfx.d), 1e-5)), gs = 0.0, ws = 0.0;
        for (int k = 0; k < 16; ++k) {
            ivec2 o = ivec2(k & 3, k >> 2);
            vec2 q = texelFetch(u_ltm, clamp(i0 + o, ivec2(0), ivec2(lsz) - 1), 0).xy;
            vec2 dd = max(2.0 - abs(fr - vec2(o)), 0.0);
            float dl = (q.y - lp) / 0.4;      // (0.4 of a stop)
            float wq = dd.x * dd.y * (exp(-0.5 * dl * dl) + 1e-4);
            gs += wq * q.x; ws += wq;
        }
        mapped = pfx_ltm_apply_gain(mapped, gs / max(ws, 1e-6), ltm_strength);
    } else if (ltm_strength > 0.0) {
        vec2 luv = gl_FragCoord.xy * pc.viewport.zw;
        vec2 lt = 1.0 / vec2(textureSize(u_ltm, 0));
        vec2 lab = 0.25 * (textureLod(u_ltm, luv + vec2(-lt.x, -lt.y), 0.0).xy + textureLod(u_ltm, luv + vec2(lt.x, -lt.y), 0.0).xy
                         + textureLod(u_ltm, luv + vec2(-lt.x,  lt.y), 0.0).xy + textureLod(u_ltm, luv + vec2(lt.x,  lt.y), 0.0).xy);
        lab.x = max(lab.x, 0.0);
        mapped = pfx_ltm_apply(mapped, lab, ltm_strength);
    }
    // One luminance gain for all channels, independent of the player's contrast pivot.
    mapped *= 1.0 - 0.08 * wood;
    // Tone controls applied post-tonemap, pre-sRGB. Order: brightness
    // (linear scale) -> contrast (pivot around 0.5) -> gamma curve.
    float brightness = max(pc.sharpen_params.w, 0.001);
    float contrast   = max(pc.sharpen_params.z, 0.001);
    float gamma_v    = max(pc.sun_screen.w,    0.001);
    mapped *= brightness;
    mapped = clamp((mapped - 0.5) * contrast + 0.5, 0.0, 1.0);
    mapped = pow(mapped, vec3(1.0 / gamma_v));
    {   // (the picture's contrast: compose_response.glsl)
        float mid = 0.16;
        if (pfx.d.valid > 0.5) mid = dot(tone_curve(vec3(pfx.d.avg * pfx_exposure(pfx.d)), tm, pfx.d.look.x, pfx_look_L(pfx.d), pfx.d.look.y), vec3(0.2126, 0.7152, 0.0722));
        mapped = film_contrast(mapped, clamp(0.72 * mid, 0.02, 0.15), u_exposure.grade2.w, smoothstep(0.006, 0.06, mid));
    }

    // ---- Colour grading (display-linear). The controls are in the per-frame block
    // (u_exposure.grade / grade2, frame.cpp), as the numbers they are. ----
    float g_temp  = u_exposure.grade.x;
    float g_sat   = u_exposure.grade.y;
    float g_vib   = u_exposure.grade.z;
    float g_frame = u_exposure.grade.w;
    float g_split = u_exposure.grade2.x, g_grain = u_exposure.grade2.y, g_vig = u_exposure.grade2.z;
    {
        const vec3 kL = vec3(0.2126, 0.7152, 0.0722);
        // White balance: scale red against blue, luminance preserved.
        vec3 wb = vec3(1.0 + 0.16 * g_temp, 1.0, 1.0 - 0.20 * g_temp);
        mapped *= wb / dot(wb, kL);
        // Split toning: cool shadows, warm highlights (the classic film look).
        float Y = dot(mapped, kL);
        vec3 sh = vec3(0.90, 1.00, 1.10), hi = vec3(1.08, 1.00, 0.88);
        vec3 tone = mix(sh / dot(sh, kL), hi / dot(hi, kL), smoothstep(0.15, 0.75, Y));
        mapped *= mix(vec3(1.0), tone, g_split);
        // Saturation, then vibrance (lifts muted colours, leaves vivid ones).
        Y = dot(mapped, kL);
        mapped = mix(vec3(Y), mapped, g_sat);
        float mx = max(mapped.r, max(mapped.g, mapped.b)), mn = min(mapped.r, min(mapped.g, mapped.b));
        float cs = (mx - mn) / max(mx, 1e-4);
        mapped = mix(vec3(Y), mapped, 1.0 + g_vib * (1.0 - cs) * 0.8);
        mapped = grade_to_gamut(mapped, Y);
    }

    // Brush size indicator. Drawn in tonemapped LDR (post-aces) so the
    // ring colour reads the same in any lighting. Reconstruct this
    // pixel's world position from its depth value, compare its world
    // XZ distance to the brush radius, and tint pixels within a thin
    // band on either side of the radius. Skipped for background
    // pixels (depth ≈ 1) so the ring doesn't draw on the sky.
    if (pc.brush_indicator.w > 0.5 && depth < 0.9999999) {
        vec2 uv = gl_FragCoord.xy * pc.viewport.zw;
        // NDC for this pixel - same convention as view_ray(): the
        // projection already carries the Vulkan Y flip, so ndc.y = 2uv-1
        // (the old 1-2uv mirrored the ring). Vulkan z range is [0,1].
        vec4 ndc = vec4(uv * 2.0 - 1.0, dz_buf(depth), 1.0);
        vec4 wp_h = pc.inv_view_proj * ndc;
        vec3 world = wp_h.xyz / wp_h.w;
        float d = length(world.xz - pc.brush_indicator.xy);
        float radius   = pc.brush_indicator.z;
        float ring_w   = max(0.04, radius * 0.025);
        // Smooth triangular band around the radius — fully tinted at
        // |d - radius| = 0, falling off to 0 at |d - radius| = ring_w.
        float band = 1.0 - clamp(abs(d - radius) / ring_w, 0.0, 1.0);
        // Soft inner fill so the brush footprint reads at a glance —
        // 8% strength inside the ring; ring itself is the bright edge.
        float fill = (d < radius) ? 0.08 : 0.0;
        vec3 ring_color = vec3(0.2, 0.95, 1.0);   // cyan, reads on any terrain
        mapped = mix(mapped, ring_color, clamp(band * 0.85 + fill, 0.0, 1.0));
    }

    // Subtle cinematic vignette. Radial darkening from screen centre —
    // ~8% drop at the corners, zero through the centre 60% of the frame.
    // Cheap (1 length, 1 smoothstep) and always on; deliberately mild so
    // it reads as atmosphere not as a black border.
    {
        vec2 ndc = gl_FragCoord.xy * pc.viewport.zw * 2.0 - 1.0;
        float r  = length(ndc);
        float vig = 1.0 - 0.60 * g_vig * smoothstep(0.6, 1.4, r);
        mapped *= vig;
    }

    // Output dither. Triangular distribution (the sum of two uniform
    // randoms, +-1 LSB): unlike a +-0.5 LSB uniform dither it leaves no
    // stripes of alternately noisy and clean pixels along the quantisation
    // steps of a dark gradient. Independent per colour channel (no coloured
    // bands), white rather than interleaved-gradient noise (that one has a
    // visible diagonal weave in near-black areas), and re-seeded every
    // frame so the eye averages it away.
    // Colour-blind filter (accessibility setting): a 3x3 matrix in display-linear (post_fx.glsl).
    if (pfx.d.look.w > 0.5) mapped = pfx_colorblind(mapped, int(pfx.d.look.w + 0.5));
    vec3 dith;
    {
        uvec2 dp = uvec2(gl_FragCoord.xy);
        uint ds = dp.x * 1973u + dp.y * 9277u + uint(fract(pc.sky_color.w) * 131072.0) * 26699u;
        vec3 a, b;
        ds = ds * 747796405u + 2891336453u; ds = ((ds >> ((ds >> 28u) + 4u)) ^ ds) * 277803737u; a.x = float((ds >> 22u) ^ ds) / 4294967295.0;
        ds = ds * 747796405u + 2891336453u; ds = ((ds >> ((ds >> 28u) + 4u)) ^ ds) * 277803737u; b.x = float((ds >> 22u) ^ ds) / 4294967295.0;
        ds = ds * 747796405u + 2891336453u; ds = ((ds >> ((ds >> 28u) + 4u)) ^ ds) * 277803737u; a.y = float((ds >> 22u) ^ ds) / 4294967295.0;
        ds = ds * 747796405u + 2891336453u; ds = ((ds >> ((ds >> 28u) + 4u)) ^ ds) * 277803737u; b.y = float((ds >> 22u) ^ ds) / 4294967295.0;
        ds = ds * 747796405u + 2891336453u; ds = ((ds >> ((ds >> 28u) + 4u)) ^ ds) * 277803737u; a.z = float((ds >> 22u) ^ ds) / 4294967295.0;
        ds = ds * 747796405u + 2891336453u; ds = ((ds >> ((ds >> 28u) + 4u)) ^ ds) * 277803737u; b.z = float((ds >> 22u) ^ ds) / 4294967295.0;
        // Avoid coloured speckles in deep shadow. Keep a little correlated
        // dither above black to break up bands without lifting black pixels.
        float shadowY = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
        float visible = smoothstep(0.002, 0.038, shadowY);
        vec3 triNoise = a + b - 1.0;
        dith = mix(vec3(triNoise.r * 0.36), triNoise, visible) * smoothstep(0.0, 0.0015, shadowY);                       // -1 .. 1, triangular
        // Film grain: one more triangular random (same for the three channels).
        // Its size is set in PERCEPTUAL terms and converted to linear with the
        // slope of the display curve at this brightness: strongest in the
        // midtones, fading to nothing in black and white. (It used to be a
        // fixed linear amount with a floor, which the display encoding blew
        // up in the shadows: black areas came out as coarse noise several
        // steps tall.)
        if (g_grain > 0.0) {
            float ga, gb;
            ds = ds * 747796405u + 2891336453u; ds = ((ds >> ((ds >> 28u) + 4u)) ^ ds) * 277803737u; ga = float((ds >> 22u) ^ ds) / 4294967295.0;
            ds = ds * 747796405u + 2891336453u; ds = ((ds >> ((ds >> 28u) + 4u)) ^ ds) * 277803737u; gb = float((ds >> 22u) ^ ds) / 4294967295.0;
            float Yg = clamp(dot(mapped, vec3(0.2126, 0.7152, 0.0722)), 0.0, 1.0);
            float e = pow(Yg, 0.4545);                                   // perceptual brightness
            float shape = 4.0 * e * (1.0 - e) * 0.85 + 0.15 * smoothstep(0.0, 0.12, e) * (1.0 - smoothstep(0.9, 1.0, e));
            float slope = 2.2 * pow(max(Yg, 1e-5), 0.5455);              // d(linear) / d(perceptual)
            mapped = max(mapped + (ga + gb - 1.0) * g_grain * 0.035 * (1.0 - 0.30 * shape) * shape * slope * smoothstep(0.012, 0.075, shadowY), vec3(0.0));
        }
    }
    if (pc.tone.z > 0.0) {
        // HDR10 output. `mapped` is the SDR display-linear image (same
        // look as SDR); expand only its highlights toward the display
        // peak with y / (1 - a*y^4) on luminance (slope 1 and identity
        // through the midtones, f(1) = peak / paper), then BT.709 ->
        // BT.2020, scale to nits and PQ-encode (SMPTE ST 2084).
        float P = max(pc.tone.w / pc.tone.z, 1.0);
        // THE SKY IS NOT A HIGHLIGHT (2026-12-13, agent "render": "a flat band of pure white over the horizon", from the
        // ground and from floor 33). The expansion below is for highlights - a lamp, a glint, the sun. The clear sky near the
        // horizon is a broad, smooth area at 0.85 - 0.97 of the SDR curve; stretched by it to 2 - 5 x paper white (up to the
        // display's peak) with its channels already at 1, the last ten degrees over the horizon came out as one flat white
        // band at several hundred nits - in the picture (and the screenshots, which clip above paper white) the same white.
        // The sky's share of a pixel keeps the SDR grading (paper-relative: a bright, graded haze); only the sun and the glow
        // round it (about 6 degrees) are still expanded. Geometry is untouched.
        // (The clouds in front of land and sea are the sky's as well, 2026-12-27: seen from the air they were burnt out to a
        //  flat white, with a step along the horizon where the same cloud went on before the sky.)
        float cloud_w = 0.0;
        if (!uw && pc.atmo.x > 1.5 && depth > 0.9995 && edge_w < 1.0 && (pc.atmo.z - 6360.0) * 1000.0 > u_exposure.misc2.x)
            cloud_w = (1.0 - edge_w) * textureLod(u_clouds, sample_uv, 0.0).a;
        planet_w = max(planet_w, cloud_w);
        if (edge_w + planet_w > 0.0) {
            float sun_k = smoothstep(0.995, 0.99996, dot(view_ray(gl_FragCoord.xy * pc.viewport.zw), normalize(pc.sun_dir.xyz)));
            P = mix(P, mix(1.0, P, sun_k), clamp(edge_w + planet_w, 0.0, 1.0));
        }
        vec3 pq = hdr_encode_pq(hdr_display_nits(mapped, pc.tone.z, P));
        outColor = vec4(pq + dith / 1023.0, 1.0);
        return;
    }
    // 8-bit output: dithered after encoding so dark gradients don't band.
    vec3 enc = to_srgb(mapped);
    enc += dith / 255.0;
    outColor = vec4(enc, 1.0);
}
#endif  // SKY_FILL
