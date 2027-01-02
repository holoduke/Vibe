// THE WILD FLORA (2026-12-13, agent "flora"): plant communities over the whole procedural world.
// The owner: "we have much more foliage at the castle with flowers and other stuff ... in our procedural
// world we have those as well ... near coast different ones than more land inwards, same for height
// differences, and just random areas that have more or less of something ... make it part of the algorithm."
//
// THE RULE, per candidate of tuft_place.comp flora_place (src/engine/flora_community.h is its C++ twin -
// KEEP THE TWO IN STEP: constants, hashes, order of operations; tests/test_flora.cpp `[flora]`):
//   1. the ground's facts: height, height over the local water, the sea's weight (the sea grid), slope,
//      how much the face is turned to the sun (+z), the forest's density and the distance to a river
//      (the flora grid: plant_gpu.cpp, from the same world_forest / world_river_distance as the trees);
//   2. six community weights from them, a partition of one, smooth everywhere: coast, alpine (high or
//      rocky), wet (the water's margins), woodland floor, hill heath, lowland meadow - and inside the
//      meadow and the heath the rare patches (a peak of a slow noise: a lupin stand, a poppy field, a
//      foxglove glade, a bramble thicket);
//   3. one die per candidate picks the community by those weights (the edge between two is a dither,
//      the same clumps every frame), a second whether anything grows (the community's density times a
//      slow "more or less" patch noise and clearings), a third the species: each community's eight slots,
//      each slot weighted by its own drift noise (24 m) - drifts of one flower - and by the season.
#ifndef FLORA_COMMUNITY_GLSL
#define FLORA_COMMUNITY_GLSL

const int kFlComm = 9;          // 0 coast, 1 meadow, 2 wet, 3 wood, 4 hill heath, 5 alpine, 6 rare patch; 7 kept turf, 8 its unmown edge
const int kFlKept = 7;          // (these two by the place, not by the land's facts: beside roads, between buildings - engine/kept_ground.h)
const int kFlSlots = 33;
const int kFlPurpleGrass = 32;

float fl_h21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
#include "corner_hash.glsl"
float fl_vn(vec2 p) {
    vec2 i = floor(p), f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    return ch_mix(ch_h21(i, i + 1.0, 33.33), f);
}

// The slots: the mesh (species of ScatterSet), two colours, the size range, flags.
//   flag 1 a flower (its petals fade in autumn, few in winter), 2 a spring flower, 4 an autumn one (fungi),
//   8 green all year, 16 a blade plant drawn by the grass path (species 15 / 36: the colour is its own, blue + 2)
const int kFlMesh[kFlSlots] = int[](
    15, 45, 1, 13, 2, 46,             // 0 marram, 1 thrift, 2 sea campion, 3 sea holly, 4 horned poppy, 5 alpine rose
    2, 5, 1, 4, 8, 10, 6,             // 6 poppy, 7 buttercup, 8 daisy, 9 cornflower, 10 clover, 11 dandelion, 12 lupin
    7, 12, 13, 6, 0,                  // 13 reed, 14 yellow flag, 15 meadowsweet, 16 loosestrife, 17 fern
    3, 1, 12, 14, 11, 48,             // 18 bluebell, 19 wood anemone, 20 foxglove, 21 fungi, 22 nettle, 23 bramble
    36, 47, 15, 3,                    // 24 heather, 25 bilberry, 26 bent grass, 27 harebell
    47, 5, 1, 9, 15);                     // 28 moss campion, 29 gentian, 30 saxifrage, 31 plantain, 32 purple grass
