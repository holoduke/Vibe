#ifndef VIBE_WHEEL_BLUR_GLSL
#define VIBE_WHEEL_BLUR_GLSL

// A rotating solid has ordinary surface properties. Keep its G-buffer tag
// until postprocessing so only its own pixels see the tread's motion.
const int kRollingWheel = 19;
int surface_material(int id) { return id == kRollingWheel ? 1 : id; }

// Neither side of the silhouette may borrow spin from the other. The
// remaining materials retain their usual depth and velocity weighting.
bool blur_same_surface(bool wheel, bool anyWheel, bool allWheel) {
    return wheel ? allWheel : !anyWheel;
}
#ifndef __cplusplus
bvec4 wheel_coverage(vec4 ids) {
    return lessThan(abs(ids - float(kRollingWheel) / 255.0), vec4(0.5 / 255.0));
}
#endif
#endif
