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

// THE ROOMS WHERE SOMETHING GOES ON (2026-12-30): a pane whose storey is under nought (the city's shop storeys and ground floors) has no
// office behind it but a bar, a gallery, a green lounge or a room to play in, by its number. The same box and arithmetic as interior_room.
// uv: x rooms along the wall (to the right as seen by up x Ng), y 0 floor .. 1 ceiling. foot: a pixel, in rooms.
vec3 fg_neon(float h) {
    return h < 0.28 ? vec3(0.08, 0.72, 1.0) : h < 0.56 ? vec3(1.0, 0.10, 0.50) : h < 0.78 ? vec3(0.48, 0.20, 1.0) : vec3(1.0, 0.50, 0.12);
}
vec3 fg_venue(vec3 P, vec3 Ng, vec2 uv, float night, float foot, out float far_k) {
    const vec3 K = vec3(5.25, 3.5, 5.0);                      // width, height, depth, metres
    vec2  id = vec2(floor(uv.x), 3.0), f = vec2(fract(uv.x), clamp(uv.y, 0.0, 1.0));
    float h0 = iw_hash(id), h1 = iw_hash(id + 17.3), h2 = iw_hash(id + 41.9), h3 = iw_hash(id * 1.7 + 5.1);
    int   kind = int(h0 * 3.999);
    vec3  A = fg_neon(h1), warm = vec3(1.0, 0.74, 0.46);
    far_k = smoothstep(0.12, 0.5, foot);
    vec3  mean = kind == 1 ? vec3(0.60, 0.58, 0.55) : 0.17 * warm + 0.24 * A;
    if (far_k >= 1.0) return mean * mix(0.7, 1.0, night);

    vec3  d = normalize(P - scene.camera_pos.xyz), up = vec3(0.0, 1.0, 0.0), T = normalize(cross(up, Ng));
    vec3  rd = vec3(dot(d, T), d.y, max(dot(d, -Ng), 1e-3)) / K, ro = vec3(f, 0.0);
    rd.xy += vec2(lessThan(abs(rd.xy), vec2(1e-6))) * 1e-6;
    float tx = (step(0.0, rd.x) - ro.x) / rd.x, ty = (step(0.0, rd.y) - ro.y) / rd.y, tz = 1.0 / rd.z, t = min(tz, min(tx, ty));
    vec3  hit = ro + rd * t, sp = hit, col, glow = vec3(0.0);
    vec2  q = t == tz ? hit.xy : hit.zy, m = q * vec2(t == tz ? K.x : K.z, K.y);      // (on a wall: 0..1, and metres)
    bool  back = t == tz, floor_ = t == ty && rd.y < 0.0, ceil_ = t == ty && rd.y > 0.0;
    vec2  p = hit.xz * K.xz;                                                          // (on the floor and the ceiling, metres)
    vec3  velvet = mix(vec3(0.42, 0.05, 0.10), vec3(0.04, 0.22, 0.26), step(0.5, h2));

    if (kind == 0) {                                          // A BAR: shelves of bottles lit from behind
        col = vec3(0.11, 0.075, 0.055) * (0.75 + 0.25 * step(0.12, fract(m.x * 3.3)));
        if (back && abs(q.x - 0.5) < 0.42 && q.y > 0.34 && q.y < 0.86) {
            float r = (q.y - 0.34) / 0.13, fy = fract(r) * 0.455, n = floor(m.x / 0.095) + 61.0 * floor(r), b = iw_hash(vec2(n, h2 * 50.0));
            float bx = abs(fract(m.x / 0.095) - 0.5) * 0.095, tall = 0.24 + 0.10 * iw_hash(vec2(n, 3.0));
            glow = mix(warm, A, 0.35) * (0.16 + 0.75 * exp(-fy * 6.0));
            if (b > 0.12 && fy < tall && bx < (fy < tall - 0.09 ? 0.034 : 0.012))
                glow *= (b < 0.35 ? vec3(0.95, 0.42, 0.08) : b < 0.55 ? vec3(0.10, 0.45, 0.20) : b < 0.75 ? vec3(0.75, 0.80, 0.85) : b < 0.88 ? vec3(0.08, 0.25, 0.70) : vec3(0.65, 0.06, 0.10)) * 0.8;
            if (fy > 0.43) glow = vec3(0.0);
            col = vec3(0.03);
        }
        if (floor_) col = vec3(0.05, 0.045, 0.05);
        if (ceil_) { col = vec3(0.035); vec2 e = abs(hit.xz - vec2(0.5, 0.55)) - vec2(0.36, 0.30); glow = A * 1.6 * (1.0 - smoothstep(0.004, 0.012, abs(max(e.x, e.y)))); }
    } else if (kind == 1) {                                   // A GALLERY: pale walls, two big pictures, a thing of light on a plinth
        col = vec3(0.72, 0.71, 0.68);
        float side = back ? abs(q.x - 0.5) - 0.23 : q.x - 0.55, wide = back ? 0.17 : 0.24;
        vec2  a = vec2(side / wide, (q.y - 0.52) / 0.27);
        if (!floor_ && !ceil_ && max(abs(a.x), abs(a.y)) < 1.0) {
            float s = back ? step(0.5, q.x) : 2.0 + step(0.0, rd.x), g = iw_hash(id + 7.0 * s + 2.2);
            vec3  c0 = fg_neon(iw_hash(id + 3.0 * s)), c1 = vec3(0.92, 0.88, 0.80), c2 = vec3(0.03, 0.04, 0.10);
            float v = g < 0.35 ? sin(9.0 * length(a - vec2(0.3, 0.2)) + 3.0 * a.x) : g < 0.7 ? sin(6.0 * a.y + 2.5 * sin(3.0 * a.x + 9.0 * g)) : (length(a) - 0.55) * 6.0;
            col = max(abs(a.x), abs(a.y)) > 0.955 ? vec3(0.02) : mix(mix(c2, c0, smoothstep(-0.7, 0.0, v)), c1, smoothstep(0.35, 0.8, v));
        }
        if (floor_) col = vec3(0.34, 0.33, 0.32) * (0.94 + 0.06 * step(0.012, min(fract(p.x), fract(p.y))));
        if (ceil_) { vec2 c = vec2(fract(p.x / 1.05) - 0.5, abs(hit.z - 0.45) * K.z); if (c.y < 0.03) col = vec3(0.02); if (c.y < 0.075 && abs(c.x) < 0.07) glow = vec3(2.4, 2.2, 1.9); }
    } else if (kind == 2) {                                   // A GREEN LOUNGE: a wall that grows, a ring of light on it
        col = vec3(0.20, 0.15, 0.11);
        if (back) {
            vec2  c = floor(m * vec2(9.0, 11.0) + vec2(0.5 * floor(m.y * 11.0), 0.0)), w = fract(m * vec2(9.0, 11.0) + vec2(0.5 * floor(m.y * 11.0), 0.0)) - 0.5;
            float l = iw_hash(c + 9.0 * h2), z = iw_hash(floor(m * 1.7) + 4.0);
            col = mix(vec3(0.035, 0.12, 0.035), vec3(0.14, 0.30, 0.07), l) * mix(0.55, 1.25, z) * (1.15 - 1.5 * dot(w, w)) + vec3(0.30, 0.03, 0.12) * step(0.965, l);
            float ring = abs(length(m - vec2(0.5, 0.56) * K.xy) - 0.78);
            glow = A * (2.2 * (1.0 - smoothstep(0.018, 0.034, ring)) + 0.16 * exp(-ring * 5.0));
        }
        if (floor_) col = vec3(0.26, 0.17, 0.10) * (0.8 + 0.2 * step(0.04, fract(p.x * 6.0)));
        if (ceil_) { float s = fract(p.x * 5.0); col = vec3(0.30, 0.20, 0.12) * step(0.35, s); if (mod(floor(p.x * 5.0), 6.0) < 0.5 && s < 0.35) glow = warm * 1.5; }
    } else {                                                  // A ROOM TO PLAY IN: one wall a screen, lines of light in the corners
        col = vec3(0.075, 0.06, 0.12);
        vec2  a = (q - vec2(0.5, 0.54)) / vec2(0.38, 0.29);
        if (back && max(abs(a.x), abs(a.y)) < 1.0) {          // (a sun in stripes over a net of light)
            float y = a.y + 0.18, s = length((a - vec2(0.0, 0.16)) * vec2(1.75, 1.0)), z = 1.0 / max(-y, 0.05);
            glow = y > 0.0 ? mix(vec3(0.42, 0.06, 0.40), vec3(0.03, 0.02, 0.16), smoothstep(0.0, 0.9, y)) : vec3(0.02, 0.01, 0.07);
            if (y > 0.0 && s < 0.62 && fract(a.y * 8.0) > 0.42 - 0.55 * a.y) glow = mix(vec3(1.0, 0.16, 0.42), vec3(1.0, 0.72, 0.20), smoothstep(-0.1, 0.65, a.y)) * 1.3;
            if (y < 0.0) glow += vec3(0.10, 0.75, 1.0) * (step(0.90, fract(a.x * z * 1.6 + 0.05)) + step(0.86, fract(z * 1.3))) * smoothstep(0.0, 0.25, -y) * 0.8;
            col = vec3(0.0);
        } else if (!floor_ && !ceil_ && min(hit.x, 1.0 - hit.x) < 0.012 && hit.z > 0.96) glow = A * 1.8;
        if (!back && !floor_ && !ceil_ && abs(q.y - 0.30) < 0.007) glow = A * 1.4;
        if (floor_) col = vec3(0.05, 0.04, 0.075);
        if (ceil_) { col = vec3(0.03); float e = min(min(hit.x, 1.0 - hit.x) * K.x, (1.0 - hit.z) * K.z); glow = A * 1.8 * (1.0 - smoothstep(0.02, 0.05, abs(e - 0.35))); }
    }
    col *= 0.70 + 0.30 * smoothstep(0.0, 0.12, min(min(hit.x, 1.0 - hit.x), min(hit.y, 1.0 - hit.y)));

    // what stands in it: planes parallel to the glass, nearest first wins (interior_room)
    float tb = t;
    #define FG_PLANE(Z) float tp = (Z) / rd.z; vec3 fh = ro + rd * tp; bool in_ = tp < tb
    #define FG_PUT(C, G) { tb = tp; sp = fh; col = C; glow = G; }
    if (kind == 0) {
        { FG_PLANE(0.44); float s = abs(fract(fh.x * 5.0) - 0.5) * 1.05; if (in_ && abs(fh.x - 0.5) < 0.4) { if (abs(fh.y - 0.215) < 0.014 && s < 0.17) FG_PUT(velvet, vec3(0.0)) else if (fh.y < 0.205 && (s < 0.020 || (s < 0.13 && fh.y < 0.012))) FG_PUT(vec3(0.03), vec3(0.0)) } }
        { FG_PLANE(0.56); if (in_ && abs(fh.x - 0.5) < 0.44 && fh.y < 0.315) { if (fh.y > 0.295) FG_PUT(vec3(0.34, 0.31, 0.28), vec3(0.0)) else if (fh.y > 0.278) FG_PUT(vec3(0.0), A * 2.0) else FG_PUT(vec3(0.17, 0.085, 0.05) * (0.6 + 0.4 * step(0.25, fract(fh.x * 34.0))), A * 0.10 * smoothstep(0.0, 0.28, fh.y)) }
          float x = (abs(fh.x - 0.5) > 0.14 ? abs(fh.x - 0.5) - 0.28 : fh.x - 0.5) * K.x, y = (fh.y - 0.66) * K.y;
          if (in_ && x * x + y * y < 0.0170) FG_PUT(vec3(0.0), warm * 2.6) else if (in_ && abs(x) < 0.008 && y > 0.0) FG_PUT(vec3(0.02), vec3(0.0)) }
    } else if (kind == 1) {
        FG_PLANE(0.46); vec2 e = (fh.xy - vec2(0.5, 0.45)) * K.xy; float r = abs(length(e) - 0.24);
        if (in_ && r < 0.035) FG_PUT(vec3(0.0), A * 2.4) else if (in_ && abs(e.x) < 0.24 && fh.y < 0.36) FG_PUT(vec3(0.80), A * 0.10 * smoothstep(0.1, 0.36, fh.y))
    } else if (kind == 2) {
        { FG_PLANE(0.40); float x = abs(fh.x - 0.5) * K.x; if (in_ && ((x < 0.55 && abs(fh.y - 0.115) < 0.008) || (x < 0.03 && fh.y < 0.115) || (x < 0.22 && fh.y < 0.010))) FG_PUT(vec3(0.05), vec3(0.0)) }
        { FG_PLANE(0.62); float x = (fh.x - 0.5) / 0.31, top = 0.235 - 0.05 * pow(abs(x), 9.0); if (in_ && abs(x) < 1.0 && fh.y < top && fh.y > 0.03) FG_PUT(velvet * 1.5 * (0.70 + 0.30 * smoothstep(0.0, 0.06, abs(fract(x * 1.5 + 0.5) - 0.5)) - 0.25 * step(fh.y, 0.12)), vec3(0.0))
          vec2 e = (fh.xy - vec2(h3 > 0.5 ? 0.12 : 0.88, 0.44)) * K.xy; if (in_ && dot(e, e) < 0.026) FG_PUT(vec3(0.0), warm * 2.4) else if (in_ && ((abs(e.x) < 0.012 && e.y < 0.0) || (abs(e.x) < 0.13 && fh.y < 0.01))) FG_PUT(vec3(0.04), vec3(0.0)) }
    } else {
        FG_PLANE(0.50); vec2 e = vec2((abs(fh.x - 0.5) - 0.19) / 0.105, fh.y / 0.27);
        if (in_ && abs(e.x) < 1.0 && e.y < 1.0 - 0.25 * pow(abs(e.x), 6.0) && (e.y < 0.52 || abs(e.x) < 0.80)) FG_PUT(vec3(0.16, 0.14, 0.24) * (0.7 + 0.3 * e.y), abs(abs(e.x) - 0.70) < 0.05 && e.y < 0.9 ? A * 0.9 : vec3(0.0))
    }
    #undef FG_PUT
    #undef FG_PLANE

    // its light: the pendants' pool, the pictures' wash from above, the ring, the screen
    vec3 l;
    if (kind == 0) { vec3 e = (sp - vec3(0.5, 0.62, 0.56)) * K * vec3(0.55, 1.0, 1.0); l = warm * (0.18 + 1.5 / (1.0 + 1.1 * dot(e, e))) + A * 0.10; }
    else if (kind == 1) l = vec3(1.0, 0.96, 0.90) * (0.34 + 0.52 * smoothstep(0.0, 0.95, sp.y) * smoothstep(0.25, 1.0, sp.z));
    else if (kind == 2) { vec3 e = (sp - vec3(h3 > 0.5 ? 0.12 : 0.88, 0.44, 0.60)) * K; l = warm * (0.42 + 1.6 / (1.0 + 1.2 * dot(e, e))) + A * 0.45 * smoothstep(0.3, 1.0, sp.z); }
    else l = A * 0.55 + vec3(0.75, 0.30, 0.60) * 1.3 * smoothstep(0.0, 1.0, sp.z);
    vec3 lamps = 1.9 * col * l + 1.3 * glow;                  // (through a tinted pane, beside lit shops: brighter than such a room is)
    vec3 room = lamps * mix(0.7, 1.0, night) + col * iw_day_light(Ng) * 0.16 * mix(1.35, 0.45, clamp(sp.z, 0.0, 1.0)) * (1.0 - night);
    return mix(room, mean * mix(0.7, 1.0, night), far_k);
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
    // (a wall whose bays are counted the other way round: its rooms turn with it, or they would shift the wrong way as the eye moves)
    if (dFdx(uv.x) * dot(dFdx(P), T) + dFdy(uv.x) * dot(dFdy(P), T) < 0.0) ruv.x = -ruv.x;
    bool  venue = cell.y < 0.0;                              // (a storey under nought: fg_venue)
    float far_k;
    vec3  room = venue ? fg_venue(P, Ng, vec2(ruv.x, f.y), night, max(w.x / s.room_bays * 0.5, w.y), far_k)
                       : interior_room(P, Ng, ruv, night, max(w.x / s.room_bays * 0.5, w.y), far_k);
    float far_r = smoothstep(0.10, 0.45, max(w.x / s.room_bays, w.y));
    vec3  mean = interior_window_room_mean(night, Ng);
    vec2  rooms = vec2(floor(uv.x / s.room_bays), cell.y) + seed * vec2(977.0, 0.0);
    if (venue) { mean = room; }
    else if (night > 0.01) {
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
