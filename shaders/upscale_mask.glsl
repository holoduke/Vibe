// WHAT THE TEMPORAL UPSCALER IS TOLD ABOUT PIXELS ITS MOTION VECTORS DO NOT DESCRIBE (2026-12-20).
// Two masks at render resolution, 0 .. 1 (shaders/upscale_mask.comp writes them, FSR 3 reads them:
// render/fsr3.cpp). Tested as they stand here: tests/test_upscale_inputs.cpp compiles this file.
//
// REACTIVE: how much of the pixel was drawn WITHOUT depth and motion - particles, smoke, flames, beams,
// rain, spray, mist. The upscaler holds such a pixel's history by the motion of the surface BEHIND it, so
// the effect trails or is rubbed out; a reactive pixel takes more of this frame. Found by comparing
// the picture part-way through the effects pass (after what lies on or is a surface: decals, blood,
// glass, tyre marks - those move with their surface and are held by its motion vectors) with the
// picture after it: a floating effect does not have to say what it is, and one that changes nothing
// visible marks nothing.
// Both colours are brought under 1 first (c / (1 + max)): a flame of 40 over a wall of 0.2 and smoke
// of 0.3 over the same wall are both "all of the pixel changed".
// `cap` stays under 1 (0.9, as the SDK advises): a pixel that keeps NO history is the raw
// low-resolution picture and flickers with the sub-pixel offset.
float upscale_mask_reactive(vec3 before, vec3 after, float scale, float cap) {
    vec3 a = before / (1.0f + max(before.r, max(before.g, before.b)));
    vec3 b = after  / (1.0f + max(after.r,  max(after.g,  after.b)));
    vec3 d = abs(b - a);
    float change = max(d.r, max(d.g, d.b));
    // (relative to the brighter of the two: a faint change on a dark wall counts like a strong one
    //  on a bright wall; the floor keeps sensor-level differences of a black pixel out)
    float level = max(max(a.r, max(a.g, a.b)), max(b.r, max(b.g, b.b)));
    return clamp(scale * change / max(level, 0.04f), 0.0f, cap);
}

// COMPOSITION: water. Its motion vector is the surface's, but what it shows - the mirror picture, the
// glints on moving waves - does not move with the surface. Near water is marked most (the glints are
// large there), far water hardly: the same fall-off as the built-in TAA's water term (taa.frag),
// 1 / (1 + 0.001 d^2), times `strength`.
float upscale_mask_water(float dist_m, float strength) {
    return clamp(strength / (1.0f + 0.001f * dist_m * dist_m), 0.0f, 1.0f);
}
