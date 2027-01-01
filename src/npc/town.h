#pragma once
#include "npc/limits.h"
#include "npc/community.h"
#include "npc/lives.h"
#include <algorithm>
#include <cmath>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <iosfwd>
#include <string>
#include <vector>

namespace vibe::npc::town {
constexpr int kPreFootballSlots=640; // town7 files written before the West Court teams
constexpr int kPreRussetSlots=672;   // ... and before Raven Point's visitors
enum class Routine : uint8_t { Home, Work, Lunch, Outdoors, Indoors, Meet, Count };
enum class Event : uint8_t { None, Coffee, Walk, Sunset, Shelter, Winter, Market, Reunion };
enum class Phase : uint8_t { Quiet, Invite, Active, Disperse };
enum class Reaction : uint8_t { None, Talk, Listen, Greet, Queue, Watch, Pair, Bump };
enum class Change : uint8_t { Invite, Start, Finish, Encounter, Reunion, Welcome, Crowded, Queue, Bump, Sale, SoldOut, News, Performance, Supply, Collision, Witness, Care, Reopen };
enum class Group : uint8_t { Solo, Family, Couple, Friends };
enum class Story : uint8_t { None, Dispute, Apology, Directions, Thanks };
inline bool shoulder_contact(float separation,float height,float facing,float speed) {
    return separation<.69f && separation>.2f && height<.32f && facing<-.35f && speed>.75f;
}
// A passing nod never takes a route or reserves a standing spot. The other
// walker responds a fraction later. Cooldown survives an interrupted pass.
struct Passing {
    int peer=-1;
    float start=-100.f;
    bool ready(float now) const { return now-start>=22.f; }
    bool active(float now) const { return peer>=0 && now>=start && now-start<1.55f; }
};
inline bool face_to_face(float dx,float dy,float dz,float yaw,float otherYaw) {
    const float d2=dx*dx+dz*dz;
    if (std::abs(dy)>.38f || d2<2.2f*2.2f || d2>5.f*5.f) return false;
    const float threshold=.48f*std::sqrt(d2);
    return dx*std::sin(yaw)-dz*std::cos(yaw)>threshold &&
           dz*std::cos(otherYaw)-dx*std::sin(otherYaw)>threshold;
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
inline int shift_start(int worker) { return 390+15*int((uint32_t(worker)*13u)%16); }
inline bool shift(int worker,float hour) {
    const float start=shift_start(worker)/60.f;
    return hour>=start && hour<start+8.5f;
}
struct Cue {
    int apartment=0;
    float feeling=0, payment=0;
    bool watching=false;
    uint8_t topic=0;
    float stair=0;
    bool dining=false;
    bool atHome=false, performing=false, gossip=false;
    bool canChat=false; // Identity also stays on people who are asleep or on duty.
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
enum class Intent : uint8_t { Sleep, Home, Recover, Work, Meal, Shop, Rest, Social, Hobby };
struct Day {
    Intent intent=Intent::Home;
    Hobby hobby=Hobby::Other;
    bool sleeping=false;
    Routine routine=Routine::Home;
    float hunger=0, fatigue=0, company=0, comfort=1, mood=0;
    Goal goal=Goal::None;                  // what he works at these days (npc/lives.h)
    int with=-1;                           // whom he would rather spend his free time with (a resident), -1: nobody
};
struct Tie { int who=-1; Kin kin=Kin::Stranger; };
// Absolute game minutes. Each resident owns a watermark, including during
// partially completed worker batches. No transforms, paths or animation state.
struct Life {
    int through=-1, lastMeal=-1, meals=0, missed=0, shifts=0, groceries=0;
    int pantry=6, stress=0, lastPlace=-1, lastGathering=-1, companion=0;
    int paidDay=-1, table=-1;
    int rentPaid=0, arrears=0, lease=-1, moves=0, nights=0, visit=-1;
    Aim aim;                               // what he is working at, and what came of it so far (npc/lives.h)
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
    Life life;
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
struct Windows {
    // A word per floor. The 8 nibbles represent 4 window rooms each.
    std::array<uint32_t,kFlats/8> light{};
    std::array<uint8_t,kFlats> travel{};
    std::array<bool,kFlats> previous{};
    // Pending arrivals and fades, compacted in place after each tick.
    std::array<uint16_t,kFlats> pending{};
    int pendingCount=0, brightness=0;
    bool enabled=false;
    uint32_t lastSeed=0;
    float validFrom=0, validUntil=0;
    int count=0;
    float mean=0;
    int level(int i) const { return (light[i/8]>>(4*(i%8)))&15u; }
    void update(float hour,const std::array<bool,kFlats>& occupied,uint32_t seed);
};
struct Audit {
    unsigned previousStep=0;
    float x=0,y=0,z=0;
    int floating=0;
    bool jump=false;
    void sample(unsigned step,float px,float py,float pz,float floor) {
        const float dx=px-x, dz=pz-z;
        const float limit=.65f+.45f*float(step-previousStep);
        jump=previousStep && step>previousStep && step-previousStep<=10 &&
            (dx*dx+dz*dz>limit*limit || std::abs(py-y)>1.3f);
        const float above=py-floor;
        floating=above>.28f && above<1.6f ? std::min(floating+1,3) : 0;
        previousStep=step; x=px; y=py; z=pz;
    }
};
struct FrameBudget {
    float average=.016f, stress=0;
    int tier=0;
    void sample(float dt,int active);
    int searches() const { return 24-6*tier; }
};
struct Stats {
    int population=0, active=0, friends=0, chats=0, pairs=0, queues=0;
    int residentsHome=0, tenants=0, indoors=0, commuters=0, sales=0, misses=0, stock=0, anomalies=0;
    bool festival=false;
    int deliveries=0, closed=0, audience=0;
    int lit=0, budget=24, overlaps=0, jumps=0, hovering=0;
    int groups=0, stories=0, checks=0, skipped=0;
    int full=0, medium=0, distant=0, dormant=0, borrowed=0, deferred=0;
    std::array<int,int(Routine::Count)> routines{};
    Event event=Event::None;
    Phase phase=Phase::Quiet;
    int zone=-1;
    float remaining=0;
    uint64_t signals=0;
    bool save_error=false;
    int background=0, dwellings=0, capacity=0, archived=0;
    uint64_t meals=0, missedMeals=0, shifts=0, groceries=0, gatherings=0, goals=0;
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
Day schedule(uint32_t key,float hour,float fair,float cold,int employed=-1);
struct Director {
    Event event=Event::None;
    Phase phase=Phase::Quiet;
    float until=8.f;
    int zone=-1;
    uint32_t sequence=0;
    Event previous=Event::None;
    int lastZone=-1;
    int market=-1, nextSite=-1;
    float expires=0;
    bool festival=false;
    void hear(const Signal& s);
    void route(int alternative,float now);
    float pressure=0;
    bool invites(int z) const { return z==zone && (phase==Phase::Invite || phase==Phase::Active); }
    void tick(float now,float hour,float fair,float cold,int site,bool shopping,bool reunion,Bus& bus);
};
struct Shop {
    int stock=40, sales=0, missed=0;
    int price() const { return stock<6 ? 8 : stock<16 ? 6 : 4; }
};
struct House { int number=0, beds=0; };
struct Housing {
    std::vector<House> houses;
    int shoreZone=-1;
    int beds() const {
        int n=0;
        for (auto h:houses) n+=h.beds;
        return n;
    }
    int target() const { return 2*kFlats+beds(); }
};
Housing read_housing(const std::string& directory);
// Sparse, keyed by zero-based resident, never by a recycled render slot.
// Dates are absolute game minutes. Driver 1 is the owner, 0 anonymous traffic.
// Network peers have session identities only and are anonymised on disk.
struct Character {
    float caution, empathy, curiosity, confidence, sociability, patience, discipline, risk, loyalty, aggression;
};
struct Incident {
    int when=0, zone=0, patient=-1, severity=0;
    uint32_t driver=0, car=0;
    float x=0, z=0;
};
enum class Response : int { Watch, Help, Call, Alarm, Victim, Visit };
struct Memory {
    Incident event;
    Response response=Response::Watch;
    int until=0;
    float strength(int time) const {
        return time<event.when || time>=until ? 0.f : float(until-time)/float(until-event.when);
    }
};
struct Care {
    int since=-1, discharge=-1, leave=-1, fit=-1, visitor=-1, visits=0;
    bool off(int time) const { return since>=0 && time>=since && time<leave; }
    bool limping(int time) const { return since>=0 && time>=since && time<fit; }
};
struct Record {
    std::vector<Memory> memories;
    Care care;
    int helper=-1, bond=0;
};
struct Parked {
    int driver=0, look=0, bay=-1;
    float x=0, z=0, remaining=0;
};
// A remaining stay at an authored chair or standing place. Store the map
// coordinates to detect moved/reused anchors without trusting arbitrary poses.
struct Stay {
    int id=0, zone=0, role=0, place=0, look=0, item=0, placed=0;
    bool seated=false;
    float x=0, y=0, z=0, remaining=0;
};
struct Continuity {
    std::map<int,Stay> stays;
    std::vector<Parked> parking;
    std::map<int,Record> people;
    std::map<int,int> disruption;
    std::vector<Incident> journal;
    const Record* find(int id) const {
        const auto i=people.find(id);
        return i==people.end() ? nullptr : &i->second;
    }
    const Memory* recall(int id,int now,uint32_t driver=0,uint32_t car=0) const;
    bool delayed(int zone,int time) const {
        const auto it=disruption.find(zone);
        return it!=disruption.end() && it->second>time;
    }
    void expire(int time);
    void write(std::ostream&,const Director&,float now) const;
    bool read(std::istream&,Director&,int residents,int time);
};
struct Population {
    Continuity continuity;
    float referenceClock=0;
    Character character(int id) const;
    bool on_leave(int id,int time) const;
    bool limping(int id) const;
    void incident(Incident event,const std::vector<int>& nearby,float now);
    void visit(int id,int time);

    Housing housing;
    std::vector<int> homes; // tower unit index, then Shoreside plot index
    std::array<int,kFlats> inside{};
    std::vector<int> tenants;                              // how many live in each home (numbered as in homes)
    int beds(int unit) const { return unit<kFlats ? 3 : housing.houses[size_t(unit-kFlats)].beds; }
    void move_home(int id,int to);
    // Derived from the active map and fleet. Never serialise a render slot.
    int commuters=0;
    std::array<bool,kMaxAgents> staff{};
    bool commuter(int id) const { return id>=kTownSlots && id<kTownSlots+commuters; }
    bool workday(int id,int date) const;
    bool on_duty(int id,int date,float hour) const;
    bool employed(int id,int date) const;
    int wage(int id) const;
    int rent(int id,int date) const;
    void renew(int id,int date);
    // TWO WHO ARE A COUPLE LIVE TOGETHER (housing.cpp): shares - with the one of his heart, in one home, since one moved in with the other.
    bool shares(int id) const;
    bool may_move(int id,int to) const;
    bool move_in(int id,int date);
    void assign_homes(const std::vector<int>& locals);
    int unit(int id) const {
        if (homes.empty()) return towerUnit(int(address(id))-1);
        return homes[id]<kFlats ? homes[id] : -1;
    }
    Community community;
    Windows windows;
    FrameBudget budget;
    bool tower=false;
    int lastHour=-1;
    std::vector<Shop> shops;
    void hourChange(float hour);
    void supply(int zone,float now);
    bool buy(int id,int zone,float now);
    void spread(int from,int to,float now);
    int apartment(int id) const {
        return tower ? flat(unit(id)) : 0;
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
    int minute=-1, sweep=-1;
    std::vector<int> colleagues, club;
    // THEIR LIVES (npc/lives.h, lives.cpp)
    std::vector<int> hearts;                               // who it could become something with, -1: nobody. Not saved: always the same
    static constexpr int Gathering=1215;                   // minutes of the day: the evening's visits
    void pair_hearts();
    Kin kin(int a,int b,int day) const;                    // what b is to a on that day
    Kin bond(int a,int day) const;                         // ... he and the one of his heart, whatever quarrel there is today
    std::string home_words(int id) const;                  // of his home, if there is something to tell; "": nothing
    std::vector<Tie> ties(int id,int day) const;           // everybody who is something to him
    int partner(int id,int day) const;                     // whom he goes out or lives with, -1
    void begin(int id,int date);
    void live(int id,int date);
    int small_talk(int a,int b) const;                     // the first line of what these two talk about, 0: the usual (engine/town_voice.cpp)
    std::string own_words(int id) const;                   // what is on his mind; what he works at; who he is close to
    std::string aim_words(int id) const;
    std::string people_words(int id) const;
    Hobby hobby(int id) const { return community.hobby(id+1,key(id)); }
    void pair_interests();
    int guest(int id,int time) const;
    float driver_strain(int id) const;
    float visit_score(int id,int host,float metres) const;
    bool can_visit(int id,int host,int time) const;
    void doorstep_visit(int id,int host,float now);
    void observe(float hour);
    void settle(int id,int until);
    Day plan(int id,float hour,float fair,float weatherCold) const;
    Day day(int id,float hour,float fair) const;
    uint32_t timetable(int id) const;
    int sampleMinute=-1, sampleFair=0, sampleCold=0;
    bool dirty=false;
    void init(uint32_t world,int count,int zones);
    void advance(float hour,float fair);
    uint32_t key(int id) const { return hash(seed+uint32_t(id)*2654435761u); }
    int household(int id) const {
        if (!homes.empty() && id>=kTownSlots && id<2*kTownSlots) return id;
        const auto& group=parties[id%kTownSlots];
        return group.kind==Group::Solo ? id : id-id%kTownSlots+group.leader;
    }
    int district(int id) const {
        if (!homes.empty()) return homes[id]>=kFlats ? housing.shoreZone : 0;
        return int(key(household(id))%uint32_t(districts));
    }
    uint32_t address(int id) const {
        if (!homes.empty()) {
            const int home=homes[id];
            return home<kFlats ? uint32_t(flat(home)) : uint32_t(100000+housing.houses[home-kFlats].number);
        }
        return 1+uint32_t(parties[id%kTownSlots].kind==Group::Friends ? id : household(id));
    }
    uint32_t job(int id) const { return 1+hash(key(id)^0x4017u)%uint32_t(districts*16); }
    int destination(int id,Routine r) const {
        if (r==Routine::Work) return int((job(id)-1)/16);
        if (!homes.empty() && r!=Routine::Home) return int(hash(key(household(id))^uint32_t(r))%districts);
        return district(id);
    }
    Story encounter(int a,int b,bool crowded,float now);
    void meet(int a,int b,float now);
    void reputation(int id,int change,float now);
    std::string encode() const;
    bool restore(const std::string& data);
};
}
