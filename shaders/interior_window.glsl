// interior_window.glsl - part of cube.frag (included there). THE ROOM BEHIND A WINDOW, WITHOUT THE ROOM
// (2026-11-30; the trick is known as interior mapping, van Dongen 2008, and is what the big engines'
// "fake interiors" are): a pane of the tower (material -7, tools/tower/make_tower.py) is one quad, and
// behind every one of its 4 600 windows a room is seen - with a back wall, side walls, a floor and a
// ceiling that shift against each other as the eye moves, as a real room's do.
//
// How: the pane's texture coordinates say which room this is (x: half a bay a unit, so a room is two
// bays wide; y: the floor) and where in its window the pixel lies. The ray from the eye through that
// point is carried into the room's own box (width 5.4 m, height 4 m, depth 6 m as 0..1 each way) and
// met with the box's five inner faces by arithmetic - no geometry, no texture.
//
// ROOMS THAT READ AS ROOMS (2026-12-13, agent "tower3"; the owner: "Ritler's room looks different than
// the others ... make other rooms also visible"). Floors 3..14 are offices, floors 15 and up flats (a
// few office floors among them). A flat's room is one of three kinds by its hash - a living room (a
// sofa's back, an armchair, a floor lamp, a TV and its cabinet on the back wall, a rug), a bedroom (the
// bed's foot, a headboard, a wardrobe on a side wall, a bedside lamp), a kitchen-diner (base and wall
// cabinets, a table and chairs, a pendant). Furniture is a few planes parallel to the glass at their own
// depths, each a silhouette by arithmetic, so it shifts against the walls as the eye moves. Curtains
// (pleated, at the room's two sides, some drawn half), sheers or venetian blinds hang in front.
// LIGHT: by day the room is lit by the daylight through the glass - bright by the window, dim at the
// back - and almost no lamp is on (4 %); at night a third of the flats and a fifth of the offices are
// lit, and a lit room is lit BY ITS LAMP (a pool round the floor lamp, the pendant, the bedside lamp:
// the fall-off from the lamp's place in the box), not evenly; a few dark rooms have a TV's blue glow.
float iw_hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

// THE FACADE FROM AFAR (2026-12-01, "from a distance the skyscraper is a bit transparent"). It was
// a sky-coloured cut-out: every pane mirrored the SKY whichever way it faced - 0.55 .. 1.15 x the sky
// colour even where the mirrored ray points down at the land and the sea - and every room had the
// same light, sun side or shade side. From a kilometre the rooms are their dim average, so what
// was left was the sky's own hue on every face, and the haze added more of it. A real curtain
// wall mirrors its surroundings: the sky above the horizon (bright toward the sun, paler and darker
// low down), the land and the sea below it - much darker than the sky - and the faces toward the
// sun are lit inside, those away from it are not. So the face of a tower differs from face to
// face and from top (sky) to foot (ground), and reads as a building, not a hole.
//
// What the glass mirrors in the direction r (the scene's own sky and sun numbers, as every lit
// surface uses them; below the horizon a ground of land and sea lit by the sun and the sky, the
// horizon's haze over the first degrees).
vec3 iw_environment(vec3 r) {
    vec3  L = normalize(scene.sun_direction.xyz);
    vec3  sun = scene.sun_color.rgb * scene.sun_color.a * step(0.0, L.y);
    vec3  horizon = scene.sky_color.rgb * 0.55 + scene.sun_color.rgb * 0.10;
    vec3  sky = mix(horizon, scene.sky_color.rgb, sqrt(clamp(r.y, 0.0, 1.0)));
    float h = max(dot(r, L), 0.0); h *= h; h *= h; h *= h;
    sky += sun * 0.08 * h;                                            // (brighter toward the sun)
    vec3  ground = vec3(0.075, 0.085, 0.085) * (sun * max(L.y, 0.0) + scene.sky_color.rgb * 0.6);
    return mix(sky, ground, smoothstep(0.0, 0.10, -r.y));
}

