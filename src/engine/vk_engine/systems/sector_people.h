#pragma once
// places/sector_people.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
// THE PEOPLE OF THE PLACES FROM OUTSIDE (docs/systems/places.md "Sectors", docs/systems/hosting-a-sector.md "Its people"): a hosted
// place or a village has a small NPC world of its own (npc::World, npc/npc_village.cpp), made of the place's `nav` file on a worker
// when the player comes near. While he is there it stands where home's world stands else (eng.npc_): its people are drawn, spoken
// to, struck and frightened by the same code as the city's. Home's world waits meanwhile, as it does whenever the player is away.
#include "engine/vk_engine.h"
#include "npc/npc.h"
#include "engine/vk_engine/systems/packages.h"

#include <future>
#include <memory>
#include <string>

namespace vibe {

using SectorPeopleSys = VulkanEngine::Sys<struct SectorPeopleSysTag>;

template<> struct VulkanEngine::Sys<SectorPeopleSysTag> : SysBase {
    using SysBase::SysBase;

    void tick(float dt);                        // once a frame, before npc_tick: whose people there are now
    bool here() const { return on_; }           // eng.npc_ is a place's from outside, not home's
    npc::World* home_world() const { return on_ ? home_.get() : eng.npc_.get(); }      // home's, wherever the player is (null: this level has none)
    void stop();                                // the game ends: its worker is waited for

private:
    struct Guest {
        std::string id;                         // (empty: none)
        glm::dvec3 base{0.0};                   // the place's, in home's coordinates
        float reach = 0.0f;                     // m from its base to its furthest corner
        glm::vec3 at{0.0f}; float turn = 0.0f;  // its base and how far it is turned in the chart it stands in now
        uint32_t serial = 0;                    // ... that chart
        bool carless = false;                   // its road's cars were left out: cars drive in home's chart only (places/charts.cpp keeps to it near here)
        std::unique_ptr<npc::World> w;          // (null while it is eng.npc_, or not made yet)
    };
    void frame_of(Guest& g) const;              // (at, turn, serial: the current chart's)
    void begin(const PkgPeople& p);
    void enter();
    void leave(const char* why);
    void carry();                               // another chart: its people go along
    void forget_all();                          // what the engine keeps by a person's number belongs to the other world

    bool  on_ = false;
    float look_in_ = 0.0f, missing_ = 0.0f;
    Guest g_;
    std::unique_ptr<npc::World> home_;
    std::future<Guest> job_;
    std::string failed_;                        // (a place whose file gave nobody: not asked again)
};

} // namespace vibe
