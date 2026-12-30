// THE PLANET'S OWN WEATHER (2026-12-27): one function of the place on the globe, compiled for the graphics card (clouds.comp:
// what is seen from the air and from orbit) and for the game (engine/planet_weather.h: what falls on whoever is there), so the
// storm seen from space is the storm one lands in. The belts of a real planet: showers in clusters along the equator, dry and
// clear beside them with sheets of low cloud over the sea, and in the middle latitudes fronts and the spirals of the lows.
// The SITE is the place the weather is held or picked for (the menu, the forecast): round it that weather holds, and it
// goes over into the planet's a few hundred kilometres out.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
#include <cstdint>
namespace vibe::planet_weather {
using uint = uint32_t;
using glm::vec2; using glm::vec3; using glm::vec4; using glm::ivec3; using glm::uvec3;
using glm::floor; using glm::mix; using glm::smoothstep; using glm::clamp; using glm::min; using glm::max; using glm::abs;
using glm::dot; using glm::cross; using glm::normalize; using glm::acos; using glm::atan; using glm::sin; using glm::cos;
using glm::exp; using glm::log; using glm::pow; using glm::sqrt; using glm::sign;
#define PW_FN inline
#define PW_ARG , const State& pw
#define PW_PASS , pw
#else
#define PW_FN
#define PW_ARG
#define PW_PASS
#endif

const int kStorms = 20;             // (the last one is the site's own, there while its sky is closed)
const float kPlanetKm = 6360.f;

#ifdef __cplusplus
struct State {
#else
layout(std140, set = 0, binding = 28) uniform PlanetWeather {
#endif
    vec4 turn;                      // how far the middle latitudes (x) and the tropics (y) have turned round the axis; zw: the slow change of the patterns
    vec4 pole;                      // xyz: the axis; w: the cloud coverage of a clear day (clouds.comp params.x)
    vec4 site;                      // xyz: the way to the site; w: its cloud coverage
    vec4 site_sky;                  // x rain, y how closed a sheet, z 1: there is a site, w how much of a low of its own stands over it (storm_b of the last one)
    vec4 eye;                       // quaternion: the eye's ground frame (east, up, south) -> the planet's
    vec4 storm_a[kStorms];          // xyz: the centre; w: the radius (radians)
    vec4 storm_b[kStorms];          // x strength 0..1, y the arm's phase, z the turn (1 north, -1 south), w 1: a tropical storm
#ifdef __cplusplus
};
#else
} pw;
#endif

PW_FN float pw_hash(ivec3 c) {
    uvec3 q = uvec3(c) * uvec3(1597334673u, 3812015801u, 2798796415u);
    uint h = (q.x ^ q.y ^ q.z) * 1597334673u;
    h ^= h >> 15u; h *= 2246822519u; h ^= h >> 13u;
    return float(h >> 8u) * (1.f / 16777215.f);
}
PW_FN float pw_noise(vec3 p) {
    vec3 fl = floor(p), f = p - fl;
    ivec3 i = ivec3(fl);
    f = f * f * f * (f * (f * 6.f - 15.f) + 10.f);
    float a = mix(mix(pw_hash(i), pw_hash(i + ivec3(1, 0, 0)), f.x), mix(pw_hash(i + ivec3(0, 1, 0)), pw_hash(i + ivec3(1, 1, 0)), f.x), f.y);
    float b = mix(mix(pw_hash(i + ivec3(0, 0, 1)), pw_hash(i + ivec3(1, 0, 1)), f.x), mix(pw_hash(i + ivec3(0, 1, 1)), pw_hash(i + ivec3(1, 1, 1)), f.x), f.y);
    return mix(a, b, f.z);
}
PW_FN float pw_fbm(vec3 p) {
    return .53f * pw_noise(p) + .29f * pw_noise(p * 2.03f + vec3(7.3f, 1.9f, 4.7f)) + .18f * pw_noise(p * 4.11f + vec3(2.1f, 8.8f, 5.2f));
}
PW_FN vec3 pw_turn(vec3 v, vec3 axis, float a) {
    float c = cos(a), s = sin(a);
    return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.f - c));
}

