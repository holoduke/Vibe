// stony_land.glsl - RICH ROCKY GROUND AWAY FROM THE VOLCANO (2026-12-23, the owner: "I like the rocky terrain we have at the volcano.
// In places away from the volcano can we also have this rich terrain with stones and other stuff. Not everywhere of course").
// Stretches some hundreds of metres across, a sixth or so of the open country: scree and stones on the ground, loose stones and
// blocks with their chips round them, less turf. One rule for all of it, read by the ground (terrain_rm_main_ground.glsl), the
// stones, grass and plants (stone_carpet.glsl scp_weight, tuft_place.comp) and the blocks (engine/stony_land.h, objects.cpp).
// a, b, c: the world's tiling value noise at kStonyK (the caller's own: tile_noise2, scp_noise, scarpet::noise - the same
// everywhere on the planet); above: metres over the sea; x, z: the place (the castle's grounds stay as they are).
#ifndef STONY_LAND_GLSL
#define STONY_LAND_GLSL
#ifdef __cplusplus
#define STONY_FN inline
#else
#define STONY_FN
#endif
STONY_FN float stonyStep(float a, float b, float x) {
    float t = (x - a) / (b - a);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}
// The land behind the sea cliffs (sea_cliffs.h kBox), 0 .. 1: high, but a green headland and no mountain (2026-12-28: Raven Point
// stood on a heap of rubble: one of the rich stretches lay just there). A few stony spots are left of either rule.
STONY_FN float stonyHeadland(float x, float z) {
    return stonyStep(1160.0f, 1260.0f, x) * (1.0f - stonyStep(1760.0f, 1860.0f, x)) * stonyStep(-2480.0f, -2400.0f, z) * (1.0f - stonyStep(-1420.0f, -1340.0f, z));
}
STONY_FN float stonyLand(float a, float b, float c, float above, float x, float z) {
    float ax = x < 0.0f ? -x : x, az = z < 0.0f ? -z : z;
    float out_m = ax > az ? ax : az;
    float n = 0.60f * a + 0.27f * b + 0.13f * c;
    float stretch = stonyStep(0.605f, 0.70f, n) * stonyStep(9.0f, 24.0f, above) * stonyStep(420.0f, 900.0f, out_m);
    // THE MOUNTAINS (2026-12-23, evening, the owner: "the small rocks uphill the volcano also in other places: the mountains near our
    // castle are not so nice"): from where the green ends most of a mountain is stony, the castle's own too; only its yard is left as it is.
    // (2026-12-24, the owner: "the parts of terrain with no green, so rocky sand, need to have much more smaller rocks, blended in
    // the terrain": from where the green ends - 55 to 79 m of height; 87 to 129 before - and with few gaps)
    float mountain = 0.95f * stonyStep(0.20f, 0.42f, n) * stonyStep(34.0f, 58.0f, above) * stonyStep(120.0f, 260.0f, out_m);
    return (stretch > mountain ? stretch : mountain) * (1.0f - 0.86f * stonyHeadland(x, z));
}
// ... AND BY HOW THE PLACE LIES (2027-01-02; engine/land_lie.h). By height alone a whole hill over 79 m was stony, its gullies and its knolls the same.
// Water and soil gather in a hollow: the green climbs higher there and covers the stones; a crest is bare from lower down; and what breaks off steep
// land gathers at its foot. lie: +1 in a hollow .. -1 on a crest; loose: the rock that gathers there, 0 .. 1.
STONY_FN float stonyPlace(float a, float b, float c, float above, float x, float z, float lie, float loose) {
    float half_up = above > 6.0f ? 0.5f * (above - 6.0f) : 0.0f;
    float lift = lie > 0.0f ? (half_up < 18.0f ? half_up : 18.0f) * lie : 16.0f * lie;      // (land_lie.h lift: the trees' own)
    float s = stonyLand(a, b, c, above - lift, x, z) * (1.0f - 0.55f * stonyStep(0.15f, 0.65f, lie) * (1.0f - stonyStep(0.10f, 0.40f, loose)));
    return s > loose ? s : loose;
}
// BARE ROCK ON A SHARP CREST: how much steeper the ground counts there than it is, where rock or soil is decided by the slope (taken off its
// normal's y). n: the patches, 0 .. 1.
STONY_FN float stonyBare(float lie, float loose, float n) {
    return 0.42f * stonyStep(0.45f, 0.72f, -lie) * stonyStep(0.10f, 0.45f, loose) * stonyStep(0.40f, 0.62f, n);
}
#undef STONY_FN
#endif
