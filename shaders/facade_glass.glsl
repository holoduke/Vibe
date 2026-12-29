// facade_glass.glsl - part of cube.frag (included there) and of deferred_lighting.frag (the constants). A CURTAIN WALL (2026-12-29;
// the towers of the city at the old mill, tools/planet/make_highmill.py): the material of texture index -92 .. -95. One quad may be a
// whole side of a tower: its texture coordinates count the bays (x, one a unit) and the storeys (y, one a unit, whole at the floor line),
// and every pixel finds out itself what it is:
//   the frame   mullions on the bay lines, a transom on the floor line and one under the window's head
//   the spandrel  the opaque glass before the edge of the floor
//   the pane    the glass with a room behind it (interior_window.glsl)
// Each pane hangs a little out of true, as real ones do: what a tower mirrors is broken up pane by pane. That is what makes glass read as
// glass from a kilometre.
//
// THE MIRROR IS NOT DRAWN HERE. This shader gives the light that comes THROUGH the glass and what the frame reflects, and marks the pixel
// (material 5, gbuffer1.a = 1, .b = how much it mirrors head-on, gbuffer0.rgb the mirror's colour); the lighting pass adds what stands
// before the glass: the sky-view picture with the real clouds (car_coat_sky), and within kFgRays of the eye a ray for each pixel
// (refl_trace.comp) - the tower across the street, the trees, the cars.
#ifndef VIBE_FACADE_GLASS_GLSL
#define VIBE_FACADE_GLASS_GLSL
const float kFgRays0 = 190.0, kFgRays1 = 260.0;      // m: all of the mirror by rays within the first, none beyond the second
// The mirror's share at an angle: `head_on` as marked (the frame's part of the pixel is already out of it).
float fg_mirror(float head_on, float ndv) {
    return head_on + (1.0 - head_on) * pow(1.0 - clamp(ndv, 0.0, 1.0), 5.0) * min(1.0, head_on * 9.0);
}
#ifdef FG_SURFACE
struct FgStyle {
    vec3  through;      // what a pass through the glass leaves
    float head_on;      // the coating's mirror, head-on
    vec2  frame;        // half a mullion's width (bays), half a transom's height (storeys)
    float sill;         // the spandrel's height (storeys)
    float room_bays;    // bays to a room
    vec3  metal;        // the frame's colour
    vec3  spandrel;     // the spandrel's backing
    bool  flats;
    float hang;         // how far a pane hangs out of true (radians)
};
FgStyle fg_style(int k) {
    if (k == 1) return FgStyle(vec3(0.46, 0.36, 0.25), 0.21, vec2(0.022, 0.012), 0.20, 3.0, vec3(0.17, 0.10, 0.055), vec3(0.050, 0.032, 0.020), false, 0.0050);   // bronze
    if (k == 2) return FgStyle(vec3(0.40, 0.44, 0.45), 0.13, vec2(0.030, 0.014), 0.05, 2.0, vec3(0.055, 0.052, 0.048), vec3(0.030), false, 0.0036);              // dark: between stone piers
    if (k == 3) return FgStyle(vec3(0.78, 0.82, 0.80), 0.09, vec2(0.016, 0.009), 0.00, 3.0, vec3(0.42, 0.42, 0.41), vec3(0.30), true, 0.0030);                   // clear: flats
    return FgStyle(vec3(0.38, 0.46, 0.48), 0.29, vec2(0.018, 0.010), 0.22, 3.0, vec3(0.46, 0.48, 0.50), vec3(0.055, 0.075, 0.090), false, 0.0058);               // ice: silver blue
}
struct FgPixel { vec3 light; vec3 tint; vec3 n; float mirror; };

// The share of a pixel of width w that a line of half width h on the whole numbers covers at x.
float fg_line(float x, float w, float h) {
    if (w >= 1.0) return 2.0 * h;
    float d = x - round(x);
    return clamp((clamp(d + 0.5 * w, -h, h) - clamp(d - 0.5 * w, -h, h)) / max(w, 1e-5), 0.0, 1.0);
}
// The frame's own light (near by there are real fins before it, lit as everything is). It knows nothing of the shade the next tower
// throws, so it takes the same soft daylight the rooms behind have, and never stands out white from a wall in the shade.
vec3 fg_frame_light(vec3 col, vec3 N) { return col * iw_day_light(N) * 0.42; }
// THE LIT WINDOWS FROM FAR (night): rooms smaller than a pixel would average to one even glow; a city's windows never do. The rooms are
// taken together in clusters that stay about two pixels wide - of 1, 2, 4 .. rooms - each cluster lit or not, with less contrast the
// more rooms it stands for. x the rooms, w: rooms to a pixel.
float fg_clusters(vec2 id, vec2 w, float lit) {
    float l = clamp(log2(max(max(w.x, w.y) * 2.2, 1.0)), 0.0, 6.0), l0 = floor(l);
    float a = iw_hash(floor(id / exp2(l0)) + 3.1 * l0), b = iw_hash(floor(id / exp2(l0 + 1.0)) + 3.1 * (l0 + 1.0));
    float sa = step(a, lit) / lit, sb = step(b, lit) / lit, k = 1.0 / (1.0 + 0.35 * l);
    return mix(1.0, mix(sa, sb, l - l0), k);
}