// The sky over the point G (a unit vector): x cloud 0..1 (the weather's own "cover"), y rain 0..1, z how closed a sheet it is
// (0: single towers), w the high ice cloud.
PW_FN vec4 planet_sky(vec3 G PW_ARG) {
    vec3 axis = vec3(pw.pole);
    float lat = dot(G, axis), away = abs(lat);
    vec3 P = G;                                 // (the patterns are read here: wound round each low)
    float rough = pw_noise(G * 14.f) - .5f, rough2 = pw_noise(G * 33.f + 5.f) - .5f;
    float shield = 0.f, storm_rain = 0.f, dry = 0.f, tops = 0.f, deck = 0.f, cells = 0.f;
    for (int i = 0; i < kStorms; ++i) {
        vec4 A = pw.storm_a[i], B = pw.storm_b[i];
        if (B.x <= .01f) continue;
        vec3 C = vec3(A);
        float r = acos(clamp(dot(G, C), -1.f, 1.f)) / A.w;
        if (r > 2.4f) continue;
        vec3 e = normalize(cross(axis, C)), n = cross(C, e);
        float th = atan(dot(G, n), dot(G, e)), k = B.x * (1.f - smoothstep(1.3f, 2.4f, r));
        float lr = log(max(r, .03f));
        if (B.w > .5f) {
            // a tropical storm: a dense disc with an eye, thin bands wound tight round it
            P = pw_turn(P, C, B.z * k * 3.2f * exp(-2.2f * r));
            float w = th + B.z * 3.1f * lr - B.y + 1.1f * rough;
            float disc = 1.f - smoothstep(.34f, .72f, r + .34f * rough + .16f * cos(w));
            float bands = pow(.5f + .5f * cos(2.f * w), 2.5f) * smoothstep(.2f, .5f, r) * (1.f - smoothstep(.95f, 1.6f, r + .5f * rough2));
            float s = max(disc, .85f * bands) * smoothstep(.030f, .062f, r);
            shield = max(shield, k * s); storm_rain = max(storm_rain, k * max(disc, .7f * bands) * smoothstep(.030f, .062f, r));
            tops = max(tops, k * (1.f - smoothstep(.5f, 1.5f, r + .5f * rough))); deck = max(deck, k * disc);
        } else {
            // a low of the middle latitudes: cloud wrapped round the centre, one long arm (the cold front) trailing toward the
            // equator, and behind that arm the dry air that makes the comma
            P = pw_turn(P, C, B.z * k * 1.9f * exp(-1.5f * r));
            float w = th + B.z * 1.75f * lr - B.y + 1.0f * rough + .5f * rough2;
            float env = smoothstep(.04f, .22f, r) * (1.f - smoothstep(1.35f, 2.3f, r));
            float arm = pow(.5f + .5f * cos(w), 3.2f + 3.5f * smoothstep(.4f, 1.6f, r)) * env;
            float core = exp(-pow(r / .30f, 2.f)) * mix(1.f, smoothstep(-.35f, .25f, cos(w - B.z * .5f) + r * 1.5f), smoothstep(.04f, .16f, r));
            // (toward its end the arm comes apart in strands, and it is no broad band out there)
            float strand = .5f + .5f * cos(3.2f * w + 2.6f * rough + 5.f * rough2), far_ = smoothstep(.45f, 1.25f, r);
            arm *= 1.f - far_ * (.18f + .42f * strand);
            float s = max(core, arm);
            shield = max(shield, k * min(1.f, 1.15f * s)); storm_rain = max(storm_rain, k * smoothstep(.45f, .95f, s) * .85f);
            dry = max(dry, k * env * pow(.5f + .5f * cos(w - B.z * 1.5f), 2.f) * (1.f - smoothstep(.9f, 1.7f, r)));
            // the ice cloud the winds aloft carry out ahead of the arm, and in the cold air behind it small broken clouds over the open ground
            float ahead = pow(.5f + .5f * cos(w + B.z * .75f), 2.2f) * env;
            tops = max(tops, k * max(smoothstep(.2f, .8f, s), .9f * smoothstep(.25f, .85f, ahead))); deck = max(deck, k * smoothstep(.3f, .8f, s));
            cells = max(cells, k * env * pow(.5f + .5f * cos(w - B.z * 1.9f), 1.5f) * smoothstep(.30f, .62f, r) * (1.f - smoothstep(1.5f, 2.2f, r)));
        }
    }
    vec3 change = vec3(pw.turn.z, pw.turn.w, .7f * pw.turn.z - .4f * pw.turn.w);
    float tropics = 1.f - smoothstep(.40f, .62f, away + .16f * rough);
    // the middle latitudes and beyond: drawn out along the west wind, folded
    float mid = 0.f, mid_deck = 0.f, mid_rain = 0.f;
    if (tropics < 1.f) {
        vec3 M = pw_turn(P, axis, pw.turn.x);
        vec3 q = M * 2.6f + change;
        vec3 fold = vec3(pw_noise(q + 1.7f), pw_noise(q + 17.3f), pw_noise(q + 31.9f)) - .5f;
        vec3 m = M * 3.6f + fold * 2.6f + axis * (dot(M, axis) * 3.4f) + change;
        float f = pw_fbm(m), g = pw_noise(m * 1.7f + 40.f);
        float front = pow(max(0.f, 1.f - abs(2.f * f - 1.f) * 1.9f), 2.f) * smoothstep(.38f, .62f, g);
        float field = smoothstep(.44f, .70f, f + .12f * rough + .08f * rough2);
        mid = max(.10f + .70f * field, .92f * front);
        mid = max(mid, .55f * smoothstep(.84f, .95f, away) * smoothstep(.3f, .6f, g));
        mid_deck = max(front, field * smoothstep(.45f, .65f, g)); mid_rain = .75f * front * front;
    }
    // the tropics: clusters of towers along a wandering line by the equator, clear air beside it, sheets of low cloud over some seas
    float low = 0.f, low_deck = 0.f, low_rain = 0.f, anvils = 0.f;
    if (tropics > 0.f) {
        vec3 T = pw_turn(P, axis, pw.turn.y);
        float line = .07f + .16f * (pw_noise(T * 2.1f + change) - .5f);
        float belt = exp(-pow((lat - line) / .085f, 2.f));
        float knot = smoothstep(.44f, .68f, pw_fbm(T * 8.5f + change * 2.f));
        float sheet = smoothstep(.47f, .70f, pw_fbm(T * 3.3f + change + 60.f) + .10f * rough + .10f * rough2) * smoothstep(.12f, .34f, away + .16f * rough);
        low = max(max(.10f, belt * (.22f + .75f * knot)), .70f * sheet);
        low_deck = max(sheet, .5f * belt * knot); low_rain = belt * knot * knot; anvils = belt * knot;
    }
    float cover = mix(mid, low, tropics), sheet = mix(mid_deck, low_deck, tropics), rain = mix(mid_rain, low_rain, tropics);
    cover *= 1.f - .85f * dry; rain *= 1.f - dry;
    cover = max(cover, cells * (.30f + .30f * smoothstep(.40f, .66f, pw_noise(G * 46.f + 21.f) + .4f * rough2)));
    float high = max(max(tops, tropics * anvils), .8f * smoothstep(.52f, .74f, pw_fbm(P * vec3(3.1f) + change + 90.f)));
    rain = max(rain, storm_rain);
    float closed = smoothstep(.03f, .60f, rain);      // (it does not rain from an open sky)
    return clamp(vec4(max(max(cover, shield), .88f * closed), rain, max(max(sheet, deck), .9f * closed), high), 0.f, 1.f);
}

