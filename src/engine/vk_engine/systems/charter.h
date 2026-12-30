#pragma once
// places/charter_world.cpp, places/charter_draw.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
// THE CHARTER between home's airfield and Neo City's: three aircraft (npc/charter.h has how they fly and who may go; docs/systems/charter.md).
#include "engine/vk_engine.h"
#include "game/level.h"
#include "npc/charter.h"

#include <functional>
#include <string>
#include <vector>


namespace vibe {
namespace npc { class TaxiSim; }

using CharterSys = VulkanEngine::Sys<struct CharterSysTag>;

template<> struct VulkanEngine::Sys<CharterSysTag> : SysBase {
    using SysBase::SysBase;

    // --- them (charter_world.cpp)
    npc::CharterLine line;
    int filmed = 0;                                                        // which one a test's camera follows (film_cam.h, mode j)
    npc::Regional& seen() { return line.seen(); }                          // the one the player has to do with: aboard, or the nearest
    const npc::Regional& seen() const { return line.seen(); }
    bool here() const;                                                     // in home's chart, and there are any
    // Once a frame. What home's field has to say (people/taxi_world.cpp) comes with it; true: the runway is theirs.
    bool step(float dt, npc::TaxiSim* taxi, bool occupied, bool blocked);
    void tick(float dt);                                                   // ... where nobody asks for the above (no field at home)
    bool aboard() const { return line.aboard() >= 0; }
    bool use(bool pressed);                                                // the player at its door, or in it: gets on, off, jumps. True: the key was for that
    void leave() { for (auto& j : line.jet) j.passenger = false; }        // he is somewhere else at once (he flies, he goes home)
    void sit(const game::PlayerInput& in, float dt);                       // a tick aboard: he walks the aisle, and is where the aircraft is
    void lean(glm::mat4& view, glm::vec3 eye) const;                       // the view leans with the cabin
    glm::mat3 cabin_tilt() const;                                          // how the cabin leans, from upright (for whoever is in it)
    bool seated() const { return seat_ >= 0; }                             // ... in a window seat (Crouch: sits down, gets up; Use in it: dozes until the descent)
    bool can_doze() const;
    bool can_jump() const { return !seated() && !dozing() && line.seen().can_jump(); }
    bool dozing() const { return doze_ > 0.0f; }
    float dark_eyes() const;                                               // 0 .. 1: his eyes are shut
    static constexpr float kPrompt = 9.0f;
    bool  prompts() const { return since_ < kPrompt; }                     // he has just got on, sat down, got up, or may do something new
    bool holds_chart(double x, double z, double m) const;                  // home's coordinates are kept here (places/charts.cpp): he is aboard, or by Neo City's airfield

    // --- what is seen of them (charter_draw.cpp)
    void make();                                                           // the model's parts, once
    void destroy();
    void parts(std::vector<const CastleMeshGpu*>& out);
    uint64_t signature() const;
    void lamps(glm::vec3 eye, const std::function<void(glm::vec3, float, glm::vec3)>& blob, float now) const;      // as points
    void lights(std::vector<glm::vec4>& out) const;                        // on what is near them (pairs: position + reach, colour)
    bool beam(glm::vec4& pos, glm::vec4& dir, glm::vec4& col) const;       // the nearest one's landing light
    void heat(std::vector<glm::vec4>& out, glm::vec3 eye) const;

    // --- Neo City's airfield: its lamps, and the boards in its hall (charter_field.cpp)
    void field_lamps(glm::vec3 eye, glm::vec3 fwd, float dusk, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow, float now);      // glow: where, its size, pixels at least (as fx.cpp's point_glow has it), how far undimmed, colour
    void boards_tick(float dt);
    void board_parts(std::vector<const CastleMeshGpu*>& out) const;

private:
    void take_seat(bool right);
    void doze(float dt);
    void frame(float dt);                                                  // after the step: the player with it, the log, tyre smoke, jolts
    struct Lamp { glm::vec3 p, c; float r, reach; };
    void lamps_of(const npc::CharterJet& j, int k, float now, glm::vec3 eye, std::vector<Lamp>& out) const;
    bool dark() const;
    struct FieldLamp { glm::vec3 p{0.0f}, tint{1.0f}; glm::vec2 way{0.0f}; float k = 1.0f, flash = 0.0f; int kind = 0; };      // kind 0: a lamp, 1: red or white by the angle, 2: a mast's, 3: a warning
    std::vector<FieldLamp> field_;
    bool field_read_ = false;
    void field_read();
    struct Glyph { float adv = 0.0f; std::vector<glm::vec2> tri; };
    struct Board { int what = 0; std::string text; std::vector<glm::mat4> at; std::vector<CastleMeshGpu> ink, shown; };      // what 0: both ways, -1: departures, else a gate
    std::vector<Glyph> font_;                                              // by character code; its capitals are 1 high
    std::vector<Board> boards_;
    bool  boards_ready_ = false;
    float boards_look_ = 0.0f;
    void  boards_setup();
    void  boards_destroy();
    void  board_write(Board& p, const std::vector<game::LevelMesh>& ink);
    float put(game::LevelMesh& m, const std::string& s, float x, float y, float cap, float align = 0.0f) const;      // (align 0 left, 0.5 middle, 1 right)
    std::string flight_says(const npc::CharterJet& j, bool arrives, int& ink) const;
    struct Part { CastleMeshGpu g; int group; bool red, fine, lit, glass; };
    struct Joint { glm::vec3 at{0.0f}, along{0.0f, 1.0f, 0.0f}; };
    std::vector<Part> parts_;
    std::vector<Joint> joints_;                                            // one for each of kGroups (charter_draw.cpp)
    bool tried_ = false;
    std::vector<CastleMeshGpu> drawn_;
    uint64_t drawn_frame_ = ~0ull;
    struct Was { std::vector<glm::mat4> m; uint64_t frame = ~0ull; } was_[npc::CharterLine::kJets];
    float fan_[npc::CharterLine::kJets][2]{};
    float smoke_[npc::CharterLine::kJets][3]{};
    int   phase_[npc::CharterLine::kJets]{-1, -1, -1};
    bool  touched_[npc::CharterLine::kJets]{};
    uint64_t stepped_ = ~0ull;
    float yaw_ = 0.0f; int rode_ = -1;
    int   seat_ = -1; float seat_k_ = 0.0f, since_ = 0.0f, doze_ = 0.0f;   // which seat (2 x row + 1 on the right); how far he has sat down; the doze's clock
    glm::vec3 seat_eye_{0.0f};
    bool  crouch_was_ = false, offered_ = false;
    glm::vec3 nudge_{0.0f}, nudge_v_{0.0f};                                // how the seat's give throws the eye (m, the cabin's axes)
};

} // namespace vibe
