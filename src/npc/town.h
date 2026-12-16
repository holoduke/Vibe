#pragma once
#include "npc/limits.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vibe::npc::town {
enum class Routine : uint8_t { Home, Work, Lunch, Outdoors, Indoors, Meet, Count };
enum class Event : uint8_t { None, Coffee, Walk, Sunset, Shelter, Winter, Market, Reunion };
enum class Phase : uint8_t { Quiet, Invite, Active, Disperse };
enum class Reaction : uint8_t { None, Talk, Listen, Greet, Queue, Watch, Pair, Bump };
enum class Change : uint8_t { Invite, Start, Finish, Encounter, Reunion, Welcome, Crowded, Queue, Bump, Sale, SoldOut, News, Performance };
enum class Group : uint8_t { Solo, Family, Couple, Friends };
enum class Story : uint8_t { None, Dispute, Apology, Directions, Thanks };
inline bool shoulder_contact(float separation,float height,float facing,float speed) {
    return separation<.69f && separation>.2f && height<.32f && facing<-.35f && speed>.75f;
}
struct Party {
    int leader=-1, last=-1;
    Group kind=Group::Solo;
};
// tools/tower/make_tower.py has 72 slabs including the three-storey
// podium. Leave the authored apartment on 33 and the two public lifts alone.
constexpr int kFlats=68*8;
inline int flat(int unit) {
    if (unit<0 || unit>=kFlats) return 0;
    int floor=3+unit/8;
    if (floor>=33) ++floor;
    return floor*100+unit%8+1;
}
inline int towerUnit(int resident) {
    if (resident>=512 && resident<812) return resident-512;
    if (resident>=1024 && resident<1024+kFlats) return resident-1024;
    return -1;
}
inline bool shift(int worker,float hour) {
    const float start=6.5f+.25f*((uint32_t(worker)*13u)%16);
    return hour>=start && hour<start+8.5f;
}
struct Cue {
    int apartment=0;
    float feeling=0, payment=0;
    bool atHome=false, performing=false, gossip=false;
    Group group=Group::Solo;
    Story story=Story::None;
    int16_t leader=-1;
    float arrival=-1, heading=0;
    uint32_t home=0, job=0;
    uint32_t resident=0;
    int16_t partner=-1;
    Reaction reaction=Reaction::None;
    Event event=Event::None;
    float phase=0;
    int8_t reputation=0;
    uint8_t line=0;
    float energy=1;
};
struct Day {
    Routine routine=Routine::Home;
    float hunger=0, fatigue=0, company=0, comfort=1, mood=0;
};
struct History {
    uint32_t friend_id=0;
    uint16_t meetings=0;
    int8_t standing=0;
    uint8_t favourite=0;
    Story pending=Story::None;
    uint32_t contact=0;
    uint16_t resolved=0;
    int cash=35;
    int feeling=0, news=0, affinity=0;
    bool worked=false;
};
struct Signal { Change what{}; uint32_t who=0, other=0; float time=0; };
struct Bus {
    std::array<Signal,128> log{};
    uint64_t written=0;
    void send(Signal s) { log[written++%log.size()]=s; }
    template<class F> void read(uint64_t& cursor,F f) const {
        if (cursor>written) cursor=0;
        if (written-cursor>log.size()) cursor=written-log.size();
        const auto end=written;
        while (cursor<end) f(log[cursor++%log.size()]);
    }
};
struct Stats {
    int population=0, active=0, friends=0, chats=0, pairs=0, queues=0;
    int residentsHome=0, tenants=0, indoors=0, commuters=0, sales=0, misses=0, stock=0, anomalies=0;
    int groups=0, stories=0, checks=0, skipped=0;
    int full=0, medium=0, distant=0, dormant=0, borrowed=0, deferred=0;
    std::array<int,int(Routine::Count)> routines{};
    Event event=Event::None;
    Phase phase=Phase::Quiet;
    int zone=-1;
    float remaining=0;
    uint64_t signals=0;
    bool save_error=false;
};
using Parallel=std::function<void(int,int,const std::function<void(int,int)>&)>;
inline uint32_t hash(uint32_t x) {
    x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; return x^(x>>16);
}
inline const char* event_name(Event e) {
    switch (e) {
        case Event::Coffee: return "Coffee break";
        case Event::Walk: return "Group walk";
        case Event::Sunset: return "Sunset gathering";
        case Event::Shelter: return "Waiting out the rain";
        case Event::Winter: return "Winter meetup";
        case Event::Market: return "Shopping rush";
        case Event::Reunion: return "Old friends";
        default: return "Quiet";
    }
}
Day schedule(uint32_t key,float hour,float fair,float cold);
struct Director {
    Event event=Event::None;
    Phase phase=Phase::Quiet;
    float until=8.f;
    int zone=-1;
    uint32_t sequence=0;
    Event previous=Event::None;
    int lastZone=-1;
    float pressure=0;
    bool invites(int z) const { return z==zone && (phase==Phase::Invite || phase==Phase::Active); }
    void tick(float now,float hour,float fair,float cold,int site,bool shopping,bool reunion,Bus& bus);
};
struct Shop {
    int stock=40, sales=0, missed=0;
    int price() const { return stock<6 ? 8 : stock<16 ? 6 : 4; }
};
struct Population {
    bool tower=false;
    int lastHour=-1;
    std::vector<Shop> shops;
    void hourChange(float hour);
    bool buy(int id,int zone,float now);
    void spread(int from,int to,float now);
    int apartment(int id) const {
        return tower ? flat(towerUnit(int(address(id))-1)) : 0;
    }
    uint32_t seed=0;
    float cold=0;
    Parallel parallel;
    Bus bus;
    Director director;
    Stats stats;
    std::array<Party,kMaxAgents> parties{};
    std::vector<History> history;
    std::vector<Routine> routine;
    std::vector<int> demand;
    int cursor=0, districts=1;
    int sampleMinute=-1, sampleFair=0, sampleCold=0;
    bool dirty=false;
    void init(uint32_t world,int count,int zones);
    void advance(float hour,float fair);
    uint32_t key(int id) const { return hash(seed+uint32_t(id)*2654435761u); }
    int household(int id) const {
        const auto& group=parties[id%kMaxAgents];
        return group.kind==Group::Solo ? id : id-id%kMaxAgents+group.leader;
    }
    int district(int id) const { return int(key(household(id))%uint32_t(districts)); }
    uint32_t address(int id) const {
        return 1+uint32_t(parties[id%kMaxAgents].kind==Group::Friends ? id : household(id));
    }
    uint32_t job(int id) const { return 1+hash(key(id)^0x4017u)%uint32_t(districts*16); }
    int destination(int id,Routine r) const {
        return r==Routine::Work ? int((job(id)-1)/16) : district(id);
    }
    Story encounter(int a,int b,bool crowded,float now);
    void meet(int a,int b,float now);
    void reputation(int id,int change,float now);
    std::string encode() const;
    bool restore(const std::string& data);
};
}
