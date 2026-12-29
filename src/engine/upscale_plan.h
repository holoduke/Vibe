#pragma once
// WHICH UPSCALER RESOLVES THE FRAME, AND AT WHAT SIZE THE WORLD IS DRAWN FOR IT (2026-12-06).
//
// The owner, on the AMD machine: "Screen is very blocky." The copy of the game there had been built in a work tree
// whose external/ submodules were empty: no FSR in the exe at all. Nothing said so - `fsr2_enabled` and
// `fsr_backend = 1` still asked for it, so the world was drawn at 77 % of the window, moved a whole render pixel
// from frame to frame for an upscaler that was not there, and enlarged by plain filtering: stair-stepped edges,
// crawling pixels. The rule since: what the settings ASK for and what this exe CAN do are two things, decided in
// one place (`resolve`), once, after the settings are loaded (setup.cpp `apply_vendor_upscaler_defaults`):
//   - FSR 3 asked, not there (not built in, or its DLL does not load) -> FSR 2 when that is built in;
//   - no upscaler at all -> the upscaler switch goes off for this run (no sub-pixel motion and no texture bias
//     meant for one), the world is drawn at least at the window's size.
// The render size for an upscaler that IS there: `render_scale` below (the FSR floor lives here too).
#include <algorithm>
#include <cstdint>

namespace vibe::upscale_plan {

// rt_.fsr_backend: 0 = FSR 2 (static library), 1 = FSR 3 (DLLs), 2 = DLSS. kNone: nothing can resolve the frame.
constexpr int kNone = -1;

// Streamline chooses plugins before device creation. At that point DLSS
// support is provisional. Confirm it before sizing the first render targets.
constexpr int automatic_backend(bool nvidia, bool dlss_supported) {
    return nvidia && dlss_supported ? 2 : 1;
}

// Only change the active backend. A session on another GPU or without the
// plugin can save this profile too. Keep the player's DLSS choices for later.
inline void apply_automatic(auto& settings, bool nvidia, bool dlss_supported) {
    settings.fsr2_enabled = true;
    settings.fsr_backend = automatic_backend(nvidia, dlss_supported);
    if (settings.fsr_backend == 1 && settings.dlss_fg > 0) settings.fg_enabled = true;
}

// Streamline reports presents since the previous state query. Discard the
// first delta after a mode switch or a missed query, then time full intervals.
struct PresentRate {
    double start = -1.0;
    uint32_t rendered = 0, presented = 0;
    float fps = 0.0f;
    bool sample(double now, uint32_t delta, float& ratio) {
        if (start < 0.0) { start = now; return false; }
        ++rendered;
        presented += delta;
        if (now - start < 1.0) return false;
        fps = float(presented / (now - start));
        ratio = float(presented) / float(rendered);
        start = now;
        rendered = presented = 0;
        return true;
    }
};

// Per-frame choice after contexts and output images have been prepared.
// Only a ready producer may supply the compose descriptor.
enum class Source { Taa, Taau, Fsr2, Fsr3, Dlss };
constexpr Source frame_source(bool enabled, int backend, bool dlss, bool fsr3, bool fsr2, bool taau) {
    if (enabled) {
        if (backend == 2 && dlss) return Source::Dlss;
        if (backend == 1 && fsr3) return Source::Fsr3;
        if (fsr2) return Source::Fsr2;
    }
    return taau ? Source::Taau : Source::Taa;
}
constexpr bool external(Source s) {
#ifdef __APPLE__      // (TAAU is the upscaler there, with everything an upscaler is given: the sub-pixel offset, the finished picture - shaders/taau_metal.glsl)
    if (s == Source::Taau) return true;
#endif
    return s == Source::Fsr2 || s == Source::Fsr3 || s == Source::Dlss;
}

// Streamline chooses its plugins before the device exists. Auto selection on
// NVIDIA will enable DLSS even if the last session saved an FSR fallback.
constexpr bool preload_dlss_fg(int frames, bool auto_dlss, int saved_backend, bool saved_enabled) {
    return frames > 0 && (auto_dlss || (saved_backend == 2 && saved_enabled));
}

constexpr bool request_dlss_fg(bool automatic, bool nvidia, bool enabled, int backend, int frames) {
    return preload_dlss_fg(frames, automatic && nvidia, backend, !automatic && enabled);
}

// Pick a backend the device and this build can run before sizing the scene.
constexpr int resolve(int asked, bool fsr3_ok, bool fsr2_ok, bool dlss_ok) {
    if (asked == 2) return dlss_ok ? 2 : (fsr2_ok ? 0 : (fsr3_ok ? 1 : kNone));
    if (asked == 1) return fsr3_ok ? 1 : (fsr2_ok ? 0 : kNone);
    return fsr2_ok ? 0 : (fsr3_ok ? 1 : kNone);
}

// The share of the window the world is drawn at. `upscaler_on` = the settings ask for an upscaler,
// An unavailable upscaler imposes a native minimum. Explicit supersampling
// still works as it never needs that SDK.
constexpr float render_scale(float wish, bool upscaler_on, int backend, float fsr_floor) {
    float sc = std::max(0.1f, wish);
    if (!upscaler_on) return sc;                  // (the plain path: the slider is the user's own choice)
    if (backend == kNone) return std::max(sc, 1.0f);
    if (backend == 1) sc = std::max(sc, fsr_floor);
    if (backend == 2) sc = std::max(sc, 0.5f);
    return sc;
}

struct Size {
    uint32_t width, height;
    constexpr bool operator==(const Size&) const = default;
    constexpr uint64_t pixels() const { return uint64_t(width) * height; }
};

constexpr Size scaled(Size output, float scale) {
    auto dim = [scale](uint32_t n) { return std::max(1u, uint32_t(float(n) * scale + 0.5f)); };
    return {dim(output.width), dim(output.height)};
}

// External contexts are created with the display size as maxRenderSize.
// Supersampled frames use TAA and downsample in the first display-sized colour pass.
constexpr bool fits(Size input, Size output) {
    return input.width <= output.width && input.height <= output.height;
}
constexpr bool dlss_size(Size input, Size output) {
    return fits(input, output) && input.width * 2u >= output.width && input.height * 2u >= output.height;
}

// Render dimensions are fixed for the frame. A menu change may still be
// waiting for a resize, so check the real images before preparing any SDK.
struct FramePlan {
    bool enabled;
    int backend;
    bool taau;

