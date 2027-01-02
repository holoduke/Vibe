#pragma once
// A STEP THAT IS NO STEP (2027-01-02, the owner: "No weird movements"). Somebody who stands about is told to walk for a few hundredths of a second now
// and then - a way asked for and given up again, a place made for another - at a pace of nothing: pose Walk, speed 0.000 for six frames, then Stand
// again. Nobody sees a step, but his posture was put away for it and taken up afresh: folded arms came down and went back up at the service station.
// Who stood for a while and is told to walk stays somebody who stands until he really goes: faster than kCreep, or turning, or moved, or told so
// for longer than kWait. Kept a person, in the order of the views (engine/vk_engine/npc_world.cpp npc_pose).
#include "npc/npc.h"

#include <cmath>

namespace vibe::npc {

struct StillHold {
    static constexpr float kStood = 0.5f;      // s he has to have stood
    static constexpr float kWait = 0.6f;       // s a pace of nothing is not believed
    static constexpr float kCreep = 0.2f;      // m/s
    static constexpr float kMoved = 0.06f;     // m
    static constexpr float kTurned = 0.15f;    // rad

    float     stood = 0.0f, told = 0.0f, yaw = 0.0f;
    glm::vec3 pos{ 0.0f };
    uint16_t  id = 0xffff;
    uint8_t   style = 0;

    // Called once a frame with what the world says of him; true: `v` was put back to standing.
    bool update(View& v, float dt) {
        if (v.kind != Kind::Person || v.hidden || v.act != Act::None || id != v.id) { *this = {}; id = v.id; if (v.kind != Kind::Person || v.hidden || v.act != Act::None) return false; }
        if (v.pose == Pose::Stand) { stood += dt; told = 0.0f; yaw = v.yaw; pos = v.pos; style = v.style; return false; }
        told += dt;
        const float turn = std::abs(std::remainder(v.yaw - yaw, 6.2831853f)), gone = glm::distance(glm::vec2(v.pos.x, v.pos.z), glm::vec2(pos.x, pos.z));
        if (v.pose != Pose::Walk || stood < kStood || told > kWait || std::abs(v.speed) >= kCreep || turn > kTurned || gone > kMoved) { stood = 0.0f; return false; }
        v.pose = Pose::Stand; v.style = style;      // (the pace stays his own: a real start is felt by the animator from its first frame)
        return true;
    }
};

}  // namespace vibe::npc
