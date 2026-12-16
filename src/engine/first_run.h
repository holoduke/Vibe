#pragma once
#include <filesystem>

namespace vibe::first_run {
inline constexpr const char* defaults = "vibe_settings.cfg.default";
inline bool fresh = false;
inline bool title = false;
inline bool story_pending = false;

inline bool missing(const char* path) {
    std::error_code ec;
    const bool present = std::filesystem::exists(path, ec);
    return !ec && !present;
}
// Settings are read in several passes, starting before device creation.
// Always write to the user's path, never to the packaged preset.
inline const char* input(const char* path) {
    return fresh && missing(path) ? defaults : path;
}
}
