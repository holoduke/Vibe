#pragma once
// vehicles/pilot.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using PilotSys = VulkanEngine::Sys<struct PilotSysTag>;

template<> struct VulkanEngine::Sys<PilotSysTag> : SysBase {
    using SysBase::SysBase;

    void      pilot_keep_planes();      // the flyable aircraft exist (made on their stands, again after a crash)
    bool      pilot_use();      // E: board the aircraft at hand, or get out of it (stopped on the ground)
    bool      pilot_flying() const;      // this player sits in an aircraft
    void      pilot_tick(InputFrame& in, float dt);      // the controls (before the simulation): stick, throttle, gear, view
    void      pilot_fly(SpacejetFlight& f, float dt);      // one step of a flyable aircraft (spacejets.cpp's loop, mode Player)
    void      pilot_audio_tick(float dt);      // a piloted aircraft's engine, synthesised as it sounds (engine/jet_synth.h)
    void      pilot_audio_stop();
    void      pilot_after(float dt);      // the camera at the cockpit or behind, the cockpit's parts placed
    float     pilot_view_roll() const;      // the cockpit view's roll about the line of sight (world_render.cpp)
    void      pilot_parts(std::vector<const CastleMeshGpu*>& out) const;      // the cockpit, from the eye (castle_mesh.cpp)
    void      world_sound_hud();      // F9: the world's active sounds on the screen (pilot.cpp)
    void      pilot_hud();      // speed, height, heading, throttle, the pitch ladder
    void      pilot_net_send(float dt);
    void      pilot_net_receive();
    SpacejetFlight* pilot_plane();      // the aircraft this player flies (null: none)
};

} // namespace vibe
