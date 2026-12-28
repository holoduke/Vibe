#pragma once
#include "game/npc_injury.h"
#include "npc/npc.h"
#include <algorithm>
#include <array>
#include <vector>

namespace vibe::hotel_cast {
// The simulation, medics, works crews and race marshals keep their existing IDs.
// The band, lobby and guards must not trade injury or aim state when the music stops.
constexpr int first = npc::kMaxViews + 160;
constexpr int lounge = first + 4;
constexpr int lobby = lounge + 16;
constexpr int terrace = lobby + 12;    // guests before the doors
constexpr int party = terrace + 8;     // (the party centre's people: levels/city/code/party_centre.cpp, a place of the rig each)
constexpr int partySize = 288;
constexpr int limit = party + partySize;
constexpr bool member(int i) { return i >= first && i < limit; }
constexpr bool guard(int i) { return i == first || i == first+1; }
// Somebody who stays or dines here (not the door team): dressed by the "hotel" rows of assets/people_mh/wear.txt.
constexpr bool guest(int i) { return i >= lounge && i < party; }
constexpr bool target(int i) { return (i >= 0 && i < npc::kMaxViews) || member(i); }
// A virtual driver previously shared its ID with a pedestrian in a busy world.
constexpr uint32_t driverBase = 1u << 16;

inline void pad(std::vector<npc::View>& views, int next) {
    npc::View hidden{};
    hidden.kind=npc::Kind::Person;
    hidden.hidden=true;
    hidden.car=npc::kNoCar;
    hidden.pos={0,-20000,0};
    while (int(views.size())<next) {
        hidden.id=uint16_t(views.size());
        views.push_back(hidden);
    }
}

struct Member {
    game::NpcInjury injury{};
    bool down=false;
    void fall() { down=true; injury={}; }
    void update(npc::View& v,float dt) {
        if (down) { v.hidden=true; v.car=npc::kNoCar; return; }
        if (!injury.active()) return;
        if (!injury.person(v.id,v.look)) { injury={}; return; }
        injury.tick(dt);
        if (!v.hidden && v.pose!=npc::Pose::Sit) injury.travel(v.pos.x,v.pos.z,dt);
        else injury.tracking=false;
    }
};
struct Cast {
    std::array<Member,limit-first> people{};
    float away[2]{};                   // (the hotel's, the party centre's)
    Member& at(int id) { return people[size_t(id-first)]; }
    void update(std::vector<npc::View>& views,float dt,bool present,bool centre=false) {
        const int from=centre ? party : first, to=centre ? limit : party;
        float& gone=away[centre];
        if (!present) {
            if (gone<120 && (gone+=dt)>=120) std::fill(people.begin()+(from-first),people.begin()+(to-first),Member{});
            return;
        }
        gone=0;
        for (int i=from; i<to && i<int(views.size()); ++i) at(i).update(views[i],dt);
    }
};
} // namespace vibe::hotel_cast