// (24, the heather: heath_region.glsl heath_clump_colour's own range - it stood three times as bright here, pink sponges in the meadow)
const vec3 kFlColA[kFlSlots] = vec3[](
    vec3(0.33, 0.38, 0.24), vec3(0.86, 0.36, 0.56), vec3(0.93, 0.91, 0.87), vec3(0.46, 0.56, 0.76), vec3(0.96, 0.82, 0.10), vec3(0.74, 0.13, 0.30),
    vec3(0.80, 0.06, 0.03), vec3(0.95, 0.76, 0.06), vec3(0.88, 0.87, 0.82), vec3(0.16, 0.26, 0.85), vec3(0.88, 0.86, 0.80), vec3(0.98, 0.74, 0.04), vec3(0.80, 0.30, 0.55),
    vec3(0.32, 0.38, 0.16), vec3(0.96, 0.82, 0.12), vec3(0.93, 0.89, 0.72), vec3(0.78, 0.20, 0.62), vec3(0.09, 0.21, 0.055),
    vec3(0.22, 0.20, 0.62), vec3(0.94, 0.93, 0.91), vec3(0.80, 0.32, 0.62), vec3(0.50, 0.33, 0.18), vec3(0.6, 0.6, 0.6), vec3(0.93, 0.90, 0.88),
    vec3(0.195, 0.066, 0.135), vec3(0.16, 0.18, 0.42), vec3(0.40, 0.37, 0.17), vec3(0.45, 0.52, 0.88),
    vec3(0.95, 0.55, 0.74), vec3(0.10, 0.18, 0.80), vec3(0.95, 0.95, 0.93), vec3(0.6, 0.6, 0.6), vec3(0.34, 0.11, 0.30));
const vec3 kFlColB[kFlSlots] = vec3[](
    vec3(0.43, 0.45, 0.29), vec3(0.95, 0.56, 0.72), vec3(0.95, 0.80, 0.85), vec3(0.62, 0.68, 0.82), vec3(0.98, 0.70, 0.08), vec3(0.84, 0.27, 0.45),
    vec3(0.70, 0.04, 0.03), vec3(0.98, 0.84, 0.10), vec3(0.92, 0.90, 0.86), vec3(0.32, 0.30, 0.90), vec3(0.85, 0.55, 0.65), vec3(0.98, 0.80, 0.08), vec3(0.45, 0.22, 0.75),
    vec3(0.42, 0.40, 0.20), vec3(0.98, 0.88, 0.20), vec3(0.96, 0.93, 0.82), vec3(0.62, 0.16, 0.70), vec3(0.12, 0.26, 0.07),
    vec3(0.32, 0.26, 0.70), vec3(0.95, 0.88, 0.92), vec3(0.62, 0.25, 0.70), vec3(0.68, 0.56, 0.40), vec3(0.6, 0.6, 0.6), vec3(0.90, 0.70, 0.78),
    vec3(0.225, 0.105, 0.200), vec3(0.22, 0.20, 0.50), vec3(0.50, 0.44, 0.22), vec3(0.55, 0.60, 0.92),
    vec3(0.96, 0.92, 0.92), vec3(0.20, 0.26, 0.90), vec3(0.97, 0.92, 0.95), vec3(0.6, 0.6, 0.6), vec3(0.54, 0.26, 0.61));
const vec2 kFlSize[kFlSlots] = vec2[](
    vec2(0.75, 1.25), vec2(0.8, 1.3), vec2(0.6, 0.9), vec2(0.6, 0.95), vec2(0.8, 1.1), vec2(0.8, 1.45),
    vec2(0.9, 1.4), vec2(1.0, 1.5), vec2(1.0, 1.5), vec2(1.0, 1.4), vec2(0.9, 1.3), vec2(0.9, 1.3), vec2(1.0, 1.5),
    vec2(0.75, 1.3), vec2(0.75, 1.05), vec2(1.0, 1.4), vec2(1.0, 1.4), vec2(0.6, 1.2),
    vec2(1.0, 1.4), vec2(0.55, 0.8), vec2(0.8, 1.25), vec2(0.85, 1.25), vec2(0.85, 1.25), vec2(0.8, 1.3),
    vec2(0.8, 1.3), vec2(0.8, 1.2), vec2(0.45, 0.8), vec2(0.7, 1.0),
    vec2(0.7, 1.2), vec2(0.6, 0.9), vec2(0.45, 0.7), vec2(0.9, 1.3), vec2(0.48, 0.86));
