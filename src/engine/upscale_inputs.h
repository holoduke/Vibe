#pragma once
// WHAT THE UPSCALERS ARE TOLD ABOUT THE PICTURE THEY GET (2026-12-06, the frame-order review;
// docs/ARCHITECTURE.md "The frame's order round the upscaler").
//
// The engine's own conventions, the same for every path:
//   - motion vector = current_uv - previous_uv, in parts of the render picture (cube.frag `outMotion`),
//     WITHOUT the sub-pixel offset of the projection (scene.restir_params.zw takes it out);
//   - the projection's offset `jitter` (FrameView::jitter, added to proj[2][0..1]) moves the picture by
//     -jitter in NDC (GLM: w = -z_view), in Vulkan's NDC (y down) on both axes.
// What each upscaler wants, written down ONCE here so that the three dispatches cannot drift apart again:
//   - FSR 2 / FSR 3 (upscale and frame generation's prepare) and DLSS all want the motion FROM the pixel
//     of this frame TO where it was in the frame before: previous - current. FSR looks its history up at
//     uv + motion * scale / size (ffx_fsr2_reproject.h). So the scale is NEGATIVE for all of them.
//     (Until this review both FSR paths were given +size: the history was looked up on the wrong side,
//      twice the motion away. Standing still it was right - every test picture was taken standing still.)
//   - the sub-pixel offset in render pixels: -jitter * 0.5 * size on both axes, for all of them.
//     (FSR 2 had +: it never settled.)
#include <cmath>
#include <cstdint>
#include <glm/mat4x4.hpp>
#include <glm/matrix.hpp>

namespace vibe::upscale_inputs {

struct V2 { float x, y; };

// The engine's shared previous view-projection includes the previous
// sample offset. Streamline needs both ends of this transform jitter-free.
inline glm::mat4 unjittered_projection(glm::mat4 proj, glm::vec2 jitter) {
    proj[2][0] -= jitter.x;
    proj[2][1] -= jitter.y;
    return proj;
}

struct DlssCameraHistory {
    glm::dmat4 previous{1.0};
    uint64_t next_frame = 0;
    bool continuous(uint64_t frame) const { return frame != 0 && frame == next_frame; }
    glm::dmat4 advance(uint64_t frame, const glm::mat4& projection, const glm::mat4& view, bool reset) {
        // Keep both matrices in double precision for distant cameras.
        const auto current = glm::dmat4(projection) * glm::dmat4(view);
        const auto to_previous = !reset && continuous(frame) ? previous * glm::inverse(current) : glm::dmat4(1.0);
        previous = current;
        next_frame = frame + 1;
        return to_previous;
    }
};

// Motion scale for FSR 2 / FSR 3 (`motionVectorScale`): engine motion (uv) -> previous - current in render pixels.
constexpr V2 fsr_motion_scale(float render_w, float render_h) { return { -render_w, -render_h }; }
// Motion scale for DLSS (`mvecScale`): engine motion (uv) -> previous - current in parts of the picture.
constexpr V2 dlss_motion_scale() { return { -1.0f, -1.0f }; }
// The sub-pixel offset as every upscaler wants it (`jitterOffset`), in render pixels.
constexpr V2 jitter_pixels(float jitter_x, float jitter_y, float render_w, float render_h) {
    return { -jitter_x * 0.5f * render_w, -jitter_y * 0.5f * render_h };
}
// Where FSR looks for a pixel's history (uv), given the engine's motion and the scale handed over.
constexpr V2 fsr_history_uv(V2 uv, V2 engine_motion, V2 scale, float render_w, float render_h) {
    return { uv.x + engine_motion.x * scale.x / render_w, uv.y + engine_motion.y * scale.y / render_h };
}

// THE SUB-PIXEL OFFSET ITSELF (2026-12-19: moved here from compute_frame_view so it can be tested).
// Halton (2, 3), centred: every frame the projection is moved by up to half a render pixel, `phases`
// frames long, then again. In NDC, to add to proj[2][0] and proj[2][1]; strength 1 = the full pixel.
constexpr float halton(int base, int index) {
    float f = 1.0f, r = 0.0f;
    while (index > 0) { f /= float(base); r += f * float(index % base); index /= base; }
    return r;
}
constexpr V2 jitter_ndc(uint64_t frame, int phases, float strength, float render_w, float render_h) {
    const int idx = int(frame % uint64_t(phases > 0 ? phases : 1)) + 1;
    return { (halton(2, idx) - 0.5f) * 2.0f * strength / render_w,
             (halton(3, idx) - 0.5f) * 2.0f * strength / render_h };
}
// How long the sequence is for an SDK upscaler: 8 x (display / render)^2, so that every OUTPUT pixel is
// covered (1.0x = 8 frames, 0.67x = 18, 0.5x = 32), within 8 .. 64. The built-in TAA uses 16.
inline int jitter_phases(float display_w, float render_w) {
    const float ratio = display_w / (render_w > 1.0f ? render_w : 1.0f);
    const int n = int(std::ceil(8.0f * ratio * ratio));
    return n < 8 ? 8 : (n > 64 ? 64 : n);
}
// The built-in TAA moves the projection only when it is the pass that resolves the frame (`plain_taa`:
// the compose source is TAA - not TAAU, whose compose branch rebuilds the sky from this frame's depth).
constexpr bool taa_jitter_on(bool enabled, float strength, bool plain_taa) {
    return enabled && strength > 0.0f && plain_taa;
}

// (How much the built-in TAA's history weighs once the offset is on: shaders/temporal_history.glsl
//  history_base_weight, tested as GLSL in tests/test_render_streaming.cpp.)

// A CAMERA CUT: the eye is somewhere else altogether this frame (travel to another site, a respawn, the
// launch into another chart) - the upscaler must start its history again (`reset`) instead of blending
// the old place into the new one for a few frames. Told by the eye's jump alone, so nobody who moves the
// player has to remember to say so: more than 40 m in one frame AND faster than 12 km/s (the rocket in
// orbit does under 8). `had_prev` false (no frame before, or the frame code says its matrices are from
// another place): a cut.
// [2026-12-06] `height_m`: the eye's height. High up a frame's move is no cut until it is a good part of the
// height (a quarter): free flight goes faster the higher it is - 12 km/s from 18 km up, 25 km/s at 37 km - and
// was a "cut" every frame there: the history started again each frame, the picture stayed the raw low-resolution
// one, flickering, while what is seen from there hardly moves in a frame.
inline bool camera_cut(bool had_prev, float dx, float dy, float dz, float dt_s, float height_m = 0.0f) {
    if (!had_prev) return true;
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
    return d > 40.0f && d > 0.25f * height_m && d > 12000.0f * (dt_s > 1e-4f ? dt_s : 1e-4f);
}

}  // namespace vibe::upscale_inputs
