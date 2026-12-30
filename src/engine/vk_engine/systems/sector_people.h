#pragma once
// places/sector_people.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
// THE PEOPLE OF THE PLACES FROM OUTSIDE (docs/systems/places.md "Sectors", docs/systems/hosting-a-sector.md "Its people"): a hosted
// place or a village has a small NPC world of its own (npc::World, npc/npc_village.cpp), made of the place's `nav` file on a worker
// when the player comes near. While he is there it stands where home's world stands else (eng.npc_): its people are drawn, spoken
// to, struck and frightened by the same code as the city's. Home's world waits meanwhile, as it does whenever the player is away.
// THE QUARTERS OF ONE CITY (2026-12-30; place.pkg `city <word>`) are one such world together: each brings its people and its street.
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
    struct Part {                               // one of the places in it
        PkgPeople of;                           // (its base in home's coordinates, the metres from there to its furthest corner)
        glm::vec3 at{0.0f}; float turn = 0.0f;  // its base and how far it is turned in the chart it stands in now
        std::shared_ptr<glm::mat4> frame = {};  // ... the same as a matrix, for its line's trains (npc::World::set_train: the world keeps a hold of it)
    };
    struct Guest {
        std::string id;                         // (empty: none; a city's: `city <word>`)
        std::vector<Part> parts;                // the place, or the city's quarters
        uint32_t serial = 0;                    // ... that chart
        bool carless = false;                   // its road's cars were left out: cars drive in home's chart only (places/charts.cpp keeps to it near here)
        bool train = false;                     // (its people take a train: they are told the line's clock each frame)
        std::unique_ptr<npc::World> w;          // (null while it is eng.npc_, or not made yet)
    };
    void frame_of(Guest& g) const;              // (at, turn, serial: the current chart's)
    static std::string name_of(const PkgPeople& p) { return p.city.empty() ? p.id : "city " + p.city; }
    void begin(std::vector<PkgPeople> all);     // (of one city, or one place)
    void enter();
    void leave(const char* why);
    void carry();                               // another chart: its people go along
    void forget_all();                          // what the engine keeps by a person's number belongs to the other world

    bool  on_ = false;
    float look_in_ = 0.0f, missing_ = 0.0f;
    Guest g_;
    std::unique_ptr<npc::World> home_;
    std::future<Guest> job_;
    std::string seen_; float seen_for_ = 0.0f;  // the places that would be made into one world, and how long it has been these: they come in one by one
    std::string failed_;                        // (a place whose file gave nobody: not asked again)
};

} // namespace vibe