const int kFlFlag[kFlSlots] = int[](
    24, 1, 1, 1, 1, 9,
    1, 1, 1, 1, 9, 1, 1,
    8, 1, 1, 1, 8,
    2, 2, 1, 4, 8, 9,
    25, 8, 24, 1,
    1, 1, 1, 8, 24);
// The mesh's height at size 1 (m): the culling sphere and the projected-size cut.
const float kFlHeight[kFlSlots] = float[](
    0.90, 0.26, 0.34, 0.62, 0.44, 0.55,
    0.44, 0.26, 0.34, 0.48, 0.12, 0.22, 0.66,
    1.40, 0.95, 0.62, 0.66, 0.55,
    0.34, 0.34, 0.95, 0.12, 0.55, 0.85,
    0.40, 0.14, 0.90, 0.34,
    0.14, 0.26, 0.34, 0.20, 0.90);
// Each community's eight slots and their weights (0 = none).
const int kFlCommSlot[kFlComm * 8] = int[](
    0, 1, 2, 3, 4, 5, 31, 10,             // coast
    6, 7, 8, 9, 10, 11, 31, 12,           // meadow
    13, 14, 15, 16, 17, 7, 22, 10,        // wet
    17, 18, 19, 20, 21, 22, 23, 8,        // woodland floor
    24, 5, 25, 26, 27, 1, 7, 10,          // hill heath
    28, 29, 30, 26, 1, 27, 25, 0,         // alpine
    12, 6, 20, 23, 9, 8, 7, 16,           // rare patch (the type picks one of the first four)
    10, 11, 8, 7, 31, 29, 26, 19,         // kept turf: clover, dandelions, daisies, buttercups
    31, 22, 11, 26, 7, 10, 23, 8);        // its unmown edge: docks, nettles, dandelions, seeding grass
// (slot 5, the alpine rose: the hills only, 0 on the coast)
const float kFlCommW[kFlComm * 8] = float[](
    3.0, 3.0, 1.5, 0.6, 0.5, 0.0, 0.3, 0.3,
    1.0, 1.2, 1.2, 0.8, 1.5, 0.8, 0.6, 0.15,
    3.0, 1.0, 1.2, 0.8, 0.8, 0.4, 0.3, 0.3,
    3.0, 1.5, 1.0, 0.5, 0.6, 0.6, 0.5, 0.15,
    3.0, 1.2, 1.2, 1.5, 0.6, 0.2, 0.2, 0.2,
    2.0, 0.8, 1.0, 1.2, 0.6, 0.4, 0.3, 0.0,
    0.0, 0.0, 0.0, 0.0, 0.25, 0.25, 0.25, 0.15,
    2.6, 1.7, 1.1, 0.9, 0.35, 0.0, 0.0, 0.0,
    1.5, 0.8, 1.3, 1.2, 0.5, 0.5, 0.12, 0.35);
const float kFlDensity[kFlComm] = float[](0.70, 0.38, 0.65, 0.50, 0.56, 0.35, 0.62, 0.46, 0.72);

struct FlGround {
    vec2  xz;
    float h;          // height (m)
    float hw;         // over the local water's level (m)
    float sea;        // the sea's weight 0..1 (sea grid)
    float slope;      // degrees
    float sunny;      // the slope turned to the sun: normal.z (+z faces south, snow_line.glsl), -1..1
    float forest;     // the forest's density 0..1 (the flora grid; the home tile's tree cover)
    float river;      // distance to the nearest river (m; the flora grid)
    float lie;        // the lie of the land: +1 in a hollow .. -1 on a crest (the flora grid; engine/land_lie.h)
};

