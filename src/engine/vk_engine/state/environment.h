#pragma once
// Environment: time of day and weather (environment.cpp): its state.
//
// Private to the files that implement it - vk_engine.h only knows the name of this struct
// and holds a pointer to it (env_), so a change here rebuilds those files and not the
// whole engine. Created and freed in vk_engine/private_state.cpp.

#include "engine/vk_engine.h"
#include "engine/weather_surface.h"
#include "engine/weather_forecast.h"
#include "engine/planet_weather.h"
#include "engine/rain_runoff.h"

namespace vibe {
namespace gannet { struct Fleet; }

struct VulkanEngine::EnvState {
    std::shared_ptr<gannet::Fleet> yachts; // Port Shoreside's two and the container ship.
    EnvBase base{};              // the user's values while the driver overrides rt_
    glm::dvec3 planet_sun{0.,1.,0.};  // true solar direction before the local dusk or moon substitution
    int local_minute = 0;             // solar time at the player, home clock stays shared
    bool  applied = false;
    float rain = 0.0f;           // rain intensity 0..1
    float snow = 0.0f;           // snow lying on the ground 0..1
    float snowfall = 0.0f;       // snow falling 0..1
    float wet = 0.0f;            // ground wetness 0..1 (a typical surface: ws.wet_at; the old single number)
    // Weather on surfaces over time (engine/weather_surface.h; scene.weather / weather_b):
    // stepped in game time, ws_rate game seconds a real second (the day clock's rate x the test scale).
    WeatherSurface ws{};
    RainRunoff rain_grid{};
    SeasonThaw thaw{};           // a season set away from winter takes the lying snow with it (weather_surface.h)
    float temp_c = 15.0f;        // the air's temperature now (weather_temperature)
    float ws_rate = 13.5f;
    float ws_sun = 0.0f;         // direct sun on open ground 0..1, as the step saw it
    // THE SHELTER MAP (weather_shelter.cpp, shaders/weather_shelter.comp): what is over the ground
    // round the player, seen from above through the ray-tracing structure - the top of what is solid
    // (roofs, canopies, bridges, cars) and the leaves of crowns - in a 128 m window of 0.5 m texels
    // (scene binding 66, scene.weather_c). Read by the raymarched ground (weather_surface.glsl wx_cover).
    struct Shelter {
        VkImage image = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; VkImageView view = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
        VkDescriptorSetLayout set_layout = VK_NULL_HANDLE; VkDescriptorPool pool = VK_NULL_HANDLE; VkDescriptorSet set = VK_NULL_HANDLE;
        VkPipelineLayout layout = VK_NULL_HANDLE; VkPipeline pipeline = VK_NULL_HANDLE;
        VkBuffer tlas_bound = VK_NULL_HANDLE;
        bool  failed = false;
        glm::vec2 corner{ 0.0f };    // world xz of texel (0, 0)'s corner
        float base_y = 0.0f;         // heights are stored relative to this (half floats)
        bool  valid = false;         // the whole window has been traced at this corner and base
        int   next_row = 0;          // (next physical row in the rotating refresh)
    } shelter;
    // Dusk / dawn (environment.cpp): warm-tint amount, the real sun's
    // elevation (-1000 = no clock), and the sky's own sun direction while
    // the sun is under the horizon.
    float golden = 1.0f, sun_elev = -1000.0f;
    bool  sky_real = false, sky_init = false;
    float sky_pitch = 0.0f, sky_yaw = 0.0f, sky_ease = 1.0f;
    float sky_k_last = 0.0f;      // the sky's level of the picture before (environment.cpp: where the sky's model changes)
    bool  moon_light = false;     // the night sky model in use: moon (true) or the glow of the sun under the horizon
    float amb_k = 1.0f;          // night fill-light factor (1 by day and on a clear full-moon night)
    float shade = 1.0f;          // how much of a shadow the sun or the moon still casts: 0 on a night without one (sky_light::shade_share)
    float overcast = 0.0f;       // the closed deck, 0..1, as the light sees it (core/descriptors.cpp "ONE SKY LIGHT")
    weather::Forecast forecast;  // the weather that changes by itself (weather_forecast.h)
    double live_day = 0.0;       // turns of the clock the showers go by, without the day clock
    double gust_t = 0.0;         // seconds, for the gusts
    planet_weather::State planet{};      // the planet's weather now, with the site's (clouds.comp reads it too)
    glm::vec4 planet_here{ 0.0f };       // what the planet has here: planet_sky, eased
    float site_w = 1.0f;                 // how much of the site's weather holds here (1: all of it)
    glm::vec3 planet_at{ 0.0f };         // the place it is for (a jump across the planet: no easing)
    float gust = 1.0f;           // the wind now against the weather's own (a gust > 1)
    float recent_rain = 0.0f;    // the rain of the last minute (the drops a rainbow stands in)
    float fog_veil = 0.0f;       // fog before the sky, packed for compose.frag (0: none)
    float rainbow = 0.0f;        // 0..1 (compose.frag, through lens_fx.cpp)
    float ice_halo = 0.0f;       // 0..1 the ring of ice crystals round a winter sun (compose.frag, the same way)
    float far_rain = 0.0f;       // 0..1: curtains of rain under the clouds far off (clouds.comp)
    float haze_k = 1.0f;         // the weather's thickening of the distance haze (1 clear; ground_haze.glsl via scene.atmo_params.z)
    float moon_vis = 1.0f;       // moon not hidden by terrain from the player (eased 0..1)
    float moon = 1.0f;           // moonlight in the sky right now, 0..1 (phase, height, setting)
    // Where the moon and the real sun stand (unit vectors toward them; the moon is drawn as a
    // sphere lit by the sun - compose.frag atmo_moon). light_is_sun: the scene's directional
    // light is the sun itself (not the moon, not the glow under the horizon).
    glm::vec3 moon_dir{0.0f, -1.0f, 0.0f}, sun_dir{0.0f, 1.0f, 0.0f};
    bool  light_is_sun = true;
    float night = -1.0f;         // lantern factor 0..1 (< 0: clock off)
    float lightning = 0.0f;      // current flash brightness
    float flash_k = 1.0f;        // the flash's factor on the sky's brightness and its light (environment.cpp sky_dim)
    float wind_scale = 1.0f;
    // The wind on the water (apply_environment; scene_ubo.glsl water_wind): xy = the way it
    // blows (unit), z = speed m/s, w = the swell's height scale pow(saturate(z / 30), 2.2).
    glm::vec4 water_wind{ 0.944f, 0.330f, 7.0f, 0.00718f };
    // The wind the OPEN SEA's waves are made by (m/s; environment.cpp water_wind_now): the weather's
    // wind, but never under a sea breeze that grows with it - the wind over a hundred kilometres of
    // open water, not the still air in a valley. It sets the FFT cascades (water_sim.cpp) and the
    // swell's scale (water_wind.w); scene water_sun.z for the sea's whitecaps and glint.
    float sea_wind = 7.0f;
    // The way the wind direction has carried the water's drifting patterns: the sum of the
    // direction over time (m per m/s of drift; scene_ubo.glsl water_swell.yz). Summed, not
    // direction x clock - that swung the patterns round whenever the wind veered.
    glm::vec2 water_drift{ 0.0f, 0.0f };
    float cloud_k = 1.0f, cloud_direct = 1.0f;   // cloud light: sky level, direct factor
    float cloud_shadow_k = 0.72f;                     // cloud-shadow contrast on the ground
};

} // namespace vibe
