#pragma once
// places/sectors.cpp, places/sector_events.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
// THE SECTORS ROUND THE PLAYER (docs/systems/places.md "Sectors"): what the register (engine/sector_register.h) or the rule
// (engine/settlements.h) has standing there is brought into the level before the player sees it; and what happens in the places near
// the player (engine/sector_logic.h) is run: the game's events in, the places' requests out.
#include "engine/vk_engine.h"
#include "engine/sector_logic.h"

#include <memory>
#include <string>
#include <vector>

namespace vibe {

using SectorsSys = VulkanEngine::Sys<struct SectorsSysTag>;

// A village or a hosted place somewhere round the player, for the travel menu and the names from high up.
struct SectorName { std::string id, name; glm::dvec3 G{0.0, 1.0, 0.0}; float y = 0.0f; double metres = 0.0; bool hosted = false; };

struct SectorPlan;      // (places/sectors.cpp)

template<> struct VulkanEngine::Sys<SectorsSysTag> : SysBase {
    explicit Sys(VulkanEngine& engine);
    ~Sys();

    // ---- which sectors: places/sectors.cpp
    void tick(float dt);                                 // once a frame, before the packages are polled
    void stop();                                         // the game ends: its worker is waited for
    const std::vector<SectorName>& names() const { return names_; }      // nearest first
    void travel_to(const SectorName& n);

    // ---- what happens in them: places/sector_events.cpp
    double logic_time() const { return time_; }          // seconds of play: stands still while the game does
    void logic_arrived(const std::string& id, sector_logic::Place& p);      // (its remembered variables are given back to it)
    void logic_left(const std::string& id, const sector_logic::Place& p);
    // Whether any place near the player waits for that: one bit, asked before anything is made for an event.
    bool heard(sector_logic::On e) const { return (heard_ >> int(e)) & 1u; }
    void event(sector_logic::On e, glm::vec3 at, float value = 0.0f, sector_logic::Who who = sector_logic::Who::Player);
    // A shot's way from a to b: the first target of a place on it (its point), or false. shot_hit says that it struck.
    bool shot_target(glm::vec3 a, glm::vec3 b, glm::vec3& at);
    void shot_hit(float from_metres);
    void shot_struck(glm::vec3 at, float from_metres);   // something the game itself holds for a target was struck there: a place's target box round it is told
    bool on_range(glm::vec3 shooter) const;              // the shooter stands on a shooting range's firing line
    bool use();                                          // the Use key: a place's area that offers something
    void hud();
    size_t awake() const { return awake_.size(); }

private:
    struct Awake { std::string id; sector_logic::Place* place; glm::mat4 X, Xi; };
    void events_tick(float dt);
    void logic_save();
    void carry_out(const Awake& a, const sector_logic::Request& r);

    std::unique_ptr<SectorPlan> plan_;
    std::vector<SectorName> names_;
    double time_ = 0.0;
    std::vector<Awake> awake_;
    uint32_t heard_ = 0;
    size_t   turn_ = 0;
    float    look_in_ = 0.0f, save_in_ = 60.0f;
    int      look_k_ = 0;
    int      hit_place_ = -1, hit_target_ = -1; glm::vec3 hit_at_{0.0f};
    int      offer_place_ = -1, offer_rule_ = -1;
    std::vector<sector_logic::Request> asked_;
    struct Line { std::string words, more, from; double until = 0.0, since = 0.0; };
    Line     say_, title_, task_;
    double   cost_ms_ = 0.0, worst_ms_ = 0.0; int cost_n_ = 0;
    std::vector<std::pair<std::string, std::string>> kept_;      // (a place's remembered variables, by its id)
    bool     kept_read_ = false, kept_new_ = false;
};

} // namespace vibe
