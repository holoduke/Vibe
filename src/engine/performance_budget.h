#pragma once
#include "engine/upscale_plan.h"
#include <cmath>

namespace vibe::perf {

// Keep older "rendered FPS" targets intact. Use complete presentation
// intervals only. A 2x request can deliver just 1x when focus is lost.
inline float render_budget_ms(int fps, bool displayed, int refresh, float ratio) {
    if (fps <= 0) return 0.f;
    if (!displayed) return 1000.f / fps;
    const float multiplier = std::isfinite(ratio) ? std::clamp(ratio, 1.f, 4.f) : 1.f;
    return 1000.f * multiplier / std::min(fps, std::max(1, refresh));
}

struct LightSamples { int sun, ao, gi; };
constexpr LightSamples light_samples(LightSamples requested, int pressure) {
    if (pressure <= 0) return requested;
    return {std::min(requested.sun, pressure == 1 ? 4 : 2),
            std::min(requested.ao, pressure == 1 ? 3 : 2),
            std::min(requested.gi, pressure == 1 ? 2 : 1)};
}

// Change cheap sample counts first. Resize only under persistent load.
// The gap between thresholds prevents successive frames changing tiers.
// A new size costs about 90 ms at once: every target is made again and the denoiser starts anew (its maker: no dynamic
// resolution). So a sharper picture waits for a moment the view stands still (`still`), or 45 s of room to spare.
struct Controller {
    int pressure = 0;
    float over = 0.f, spare = 0.f, cooldown = 0.f;
    float tick(float dt, float gpu, float budget, bool adaptive, upscale_plan::ScaleSteps steps, bool still = true) {
        if (!(budget > 0.f && gpu > 0.f && dt > 0.f) || !std::isfinite(gpu)) return 0.f;
        if (!adaptive) pressure = 0;
        dt = std::min(dt, 0.1f);
        cooldown = std::max(0.f, cooldown - dt);
        if (cooldown > 0.f) return 0.f;
        over = gpu > budget * 1.035f ? over + dt : 0.f;
        const bool room = pressure ? gpu < budget * 0.86f : steps.up.scale && steps.up.ms < budget * 0.9f;
        spare = room ? spare + dt : 0.f;
        float next = 0.f;
        if (over > 0.55f && adaptive && pressure < 2) ++pressure;
        else if (spare > 2.5f && pressure) --pressure;
        else if (over > 1.5f && steps.down.scale) next = steps.down.scale;
        else if (spare > (still ? 4.f : 45.f) && steps.up.scale) next = steps.up.scale;
        else return 0.f;
        over = spare = 0.f;
        cooldown = next > 0.f ? 6.f : 0.8f;
        return next;
    }
};

} // namespace vibe::perf
