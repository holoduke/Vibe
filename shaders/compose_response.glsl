#ifndef VIBE_COMPOSE_RESPONSE_GLSL
#define VIBE_COMPOSE_RESPONSE_GLSL

// Display response functions shared by the final pass and its numerical
// tests in test_render_streaming.cpp. The exposure fusion pass also uses
// the fitted curve, so a change to the shadows must apply in both places.
vec3 fitted_response(vec3 v) {
    // Replace the negative offset that crushed low values to black.
    // The added slope decays before the shoulder.
    vec3 t = 0.28f / (0.28f + v);
    vec3 a = v * (v + 0.0245786f + 0.10f * t * t * t);
    vec3 b = v * (0.983729f * v + 0.4329510f) + 0.238081f;
    return a / b;
}

// Exposure fusion meters the scene before bloom and flare. Transferring
// its shadow boost and highlight cut to the same bright veil on both
// sides of a shadow can make the brighter side look darker. Fade that
// correction as glare takes over. Keep full strength without added light.
float local_tone_weight(float sceneLuma, float combinedLuma) {
    float fraction = clamp(sceneLuma / max(combinedLuma, 1e-6f), 0.0f, 1.0f);
    return fraction * fraction;
}

// Compress the saturation of highly coloured pixels towards the display
// boundary along a constant-luminance line. The first 72% of the distance
// to the boundary is unchanged. The slope at the join is one.
vec3 grade_to_gamut(vec3 rgb, float luminance) {
    float y = clamp(luminance, 0.0f, 1.0f);
    vec3 chroma = rgb - vec3(luminance);
    float upper = max(chroma.r, max(chroma.g, chroma.b)) / max(1.0f - y, 1e-6f);
    float lower = -min(chroma.r, min(chroma.g, chroma.b)) / max(y, 1e-6f);
    float radius = max(upper, lower);
    const float knee = 0.72f;
    float excess = max(radius - knee, 0.0f);
    float compressed = knee + (1.0f - knee) * excess / (1.0f - knee + excess);
    float scale = min(1.0f, compressed / max(radius, 1e-6f));
    return clamp(vec3(y) + chroma * scale, 0.0f, 1.0f);
}

// A one-pixel fleck can have four mutually similar neighbours. Include
// the centre when testing for peaks. Smooth ramps have little residual.
float sharpen_gain(vec3 centre, vec3 sum, vec3 lo, vec3 hi) {
    const vec3 luma = vec3(.2126f, .7152f, .0722f);
    float span = dot(hi - lo, luma);
    float isolated = abs(dot(centre - .25f * sum, luma)) / max(span, .015f);
    float guard = smoothstep(.20f, .74f, isolated);
    return (1.0f - .88f * guard) * (1.0f - .68f * smoothstep(.17f, .50f, span));
}

// THE PICTURE'S CONTRAST (2026-12-24, the owner: "bright highlights and deep shadows, it is too washed out"). Measured by day: the
// darkest half per cent of the picture at 40 of 255, the brightest two per cent at 180 - no black, no white, and on an HDR display
// nothing above paper white. A print's curve, on the luminance alone (the hue stays), in stops from the scene's own middle (`mid`:
// the metered average as the display shows it, so that a night or a wood is graded round ITS middle and not crushed). Below it up to
// `amount` x 1.5 stops deeper, above it up to 0.95 brighter; both level off, so no detail is lost at the ends, and the
// top rolls into white from 0.72 on.
// deep: how much of the shadows' part - none where the whole scene is dark (a night's fields are at 2 of 255 already).
vec3 film_contrast(vec3 c, float mid, float amount, float deep) {
    float y = max(dot(c, vec3(0.2126f, 0.7152f, 0.0722f)), 0.0f);
    if (y < 1e-6f || amount <= 0.0f) return c;
    float d = log2(y / mid);
    float s = d < 0.0f ? -1.5f * deep * (1.0f - exp(d / 2.6f)) : 0.95f * (1.0f - exp(-d / 1.6f));
    float o = y * exp2(s * amount);
    if (o > 0.72f) o = max(y, 0.72f + 0.28f * (1.0f - exp(-(o - 0.72f) / 0.28f)));
    return c * (o / y);
}

// Scattering grows with the fraction of unblocked samples. Give the
// volumetric fog pass most of the light along wide-open paths.
float shaft_scatter(float openSky, bool volumetric) {
    return openSky / (1.0f + (volumetric ? 2.5f : .65f) * openSky);
}

// NIGHT EYES (2026-12-23): in the dark the eye's cones give up and its rods see on, without colour and most sensitive to
// blue-green: a moonlit field is grey-blue, a red car nearly black, while a lamp beside it keeps its colour. col: the light
// before exposure; scene_avg: the metered average in the reference units of exposure.comp (dark below 0.01); night: 0 by day in the
// open - the shade of a wood is metered as dark as a field at night, and is nothing like it - .. 1 at night, in a closed dark room.
vec3 night_eyes(vec3 col, float scene_avg, float unit, float night) {
    float dark = night * (1.0f - smoothstep(0.0006f, 0.012f, scene_avg));
    if (dark <= 0.0f) return col;
    float y = dot(col, vec3(0.2126f, 0.7152f, 0.0722f)) * unit;
    float rods = 1.0f - smoothstep(0.0015f, 0.020f, y);           // (what is lit is seen by the cones)
    float v = dot(col, vec3(0.06f, 0.60f, 0.34f));
    return mix(col, v * vec3(0.86f, 1.00f, 1.22f), 0.62f * dark * rods);
}
// HALATION: light that went through the film comes back off its base and exposes the red layer again round a strong lamp.
// glow: the bloom (a wide blur of what is bright); here: this pixel's own light. Only where the glow is stronger than the place.
vec3 film_halation(vec3 glow, float here) {
    float g = dot(glow, vec3(0.2126f, 0.7152f, 0.0722f));
    return g * vec3(1.0f, 0.27f, 0.05f) * smoothstep(0.02f, 0.6f, g / (here + 0.35f * g + 1e-4f) - 0.5f);
}

#endif