FgPixel facade_glass(vec3 P, vec3 Ng, vec2 uv, float night, int kind, float seed, vec3 tint) {
    FgStyle s = fg_style(kind);
    vec2  w = max(fwidth(uv), vec2(1e-5));
    vec3  d = normalize(P - scene.camera_pos.xyz);
    if (dot(d, Ng) > 0.0) Ng = -Ng;
    vec2  cell = floor(uv), f = uv - cell;
    float mull = fg_line(uv.x, w.x, s.frame.x);
    float tran = max(fg_line(uv.y, w.y, s.frame.y), s.sill > 0.0 ? fg_line(uv.y - s.sill, w.y, s.frame.y) : 0.0);
    float frame = clamp(mull + tran - mull * tran, 0.0, 1.0);
    // is this the spandrel? (as a share: from far both are in one pixel)
    float sp = s.sill > 0.0 ? clamp((s.sill - f.y) / w.y + 0.5, 0.0, 1.0) : 0.0;
    sp = mix(sp, s.sill, smoothstep(0.35, 1.0, w.y));

    // the pane hangs out of true: less, and in the end not at all, as it gets smaller than a few pixels
    vec2  pane = vec2(cell.x, cell.y * 2.0 + step(s.sill, f.y) + seed * 131.0);
    float seen = 1.0 - smoothstep(0.10, 0.45, max(w.x, w.y));
    vec2  tilt = (vec2(iw_hash(pane), iw_hash(pane + 57.7)) - 0.5) * 2.0;
    tilt *= abs(tilt) * s.hang * seen;                       // (most hang nearly true, a few do not)
    vec3  T = normalize(cross(vec3(0.0, 1.0, 0.0), Ng) + vec3(1e-6, 0.0, 0.0)), B = cross(Ng, T);
    vec3  n = normalize(Ng + T * tilt.x + B * tilt.y);

    // the room behind (offices: the room shader's floors 3 .. 14, flats: 15 and up; twelve storeys, then on with other rooms)
    vec2  ruv = vec2(uv.x / s.room_bays, uv.y);
    float turn = floor(cell.y / 12.0);
    ruv = vec2(ruv.x + 61.0 * turn + 977.0 * seed, mod(cell.y, 12.0) + (s.flats ? 18.0 : 3.0) + min(f.y, 0.999));
    float far_k;
    vec3  room = interior_room(P, Ng, ruv, night, max(w.x / s.room_bays * 0.5, w.y), far_k);
    float far_r = smoothstep(0.10, 0.45, max(w.x / s.room_bays, w.y));
    vec3  mean = interior_window_room_mean(night, Ng);
    vec2  rooms = vec2(floor(uv.x / s.room_bays), cell.y) + seed * vec2(977.0, 0.0);
    if (night > 0.01) {
        // a storey in seven works late: all its lights on
        float late = s.flats ? 0.0 : step(iw_hash(vec2(cell.y, seed * 7.0 + 2.3)), 0.14);
        vec3  office = vec3(0.95, 0.93, 0.86) * 0.62;
        float level = 0.75 + 0.5 * iw_hash(rooms + 9.1);
        room += late * night * office * level * 0.42 * (0.55 + 0.45 * smoothstep(s.sill, 1.0, f.y)) * (1.0 - far_k);
        mean *= fg_clusters(rooms, w / vec2(s.room_bays, 1.0), 0.34);
        mean += late * night * office * 0.30;
        // (each room its own lamps: an office from warm to neutral, a flat warm; bright enough to be seen through a coated pane from the street)
        float t = iw_hash(rooms + 4.4);
        vec3  lamp = mix(vec3(1.16, 0.86, 0.56), vec3(1.0, 0.98, 0.94), s.flats ? 0.45 * t * t : t);
        room *= mix(vec3(1.0), 2.5 * lamp, night);
        mean *= mix(vec3(1.0), 2.5 * mix(lamp, vec3(1.07, 0.92, 0.75), far_r), night);
    }
    room = mix(room, mean, max(far_r, far_k));
    vec3  back = s.spandrel * (0.35 * iw_day_light(Ng)) * (1.0 - night);
    float F = fg_mirror(s.head_on, dot(-d, n));
    vec3  through = mix(room * pow(s.through, vec3(2.0 - night)), back, sp) * (1.0 - F);

    FgPixel o;
    o.light = mix(through, fg_frame_light(s.metal, Ng), frame);
    o.tint = tint;
    o.n = n;
    o.mirror = s.head_on * (1.0 - frame);
    return o;
}
#endif
#endif
