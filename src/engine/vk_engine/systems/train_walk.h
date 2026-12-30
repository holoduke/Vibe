#pragma once
// places/train_walk.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
// THE PLAYER ABOARD A TRAIN of a place from outside (its `logic`'s track: engine/sector_logic.h).
#include "engine/vk_engine.h"
#include "engine/sector_logic.h"

namespace vibe {

using TrainWalkSys = VulkanEngine::Sys<struct TrainWalkSysTag>;

template<> struct VulkanEngine::Sys<TrainWalkSysTag> : SysBase {
    using SysBase::SysBase;

    void carry(float dt);                                                         // a tick begins: he goes where his car goes, before his own step
    bool walk(game::Player& p, const game::PlayerInput& in, float dt);            // his step, in the car's own metres (false: he is not in one)
    void after(float dt);                                                         // once a frame, after the places' clock: he is drawn where the car is drawn
    bool aboard() const { return on_; }

private:
    struct Line { std::string id; std::shared_ptr<const sector_logic::Program> P; sector_logic::Trains T; glm::mat4 X{1.0f}; };
    glm::mat4 car(const Line& l, int k, int c, double t) const { return l.X * l.T.car(*l.P, k, c, t); }
    const Line* line() const;                                                     // the one he is in (null: it is not there any more)
    bool on_foot() const;

    std::vector<Line> lines_;
    std::string id_;
    bool  on_ = false;
    int   k_ = 0, c_ = 0;                                                         // which train, which of its cars
    glm::vec3 at_{0.0f}, was_{0.0f};                                              // his middle in the car's metres (npc/train_ride.h), now and a tick ago
    double t_ = 0.0;                                                              // the line's clock at his last tick
    float yaw_ = 0.0f;                                                            // which way the car looked in the last frame
};

} // namespace vibe
