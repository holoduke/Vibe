#pragma once
// SCREENS THAT PLAY A FILM (2026-12-29; places/live_screens.cpp, shaders/media_wall.glsl): the large screens on Highmill's towers. A place's
// manifest names its films (`film dragon.mp4`) and a material shows one (slot -100 the first, -101 the second .. facade_glass.h); a lamp may
// take a film's colours (`lightin .. glow film 0`), so that the street before the screen is lit by what it shows.
// One thread reads the films (engine/video_play.h). A film runs only while one of its screens is in the picture; out of it the film stands still
// and costs nothing. A frame on the card is one copy of a few megabytes, 24 times a second for each film that runs.
#include "engine/vk_engine.h"

#include <memory>

namespace vibe {

namespace live_screens {
constexpr uint32_t kBinding = 88;           // (scene set: kFilms brightness pictures, then kFilms colour pictures)
constexpr int kFilms = 8;                   // different films at once; a ninth is drawn as liquid light
int slot_of(const std::string& uri);        // the number of a film (`pkg:highmill/dragon.mp4`), given out at the first call; -1: none left. Any thread.
}

using LiveScreensSys = VulkanEngine::Sys<struct LiveScreensSysTag>;

template<> struct VulkanEngine::Sys<LiveScreensSysTag> : SysBase {
    using SysBase::SysBase;

    void init();                                              // the binding filled with a dark picture: before any mesh is drawn
    void destroy();                                           // (the card is idle)
    void record(VkCommandBuffer cmd, float dt);               // at the frame's start: the frames that are due go onto the card
    // A screen of that film is drawn this frame. What the shader is to do (media_wall.glsl, its kind): 4 + the film, 3 + kFilms + 1: dark still, 0: no such film here
    float shown(int slot, const glm::vec3& lo, const glm::vec3& hi);
    glm::vec3 light(int slot) const;                          // what it gives off now (linear, the mean of the picture)

    struct State;
    std::shared_ptr<State> s;
};

} // namespace vibe
