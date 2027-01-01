#pragma once
// The film camera's planned moves (engine/film_path.h): who is filmed writes down where it goes, and the camera flies its rows. film_view.cpp.
#include "engine/film_path.h"
#include "engine/vk_engine.h"

namespace vibe {
using FilmSys = VulkanEngine::Sys<struct FilmSysTag>;
template<> struct VulkanEngine::Sys<FilmSysTag> : SysBase {
    using SysBase::SysBase;
    static bool on();                                                          // a planned move is flown in this run
    // Who is driven or flown, as it is drawn in this frame. True: the camera is the film's - `eye`, and the point it looks at.
    bool follows(const glm::mat4& body, glm::vec3 vel, glm::vec3& eye, glm::vec3& look);
    void walks(const glm::vec3& at);                                           // the same of the player himself: on foot, in a balloon's basket, under a parachute
    bool view(glm::vec3& eye, glm::vec3& look, float& fov);                    // the row of this frame
    // The frame's step and the clock of water, wind and clouds, and the hour, where the path says them (a run with VIBE_SHOT_CLOCK).
    void pace(float& dt, double& clock);
    // That clock, put back to what the frame says: whoever reads it later in the frame has the time of the picture, not that plus what the picture took
    // so far (2026-12-31: a picture that took 0.2 s had the bowlers, the crane and the lava 0.2 s ahead, and the next one back again). 0: not held.
    double held = 0.0;
    void hold(double ahead = 0.0) const;
    void note(const glm::vec3& eye, const glm::mat4& view, float fov_deg) const;      // VIBE_FILM_EYE: where the camera was
    float roll = 0.0f;                                                         // about the line of sight, radians
    glm::vec3 car{ 0.0f }; bool has_car = false; uint64_t seen = ~0ull;      // (in which frame somebody was followed last)
};
}  // namespace vibe