// How much of the site's own weather holds at G: all of it within some 150 km, none from 700 on, along a ragged line. Under a closed
// sky only near the site, 60 km and none from 220 on: from there the cloud is the site's own low, with its arm, its gaps and its eye
// (2026-12-30: one even patch of deck, 1000 km across, lay over that spiral - from the air a lid, from space a stain).
PW_FN float pw_site(vec3 G PW_ARG) {
    if (pw.site_sky.z < .5f) return 0.f;
    float km = kPlanetKm * acos(clamp(dot(G, vec3(pw.site)), -1.f, 1.f));
    if (km > 900.f) return 0.f;
    float low = pw.site_sky.w;
    km += smoothstep(60.f, 300.f, km) * (1.f - .6f * low) * (460.f * (pw_noise(G * 24.f + 11.f) - .5f) + 160.f * (pw_noise(G * 70.f + 3.f) - .5f));
    return 1.f - smoothstep(mix(170.f, 62.f, low), mix(640.f, 220.f, low), km);
}
// `sky`: planet_sky at G. -> x cloud COVERAGE as the cloud shader counts it, y rain, z sheet, w high cloud, with the site's in it.
PW_FN vec4 pw_with_site(vec3 G, vec4 sky PW_ARG) {
    vec4 s = sky;
    s.x = mix(pw.pole.w, .97f, sky.x);
    float w = pw_site(G PW_PASS);
    return mix(s, vec4(pw.site.w, pw.site_sky.x, pw.site_sky.y, sky.w), w);
}

// The map of planet_sky (clouds.comp mode 11): the globe folded into a square, the axis' far end in its corners.
PW_FN vec2 pw_map_uv(vec3 G) {
    vec3 n = G / (abs(G.x) + abs(G.y) + abs(G.z));
    vec2 p = vec2(n.x, n.z);
    if (n.y < 0.f) p = vec2((1.f - abs(n.z)) * (n.x >= 0.f ? 1.f : -1.f), (1.f - abs(n.x)) * (n.z >= 0.f ? 1.f : -1.f));
    return p * .5f + .5f;
}
PW_FN vec3 pw_map_way(vec2 uv) {
    vec2 p = uv * 2.f - 1.f;
    vec3 n = vec3(p.x, 1.f - abs(p.x) - abs(p.y), p.y);
    if (n.y < 0.f) { float x = n.x; n.x = (1.f - abs(n.z)) * (x >= 0.f ? 1.f : -1.f); n.z = (1.f - abs(x)) * (n.z >= 0.f ? 1.f : -1.f); }
    return normalize(n);
}
// The window round the eye (mode 12): fine near it, coarse far off. Metres along the ground from the eye <-> the picture.
const float kWindowNear = 120000.f;
PW_FN vec2 pw_window_uv(vec2 metres) {
    float d = sqrt(dot(metres, metres));
    return metres / (d + kWindowNear) * .5f + .5f;
}
PW_FN vec2 pw_window_metres(vec2 uv) {
    vec2 p = uv * 2.f - 1.f;
    float d = min(sqrt(dot(p, p)), .995f);
    return p * (kWindowNear / (1.f - d));
}
#undef PW_FN
#undef PW_ARG
#undef PW_PASS
#ifdef __cplusplus
} // namespace vibe::planet_weather
#endif
