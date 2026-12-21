#pragma once

namespace vibe {

// The saved choice is independent of the renderer already running on the GPU.
struct ForestRendererSettings {
    static constexpr int partitions = 1, clusters = 2, ground = 4, shadows = 8;
    static constexpr int all = partitions | clusters | ground | shadows;

    bool enhanced = true;
    int options = all;
    bool configured = false;

    void select(bool use_enhanced) {
        if (use_enhanced == enhanced) return;
        // Old Classic profiles have a zero mask. Only the first opt-in needs
        // defaults. An old Enhanced profile may deliberately have zero options.
        if (use_enhanced && !configured && options == 0) options = all;
        configured = true;
        enhanced = use_enhanced;
    }

    bool needs_restart(bool running_enhanced, int requested_options) const {
        // Compare requests before device fallback. Missing hardware features
        // should never leave a permanent restart prompt.
        return enhanced != running_enhanced ||
               (enhanced && ((options ^ requested_options) & all) != 0);
    }

    bool operator==(const ForestRendererSettings&) const = default;
};

} // namespace vibe