// The daylight that reaches a room through a face with outward normal Ng: the sky's, and the sun's
// where the face looks toward it (a sunlit room is bright, one on the shade side is not).
vec3 iw_day_light(vec3 Ng) {
    vec3  L = normalize(scene.sun_direction.xyz);
    float sun_in = 0.15 + 0.85 * max(dot(Ng, L), 0.0);
    return scene.sun_color.rgb * scene.sun_color.a * sun_in + 0.5 * scene.sky_color.rgb;
}

// A room's light averaged over all the rooms and over the window (what interior_window gives from
// afar): the surfaces (~0.5 on average, x the daylight's fall-off into the room ~0.8), a third of the
// rooms lit at night (mean level 0.675, the lamp's pool ~0.55 of the room on average), curtains and
// blinds over ~18 % of the glass. Keep in step with the numbers in interior_window.
vec3 interior_window_room_mean(float night, vec3 Ng) {
    vec3  day_light = iw_day_light(Ng);
    const vec3 tone = vec3(0.95, 0.85, 0.72);
    vec3  room_day = 0.45 * day_light * 0.16 * 0.8 + vec3(0.9, 0.88, 0.82) * 0.25 * 0.04 * 0.05;
    vec3  room_night = 0.30 * tone * 0.675 * (0.45 * 0.55 * 0.75 + 0.03 * 1.9);
    vec3  blind_c = vec3(0.72, 0.68, 0.60) * mix(day_light * 0.30, 0.30 * tone * 0.675 * 0.8, night);
    return mix(mix(room_day, room_night, night), blind_c, 0.18);
}

// The glass over a room's light: tinted, and a mirror of the surroundings by the angle (Fresnel).
// d: from the eye. glint: how much of the sun's glint is kept (none from afar: one pane in a pixel).
// TINTED GLASS (2026-12-01, "the facade is too bright before the haze"): a curtain wall's glass is
// tinted - it lets through some 40 - 50 % (more of the green), and mirrors 5 - 8 % head-on, rising
// only at a grazing angle. Daylight in a room passes the glass twice (in, and back out to the eye):
// T^2; a lamp's light at night once: T. It was a near-clear 0.72 - 0.86 once, which made the
// facade by day brighter than the land round it, and pale in the haze.
// (Ritler's five bays on floor 33 are real glass - material g_t_glass, a -3 pane tinted to match:
// place.pkg; its tint is glass_shade's, internal.h - keep the two looking alike.)
const vec3 kIwGlassT = vec3(0.42, 0.52, 0.50);
vec3 iw_glass(vec3 room, vec3 d, vec3 Ng, float night, float glint) {
    float cosv = clamp(dot(-d, Ng), 0.0, 1.0);
    float F = 0.06 + 0.94 * pow(1.0 - cosv, 5.0);
    vec3  r = reflect(d, Ng);
    vec3  env = iw_environment(r);
    env += scene.sun_color.rgb * scene.sun_color.a * pow(max(dot(r, normalize(scene.sun_direction.xyz)), 0.0), 600.0) * 6.0 * glint;
    return room * pow(kIwGlassT, vec3(2.0 - clamp(night, 0.0, 1.0))) * (1.0 - F) + env * F * mix(1.0, 0.25, night);
}

// THE HOME TOWER MIRRORS THE REAL SKY (2026-12-30; seen in the film: its side away from the sun stood there as a black slab against a bright
// sea). iw_glass has the surroundings as two colours, 6 % of them head-on. Its panes are coated now, as the towers' of Neo City are
// (facade_glass.glsl): the lighting pass lays the sky with its clouds and the land in them (facade_sky.glsl fg_outside), and each hangs a
// little out of true. No rays: gbuffer1.b over 0.5 says so (kIwMirrorOnly + the share head-on).
const float kIwMirrorOnly = 0.5, kIwCoat = 0.15;
const vec3  kIwCoatTint = vec3(0.86, 0.95, 1.0);
// The light that comes through the glass from the room; n: the pane as it hangs.
vec3 iw_through(vec3 room, vec3 d, vec3 n, float night) {
    float F = kIwCoat + (1.0 - kIwCoat) * pow(1.0 - clamp(dot(-d, n), 0.0, 1.0), 5.0);
    return room * pow(kIwGlassT, vec3(2.0 - clamp(night, 0.0, 1.0))) * (1.0 - F);
}

