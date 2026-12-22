#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <glm/glm.hpp>

namespace vibe::npc::football {
constexpr uint8_t pitch=30, training=31;
constexpr float radius=.11f;
constexpr bool playing(int style) { return style==pitch || style==training; }
constexpr uint8_t station(std::string_view kind) {
    return kind=="football" ? pitch : kind=="futsal" ? training : 0;
}

// Each action has a one-second slot in the idle timer. Its fractional
// part is the stride or the progress of a single movement.
enum class Move { Run, Dribble, Pass, Shoot, Trap, DiveLeft, DiveRight, Cheer, Guard, Rest };
inline Move action(float cue) { return Move(int(cue)); }
inline float blend(float a,float b,float t) {
    if (action(a)!=action(b)) return b;
    return std::floor(b)+glm::fract(glm::fract(a)+std::remainder(b-a,1.f)*t);
}
struct Player {
    glm::vec2 pos{},vel{},face{},target{};
    float stride=0,age=0,lock=0,recovery=0;
    Move move=Move::Run;
    bool active=true;
    float cue() const;
};

// Metres in pitch space, with the goals on the second axis. The training
// pitch is turned through a quarter turn on the West Court deck.
struct Match {
    int first,side;
    uint8_t style;
    glm::vec3 origin;
    float width,length,goal,bar;  // half extents, crossbar height
    std::array<Player,22> players{};
    glm::vec2 ball{},velocity{},aim{};
    float height=radius,vz=0,control=0,wind=0,restart=0,free_time=0;
    int owner=-1,receiver=-1,last=-1,pass_to=-1,restart_team=0;
    bool shot=false,scored=false;
    int goals[2]{},passes=0,shots=0,interceptions=0,saves=0;
    uint32_t seed;
    Match(int base,uint8_t field,glm::vec3 centre,uint32_t random);
    glm::vec3 world(glm::vec2 p,float h=0) const;
    glm::vec2 local(glm::vec3 p) const;
    float yaw(int i) const;
    void step(float dt);
    void kick_off();
private:
    float random();
    glm::vec2 shape(int i,bool attacking) const;
    void tactics(float dt);
    void move(float dt);
    void decide(float dt);
    void fly(float dt);
    void possess(int i);
    void stop(int team,bool goal_scored);
};
} // namespace vibe::npc::football