    constexpr bool needs_fsr2(bool dlss_ready, bool fsr3_ready) const {
        return enabled && !(backend == 2 && dlss_ready) && !(backend == 1 && fsr3_ready);
    }
    constexpr Source source(bool dlss_ready, bool fsr3_ready, bool fsr2_ready) const {
        return frame_source(enabled, backend, dlss_ready, fsr3_ready, fsr2_ready, taau);
    }
};

constexpr FramePlan frame_plan(Size input, Size output, bool enabled, int backend, bool taau) {
    if (!fits(input, output)) return {false, kNone, false};
    if (backend == 2 && !dlss_size(input, output)) backend = 0;
    return {enabled && backend != kNone, backend, taau};
}

// DoF writes display-sized colour even when motion blur follows. Only
// the first consumer of an internally sized TAA image resamples it.
enum class SpatialResolve { None, DepthOfField, MotionBlur, GlareCopy, Compose };
constexpr SpatialResolve spatial_resolve(Source source, Size input, Size output,
                                         bool dof, bool blur, bool glare) {
    if (source != Source::Taa || input == output) return SpatialResolve::None;
    if (dof) return SpatialResolve::DepthOfField;
    if (blur) return SpatialResolve::MotionBlur;
    return glare ? SpatialResolve::GlareCopy : SpatialResolve::Compose;
}

struct ScaleStep {
    float scale = 0.f; // zero means no distinct size in this direction
    float ms = 0.f;
};
struct ScaleSteps { ScaleStep down, up; };

// Budget from actual pixel counts, including the FSR floor and rounding.
// Descend directly to the highest cheaper step that fits. When none fits,
// choose the smallest available step. Never rebuild at an identical size.
constexpr ScaleSteps scale_steps(Size output, Size input, float minimum, float gpu, float budget) {
    ScaleSteps steps{};
    constexpr float levels[] = {.50f, .55f, .60f, .67f, .75f, .85f, 1.f};
    for (float level : levels) {
        const float scale = std::max(level, minimum);
        const Size target = scaled(output, scale);
        if (target == input) continue;
        const float estimate = gpu * (0.25f + 0.75f * float(target.pixels()) / float(input.pixels()));
        if (target.pixels() > input.pixels()) {
            // (the next size; or straight to the largest that fits well - every change costs two bad frames, however far it goes)
            if (steps.up.scale && estimate >= budget * 0.9f) break;
            steps.up = {scale, estimate};
            continue;
        }
        if (!steps.down.scale || estimate <= budget) steps.down = {scale, estimate};
    }
    return steps;
}

}  // namespace vibe::upscale_plan
