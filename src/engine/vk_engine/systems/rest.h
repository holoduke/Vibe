#pragma once
// player/seat.cpp, player/sleep.cpp, player/swimming.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using RestSys = VulkanEngine::Sys<struct RestSysTag>;

template<> struct VulkanEngine::Sys<RestSysTag> : SysBase {
    using SysBase::SysBase;

    void      sleep_bed_add(glm::vec3 mid, glm::vec3 head, float width);      // (residential.cpp) a bed of a house
    bool      sleep_use();      // E: lie down at the bed looked at / get up again
    void      sleep_tick(float dt);      // the lying down, the fade, the time skip, the getting up
    bool      sleep_busy() const;      // in a bed: the keys do not move the player, nothing fires
    bool      sleep_view(glm::vec3& eye, glm::mat4& view) const;      // (world_render.cpp) the eye on the pillow
    bool      sleep_body(glm::mat4& model) const;      // (player_body.cpp) the body lying on the bed (third person)
    void      sleep_hud();      // the prompt at a bed, the fade, the clock
    bool      sleep_flag() const;      // (multiplayer.cpp) asleep: the others know (net::kFlagSleep)
    void      sleep_destroy();
    const PlayerSeat& player_seat() const;      // the player's own seat: what the body's clips and pose follow
    // (the body's pose code, every frame it poses the player seated) the posed eye (world, between the eyes): the first-person
    // camera follows it and the body stays drawn in first person. Without it the camera goes to game/seat_choice.h seated_eye
    // and the standing body is not drawn in first person while he is down.
    void      seat_pose_eye(glm::vec3 eye);
    bool      seat_use();      // E: sit down on the seat offered / get up again
    void      seat_input(InputFrame& in, float dt);      // the keys while seated (any movement or a jump gets up; nothing moves him), the phases, the prompt's seat, the seats held for the players
    bool      seat_busy() const;      // on a seat, sitting down or getting up: the root is the seat's to move (no walking, no collisions)
    void      seat_place_player();      // (game_loop.cpp, each physics tick while seat_busy) the root where the seat's phases put it
    bool      seat_view(glm::vec3& eye, glm::mat4& view, bool tps);      // (world_render.cpp) the eye low in the seat (first person) or an orbit round him (third)
    void      seat_after_body();      // (frame.cpp, after the player's body was posed) no standing body round a seated eye
    void      seat_hud();      // the prompt at a seat ("SIT" / "LIE DOWN"), "GET UP" while seated
    void      seat_net(net::PlayerState& ls) const;      // (multiplayer.cpp) the seat into this player's state (protocol 53)
    void      seat_destroy();
    void      seat_get_up_(const char* why);      // the place he will stand at, the getting up begins
    bool      seat_somebody_at_(glm::vec3 p, float r, float r_player) const;      // an NPC or another player on / at that place
    void  swim_hands();      // (player/swimming.cpp) the weapon away while he swims
    void  swim_stroke(const anim::CharacterAnimator& a, const glm::mat4& model, glm::vec3 velocity, bool own);      // ... what a stroke does to the water
    glm::vec2 swim_surface(glm::vec3 eye, glm::vec3 fwd) const;      // ... the water about his head, and its rise from his feet to there
    bool      sleep_beds_clear();      // (player/sleep.cpp) false: somebody lies in one
};

} // namespace vibe