// The six community weights (+ the rare patch), a partition of one.
void fl_weights(FlGround g, out float w[kFlComm]) {
    float coast = smoothstep(0.25, 0.65, g.sea) * (1.0 - smoothstep(30.0, 55.0, g.hw));
    float alt   = g.h - 12.0 * g.lie - 10.0 * g.sunny + 20.0 * (fl_vn(g.xz * (1.0 / 160.0) + vec2(3.1, 7.9)) - 0.5);
    float alpine = max(smoothstep(105.0, 130.0, alt), smoothstep(30.0, 40.0, g.slope) * smoothstep(40.0, 70.0, alt));
    // (water stands in a hollow of the low land too, far from any river)
    float seep  = 0.75 * smoothstep(0.50, 0.90, g.lie) * (1.0 - smoothstep(60.0, 90.0, g.h));
    float wet   = max(max(1.0 - smoothstep(0.4, 2.6, g.hw), 1.0 - smoothstep(6.0, 22.0, g.river)), seep) * (1.0 - smoothstep(18.0, 30.0, g.slope));
    float wood  = smoothstep(0.22, 0.55, g.forest);
    float hill  = max(smoothstep(46.0, 66.0, alt), 0.7 * smoothstep(14.0, 26.0, g.slope) * smoothstep(30.0, 50.0, alt));
    float left = 1.0;
    w[0] = coast;                       left -= w[0];
    w[5] = alpine * left;               left -= w[5];
    w[2] = wet * left;                  left -= w[2];
    w[3] = wood * left;                 left -= w[3];
    w[4] = hill * left;                 left -= w[4];
    w[1] = max(left, 0.0);
    float rare = 0.9 * smoothstep(0.77, 0.90, fl_vn(g.xz * (1.0 / 75.0) + vec2(31.7, -4.3)));
    w[6] = rare * (w[1] + w[4]);
    w[1] *= 1.0 - rare; w[4] *= 1.0 - rare;
    w[7] = 0.0; w[8] = 0.0;
}

// The season's share of a slot's plants (season = spring, summer, autumn, winter weights).
float fl_season(int flag, vec4 season) {
    vec4 m = vec4(1.0, 1.0, 0.9, 0.6);
    if ((flag & 2) != 0) m = vec4(1.6, 0.6, 0.15, 0.0);
    else if ((flag & 4) != 0) m = vec4(0.3, 0.6, 2.0, 0.2);
    else if ((flag & 1) != 0) m = vec4(0.8, 1.0, 0.35, 0.05);
    return dot(season, m) / max(dot(season, vec4(1.0)), 1e-3);
}