// A box in the plane of a piece of furniture: inside [lo, hi] (x, y of the room's box).
bool  iw_in(vec2 q, vec2 lo, vec2 hi) { return all(greaterThanEqual(q, lo)) && all(lessThanEqual(q, hi)); }

// P: the pixel's place on the pane (world). Ng: the pane's outward normal. uv: as above.
// night: 0 day .. 1 night. Returns the light that comes off the pane toward the eye (HDR).
bool iw_tower(vec3 p) {
    vec2 delta=p.xz-scene.tower_info.xy;
    return scene.tower_info.w>=0.0 && dot(delta,delta)<39.0*39.0;
}
vec3 iw_far_room(float night, vec3 n, vec3 p) {
    float gain=iw_tower(p)?mix(1.0,min(1.35,scene.tower_info.w*2.7),night):1.0;
    return interior_window_room_mean(night,n)*gain;
}
// Distance between a view ray and a limb in room metres.
float iw_limb(vec3 p,vec3 ray,vec3 a,vec3 b,float radius) {
    vec3 v=b-a, w=p-a;
    vec3 across=v-ray*dot(ray,v);
    float h=clamp(dot(w,across)/max(1e-5,dot(across,across)),0.0,1.0);
    vec3 d=w-v*h;
    return length(d-ray*dot(d,ray))-radius;
}
// The room's light alone, before the glass over it. far_k: how far the rooms are averaged (0 near .. 1 a storey is two pixels or less).
// foot: a pixel's size on the facade, in storeys.
vec3 interior_room(vec3 P, vec3 Ng, vec2 uv, float night, float foot, out float far_k) {
    const vec3 kRoom = vec3(5.4, 4.0, 6.0);                  // width, height, depth, metres
    vec2  id = floor(uv);
    vec2  f  = fract(uv);
    // (the pane begins 0.95 m over the floor - the spandrel - which is v = 0.24: f.y runs 0.24 .. 1)
    vec3  d  = normalize(P - scene.camera_pos.xyz);
    vec3  up = vec3(0.0, 1.0, 0.0);
    vec3  T  = normalize(cross(up, Ng));                      // along the facade
    // the ray in the room's box: x across, y up, z in (all 0..1)
    vec3  rd = vec3(dot(d, T), dot(d, up), dot(d, -Ng)) / kRoom;
    rd.z = max(rd.z, 1e-4);
    vec3  ro = vec3(f.x, f.y, 0.0);
    float tx = rd.x > 0.0 ? (1.0 - ro.x) / rd.x : (rd.x < 0.0 ? -ro.x / rd.x : 1e9);
    float ty = rd.y > 0.0 ? (1.0 - ro.y) / rd.y : (rd.y < 0.0 ? -ro.y / rd.y : 1e9);
    float tz = 1.0 / rd.z;
    float t  = min(tz, min(tx, ty));
    vec3  hit = ro + rd * t;

    float h0 = iw_hash(id), h1 = iw_hash(id + 17.3), h2 = iw_hash(id + 41.9), h3 = iw_hash(id * 1.7 + 5.1);
    float h4 = iw_hash(id + vec2(3.7, 91.1)), h5 = iw_hash(id * 2.3 + 11.7);
    // what the room is: offices on floors 3..14 (and one floor in five above), flats over them
    bool tenant=iw_tower(P) && id.y>=3.0 && id.y<72.0 && id.y!=33.0;
    float power=0.0;
    if (tenant) {
        int row=int(id.y)-3-int(id.y>33.0);
        uint mask=scene.tower_rooms[row/4][row%4];
        power=float((mask>>uint(int(id.x)&28))&15u)/15.0;
    }
    bool is_flat=tenant || (id.y>=15.0 && iw_hash(vec2(id.y,7.7))>0.2);
    int   kind = is_flat ? (h4 < 0.45 ? 0 : (h4 < 0.75 ? 1 : 2)) : 3;          // 0 living, 1 bedroom, 2 kitchen-diner, 3 office
    vec3  wall_c = is_flat ? mix(vec3(0.80, 0.77, 0.71), mix(vec3(0.60, 0.65, 0.68), vec3(0.78, 0.64, 0.50), h1), 0.55 * h0)
                        : mix(vec3(0.66, 0.66, 0.64), vec3(0.56, 0.60, 0.64), h1);
    vec3  fabric = mix(mix(vec3(0.30, 0.33, 0.36), vec3(0.55, 0.40, 0.26), h5), vec3(0.20, 0.26, 0.22), step(0.7, h2));
    vec3  wood = mix(vec3(0.42, 0.30, 0.19), vec3(0.62, 0.50, 0.36), h3);
    // where the room's lamp is (the box's terms) - its light pool at night
    float sx = 0.12 + 0.30 * h5, zs = 0.55 + 0.15 * h4;                      // (the sofa's left end and depth)
    vec3  lamp_p = kind == 0 ? vec3(sx - 0.05, 0.40, zs) : (kind == 1 ? vec3(0.22, 0.20, 0.92) : (kind == 2 ? vec3(0.5, 0.70, 0.5) : vec3(0.5, 0.97, 0.5)));

    vec3 col;
    float lamp = 0.0;                                          // a surface that is itself a light
    vec3  sp = hit;                                            // the point the light falls on (the box's terms)
    if (t == tz) {                                             // THE BACK WALL
        col = wall_c;
        vec2 q = hit.xy;
        if (kind == 0) {                                       // a TV on a low cabinet; a picture over the cabinet's end
            if (iw_in(q, vec2(0.28, 0.0), vec2(0.72, 0.12))) col = wood * 0.7;
            if (iw_in(q, vec2(0.36, 0.20), vec2(0.64, 0.38))) { col = vec3(0.025); }
            if (iw_in(q, vec2(0.76, 0.40), vec2(0.90, 0.60))) col = mix(vec3(0.12, 0.20, 0.34), vec3(0.62, 0.36, 0.16), h3);
        } else if (kind == 1) {                                // a padded headboard, two pictures over it
            if (iw_in(q, vec2(0.28, 0.0), vec2(0.72, 0.30))) col = fabric * (0.85 + 0.15 * step(0.5, fract(q.x * 14.0)));
            if (iw_in(q, vec2(0.33, 0.40), vec2(0.46, 0.55)) || iw_in(q, vec2(0.54, 0.40), vec2(0.67, 0.55))) col = mix(vec3(0.70, 0.66, 0.58), vec3(0.20, 0.30, 0.42), h2);
        } else if (kind == 2) {                                // base and wall cabinets, a counter, a splashback
            if (q.x > 0.04 && q.x < 0.96) {
                if (q.y < 0.22) col = mix(vec3(0.85, 0.84, 0.80), vec3(0.18, 0.22, 0.26), step(0.5, h1)) * (0.8 + 0.2 * step(0.04, fract(q.x * 6.0)));
                else if (q.y < 0.235) col = vec3(0.75, 0.73, 0.70);
                else if (q.y < 0.40) col = vec3(0.70, 0.70, 0.68);
                else if (q.y < 0.62) col = mix(vec3(0.85, 0.84, 0.80), vec3(0.18, 0.22, 0.26), step(0.5, h1)) * (0.85 + 0.15 * step(0.04, fract(q.x * 6.0)));
            }
        } else {                                               // an office: a door, a board or shelves
            if (h2 < 0.45) { if (abs(q.x - (0.25 + 0.5 * h3)) < 0.085 && q.y < 0.56) col = vec3(0.20, 0.13, 0.08); }
            else if (h2 < 0.75) { if (abs(q.x - 0.5) < 0.22 && abs(q.y - 0.50) < 0.12) col = vec3(0.86, 0.87, 0.86); }
            else { if (q.y > 0.05 && q.y < 0.55) col *= 0.55 + 0.45 * step(0.5, fract(q.y * 6.0)) * step(0.15, fract(q.x * 9.0 + h3)); }
        }
        // (a doorway to the flat's hall at one side, in half the flats)
        if (is_flat && h1 > 0.5 && abs(q.x - (h1 > 0.75 ? 0.08 : 0.92)) < 0.05 && q.y < 0.54) col = wall_c * 0.25;
    } else if (t == ty) {
        if (rd.y > 0.0) {                                      // THE CEILING
            col = vec3(0.80, 0.79, 0.76);
            if (kind == 3) {                                   // (offices: tiles, some of them lit panels)
                vec2 g = fract(hit.xz * vec2(4.0, 5.0));
                vec2 c = floor(hit.xz * vec2(4.0, 5.0));
                col = vec3(0.74);
                if (mod(c.x + c.y, 2.0) < 0.5 && g.x > 0.12 && g.x < 0.88 && g.y > 0.2 && g.y < 0.8) lamp = 1.0;
            } else if (kind != 2) {                            // (flats: two downlights)
                vec2 a = (hit.xz - vec2(0.3, 0.45)) * kRoom.xz, b = (hit.xz - vec2(0.7, 0.45)) * kRoom.xz;
                if (min(dot(a, a), dot(b, b)) < 0.012) lamp = 0.6;
            }
        } else {                                               // THE FLOOR: boards and a rug in a flat, carpet in an office
            if (is_flat) {
                col = wood * (0.86 + 0.14 * iw_hash(floor(vec2(hit.x * 16.0, hit.z * 3.0 + floor(hit.x * 16.0) * 0.37))));
                if (kind != 2 && iw_in(hit.xz, vec2(0.18, 0.30), vec2(0.82, 0.82))) col = mix(vec3(0.52, 0.46, 0.38), vec3(0.30, 0.10, 0.08), h2) * (0.9 + 0.1 * step(0.06, min(min(hit.x - 0.18, 0.82 - hit.x), min(hit.z - 0.30, 0.82 - hit.z))));
            } else col = mix(vec3(0.16, 0.17, 0.20), vec3(0.24, 0.18, 0.13), h1);
        }
    } else {                                                   // A SIDE WALL
        col = wall_c * 0.88;
        vec2 q = hit.zy;
        bool right = rd.x > 0.0;
        if (kind == 1 && right && iw_in(q, vec2(0.30, 0.0), vec2(0.85, 0.60))) col = wood * (0.75 + 0.25 * step(0.03, fract(q.x * 3.6)));       // the wardrobe
        if (is_flat && !right && iw_in(q, vec2(0.40, 0.38), vec2(0.62, 0.58))) col = mix(vec3(0.66, 0.50, 0.30), vec3(0.22, 0.34, 0.40), h5);         // a picture
        if (kind == 2 && iw_in(q, vec2(0.0, 0.0), vec2(0.45, 0.22))) col = mix(vec3(0.85, 0.84, 0.80), vec3(0.18, 0.22, 0.26), step(0.5, h1));       // the kitchen's run turns the corner
    }
    // (the corners are darker)
    col *= 0.78 + 0.22 * smoothstep(0.0, 0.10, min(min(hit.x, 1.0 - hit.x), min(hit.y, 1.0 - hit.y)));

    // FURNITURE: planes parallel to the glass, nearest first wins (each a silhouette; tp: where the ray meets it)
    float tbest = t;
    #define IW_PLANE(Z) float tp = (Z) / rd.z; vec3 fh = ro + rd * tp; bool nearer = tp < tbest && tp > 0.0
    if (kind == 0) {
        {   // the sofa's back (it faces the TV): rounded at its ends, lighter on top
            IW_PLANE(zs);
            float w = 0.48, m = sx + 0.5 * w;
            float top = 0.205 - 0.035 * pow(abs(fh.x - m) / (0.5 * w), 8.0);
            if (nearer && abs(fh.x - m) < 0.5 * w && fh.y < top) { tbest = tp; sp = fh; col = fabric * (0.75 + 0.25 * smoothstep(top - 0.02, top, fh.y)); }
            // the floor lamp beside it: a pole and a shade (the shade glows when the room is lit)
            if (nearer && tp <= tbest && ((abs(fh.x - lamp_p.x) < 0.005 && fh.y < 0.38) || (abs(fh.x - lamp_p.x) < 0.035 - 0.012 * (fh.y - 0.33) / 0.09 && fh.y > 0.33 && fh.y < 0.42))) {
                tbest = tp; sp = fh; col = fh.y > 0.33 ? vec3(0.90, 0.84, 0.70) : vec3(0.05); lamp = fh.y > 0.33 ? 0.9 : 0.0;
            }
        }
        {   // an armchair nearer the window, at the other side
            IW_PLANE(0.32);
            float ax = sx > 0.3 ? 0.08 : 0.74;
            if (nearer && fh.x > ax && fh.x < ax + 0.16 && fh.y < 0.19 - 0.04 * step(0.025, min(fh.x - ax, ax + 0.16 - fh.x))) { tbest = tp; sp = fh; col = fabric * 0.8; }
        }
    } else if (kind == 1) {
        {   // the bed's foot and its duvet
            IW_PLANE(0.48);
            if (nearer && fh.x > 0.27 && fh.x < 0.73 && fh.y < 0.14) { tbest = tp; sp = fh; col = fh.y > 0.06 ? mix(vec3(0.88, 0.87, 0.84), vec3(0.40, 0.48, 0.58), step(0.5, h3)) : wood * 0.6; }
        }
        {   // the bedside lamp on its table
            IW_PLANE(0.90);
            if (nearer && abs(fh.x - lamp_p.x) < 0.05 && fh.y < 0.14) { tbest = tp; sp = fh; col = wood * 0.7; }
            if (nearer && tp <= tbest && abs(fh.x - lamp_p.x) < 0.028 && fh.y > 0.16 && fh.y < 0.22) { tbest = tp; sp = fh; col = vec3(0.90, 0.84, 0.70); lamp = 0.8; }
        }
    } else if (kind == 2) {
        {   // chairs, then the table behind them
            IW_PLANE(0.42);
            float cx = abs(abs(fh.x - 0.5) - 0.13);
            if (nearer && cx < 0.035 && (fh.y < 0.235 && (cx > 0.026 || fh.y > 0.17 || (fh.y > 0.11 && fh.y < 0.125)))) { tbest = tp; sp = fh; col = wood * 0.55; }
        }
        {
            IW_PLANE(0.52);
            if (nearer && fh.x > 0.30 && fh.x < 0.70 && ((fh.y > 0.18 && fh.y < 0.195) || (abs(abs(fh.x - 0.5) - 0.18) < 0.008 && fh.y < 0.18))) { tbest = tp; sp = fh; col = wood; }
            // the pendant over it: a cord and a shade
            if (nearer && tp <= tbest && ((abs(fh.x - 0.5) < 0.003 && fh.y > 0.74) || (abs(fh.x - 0.5) < 0.02 + 0.5 * (0.75 - fh.y) && fh.y > 0.68 && fh.y < 0.75))) {
                tbest = tp; sp = fh; col = vec3(0.08); lamp = fh.y < 0.70 ? 1.0 : 0.0;
            }
        }
    } else {
        {   // desks and chair backs, screens on them (the offices, as before)
            IW_PLANE(0.45);
            float desk = step(fh.y, 0.20 + 0.06 * step(0.5, fract(fh.x * 3.0 + h3)));
            float seg = step(0.12, fract(fh.x * 3.0 + h0));
            float screen = step(abs(fract(fh.x * 3.0 + h0) - 0.55), 0.10) * step(0.20, fh.y) * step(fh.y, 0.29);
            if (nearer && fh.x > 0.02 && fh.x < 0.98 && desk * seg > 0.5) { tbest = tp; sp = fh; col = mix(vec3(0.10, 0.08, 0.07), vec3(0.30, 0.24, 0.18), h2) * 0.8; }
            if (nearer && fh.x > 0.02 && fh.x < 0.98 && screen > 0.5) { tbest = tp; sp = fh; col = vec3(0.05); lamp = max(lamp, 0.35 * step(0.4, h1)); }
        }
    }
    if (is_flat && h3 > 0.4) {   // a plant in a pot by the glass
        IW_PLANE(0.10);
        float px = h3 > 0.7 ? 0.90 : 0.10;
        vec2  e = (fh.xy - vec2(px, 0.21)) / vec2(0.065, 0.12);
        bool  leaf = dot(e, e) < 1.0 && iw_hash(floor(fh.xy * vec2(80.0, 60.0))) > 0.3;
        if (nearer && (leaf || (abs(fh.x - px) < 0.03 - 0.1 * fh.y && fh.y < 0.09))) { tbest = tp; sp = fh; col = leaf ? vec3(0.08, 0.20, 0.07) * (0.7 + 0.6 * iw_hash(floor(fh.xy * 40.0))) : vec3(0.55, 0.52, 0.48); }
    }
    #undef IW_PLANE

    // HOW THE ROOM IS LIT
    float lit_night = step(h0, is_flat ? 0.34 : 0.22);                                         // a third of the flats, a fifth of the offices
    if (tenant) lit_night=power*(h0<.53?1.0:.085);
    vec3  tone = kind == 3 ? mix(vec3(0.95, 0.95, 0.92), vec3(0.80, 0.90, 1.0), step(0.5, h1)) : mix(vec3(1.0, 0.82, 0.60), vec3(1.0, 0.90, 0.76), h2);
    float level = mix(0.45, 1.0, h2);                                                       // dimmed .. bright
    vec3  day_light = iw_day_light(Ng);                                                    // (the sun's share by the face: above)
    float day_in = mix(1.35, 0.45, clamp(sp.z, 0.0, 1.0));                                  // (daylight: bright by the window, dim at the back)
    vec3  room_day = col * day_light * 0.16 * day_in + lamp * vec3(0.9, 0.88, 0.82) * 0.25 * step(h3, 0.04);
    vec3  dl = (sp - lamp_p) * kRoom;                                                      // (from the lamp, metres)
    float pool = kind == 3 ? 0.75 : 0.16 + 1.1 / (1.0 + 0.30 * dot(dl, dl));               // (a flat's lamp lights a pool; an office's panels evenly)
    vec3  room_night = lit_night * (col * tone * level * 0.55 * pool + lamp * tone * level * 1.9);
    // (a dark living room where the TV is on: its blue light on what faces it)
    if (!tenant && kind == 0 && lit_night < 0.5 && h1 < 0.18) room_night += col * vec3(0.18, 0.26, 0.48) * 0.35 / (1.0 + 0.25 * dot((sp - vec3(0.5, 0.29, 1.0)) * kRoom, (sp - vec3(0.5, 0.29, 1.0)) * kRoom))
                                                              + (t == tz && tbest == t && iw_in(hit.xy, vec2(0.36, 0.20), vec2(0.64, 0.38)) ? vec3(0.25, 0.35, 0.60) * 0.8 : vec3(0.0));
    vec3  room = mix(room_day, room_night, night);

    // A single walking figure per apartment at most. Reject distant
    // panes and rays blocked by furniture before evaluating the limbs.
    float eyeDist=distance(P,scene.camera_pos.xyz);
    if (tenant && power>.1 && eyeDist<150.0 && int(id.x)%4==int(id.y)%4) {
        float cycle=fract(scene.tower_info.z/28.0+h1);
        float walk=smoothstep(.0,.25,cycle)-smoothstep(.48,.73,cycle);
        vec3 hip=vec3(.85+3.75*walk,.93,1.65+.6*h2);
        float reach=hip.z/6.0/rd.z;
        vec3 sampleP=(ro+rd*reach)*kRoom;
        if (reach<tbest && distance(sampleP,hip)<1.1) {
            vec3 ray=normalize(rd*kRoom);
            float stride=sin(8.0*scene.tower_info.z+h1*6.28)*4.0*walk*(1.0-walk);
            hip.y+=.04*abs(stride);
            vec3 neck=hip+vec3(.025,.56,0);
            float body=min(iw_limb(sampleP,ray,hip,neck,.178),
                           iw_limb(sampleP,ray,neck+vec3(0,.15,0),neck+vec3(0,.21,0),.118));
            for (int j=-1;j<=1;j+=2) {
                float s=float(j);
                body=min(body,iw_limb(sampleP,ray,hip+vec3(0,0,s*.09),
                         hip+vec3(s*stride*.35,-.90,s*.10),.083));
                body=min(body,iw_limb(sampleP,ray,neck+vec3(0,-.05,s*.19),
                         hip+vec3(-s*stride*.26,-.13,s*.23),.064));
            }
            float aa=max(.012,eyeDist*.00085);
            room*=1.0-.89*(1.0-smoothstep(-aa,aa,body))*smoothstep(.1,.45,power)*(1.0-smoothstep(85.,150.,eyeDist));
        }
    }

    // CURTAINS, SHEERS, BLINDS: in front, in the pane's own terms
    vec3  lit_by = mix(day_light * 0.30, lit_night * tone * level * 0.8, night);           // (what lights a curtain: the day from outside, the room's lamp from behind)
    if (is_flat) {
        float cw = h2 < 0.15 ? 0.0 : 0.05 + 0.13 * h5 + 0.25 * step(0.85, h2);            // (each side; a few half drawn)
        float side = min(f.x, 1.0 - f.x);
        vec3  cc = mix(mix(vec3(0.86, 0.82, 0.74), vec3(0.50, 0.50, 0.52), step(0.55, h1)), vec3(0.30, 0.22, 0.20), step(0.88, h1));
        if (side < cw) room = cc * lit_by * (0.72 + 0.28 * sin(side * kRoom.x * 52.0)) * (1.0 + 0.3 * night);
        else if (h0 > 0.7) room = mix(room, vec3(0.80, 0.78, 0.74) * lit_by * 0.9, 0.42);   // (sheers drawn across)
    } else if (h3 > 0.55) {
        float drop = 1.0 - 0.76 * (0.15 + 0.85 * h2);                                       // (a venetian blind let down this far)
        if (f.y > drop) room = mix(room, vec3(0.70, 0.70, 0.68) * lit_by, 0.55 + 0.45 * step(0.35, fract(f.y * 38.0)));
    }
    // FROM AFAR (2026-12-01): when a room is a pixel or less, the rooms above are point samples of a
    // pattern finer than the pixel - dark rooms, pale blinds, lit panels in a speckle that crawls as the
    // eye moves, and reads as a facade one sees the sky through ("the skyscraper is a bit
    // transparent"). There the room fades to its average (interior_window_room_mean), as a texture's
    // smaller mips would. (The far card of the tower, part_imp.frag, shows the same average.)
    far_k = smoothstep(0.12, 0.5, foot);      // (all of it once a storey is two pixels or less)
    return mix(room, iw_far_room(night, Ng, P), far_k);
}
// The same pane for a frame with a lighting pass: its room's light, and in n how it hangs (uv: one whole number a pane).
vec3 interior_pane(vec3 P, vec3 Ng, vec2 uv, float night, out vec3 n) {
    float far_k;
    vec2  w = max(fwidth(uv), vec2(1e-5)), id = floor(uv);
    vec3  room = interior_room(P, Ng, uv, night, max(w.x * 0.5, w.y), far_k), d = normalize(P - scene.camera_pos.xyz);
    vec2  tilt = (vec2(iw_hash(id + 3.3), iw_hash(id + 57.7)) - 0.5) * 2.0;
    tilt *= abs(tilt) * 0.0050 * (1.0 - smoothstep(0.10, 0.45, max(w.x, w.y)));      // (most hang nearly true, a few do not; none once a pane is a few pixels)
    vec3  T = normalize(cross(vec3(0.0, 1.0, 0.0), Ng) + vec3(1e-6, 0.0, 0.0));
    n = normalize(Ng + T * tilt.x + cross(Ng, T) * tilt.y);
    return iw_through(room, d, n, night);
}
vec3 interior_window(vec3 P, vec3 Ng, vec2 uv, float night) {
    float far_k;
    vec3  room = interior_room(P, Ng, uv, night, max(fwidth(uv.x) * 0.5, fwidth(uv.y)), far_k), d = normalize(P - scene.camera_pos.xyz);

    // the glass over it: tinted, a mirror of the surroundings by the angle, the sun's glint where it
    // mirrors the sun (from afar a glint is one pane in a pixel: a sparkle, not a reflection - gone
    // with the rooms)
    // (VIBE_RM_SKIP=1207959552: r the mirror's share F, g how far the rooms are averaged, b the rooms' light)
    if ((int(scene.globe_info.w) & 1207959552) == 1207959552)
        return vec3(0.05 + 0.95 * pow(1.0 - clamp(dot(-d, Ng), 0.0, 1.0), 5.0), far_k, dot(room, vec3(0.3333)));
    return iw_glass(room, d, Ng, night, 1.0 - far_k);
}
