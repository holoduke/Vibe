#pragma once

#include <glm/glm.hpp>

namespace vibe::render {

struct CloudLight {
    glm::vec3 direction;
    float direct;       // fraction of the cloud pass's sky intensity
    float sky_gain = 1.0f;
};

// The land light moves up to 16 degrees at dusk so it can light the landscape.
// Clouds must instead see the sun setting through the atmosphere. Keep the sky
// exposure boost for scattered light without giving the direct beam a second peak.
inline CloudLight cloud_light(float elevation, glm::vec3 sun, glm::vec3 moon, float moonlight,
                              bool moon_sky, float sky_ease, float sky_level, float overcast) {
    constexpr float end = -4.25f;
    const float deck = glm::mix(1.0f, 0.45f, overcast);
    if (moon_sky && elevation < end) {
        const float night = 1.0f - glm::smoothstep(-7.5f, end, elevation);
        const float rise = glm::smoothstep(0.0f, 0.16f, moon.y);
        // Restore a little of the blue skylight on a clear moonlit night. It
        // reveals the shaded faces without a strong forward-scattering halo.
        const float visible = moonlight * rise * night * glm::smoothstep(0.0f, 1.0f, sky_ease);
        return {moon, 0.18f * deck * visible, 1.0f + 1.45f * visible * (1.0f - overcast)};
    }
    const float twilight = glm::smoothstep(end, 0.6f, elevation);
    const float limit = glm::mix(1.0f / glm::max(1.0f, sky_level), 1.0f, glm::smoothstep(0.0f, 2.0f, elevation));
    return {sun, deck * twilight * limit};
}

} // namespace vibe::render