// The pick: u0 the community die, u1 the density die, u2 the species die (0..1 hashes of the candidate).
// Returns the slot (-1: nothing grows here) and the community in `comm`.
float fl_patchy(vec2 xz) { return 0.3 + 1.4 * smoothstep(0.3, 0.8, fl_vn(xz * (1.0 / 38.0) + vec2(7.7, 1.3))); }
// Nothing grows for a die this high, in whatever community: what fl_pick_in says, asked before the ground is known.
bool fl_bare(vec2 xz, float u1) { return u1 >= 0.72 * fl_patchy(xz); }      // (0.72: the densest of kFlDensity)
int fl_pick_in(FlGround g, vec4 season, int comm, float u1, float u2) {
    // more or less of everything (a slow patch noise), and clearings
    float patchy = fl_patchy(g.xz);
    // Open ground uses the low end of the clearing noise for broad purple drifts.
    // Reuse the species die and remap the remainder to preserve the other species' ratios.
    bool openGround = comm == 1 || comm == 4;
    float freq = openGround ? 1.0 / 96.0 : 1.0 / 61.0;
    float zone = fl_vn(g.xz * freq + vec2(-3.1, 12.9));
    float clear = 1.0 - 0.85 * smoothstep(0.72, 0.86, zone);
    if (u1 >= kFlDensity[comm] * patchy * clear) return -1;
    if (openGround) {
        float purple = 0.88 * (1.0 - smoothstep(0.23, 0.50, zone));
        if (u2 < purple) return kFlPurpleGrass;
        u2 = (u2 - purple) / (1.0 - purple);
    }
    // Within a community, warmer banks favour poppies and cornflowers.
    // Shaded hollows favour ferns and fungi. River meadows grade into the
    // damp verge, still using exactly one plant candidate at each location.
    float exposure = max(smoothstep(-0.42, 0.46, g.sunny), 0.9 * smoothstep(0.25, 0.80, -g.lie));
    float damp = max(max(1.0 - smoothstep(1.0, 5.0, g.hw), 1.0 - smoothstep(8.0, 44.0, g.river)), smoothstep(0.20, 0.80, g.lie));
    float shelter = smoothstep(0.25, 0.88, g.forest) * (1.0 - 0.55 * exposure);
    float dry = exposure * (1.0 - damp);
    // the rare patch's type: one of its first four slots, by the patch's cell
    int rtype = int(fl_h21(floor(g.xz * (1.0 / 150.0)) + vec2(5.0, 9.0)) * 4.0);
    float sw[8];
    float tot = 0.0;
    for (int k = 0; k < 8; ++k) {
        int s = kFlCommSlot[comm * 8 + k];
        float wk = kFlCommW[comm * 8 + k];
        if (comm == 6 && k == rtype) wk = 6.0;
        if (comm != 6 || k >= 4) wk *= 0.12 + 1.8 * smoothstep(0.4, 0.78, fl_vn(g.xz * (1.0 / 24.0) + vec2(13.7, 5.3) * float(s + 1)));
        if (s == 6 || s == 9 || s == 27) wk *= 0.54 + 1.62 * dry;
        if (s == 7 || s == 10 || s == 15) wk *= 0.70 + 1.34 * damp;
        if (s == 17 || s == 21) wk *= 0.65 + 1.85 * shelter;
        if (s == 20 || s == 23) wk *= 1.42 - 1.02 * shelter;
        wk *= fl_season(kFlFlag[s], season);
        if (s == 13) wk *= 1.0 - smoothstep(0.8, 1.4, g.hw);          // (reeds: at the water's edge)
        if (s == 0)  wk *= smoothstep(0.6, 1.4, g.hw);
        if (s == 0)  wk *= 1.0 - smoothstep(8.0, 16.0, g.hw);            // (marram: on the dunes, not the clifftops)
        sw[k] = wk; tot += wk;
    }
    if (tot <= 1e-4) return -1;
    float t = u2 * tot;
    for (int k = 0; k < 8; ++k) { t -= sw[k]; if (t < 0.0) return kFlCommSlot[comm * 8 + k]; }
    return kFlCommSlot[comm * 8 + 7];
}
int fl_pick(FlGround g, vec4 season, float u0, float u1, float u2, out int comm) {
    float w[kFlComm];
    fl_weights(g, w);
    comm = 1;
    float acc = 0.0;
    for (int c = 0; c < kFlComm; ++c) { acc += w[c]; if (u0 < acc) { comm = c; break; } }
    return fl_pick_in(g, season, comm, u1, u2);
}
// (the castle's hand-scattered square, scatter.cpp: the flora fades in outside it - flora::kCastleSquare0/1)
const float kFlCastle0 = 250.0, kFlCastle1 = 290.0;

// A slot's colour: between its two by c0, brightness by c1; in autumn the petals go over.
vec3 fl_colour(int s, float c0, float c1, float autumn) {
    vec3 col = mix(kFlColA[s], kFlColB[s], c0) * (0.88 + 0.24 * c1);
    if ((kFlFlag[s] & 1) != 0) col = mix(col, vec3(0.42, 0.30, 0.16), 0.5 * autumn);
    return col;
}

// What nothing of the flora grows on (the same in C++: flora::excluded). grows = the lawn's mask / the
// near ground's grass alpha (0 on roads, paths, paving, buildings, a place's `nograss`, a tree's foot);
// carpet = the stone carpet's weight there.
bool fl_excluded(float grows, float hw, float carpet, bool hard) {
    return grows <= 0.02 || hw < 0.15 || carpet > 0.6 || hard;
}
#endif
