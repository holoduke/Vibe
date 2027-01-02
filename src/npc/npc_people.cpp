// npc_people.cpp - The NPC engine's people: plans and errands, the added sites' life, walking, the bus riders, the hikers.
// (World::Impl's functions of this subject; the struct, its state and the map of the files: npc/npc_impl.h.)
#include "npc/gallery.h"
#include "npc/sports.h"
#include "npc/shop_hours.h"
#include "npc/npc_impl.h"
#include "npc/avoid.h"
#include "npc/foot_height.h"
#include "npc/escape_path.h"
#include "npc/zebra_walk.h"
#include "npc/outings.h"
#include "npc/work_reach.h"
#include "npc/handholds.h"

#include <algorithm>
#include <chrono>

#include <cstdlib>
#include <string_view>

namespace vibe::npc {

// VIBE_TEST_RESIT=<s>: people on seats get up after <s> seconds and sit straight down again on the same seat (captures)
static const float kResit = std::getenv("VIBE_TEST_RESIT") ? float(std::atof(std::getenv("VIBE_TEST_RESIT"))) : 0.0f;

void World::Impl::plan_stay(Agent& a, std::vector<Task>& plan, bool is_seat, int idx, float time, Pose pose) {
    const Place& pl = is_seat ? seats[size_t(idx)] : spots[size_t(idx)];
    Task go; go.type = GoNode; go.a = pl.node; plan.push_back(go);
    Task ap; ap.type = GoPoint; ap.p = pl.p; if (is_seat) ap.p = seat_stand_point(idx); plan.push_back(ap);
    Task st; st.type = is_seat ? Sit : Stand; st.a = idx; st.p = pl.p; st.yaw = pl.yaw; st.time = time; st.pose = pose; plan.push_back(st);
    (void)a;
}

glm::vec3 World::Impl::seat_stand_point(int idx) const {
    const Place& pl = seats[size_t(idx)];
    const glm::vec3 np = nodes[size_t(std::max(pl.node, 0))].p;
    const glm::vec3 right(std::cos(pl.yaw), 0.0f, std::sin(pl.yaw)), fwd(std::sin(pl.yaw), 0.0f, -std::cos(pl.yaw));
    if (pl.kind != "desk" && pl.kind != "meet" && pl.kind != "bistro") {      // (a bistro chair, at its table: from the side too)
        // (2027-01-02: no further off than two steps - from a node three metres away he sat down, and got up, over a metre and a quarter)
        const glm::vec3 to = np - pl.p;
        const float d = glm::length(glm::vec2(to.x, to.z));
        glm::vec3 p = pl.p + to * std::min(0.45f, 0.62f / std::max(d, 0.01f));
        p.y = np.y;                            // (on the floor: with half the seat's height in it he stood, and set down what he carried, 10 - 20 cm up in the air)
        return p;
    }
    const float side = glm::dot(np - pl.p, right) < 0.0f ? -1.0f : 1.0f;
    glm::vec3 p = pl.p + right * (side * (pl.kind == "bistro" ? 0.62f : 0.56f)) - fwd * 0.12f;
    p.y = np.y;
    return p;
}

int World::Impl::free_in_zone(std::vector<Place>& v, const char* kind, uint8_t zone) {
    std::vector<int> c;
    for (size_t i = 0; i < v.size(); ++i) if (v[i].user < 0 && v[i].zone == zone && v[i].kind == kind &&
        (shop::open(hours) || !shop::inside(v[i].p))) c.push_back(int(i));
    return c.empty() ? -1 : c[size_t(zrng.pick(int(c.size())))];
}

void World::Impl::spot_manner(const Place& pl, Task& st, Rng& r) {
    if (pl.kind == "tech") { st.pose = Pose::Work; st.style = 0; st.step = kUpToIt; }
    // (THE HARBOUR'S TRADES, 2026-12-22: a welder down at his seam, a fitter with a hammer, a painter with a roller)
    else if (pl.kind == "weld")  { st.pose = Pose::Work; st.style = kWorkWeld; }
    else if (pl.kind == "fit")   { st.pose = Pose::Work; st.style = kWorkFit; }
    else if (pl.kind == "paint") { st.pose = Pose::Work; st.style = kWorkPaint; }
    else if (pl.kind == "point") st.style = 5;
    else if (pl.kind == "wall") { (void)r.chance(0.5f); st.style = 7; }       // (2026-12-09: was half of them style 5 - an arm that points at the wall's aim every 6.5 s, into the air: "pointing in the air". The draw stays: everybody else's plans are as they were)
    else if (pl.kind == "group" || pl.kind == "coffee") st.style = 6;
    else if (pl.kind == "sweep") st.style = 9;                                  // (a broom: the renderer's clip and the tool in the hands)
    else if (pl.kind == "rake") st.style = 10;
    else if (pl.kind == "gallery") st.style = gallery::style;
    else if (pl.kind == "marshal") st.style = 11;                               // (hand signals with two wands, at an aircraft's stand)
    else if (pl.kind == "drill") st.style = 8;                                  // (physical training: the renderer's exercise clips)
    else if (pl.kind == "barman") st.style = 12;                               // (THE BEACH: mixing, slicing, at the till - the renderer's clips)
    else if (pl.kind == "warmup") st.style = 8;                                // (... warming up on the volleyball court: the exercise clips)
    else if (pl.kind == "dance") st.style = 13;                               // (... THE EVENING: dancing to the bar's beat - the renderer's, engine/beach_party.h dance_pose)
    else if (pl.kind == "dj") st.style = 14;                                  // (... the DJ at the decks)
    else if (pl.kind == "roof") st.style = 6;                                 // (... talking under the thatch)
    else if (pl.kind == "queue") st.style = 0;                                // (... waiting for a drink)
    else if (pl.kind == "lifeguard") st.style = 4;                             // (... looking out over the water)
    else if (pl.kind == "guard" || pl.kind == "sentry") { (void)r.chance(0.5f); st.style = kStyleGuard; }
    else if (pl.kind == "spotter" || pl.kind == "spotter_hi") st.style = 4;      // (the spotters' viewpoint: looking far, at the runway)
    else if (pl.kind == "vendor") st.style = 12;                               // (... the caravan's vendor: at the machine, slicing, at the till)
    else if (pl.kind == "counter") st.style = 0;                               // (... waiting at the hatch)
    else if (pl.kind == "clerk") st.style = 12;                                // (the shopping centre: at the till, serving - the vendor's clips)
    else if (pl.kind == "cop_desk" || pl.kind == "cop_walk" || pl.kind == "inmate_cell") st.style = 0;      // (the police station: plainly)
    else if (pl.kind == "cop_post") st.style = r.chance(0.5f) ? 1 : 2;      // (a prison guard: arms crossed, or hands on the hips)
    else if (pl.kind == "inmate_gym") st.style = 8;
    else if (pl.kind == "inmate") { const float q = r.uni(); st.style = q < 0.35f ? 6 : q < 0.6f ? 8 : q < 0.8f ? 1 : 0; }      // (in the yard: a word, exercise, standing about)
    else if (pl.kind == "browse") st.style = 7;                                // (... looking at the goods: its aim)
    else st.style = 7;                                   // (window, terrace, rail, watch, edge: looks at what is there)
    st.aim = pl.aim; st.has_aim = pl.has_aim;
}

bool World::Impl::zone_stand(Agent& a, std::vector<Task>& plan, const char* kind, float t0, float t1) {
    int i = -1;
    if (a.role==Shopper && std::string_view(kind)=="queue") {
        if (!population.shops[a.zone].stock) return false;
        // Only offer the front of a staffed counter. Adjacent tills can
        // share a room, so match their authored work surface as well.
        float best=1e9f;
        for (size_t j=0;j<spots.size();++j) {
            const auto& q=spots[j];
            if (q.zone!=a.zone || q.user>=0 || serving_clerk(q)<0 ||
                (!shop::open(hours) && shop::inside(q.p))) continue;
            const float cost=glm::distance(q.p,a.pos)+.6f*glm::distance(q.p,spots[q.counter].p);
            if (cost<best) { best=cost; i=int(j); }
        }
        if (i<0) return false;
    } else if (std::string(kind) == "point") {
        // (only beside a colleague who sits at that desk)
        std::vector<int> c;
        for (size_t k = 0; k < spots.size(); ++k) {
            if (spots[k].user >= 0 || spots[k].zone != a.zone || spots[k].kind != "point") continue;
            for (const Place& s : seats)
                if (s.user >= 0 && s.user < int(agents.size()) && s.kind == "desk" && glm::distance(s.p, spots[k].p) < 1.2f && agents[size_t(s.user)].pose == Pose::Sit) { c.push_back(int(k)); break; }
        }
        if (!c.empty()) i = c[size_t(zrng.pick(int(c.size())))];
    } else if (a.zone && a.zone <= zones.size() &&
               (std::string_view(kind) == "group" || std::string_view(kind) == "coffee")) {
        const auto& groups = zones[a.zone - 1].gatherings;
        if (groups.empty()) return false;
        // A rotating first choice breaks ties. Use the strongest connection
        // at a spot so that every newcomer needn't join the largest group.
        const size_t start = size_t(zrng.pick(int(groups.size())));
        float best = -1.f;
        for (size_t n = 0; n < groups.size(); ++n) {
            const auto& g = groups[(start + n) % groups.size()];
            const auto& spot = spots[g.spot];
            if (spot.kind != kind || spot.user >= 0 || (!shop::open(hours) && shop::inside(spot.p))) continue;
            float score = 0.f;
            for (int neighbour : g.neighbours) {
                const int slot = spots[neighbour].user;
                if (slot < 0 || size_t(slot) >= agents.size()) continue;
                const auto& peer = agents[slot];
                if (&peer == &a || peer.hidden || peer.asleep || peer.gone > 0.f || peer.mood != Mood::Calm) continue;
                score = std::max(score, social::company(population, a.resident, peer.resident));
            }
            if (score > best) { best = score; i = g.spot; }
        }
    } else i = free_in_zone(spots, kind, a.zone);
    if (i < 0) return false;
    spots[size_t(i)].user = int(&a - agents.data()); a.spot = i;
    plan_stay(a, plan, false, i, zrng.range(t0, t1), Pose::Stand);
    spot_manner(spots[size_t(i)], plan.back(), zrng);
    return true;
}

bool World::Impl::zone_sit(Agent& a, std::vector<Task>& plan, int seat, float t0, float t1) {
    if (seat < 0 || seats[size_t(seat)].user >= 0) return false;
    seats[size_t(seat)].user = int(&a - agents.data()); a.seat = seat;
    plan_stay(a, plan, true, seat, zrng.range(t0, t1), Pose::Sit);
    return true;
}

bool World::Impl::shelter(Agent& a, std::vector<Task>& plan) {
    if (!roof_over || fair > 0.45f || a.indoors || roof_over(a.pos)) return false;
    auto roofed = [&](Place& p) { if (p.roof < 0) p.roof = roof_over(p.p) ? 1 : 0; return p.roof > 0; };
    auto nearest = [&](std::vector<Place>& all, std::initializer_list<std::string_view> kinds, float reach) {
        int best = -1;
        for (size_t i = 0; i < all.size(); ++i) {
            Place& p = all[i];
            if (p.user >= 0 || p.zone != a.zone || std::find(kinds.begin(), kinds.end(), p.kind) == kinds.end()) continue;
            const float d = glm::distance(p.p, a.pos);
            if (d < reach && roofed(p) && (shop::open(hours) || !shop::inside(p.p))) { reach = d; best = int(i); }
        }
        return best;
    };
    if (const int i = nearest(spots, { "group", "coffee", "window", "wall", "terrace", "rail", "edge", "watch" }, 60.0f); i >= 0) {
        spots[size_t(i)].user = int(&a - agents.data()); a.spot = i;
        plan_stay(a, plan, false, i, zrng.range(35.0f, 80.0f), Pose::Stand);
        spot_manner(spots[size_t(i)], plan.back(), zrng);
        return true;
    }
    return zone_sit(a, plan, nearest(seats, { "bench", "chair", "sofa" }, 60.0f), 40.0f, 90.0f);
}

int World::Impl::partner_here(const Agent& a) const {
    if (a.resident < 0 || size_t(a.resident) >= population.hearts.size()) return -1;
    const int o = population.hearts[size_t(a.resident)];
    if (o < 0 || town::drawn(population.kin(a.resident, o, std::max(0, population.minute) / 1440)) < 0.9f) return -1;
    const int slot = o % kTownSlots;
    if (size_t(slot) >= agents.size()) return -1;
    const Agent& b = agents[size_t(slot)];
    return b.resident == o && b.zone == a.zone && b.kind == Kind::Person && !b.asleep && !b.hidden && b.gone <= 0.0f ? slot : -1;
}

void World::Impl::think_zone(Agent& a, std::vector<Task>& plan) {
    const float r = zrng.uni();
    const int id=a.resident>=0 ? a.resident : int(&a-agents.data());
    const float now=hours_of(a);      // (the hour of his own day: npc_village.cpp)
    const auto needs=population.day(id,now,fair);
    using town::Intent;
    using town::Hobby;
    if (a.rider) { think_rider(a,plan); return; }
    if (a.porch>=0) {
        const auto& life=population.history[id].life;
        const bool market=now>=8 && now<19;
        auto stay=[&](int i,float seconds) {
            if (i<0 || spots[i].user>=0) return false;
            spots[i].user=int(&a-agents.data()); a.spot=i;
            plan_stay(a,plan,false,i,seconds,Pose::Stand);
            return true;
        };
        const bool returning=a.item==uint8_t(Item::Bag) || a.item==uint8_t(Item::Leash);
        if (needs.routine==town::Routine::Home || returning) {
            if (stay(a.porch,1.2f)) return;
        } else if (market && a.home_spot>=0 && needs.intent==Intent::Work && stay(a.home_spot,30.f)) {
            plan.back().pose=Pose::Work; return;
        } else if (market && needs.intent!=Intent::Work && life.pantry<=3 && population.shops[a.zone].stock &&
                   population.history[id].cash>=population.shops[a.zone].price() &&
                   zone_stand(a,plan,"produce",3,6)) return;
        else if (needs.intent==Intent::Rest && zone_sit(a,plan,free_in_zone(seats,"bench",a.zone),32,65)) return;
        else if (needs.intent==Intent::Hobby && needs.hobby==Hobby::Photography &&
                 fair>.4f && r<.72f && zone_stand(a,plan,"terrace",14,29)) {
            a.item=uint8_t(Item::Camera); plan.back().style=4; return;
        } else if (fair>.5f && (now<10 || now>16) && population.key(id)%4==0 &&
                 zone_stand(a,plan,"dogwalk",6,14)) {
            a.item=uint8_t(Item::Leash); return;
        } else if (hours>=18 && hours<22 && (needs.intent==Intent::Social || r<.35f)) {
            // Visit a neighbour at their address, only when they are home.
            int best=-1; float distance=1e9f;
            for (const auto& peer:agents) {
                if (&peer==&a || peer.porch<0 || peer.resident<0 || !peer.indoors || peer.visiting>=0 ||
                    spots[peer.porch].user>=0) continue;
                if (!population.can_visit(id,peer.resident,population.minute)) continue;
                const float d=population.visit_score(id,peer.resident,glm::distance(a.pos,spots[peer.porch].p));
                if (d<distance) { best=peer.porch; distance=d; }
            }
            if (stay(best,2.f)) return;
        }
        if (needs.intent==Intent::Social && zone_stand(a,plan,"group",22,46)) return;
        if (needs.intent==Intent::Hobby && r<.75f) {
            if ((needs.hobby==Hobby::Cycling || needs.hobby==Hobby::Hiking) && needs.comfort>.5f &&
                zone_stand(a,plan,"dogwalk",3,7)) return;
            if ((needs.hobby==Hobby::Gardening || needs.hobby==Hobby::Painting) &&
                zone_stand(a,plan,"terrace",16,35)) return;
            if ((needs.hobby==Hobby::Dancing || needs.hobby==Hobby::Jazz || needs.hobby==Hobby::Football) &&
                zone_stand(a,plan,"group",18,36)) return;
        }
        if (r<.4f && zone_sit(a,plan,free_in_zone(seats,"bench",a.zone),14,36)) return;
        if (zone_stand(a,plan,r<.65f?"group":"terrace",10,24)) return;
    }
    if ((a.role==Shopper || a.role==Visitor || a.role==Floater) && r<.82f && shelter(a,plan)) return;
    // A follower reserves a separate usable anchor next to the leader.
    // (two who are a couple but live apart: the one of the higher number goes where the other is)
    int leader=population.parties[&a-agents.data()].leader;
    if (leader<0 && (a.role==Shopper || a.role==Visitor || a.role==Floater))
        if (const int o=partner_here(a);o>=0 && o<int(&a-agents.data())) leader=o;
    if (leader>=0 && &agents[leader]!=&a && r<.78f) {
        const auto& lead=agents[leader];
        auto adjacent=[&](const auto& places,int index) {
            if (index<0 || size_t(index)>=places.size()) return -1;
            const auto& anchor=places[index];
            if (anchor.user!=leader || anchor.kind=="queue" || anchor.kind=="point") return -1;
            int pick=-1;
            float best=2.8f;
            for (size_t i=0;i<places.size();++i) {
                const auto& p=places[i];
                if (p.zone!=a.zone || p.user>=0 || p.kind!=anchor.kind || std::abs(p.p.y-anchor.p.y)>.4f ||
                    (!shop::open(hours) && shop::inside(p.p))) continue;
                const float d=glm::distance(p.p,anchor.p);
                if (d<best && d>.45f) { pick=int(i); best=d; }
            }
            return pick;
        };
        if (!lead.asleep && !lead.hidden && lead.mood==Mood::Calm && lead.zone==a.zone) {
            if (zone_sit(a,plan,adjacent(seats,lead.seat),25.f,55.f)) return;
            if (int i=adjacent(spots,lead.spot);i>=0) {
                spots[i].user=int(&a-agents.data()); a.spot=i;
                plan_stay(a,plan,false,i,zrng.range(22.f,46.f),Pose::Stand);
                spot_manner(spots[i],plan.back(),zrng);
                return;
            }
        }
    }
    if (a.role==Shopper && needs.intent==Intent::Shop &&
        population.history[id].cash>=population.shops[a.zone].price() && zone_stand(a,plan,"queue",8,15)) return;
    const int table=population.history[id].life.table;
    const bool freshMeal=table<0 || population.minute-table>120;
    if (a.role==Shopper && freshMeal && needs.intent==Intent::Meal && r<.7f &&
        zone_sit(a,plan,free_in_zone(seats,"chair",a.zone),35.f,70.f)) return;
    if (a.role==Shopper && needs.intent==Intent::Rest && r<.75f &&
        zone_sit(a,plan,free_in_zone(seats,"bench",a.zone),20.f,45.f)) return;
    const auto event=population.director.invites(a.zone) ? population.director.event : town::Event::None;
    switch (a.role) {
    case Desk: case Pilot: {
        const bool meeting = a.home_seat >= 0 && (seats[size_t(a.home_seat)].kind == "meet" || seats[size_t(a.home_seat)].kind == "brief");
        if (r < (meeting ? 0.86f : 0.66f) && zone_sit(a, plan, a.home_seat, 50.0f, 190.0f)) break;
        if (r < 0.80f && zone_stand(a, plan, "point", 14.0f, 36.0f)) break;
        if (r < 0.88f && zone_stand(a, plan, "coffee", 20.0f, 55.0f)) break;
        if (r < 0.93f && zone_stand(a, plan, "window", 15.0f, 40.0f)) break;
        if (r < 0.97f && zone_stand(a, plan, "wall", 12.0f, 30.0f)) break;
        if (zone_sit(a, plan, free_in_zone(seats, "sofa", a.zone), 40.0f, 120.0f)) break;
        zone_sit(a, plan, a.home_seat, 50.0f, 190.0f);
        break; }
    case Floater:
    case Visitor: {
        struct Choice { const char* kind; float social,quiet,lo,hi; };
        static constexpr Choice visitor[]={
            {"group",1,0,50,160},{"watch",.3f,.45f,30,100},{"edge",0,1,30,90}};
        static constexpr Choice floater[]={
            {"rail",0,.8f,7,20},{"window",0,1,7,20},{"coffee",1,0,7,20},
            {"wall",0,.6f,7,20},{"terrace",.45f,.45f,7,20},{"point",1,0,7,20}};
        const Choice* choices=a.role==Visitor ? visitor : floater;
        const int n=a.role==Visitor ? 3 : 6;
        const auto traits=social::traits(uint32_t(a.resident>=0?a.resident:int(&a-agents.data())),a.look);
        float scores[6];
        for (int i=0;i<n;++i) {
            const float variety=std::fmod(r+.618034f*float(i),1.f);
            scores[i]=social::activity_score(a.mind,traits,i,clock,variety,choices[i].social,choices[i].quiet);
            const std::string_view kind=choices[i].kind;
            const bool inside=kind=="window" || kind=="wall" || kind=="coffee";
            const bool rest=kind=="watch" || kind=="window";
            const bool food=kind=="coffee";
            scores[i]+=.3f*needs.company*choices[i].social+.32f*needs.fatigue*rest+
                .45f*needs.hunger*food+.5f*(1.f-needs.comfort)*inside;
            scores[i]+=.04f*population.history[id].feeling*(choices[i].social-choices[i].quiet);
            if (needs.intent==Intent::Hobby) {
                switch (needs.hobby) {
                case Hobby::Hiking: case Hobby::Cycling:
                    if (kind=="rail" || kind=="edge") scores[i]+=.65f*needs.comfort;
                    break;
                case Hobby::Gardening: case Hobby::Photography: case Hobby::Painting:
                    if (rest || kind=="terrace") scores[i]+=.58f;
                    break;
                case Hobby::Jazz: case Hobby::Dancing: case Hobby::Football:
                    scores[i]+=.55f*choices[i].social; break;
                default: break;
                }
            }
            if (needs.intent==Intent::Rest) scores[i]+=.6f*choices[i].quiet;
            if (population.history[id].favourite==i+1) scores[i]+=.09f;
            if (event==town::Event::Coffee && (food || kind=="group")) scores[i]+=.65f;
            if ((event==town::Event::Shelter || event==town::Event::Winter) && inside) scores[i]+=.8f;
            if (event==town::Event::Sunset && (rest || kind=="terrace")) scores[i]+=.6f;
            if (event==town::Event::Sunset && kind=="group") scores[i]+=1.f;
            if (event==town::Event::Reunion && choices[i].social>.8f) scores[i]+=.7f;
            if (event==town::Event::Walk && (kind=="rail" || kind=="edge")) scores[i]+=.6f;
        }
        for (int attempt=0;attempt<n;++attempt) {
            const int i=int(std::max_element(scores,scores+n)-scores);
            const auto& c=choices[i];
            if (zone_stand(a,plan,c.kind,c.lo,c.hi)) {
                a.mind.activity_at[i]=clock;
                if (!population.history[id].favourite) {
                    population.history[id].favourite=uint8_t(i+1);
                    population.dirty=true;
                }
                break;
            }
            scores[i]=-1.f;
        }
        break; }
    case Crew:
        // (the harbour's trades: a welder, fitter or painter goes back to his own kind of work most of the time)
        if (a.home_spot >= 0 && size_t(a.home_spot) < spots.size()) {
            const std::string& own = spots[size_t(a.home_spot)].kind;
            if ((own == "weld" || own == "fit" || own == "paint") && zrng.chance(0.65f) && zone_stand(a, plan, own.c_str(), 45.0f, 120.0f)) break;
        }
        if (r < 0.14f && zone_stand(a, plan, "group", 20.0f, 50.0f)) break;
        // (a site with brooms, rakes and a marshaller's place: somebody is at each most of the time)
        if (r < 0.32f && zone_stand(a, plan, "sweep", 40.0f, 110.0f)) break;
        if (r < 0.44f && zone_stand(a, plan, "rake", 40.0f, 110.0f)) break;
        if (r < 0.56f && zone_stand(a, plan, "marshal", 30.0f, 70.0f)) break;
        if (r < 0.68f && zone_stand(a, plan, "weld", 50.0f, 130.0f)) break;       // (only where a site has such places)
        if (r < 0.79f && zone_stand(a, plan, "fit", 40.0f, 100.0f)) break;
        if (r < 0.89f && zone_stand(a, plan, "paint", 50.0f, 120.0f)) break;
        zone_stand(a, plan, "tech", 12.0f, 34.0f);
        break;
    case Athlete:
        break; // The workout or rally runs in step_person, outside timed visits.
    case GalleryGuest:
        if (a.home_spot>=0 && size_t(a.home_spot)<spots.size()) {
            auto& p=spots[size_t(a.home_spot)];
            if (p.user<0) {
                p.user=int(&a-agents.data());
                a.spot=a.home_spot;
                plan_stay(a,plan,false,a.spot,zrng.range(90.f,180.f),Pose::Stand);
                spot_manner(p,plan.back(),zrng);
            }
        }
        break;
    case Spotter:        // (the spotters' viewpoint: at the fence or up a ladder most of the time; a coffee at the caravan, a seat, a word)
        if (r < 0.38f && zone_stand(a, plan, "spotter_hi", 90.0f, 300.0f)) break;
        if (r < 0.74f && zone_stand(a, plan, "spotter", 60.0f, 240.0f)) break;
        if (r < 0.84f && zone_stand(a, plan, "counter", 20.0f, 45.0f)) break;
        if (r < 0.94f && zone_sit(a, plan, free_in_zone(seats, "spotseat", a.zone), 50.0f, 160.0f)) break;
        if (zone_stand(a, plan, "group", 30.0f, 90.0f)) break;
        zone_stand(a, plan, "spotter", 60.0f, 240.0f);
        break;
    case Clerk:          // (the shopping centre: at his till - the spot he was made on - most of the day; now and then a minute on the floor)
        if (a.home_spot>=0 && spots[size_t(a.home_spot)].kind=="waiter") {
            // Visit occupied tables in this dining room, then return to the pass.
            const auto& pass=spots[size_t(a.home_spot)];
            int choice=-1;
            float best=1e6f;
            for (size_t j=0;j<spots.size();++j) {
                const auto& table=spots[j];
                if (table.zone!=a.zone || table.kind!="serve" || table.user>=0 ||
                    std::abs(table.p.x-pass.p.x)>8.7f || glm::distance(a.pos,table.p)<.9f) continue;
                for (const auto& chair:seats) {
                    if (chair.zone!=a.zone || chair.user<0 || size_t(chair.user)>=agents.size() ||
                        glm::distance(chair.p,table.aim)>1.65f || agents[chair.user].pose!=Pose::Sit) continue;
                    const float score=glm::distance(table.p,a.pos)+zrng.range(0.f,8.f);
                    if (score<best) { best=score; choice=int(j); }
                    break;
                }
            }
            if (choice<0 || (r<.4f && glm::distance(a.pos,pass.p)>1.f)) choice=a.home_spot;
            if (spots[choice].user<0) {
                spots[choice].user=int(&a-agents.data()); a.spot=choice;
                plan_stay(a,plan,false,choice,zrng.range(5.f,12.f),Pose::Stand);
                plan.back().style=choice==a.home_spot ? 12 : 6;
            }
            break;
        }
        if (r < 0.88f && a.home_spot >= 0 && size_t(a.home_spot) < spots.size() && spots[size_t(a.home_spot)].user < 0) {
            spots[size_t(a.home_spot)].user = int(&a - agents.data()); a.spot = a.home_spot;
            plan_stay(a, plan, false, a.home_spot, zrng.range(120.0f, 420.0f), Pose::Stand);
            spot_manner(spots[size_t(a.home_spot)], plan.back(), zrng);
            break;
        }
        if (zone_stand(a, plan, "browse", 15.0f, 40.0f)) { plan.back().style = 6; break; }      // (tidying a shelf, a word with a shopper)
        break;
    case Shopper:        // (the shopping centre: from shop to shop - goods to look at, a shop window, a queue at a till, a seat in the food court or on a bench)
        if ((population.history[id].news<0 || !population.shops[a.zone].stock) && r<.6f &&
            zone_stand(a,plan,"browse",10.f,24.f)) break;
        if (population.history[id].news>0 && r<.42f && zone_stand(a,plan,"queue",8.f,16.f)) break;
        if (event==town::Event::Market && r<.52f && zone_stand(a,plan,"queue",8.f,16.f)) break;
        if (freshMeal && needs.hunger>.6f && r<.38f && zone_sit(a,plan,free_in_zone(seats,"chair",a.zone),24.f,65.f)) break;
        if (r < 0.46f && zone_stand(a, plan, "browse", 12.0f, 45.0f)) break;
        if (r < 0.58f && zone_stand(a, plan, "window", 8.0f, 25.0f)) break;
        if (r < 0.70f && zone_stand(a, plan, "queue", 20.0f, 60.0f)) break;
        if (r < 0.84f && zone_sit(a, plan, free_in_zone(seats, "chair", a.zone), 40.0f, 150.0f)) break;
        if (r < 0.92f && zone_sit(a, plan, free_in_zone(seats, "bench", a.zone), 30.0f, 100.0f)) break;
        if (zone_stand(a, plan, "group", 20.0f, 60.0f)) break;
        zone_stand(a, plan, "browse", 12.0f, 45.0f);
        break;
    case Vendor:         // (in the caravan, at the hatch)
        zone_stand(a, plan, "vendor", 400.0f, 900.0f);
        break;
    case Drill:          // (stays on the square: a few minutes on one of its places, then another)
        zone_stand(a, plan, "drill", 120.0f, 300.0f);
        break;
    case Bather: think_beach(a, plan); break;      // (THE BEACH, below)
    case Copper:         // (the police station: at the desk or on his post - the spot he was made on - else on his rounds between the door, the desk, the cells and the car park)
        if (a.home_spot >= 0) {
            if (size_t(a.home_spot) < spots.size() && spots[size_t(a.home_spot)].user < 0) {
                spots[size_t(a.home_spot)].user = int(&a - agents.data()); a.spot = a.home_spot;
                plan_stay(a, plan, false, a.home_spot, zrng.range(240.0f, 600.0f), Pose::Stand);
                spot_manner(spots[size_t(a.home_spot)], plan.back(), zrng);
            }
            break;
        }
        zone_stand(a, plan, "cop_walk", 8.0f, 26.0f);
        break;
    case Inmate: {       // (the prison: by day in the yard, from one place to another; at night - and those who keep to their cells, always - in a cell)
        const bool keeps = a.home_spot >= 0 && size_t(a.home_spot) < spots.size() && spots[size_t(a.home_spot)].kind == "inmate_cell";
        const bool day = hours >= 7.5f && hours < 19.0f;
        if (keeps) {
            if (spots[size_t(a.home_spot)].user < 0) {
                spots[size_t(a.home_spot)].user = int(&a - agents.data()); a.spot = a.home_spot;
                plan_stay(a, plan, false, a.home_spot, zrng.range(200.0f, 500.0f), Pose::Stand);
                spot_manner(spots[size_t(a.home_spot)], plan.back(), zrng);
            }
            break;
        }
        if (!day && zone_stand(a, plan, "inmate_cell", 200.0f, 500.0f)) break;
        if (day && a.home_spot>=0 && size_t(a.home_spot)<spots.size() &&
            spots[size_t(a.home_spot)].kind=="inmate_gym" &&
            zone_stand(a,plan,"inmate_gym",45.f,100.f)) break;
        zone_stand(a, plan, "inmate", 25.0f, 90.0f);
        break; }
    case Guard:          // (a checkpoint: AT HIS POST - npc.h ARMED GUARDS, 2026-12-09. Each guard has his own spot (the one he was made
                         //  on) and goes back to it; nobody leaves a post for the guard house any more - so every gate is manned)
        if (a.home_spot >= 0 && size_t(a.home_spot) < spots.size() && spots[size_t(a.home_spot)].user < 0) {
            spots[size_t(a.home_spot)].user = int(&a - agents.data()); a.spot = a.home_spot;
            plan_stay(a, plan, false, a.home_spot, zrng.range(240.0f, 600.0f), Pose::Stand);
            spot_manner(spots[size_t(a.home_spot)], plan.back(), zrng);
            break;
        }
        zone_stand(a, plan, "guard", 120.0f, 300.0f);
        break;
    default: break;
    }
    if (plan.empty()) { Task st; st.type = Stand; st.p = a.pos; st.yaw = a.yaw; st.time = zrng.range(3.0f, 8.0f); plan.push_back(st); }
}

// Crossing the threshold switches from a street path to domestic activity.
// Use the same flat resting pose as the beach, on the authored mattress.
void World::Impl::rest_at_home(Agent& a) {
    a.indoors=true;
    const auto* record=population.continuity.find(a.resident);
    const bool resting=record && record->care.off(population.minute);
    const bool sleep=a.mattress>=0 && (population.plan(a.resident,hours,fair,population.cold).sleeping || resting) &&
        (!resting || population.minute>=record->care.discharge);
    a.hidden=!sleep;
    if (sleep) {
        const auto& bed=spots[a.mattress];
        a.pos=bed.p; a.yaw=bed.yaw; a.pose=Pose::Sit; a.style=6;
        a.item=a.placed=0; a.speed=a.walk_v=0; a.show_snap=true;
    }
}

void World::Impl::zone_start(Agent& a) {
    const int me = int(&a - agents.data());
    release(a);
    a.tasks.clear(); a.route.clear(); a.act = 0; a.act_t = 0.0f; a.hidden = false; a.asleep = false; a.gone = 0.0f;
    a.speed = a.walk_v = 0.0f; a.stall_t = 0.0f; a.stall_d = 1e9f; a.style = 0; a.pose = Pose::Stand; a.from = glm::vec3(0.0f);
    if (a.role==Athlete && a.home_spot>=0) {
        Place& p=spots[size_t(a.home_spot)];
        a.item=a.placed=0;
        if (auto style=football::station(p.kind)) {
            a.at_node=p.node;
            a.style=style;
            for (const auto& m:matches) if (me>=m.first && me<m.first+2*m.side) {
                a.pos=m.world(m.players[me-m.first].pos);
                a.yaw=m.yaw(me-m.first);
            }
            return;
        }
        p.user=me; a.spot=a.home_spot;
        a.style=sports::station(p.kind);
        a.at_node=p.node; a.aim=p.p; a.yaw=p.yaw;
        a.pos=sports::position(p.p,p.yaw,a.style,clock);
        return;
    }
    {   // (what they go about with: the crew a toolbox or a tablet, those on the way a clipboard, a tablet, a coffee or a phone, some visitors a phone)
        const uint32_t h = (uint32_t(a.look) * 2246822519u + uint32_t(me) * 3266489917u) >> 24;
        a.placed = 0;
        a.item = a.role == Crew ? uint8_t(h < 150 ? Item::Toolbox : Item::Tablet)
               : a.role == Floater ? uint8_t(h < 70 ? Item::Clipboard : h < 130 ? Item::Tablet : h < 190 ? Item::Cup : Item::Phone)
               : a.role == Visitor ? uint8_t(h < 90 ? Item::Phone : Item::None)
               : a.role == Desk ? uint8_t(h < 40 ? Item::Clipboard : Item::None)
               : a.role == Pilot ? uint8_t(h < 60 ? Item::Clipboard : h < 100 ? Item::Tablet : Item::None) 
               : a.role == Spotter ? uint8_t(h < 110 ? Item::Binoculars : h < 215 ? Item::Camera : Item::Cup)      // (the spotters: binoculars, a camera, now and then a coffee)
               : a.role == Shopper ? uint8_t(h < 70 ? Item::Bag : h < 110 ? Item::Phone : h < 135 ? Item::Cup : Item::None)      // (the shopping centre's shoppers: a bag, a phone, a coffee)
               : uint8_t(Item::None);
    }
    if ((a.role==Visitor || a.role==Spotter) && a.resident>=0 &&
        population.hobby(a.resident)==town::Hobby::Photography) a.item=uint8_t(Item::Camera);
    a.b_away = a.b_leave = false;
    a.indoors=false; a.visiting=-1;
    if (a.rider) { rider_start(a); return; }
    if (a.porch>=0) {
        const auto& door=spots[a.porch];
        a.pos=door.p; a.at_node=door.node; a.yaw=door.yaw+3.14159265f;
        if (population.day(a.resident,hours_of(a),fair).routine==town::Routine::Home) rest_at_home(a);
        return;
    }
    if (population.tower && (a.role==Shopper || a.role==Visitor || a.role==Floater || a.role==Spotter) &&
        a.resident>=0 && (population.plan(a.resident,hours,fair,population.cold).sleeping ||
                         population.on_leave(a.resident,population.minute))) {
        a.indoors=a.hidden=true;
        return;
    }
    if (auto slot=pending_stays.extract(me); !slot.empty()) {
        const auto& saved=slot.mapped();
        auto& places=saved.seated ? seats : spots;
        if (population.minute<=stays_until && saved.id==a.resident && saved.zone==a.zone &&
            saved.role==int(a.role) && size_t(saved.place)<places.size() && !population.on_leave(a.resident,population.minute)) {
            auto& anchor=places[saved.place];
            if (anchor.zone==a.zone && anchor.user<0 &&
                glm::distance(anchor.p,glm::vec3(saved.x,saved.y,saved.z))<.1f) {
                anchor.user=me;
                (saved.seated ? a.seat : a.spot)=saved.place;
                a.look=uint8_t(saved.look); a.item=uint8_t(saved.item); a.placed=uint8_t(saved.placed);
                a.pos=anchor.p; a.yaw=anchor.yaw; a.at_node=anchor.node;
                a.pose=saved.seated ? Pose::Sit : Pose::Stand;
                Task task; task.type=saved.seated ? Sit : Stand; task.a=saved.place;
                task.p=anchor.p; task.yaw=anchor.yaw; task.time=saved.remaining;
                if (!saved.seated) spot_manner(anchor,task,zrng);
                a.tasks.push_back(task);
                return;
            }
        }
    }
    // A site that wakes midway through lunch starts at the table. Reserve
    // a real chair and avoid replaying the meal on subsequent visits.
    if (a.role==Shopper && a.resident>=0 && shop::open(hours) &&
        (population.history[a.resident].life.table<0 ||
         population.minute-population.history[a.resident].life.table>120) &&
        population.day(a.resident,hours,fair).routine==town::Routine::Lunch) {
        const int seat=free_in_zone(seats,"chair",a.zone);
        if (seat>=0) {
            auto& place=seats[seat];
            place.user=me; a.seat=seat; a.pos=place.p; a.yaw=place.yaw;
            a.pose=Pose::Sit; a.at_node=place.node; a.style=2;
            if (a.item) { a.placed=a.item; a.item=0; }
            Task meal{Sit,seat,place.p,place.yaw,zrng.range(18.f,52.f),Pose::Sit};
            a.tasks.push_back(meal);
            return;
        }
    }
    if (a.role == Bather && !beach_here(a)) { beach_away(a); return; }      // (THE BEACH: not his hours - he is at home)
    // (THE BEACH'S EVENING: its guests and the DJ are where they would be by now - on the floor, at the counter, at the
    //  rail - not each on a stool or at a node somewhere on the sand; half of the guests with a glass)
    if (a.role == Bather && (a.b_who == uint8_t(beachday::Evening) || a.b_who == uint8_t(beachday::Dj))) {
        if (a.b_who == uint8_t(beachday::Evening) && ((uint32_t(me) * 2654435761u) >> 24) < 128u) a.item = uint8_t(Item::Cup);
        std::vector<Task> plan; think_beach(a, plan);
        for (const Task& t : plan) {
            if (t.type != Sit && t.type != Stand) continue;
            const bool sit = t.type == Sit;
            if (t.a < 0 || size_t(t.a) >= (sit ? seats.size() : spots.size())) break;
            const Place& s = sit ? seats[size_t(t.a)] : spots[size_t(t.a)];
            a.pos = s.p; a.yaw = s.yaw; a.pose = sit ? Pose::Sit : Pose::Stand; a.at_node = s.node;
            a.tasks.push_back(t);
            return;
        }
        release(a);
    }
    if (a.home_seat >= 0 && seats[size_t(a.home_seat)].user < 0) {
        const Place& s = seats[size_t(a.home_seat)];
        seats[size_t(a.home_seat)].user = me; a.seat = a.home_seat;
        a.pos = s.p; a.yaw = s.yaw; a.pose = Pose::Sit; a.at_node = s.node;
        Task st; st.type = Sit; st.a = a.home_seat; st.p = s.p; st.yaw = s.yaw; st.time = zrng.range(15.0f, 190.0f);
        a.tasks.push_back(st);
    } else if (a.home_spot >= 0 && spots[size_t(a.home_spot)].user < 0) {
        const Place& s = spots[size_t(a.home_spot)];
        spots[size_t(a.home_spot)].user = me; a.spot = a.home_spot;
        a.pos = s.p; a.yaw = s.yaw; a.at_node = s.node;
        Task st; st.type = Stand; st.a = a.home_spot; st.p = s.p; st.yaw = s.yaw; st.time = zrng.range(10.0f, 120.0f);
        spot_manner(s, st, zrng);
        if (st.pose == Pose::Work) st.time = zrng.range(6.0f, 30.0f);
        a.tasks.push_back(st);
    } else {
        std::vector<int> c;
        for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i].zone == a.zone) c.push_back(int(i));
        if (!c.empty()) { a.at_node = c[size_t(zrng.pick(int(c.size())))]; a.pos = nodes[size_t(a.at_node)].p; }
    }
}

// ---------------------------------------------------------------------------------------------
// THE BEACH (2026-12-06; npc/beach_day.h is its rule, tests/test_beach.cpp): Shoreside's beach has people by
// day, the bar its guests until late, nobody at night. Each has hours of his own (beachday::hours_of) and on a
// bad day most stay at home (beachday::comes, set_fair_weather).
//   * Who is not there is AT HOME: hidden, out of the world.
//   * When his hour comes he COMES: by car with the two he shares it with (THE BEACH GUESTS' CARS, npc_beach.cpp:
//     down the quarter's road, into a bay, out of the car, to the stairs), or on foot from the quarter's street
//     (beach_gate: the far end of its north street - and only while no player is within kBeachSeen of it; he
//     lives there). Or, when the site wakes because a player came near, he is where he would be by then (zone_start).
//   * When his hours are over he first ENDS WHAT HE DOES - a sitter stays seated a little longer and gets up
//     as anybody does, somebody standing turns to go - and goes the way he came: up the stairs, to his car and
//     off in it, or on along the street until nobody sees him go. Nobody appears or vanishes on the sand or at
//     the car park; nobody sits down and gets straight up (a seat he has just taken he keeps for 15 - 40 s).
// The guests' day: the own sunbed most of the time (ONE COMMITTED STAY: stays_on), now and then a stool at the
// bar, a table on the deck, the water's edge, a group on the wet sand, the court, the pier's rail.
bool World::Impl::beach_here(const Agent& a) const { return beachday::present(beachday::Who(a.b_who), a.b_num, hours, fair); }
int World::Impl::beach_town(uint8_t zone) const {
    for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i].zone == zone && nodes[i].name == "bch_town") return int(i);
    return -1;
}
void World::Impl::beach_away(Agent& a) {
    release(a);
    a.tasks.clear(); a.route.clear(); a.act = 0; a.act_t = 0.0f; a.speed = a.walk_v = 0.0f; a.pose = Pose::Stand; a.style = 0;
    a.hidden = true; a.b_away = true; a.b_leave = false; a.car = -1; a.b_st = 0;
    if (const int town = beach_gate(a.zone); town >= 0) { a.at_node = town; a.pos = nodes[size_t(town)].p; }
}
bool World::Impl::beach_step(Agent& a) {
    if (a.b_away) {
        if (!beach_here(a)) return true;
        if (beach_car_brings(a)) return true;                           // (his car brings him: beach_car_step)
        const int gate = beach_gate(a.zone);
        // (on foot he comes down the road to the quarter's gate: he appears up the road, out of the quarter's sight - bcars.walk)
        const bool far = gate >= 0 && bcars.walk.size() >= 2;
        if (gate >= 0 && watched(far ? bcars.walk.back() : nodes[size_t(gate)].p, kBeachSeen)) return true;      // (not while somebody would see him appear)
        a.b_away = false; a.b_leave = false; a.hidden = false;        // (his hour: he is in the street, on his way to the stairs)
        a.tasks.clear(); a.route.clear(); a.pose = Pose::Stand; a.left_seat = -1; a.car = -1;
        if (gate >= 0) { a.at_node = gate; a.pos = nodes[size_t(gate)].p; }
        if (far) { a.pos = bcars.walk.back(); a.b_st = 2; }
        return false;
    }
    if (a.hidden && a.car >= 0) return false;                           // (in his car, coming or going: step_person keeps him with it)
    const bool here = beach_here(a);
    if (a.b_leave && here) a.b_leave = false;                         // (the weather cleared: he stays after all)
    if (!a.b_leave && !here) {
        a.b_leave = true;
        if (!a.tasks.empty()) {
            Task cur = a.tasks.back();
            if (cur.type == Sit) { cur.time = std::min(cur.time, zrng.range(15.0f, 40.0f)); a.tasks.assign(1, cur); }
            else if (cur.type == Stand) { cur.time = std::min(cur.time, zrng.range(2.0f, 12.0f)); a.tasks.assign(1, cur); }
            else if (a.act == 0) { a.tasks.clear(); a.route.clear(); }      // (on his way to something: he turns for home at the next node)
        }
    }
    return false;
}
// A free spot of a kind AT THE BAR (within kBar of the DJ's place - the beach has rails on its pier and groups on
// its wet sand too, which are the day's): for a "group" rather one beside somebody who stands there already.
bool World::Impl::beach_bar_stand(Agent& a, std::vector<Task>& plan, const char* kind, float t0, float t1) {
    constexpr float kBar = 30.0f;
    glm::vec3 stage(0.0f); bool have = false;
    for (const Place& s : spots) if (s.zone == a.zone && s.kind == "dj") { stage = s.p; have = true; break; }
    if (!have) return zone_stand(a, plan, kind, t0, t1);
    const bool group = std::string(kind) == "group";
    std::vector<int> c, beside;
    for (size_t k = 0; k < spots.size(); ++k) {
        if (spots[k].user >= 0 || spots[k].zone != a.zone || spots[k].kind != kind || glm::distance(spots[k].p, stage) > kBar) continue;
        c.push_back(int(k));
        if (group) for (const Place& o : spots) if (o.user >= 0 && o.kind == "group" && glm::distance(o.p, spots[k].p) < 2.5f) { beside.push_back(int(k)); break; }
    }
    const std::vector<int>& from = beside.empty() ? c : beside;
    if (from.empty()) return false;
    const int i = from[size_t(zrng.pick(int(from.size())))];
    spots[size_t(i)].user = int(&a - agents.data()); a.spot = i;
    plan_stay(a, plan, false, i, zrng.range(t0, t1), Pose::Stand);
    spot_manner(spots[size_t(i)], plan.back(), zrng);
    return true;
}
void World::Impl::think_beach(Agent& a, std::vector<Task>& plan) {
    // ON THE ROAD beyond the gate (bcars.walk, from the gate up; b_st 1 = he went up it, 2 = he has to come down it):
    // the points of it from where he is, up or down.
    auto road = [&](bool up) {
        const std::vector<glm::vec3>& W = bcars.walk;
        size_t k = 0; float best = 1e30f;
        for (size_t i = 0; i < W.size(); ++i) { const float d = glm::distance(W[i], a.pos); if (d < best) { best = d; k = i; } }
        if (up) for (size_t i = k; i < W.size(); ++i) { Task t; t.type = GoPoint; t.p = W[i]; plan.push_back(t); }
        else for (size_t i = k + 1; i-- > 0;) { Task t; t.type = GoPoint; t.p = W[i]; plan.push_back(t); }
    };
    const bool has_road = bcars.walk.size() >= 2;
    if (a.b_leave || !beach_here(a)) {                 // home: up the stairs - to his car, or on along the street and up the road until nobody sees him go
        if (beach_car_takes(a, plan)) return;
        const int gate = beach_gate(a.zone);
        Task st; st.type = Stand; st.p = a.pos; st.yaw = a.yaw; st.time = 1.0f;
        if (gate < 0) { beach_away(a); plan.push_back(st); }
        else if (a.b_st != 0 && has_road) {
            if (glm::distance(a.pos, bcars.walk.back()) > 2.5f) { a.b_st = 1; road(true); }
            else if (watched(a.pos, kBeachSeen)) { st.time = zrng.range(5.0f, 9.0f); st.style = 3; plan.push_back(st); }
            else { beach_away(a); plan.push_back(st); }
        }
        else if (a.at_node == gate && glm::distance(a.pos, nodes[size_t(gate)].p) > 3.0f) { Task go; go.type = GoPoint; go.p = nodes[size_t(gate)].p; plan.push_back(go); }      // (held up in the crowd before it)
        else if (a.at_node != gate) { Task go; go.type = GoNode; go.a = gate; plan.push_back(go); }
        else if (has_road) { a.b_st = 1; road(true); }
        else if (watched(a.pos, kBeachSeen)) { st.time = zrng.range(5.0f, 9.0f); st.style = 3; plan.push_back(st); }      // (somebody is near: he stands there with his phone a moment longer)
        else { beach_away(a); plan.push_back(st); }
        return;
    }
    if (a.b_st != 0) {                                 // (up the road: down it to the gate first)
        a.b_st = 0;
        if (has_road) { road(false); return; }
    }
    const float r = zrng.uni();
    if (beach_outing_plan(a, plan)) return;            // (his friends are waiting: npc_beach_life.cpp)
    auto seat_of = [&](const char* kind) { return free_in_zone(seats, kind, a.zone); };
    switch (beachday::Who(a.b_who)) {
    case beachday::Barman:          // behind the counter: from one place of work to the next
        zone_stand(a, plan, "barman", 18.0f, 50.0f);
        break;
    case beachday::Lifeguard:       // on the tower's porch
        zone_stand(a, plan, "lifeguard", 120.0f, 300.0f);
        break;
    case beachday::Dj:              // at the decks, the whole set
        zone_stand(a, plan, "dj", 200.0f, 400.0f);
        break;
    case beachday::Evening: {       // THE EVENING (third pass): the bar's guests gather round the bar and the stage
        // Everything they do is at the bar (within kBar of the stage): the counter for a drink, the dance floor
        // while the DJ plays (beachday::dance_share of them, by the hour), a stool, a table, a group turned to the
        // stage, the rail, the thatch, the fire bowls on the sand. In the rain: under the roof only. Each stay is
        // one committed thing (a walk there, the stay, the next choice) - nobody changes his mind on the way.
        const bool wet = fair < 0.35f;
        const float r2 = zrng.uni();
        if (a.item == uint8_t(Item::Cup) && zrng.chance(0.25f)) a.item = uint8_t(Item::None);      // (the glass is empty: it stays on the counter)
        if (!a.item && r2 < 0.5f && beach_bar_stand(a, plan, "order", 12.0f, 24.0f)) break;       // (a drink first: fetched() puts it in his hand)
        if (!wet && r < beachday::dance_share(hours) && beach_bar_stand(a, plan, "dance", beachday::kDanceFrom, beachday::kDanceTo)) break;
        if (wet) {
            if (r2 < 0.45f && zone_sit(a, plan, a.home_seat >= 0 && seats[size_t(a.home_seat)].user < 0 ? a.home_seat : seat_of("stool"), 70.0f, 170.0f)) break;
            if (beach_bar_stand(a, plan, "roof", 50.0f, 130.0f)) break;
            if (zone_sit(a, plan, seat_of("stool"), 70.0f, 170.0f)) break;
            beach_bar_stand(a, plan, "queue", 20.0f, 50.0f);
            break;
        }
        const bool fires = hours >= 18.75f;
        if (r2 < 0.16f && zone_sit(a, plan, a.home_seat >= 0 && seats[size_t(a.home_seat)].user < 0 ? a.home_seat : seat_of("stool"), 60.0f, 150.0f)) break;
        if (r2 < 0.30f && zone_sit(a, plan, seat_of("chair"), 60.0f, 150.0f)) break;
        if (r2 < 0.44f && beach_bar_stand(a, plan, "rail", 30.0f, 80.0f)) break;
        if (r2 < 0.56f && fires && beach_bar_stand(a, plan, "fire", 40.0f, 110.0f)) break;
        if (r2 < 0.68f && beach_bar_stand(a, plan, "roof", 40.0f, 100.0f)) break;
        if (beach_bar_stand(a, plan, "group", 40.0f, 110.0f)) break;
        if (beach_bar_stand(a, plan, "roof", 40.0f, 100.0f)) break;
        if (beach_bar_stand(a, plan, "rail", 30.0f, 80.0f)) break;
        if (zone_sit(a, plan, seat_of("stool"), 60.0f, 150.0f)) break;
        zone_sit(a, plan, seat_of("chair"), 60.0f, 150.0f);
        break; }
    default:                     // the day's guests
        // (with friends more often than not; else on his own, as below)
        if (zrng.chance(0.45f) && beach_propose(a, false) && beach_outing_plan(a, plan)) break;
        if (r < 0.60f && zone_sit(a, plan, a.home_seat >= 0 && seats[size_t(a.home_seat)].user < 0 ? a.home_seat : seat_of("sunbed"), 120.0f, 280.0f)) {
            // (one in three rubs himself with sun cream beside the bed first)
            if (hours < 18.0f && zrng.chance(0.34f)) {
                Task c; c.type = Stand; c.p = seat_stand_point(plan.back().a); c.yaw = plan.back().yaw; c.time = zrng.range(8.0f, 15.0f);
                c.pose = Pose::Work; c.style = beachlife::kCream;
                plan.insert(plan.end() - 1, c);
            }
            break;
        }
        if (r < 0.52f && zone_sit(a, plan, seat_of("stool"), 50.0f, 110.0f)) break;
        if (r < 0.58f && zone_sit(a, plan, seat_of("chair"), 60.0f, 130.0f)) break;
        if (r < 0.74f && zone_stand(a, plan, "paddle", 25.0f, 70.0f)) break;
        if (r < 0.84f && zone_stand(a, plan, "group", 30.0f, 90.0f)) break;
        if (r < 0.95f && zone_stand(a, plan, "rail", 20.0f, 60.0f)) break;
        if (zone_stand(a, plan, "watch", 20.0f, 60.0f)) break;
        if (zone_sit(a, plan, seat_of("bench"), 40.0f, 100.0f)) break;
        zone_stand(a, plan, "paddle", 25.0f, 70.0f);
        break;
    }
}

void World::Impl::wake_zones() {

    for (size_t z = 0; z < zones.size(); ++z) {
        Zone& zn = zones[z];
        const bool near_ = z < zone_slot.size() && brain.awake(zone_slot[z]) &&
                           (!zn.daytime_gallery || gallery::open(hours));
        if (near_ == zn.awake) continue;
        zn.awake = near_;
        for (Agent& a : agents) {
            if (a.kind != Kind::Person || int(a.zone) != int(z) + 1 || a.no_place) continue;
            if (companion.riding && companion.id==a.resident+1) continue;
            if (a.rider && a.tr>=2) continue;      // (in the train, wherever that is)
            if (near_) {
                town_bind(a); zone_start(a);
                if (a.porch>=0 && !a.indoors && zone_villagers.count(a.zone)) already_out(a);      // (only now, that nobody sees it)
                // A site streamed back in during ignition is already evacuated.
                if (!a.hidden && pad.contains(a.pos)) {
                    const auto edge=pad.target(pad.local(a.pos),true);
                    a.pos=pad.centre+glm::vec3(edge.x,.35f,edge.y);
                }
            }
            else { drop_plan(a); a.mind={}; a.ped=false; release(a); a.tasks.clear(); a.route.clear(); a.act = 0; a.hidden = true; a.asleep = true; a.speed = a.walk_v = 0.0f; a.pose = Pose::Stand; }
        }
        beach_cars_wake(uint8_t(z + 1), near_);      // (THE BEACH GUESTS' CARS: in their bays while their people are there - npc_beach.cpp)
        if (near_) beach_outings_wake(uint8_t(z + 1));      // (WHAT FRIENDS DO TOGETHER: a few of them at it already)
    }
}

void World::Impl::set_plan(Agent& a, std::vector<Task>& plan) {
    a.tasks.assign(plan.rbegin(), plan.rend());
}

bool World::Impl::hold_seat(Agent& a, const char* kind) {
    const int i = free_place(seats, kind);
    if (i < 0) return false;
    seats[size_t(i)].user = int(&a - agents.data()); a.seat = i; return true;
}

bool World::Impl::hold_spot(Agent& a, const char* kind) {
    const int i = free_place(spots, kind);
    if (i < 0) return false;
    spots[size_t(i)].user = int(&a - agents.data()); a.spot = i; return true;
}

glm::vec3 World::Impl::seat_place(int idx, glm::vec3 p, float yaw) const {
    if (idx < 0) return item_place(p, yaw, 3);
    const std::string& k = seats[size_t(idx)].kind;
    if (k == "desk") return item_place(p, yaw, 2, seats[size_t(idx)].aim);
    if (k == "booth" || k == "chair" || k == "picnic" || k == "stool" || k == "cafe" || k == "bistro" || k == "meet") return item_place(p, yaw, 1);
    return item_place(p, yaw, 3);
}

void World::Impl::fetched(Agent& a, const Task& t) {
    if (a.item || t.a < 0 || size_t(t.a) >= spots.size() || t.type != Stand) return;
    const std::string& k = spots[size_t(t.a)].kind;
    Rng& R = a.zone ? zrng : rng;
    if (k == "order" && a.role == Bather) { a.item = uint8_t(Item::Cup); return; }      // (THE BEACH'S EVENING: a drink from the bar)
    if (k == "coffee" && (a.role == Desk || a.role == Floater || a.role == Visitor) && R.chance(0.8f)) a.item = uint8_t(Item::Cup);
    else if ((k == "pay" || k == "browse") && a.role == Traveller) { const float r = R.uni(); a.item = uint8_t(r < 0.55f ? Item::Bag : r < 0.75f ? Item::Cup : r < 0.85f ? Item::Box : Item::None); }
    else if (k == "browse" && a.role == Local && R.chance(0.35f)) a.item = uint8_t(Item::Cup);
}

bool World::Impl::stays_on(Agent& a, int seat, float& more) {
    if (seat != a.home_seat) return false;
    const uint32_t me = uint32_t(&a - agents.data()), at = uint32_t(steps);
    const float r = crowd::hash01(me * 7919u + 1u, at), r2 = crowd::hash01(me * 7919u + 2u, at);
    if (a.role == Bather) {          // (THE BEACH: his own sunbed or stool - half the time he stays on; never when it is time to go)
        if (a.b_leave || !beach_here(a) || r >= 0.5f) return false;
        more = 40.0f + 90.0f * r2;
        return true;
    }
    if (a.zone && (a.role == Desk || a.role == Pilot)) {
        const bool meeting = seats[size_t(seat)].kind == "meet" || seats[size_t(seat)].kind == "brief";
        if (r >= (meeting ? 0.86f : 0.66f)) return false;
        more = 50.0f + 140.0f * r2;
        return true;
    }
    if (!a.zone && a.role == Local) {
        if (r >= 0.45f) return false;
        more = 60.0f + 180.0f * r2;
        return true;
    }
    return false;
}

void World::Impl::think(Agent& a) {
    // (the seat it got up from a moment ago is not chosen again: held for the planning by itself)
    const int me = int(&a - agents.data());
    release(a);
    const int resit = (a.left_seat >= 0 && size_t(a.left_seat) < seats.size() && clock - a.left_at < kResitGap && seats[size_t(a.left_seat)].user < 0) ? a.left_seat : -1;
    if (resit >= 0) seats[size_t(resit)].user = me;
    think_plan(a);
    if (resit >= 0 && seats[size_t(resit)].user == me && a.seat != resit) seats[size_t(resit)].user = -1;
}

void World::Impl::think_plan(Agent& a) {
    std::vector<Task> plan;
    // (THE SHOP, npc_shop.cpp: whoever is on a visit goes on with it, whoever works at its coffee counter works)
    if (!a.zone && a.shop_at && plan_visit(a, plan)) { set_plan(a, plan); return; }
    if (!a.zone && a.barista) plan_barista(a, plan); else if (!a.zone && a.patron) plan_patron(a, plan);
    if (!plan.empty()) { set_plan(a, plan); return; }
    if (a.zone) { think_zone(a, plan); set_plan(a, plan); return; }      // (the pavilion's and the pad's people: THE ADDED SITES)
    switch (a.role) {
    default: break;
    case Cashier:
        if (hold_spot(a, "cashier")) plan_stay(a, plan, false, a.spot, rng.range(120.0f, 400.0f), Pose::Work);
        break;
    case Cook:
        if (hold_spot(a, "cook")) plan_stay(a, plan, false, a.spot, rng.range(15.0f, 45.0f), Pose::Work);
        break;
    case Server: {
        // to a table where somebody sits (or any), a word there, back behind the bar
        std::vector<int> busy;
        for (size_t i = 0; i < seats.size(); ++i) if (seats[i].user >= 0 && (seats[i].kind == "booth" || seats[i].kind == "chair" || seats[i].kind == "stool")) busy.push_back(int(i));
        if (!busy.empty() && rng.chance(0.7f)) {
            const Place& s = seats[size_t(busy[size_t(rng.pick(int(busy.size())))])];
            Task go; go.type = GoNode; go.a = s.node; plan.push_back(go);
            Task st; st.type = Stand; st.a = -1; st.p = nodes[size_t(s.node)].p; st.yaw = yaw_of(glm::vec2(s.p.x - nodes[size_t(s.node)].p.x, s.p.z - nodes[size_t(s.node)].p.z)); st.time = rng.range(4.0f, 9.0f); st.pose = Pose::Stand; plan.push_back(st);
        }
        if (hold_spot(a, "serve")) plan_stay(a, plan, false, a.spot, rng.range(8.0f, 22.0f), Pose::Work);
        break; }
    case Local: {
        const float r = rng.uni();
        if (r < 0.45f && a.home_seat >= 0 && seats[size_t(a.home_seat)].user < 0) {
            seats[size_t(a.home_seat)].user = int(&a - agents.data()); a.seat = a.home_seat;
            plan_stay(a, plan, true, a.seat, rng.range(60.0f, 240.0f), Pose::Sit);
        } else if (r < 0.70f && shop_open()) {
            shop_visit(a, 1 + srng.pick(2));
            if (plan_visit(a, plan)) { set_plan(a, plan); return; }
        } else if (r < 0.70f && hold_spot(a, "browse")) {
            plan_stay(a, plan, false, a.spot, rng.range(10.0f, 28.0f), Pose::Stand);
        } else if (r < 0.85f && hold_seat(a, rng.chance(0.5f) ? "booth" : "stool")) {
            plan_stay(a, plan, true, a.seat, rng.range(90.0f, 260.0f), Pose::Sit);
        } else if (hold_seat(a, rng.chance(0.5f) ? "picnic" : "bench")) {
            plan_stay(a, plan, true, a.seat, rng.range(40.0f, 160.0f), Pose::Sit);
        } else {
            Task go; go.type = GoNode; go.a = rng.pick(home_nodes); plan.push_back(go);
            Task st; st.type = Stand; st.p = nodes[size_t(go.a)].p; st.yaw = rng.range(-kPi, kPi); st.time = rng.range(5.0f, 20.0f); plan.push_back(st);
        }
        break; }
    case Traveller: {
        // Its errand is done (or never began): back to the car.
        if (a.car < 0) break;
        const Agent& c = agents[size_t(a.car)];
        const int n = c.stop >= 0 ? stops[size_t(c.stop)].node : c.bay >= 0 ? bays[size_t(c.bay)].node : nearest_node(c.pos);
        Task go; go.type = GoNode; go.a = n; plan.push_back(go);
        if (a.item) {
            // (what it bought goes into the boot: behind the car, facing it)
            const glm::vec3 cf(std::sin(c.yaw), 0.0f, -std::cos(c.yaw));
            Task bt; bt.type = GoPoint; bt.p = c.pos - cf * 2.75f; plan.push_back(bt);
            Task pd; pd.type = DoAct; pd.a = int(Act::PutDown); pd.p = c.pos - cf * 2.15f + glm::vec3(0.0f, 0.72f, 0.0f); pd.yaw = c.yaw; plan.push_back(pd);
        }
        Task ap; ap.type = GoPoint; ap.p = c.pos + glm::vec3(std::cos(c.yaw), 0.0f, std::sin(c.yaw)) * -1.2f; plan.push_back(ap);
        { Task da; da.type = DoAct; da.a = int(Act::CarEnter); da.p = c.pos; da.yaw = c.yaw; plan.push_back(da); }
        Task en; en.type = EnterCar; plan.push_back(en);
        break; }
    }
    if (plan.empty()) { Task st; st.type = Stand; st.p = a.pos; st.yaw = a.yaw; st.time = rng.range(3.0f, 8.0f); plan.push_back(st); }
    // (how it stands there: a cashier is a cashier; who waits a while stands some way of his own)
    for (Task& t : plan) if (t.type == Stand) {
        if (t.pose == Pose::Work) t.style = a.role == Cashier ? 1 : 0;
        else if (t.time > 6.0f) t.style = uint8_t(rng.pick(5));
    }
    set_plan(a, plan);
}

void World::Impl::errand(Agent& a, bool at_pump, bool driver, int group_seat_kind) {
    std::vector<Task> plan;
    release(a);
    const Agent& c = agents[size_t(a.car)];
    { Task da; da.type = DoAct; da.a = int(Act::CarExit); da.p = c.pos; da.yaw = c.yaw; plan.push_back(da); }
    if (at_pump && driver) {
        // fill up, standing at the pump
        const Place& stp = stops[size_t(c.stop)];
        Task ap; ap.type = GoPoint; ap.p = nodes[size_t(stp.node)].p; plan.push_back(ap);
        Task st; st.type = Stand; st.p = ap.p; st.yaw = wrap_pi(c.yaw + kPi * 0.5f); st.time = rng.range(14.0f, 26.0f); st.pose = Pose::Work; st.style = 2; plan.push_back(st);
        if (rng.chance(0.75f) && shop_open()) shop_visit(a, srng.pick(3));      // (in to pay, by way of a shelf or two: think() goes on with it)
        else if (!shop_open()) {
            if (rng.chance(0.45f) && hold_spot(a, "browse")) { plan_stay(a, plan, false, a.spot, rng.range(8.0f, 20.0f), Pose::Stand); }
            const int pay = free_place(spots, "pay", false);
            if (pay >= 0) plan_stay(a, plan, false, pay, rng.range(5.0f, 10.0f), Pose::Stand);     // (not held: people queue on one spot)
        }
    } else {
        const char* kind = group_seat_kind == 0 ? "booth" : group_seat_kind == 1 ? "stool" : "picnic";
        if (rng.chance(0.85f) && hold_seat(a, kind)) plan_stay(a, plan, true, a.seat, rng.range(80.0f, 220.0f), Pose::Sit);
        else if (shop_open()) shop_visit(a, 1 + srng.pick(3));
        else if (hold_spot(a, "browse")) plan_stay(a, plan, false, a.spot, rng.range(12.0f, 30.0f), Pose::Stand);
    }
    // (then think() sends it back to the car)
    if (plan.empty()) { Task st; st.type = Stand; st.p = a.pos; st.yaw = a.yaw; st.time = 2.0f; plan.push_back(st); }
    set_plan(a, plan);
}

float World::Impl::car_gap(const Agent& car, glm::vec2 p, glm::vec2& out) const {
    const glm::vec2 f(std::sin(car.yaw), -std::cos(car.yaw)), r(std::cos(car.yaw), std::sin(car.yaw));
    const glm::vec2 d(p.x - car.pos.x, p.y - car.pos.z);
    const float lx = glm::dot(d, r), lz = glm::dot(d, f);
    const float hw = std::max(kCarHalfW, body_of(car).half_w), hl = std::max(kCarHalfL, body_of(car).half_l);      // (its kind's outline, never smaller than it was)
    const float cx = std::clamp(lx, -hw, hw), cz = std::clamp(lz, -hl, hl);
    const glm::vec2 q(lx - cx, lz - cz);
    const float dist = glm::length(q);
    if (dist > 1e-4f) { out = r * (q.x / dist) + f * (q.y / dist); return dist; }
    // inside: out through the nearer side
    const float px = hw - std::abs(lx), pz = hl - std::abs(lz);
    if (px < pz) { out = r * (lx < 0.0f ? -1.0f : 1.0f); return -px; }
    out = f * (lz < 0.0f ? -1.0f : 1.0f); return -pz;
}

glm::vec2 World::Impl::steer_clear(const Agent& a, glm::vec2 want, bool people) const {
    const int me = int(&a - agents.data());
    const glm::vec2 p(a.pos.x, a.pos.z), mine_right(-want.y, want.x);
    glm::vec2 push(0.0f);
    for (int i : nearby(a.pos)) {
        const Agent& o = agents[i];
        if (int(i) == me) continue;
        if (o.kind == Kind::Person) {
            if (o.hidden || !people || o.gone>0.f || std::abs(o.pos.y-a.pos.y)>1.5f) continue;      // (one of the crowd's: avoid_velocity has the people)
            const glm::vec2 d(p.x - o.pos.x, p.y - o.pos.z);
            const float dist = glm::length(d), R = 1.25f;
            if (dist >= R || dist < 1e-3f) continue;
            const float w = (R - dist) / R;
            const glm::vec2 n = d / dist;
            push += n * (w * 1.3f);
            if (glm::dot(-n, want) > 0.2f) push += mine_right * (w * 1.1f);       // (ahead of me: round it, to my right)
        } else {
            if (int(i) == a.car) continue;
            if (std::abs(o.pos.x - p.x) > 5.5f || std::abs(o.pos.z - p.y) > 5.5f) continue;
            glm::vec2 n;
            const float gap = car_gap(o, p, n), R = 1.3f;
            if (gap >= R) continue;
            const float w = std::clamp((R - gap) / R, 0.0f, 1.0f);
            push += n * (w * 1.8f);
            glm::vec2 t(-n.y, n.x);                                             // (along its side: the way that goes on toward where I am going)
            if (glm::dot(t, want) < 0.0f) t = -t;
            if (glm::dot(-n, want) > 0.0f) push += t * (w * 1.6f);
        }
    }
    const glm::vec2 dir = want + push;
    const float l = glm::length(dir);
    return l > 1e-3f ? dir / l : want;
}

void World::Impl::keep_apart(Agent& a) {
    const int me = int(&a - agents.data());
    const bool near_player=brain.watched(a.pos,125.f);
    const glm::vec3 stood=a.pos;
    bool went=false;
    // (several rounds: stepping clear of one body can be a step into the next - three in a doorway)
    for (int pass = 0; pass < 6; ++pass) {
        bool moved=false;
        for (int i : nearby(a.pos)) {
            const Agent& o = agents[i];
            if (int(i) == me || o.gone > 0.0f || std::abs(o.pos.y-a.pos.y)>1.6f) continue;
            glm::vec2 p(a.pos.x, a.pos.z);
            if (o.kind == Kind::Person) {
                if (o.hidden) continue;
                const glm::vec2 d(p.x - o.pos.x, p.y - o.pos.z);
                const float dist = glm::length(d);
                // The detailed solver plans around full body radii. Keep
                // them even on slow ticks where the turn finishes late.
                const float standing = 2.f*kBody - (a.crowd ? 0.f : near_player ? .06f : .14f);
                const float R = o.pose == Pose::Sit ? (a.squeeze > 0.f ? .30f : near_player ? .43f : .36f) : apart(a, o, standing);
                if (dist >= R) continue;
                const glm::vec2 n = dist > 1e-3f ? d / dist : glm::vec2(std::cos(float(me)), std::sin(float(me)));
                p += n * (R - dist);                               // (whoever moves steps back out, the whole way)
            } else {
                if (int(i) == a.car) continue;
                if (std::abs(o.pos.x - p.x) > 4.5f || std::abs(o.pos.z - p.y) > 4.5f) continue;
                glm::vec2 n;
                const float gap = car_gap(o, p, n);
                if (gap >= kBody) continue;
                p += n * (kBody - gap);
            }
            // (never out of the way of one body and into a counter: by a wall or a shelf he stands his ground, the other goes round;
            //  2026-12-26 - the station's shop, people pushed into the furniture)
            if (nav && (a.crowd || !a.zone) && !nav->raycast_walkable(a.pos, { p.x, a.pos.y, p.y })) continue;
            moved=went=true;
            a.pos.x = p.x; a.pos.z = p.y;
        }
        if (!moved) break;
        if (grid_ready) people_grid.move(me,a.pos);
    }
    if (!went) return;
    // (2027-01-02: between a parked car and somebody who stands beside it there is no room for a third. Out of the one he was put into the other,
    //  four metres a second sideways and a hand's breadth from his face: then he stays where he was and waits for a way.)
    const auto next_to=[&](glm::vec3 at) {
        float d=1e9f;
        for (int i : nearby(at)) {
            const Agent& o=agents[i];
            if (int(i)==me || o.gone>0.f || o.kind!=Kind::Person || o.hidden || o.pose==Pose::Sit || std::abs(o.pos.y-at.y)>1.6f) continue;
            d=std::min(d,glm::distance(glm::vec2(at.x,at.z),glm::vec2(o.pos.x,o.pos.z)));
        }
        return d;
    };
    if (const float now=next_to(a.pos); now<.32f && next_to(stood)>now) {
        a.pos=stood;
        if (grid_ready) people_grid.move(me,a.pos);
    }
}

// The hips can still be turning, or a crossing may set a minimum pace.
// Limit only the actual stride toward the player. A sidestep or a step
// out of an existing overlap must remain possible.
float World::Impl::player_stride(const Agent& a, glm::vec2 dir, float distance) const {
    if (!a.crowd || distance<=0.f) return distance;
    constexpr float radius=kBody+kPlayerRadius;
    for (const auto& feet:walkers) {
        const glm::vec2 rel(a.pos.x-feet.x,a.pos.z-feet.z);
        const float reach=distance+radius;
        if (glm::dot(rel,rel)>reach*reach || std::abs(feet.y-a.pos.y)>1.5f) continue;
        if (glm::dot(rel,dir)<0.f) distance=std::min(distance,avoid_sweep(rel,dir,radius));
    }
    return distance;
}

// HOW MUCH FASTER THAN HIS OWN PACE he walks now (2026-12-26). In the rain whoever is in the open makes haste - some more than
// others, and never as fast as a jog -, under a roof he does not (asked again every 0.7 s); a horn right behind him: npc/horn.h.
float World::Impl::haste(Agent& a) {
    if (a.scurry > clock) return horn::kScurryPace;
    const float wet = std::clamp((0.85f - fair) / 0.6f, 0.0f, 1.0f);
    if (wet <= 0.0f || a.indoors) return 1.0f;
    if (roof_over && clock >= a.roof_at) { a.roofed = roof_over(a.pos); a.roof_at = clock + 0.7f; }
    return a.roofed ? 1.0f : 1.0f + wet * (0.16f + 0.22f * crowd::hash01(uint32_t(&a - agents.data()), 71u));
}

void World::Impl::walk_toward(Agent& a, glm::vec3 target, float dt, bool& arrived, float near_, float run, float v_plan) {
    dt = std::min(dt, 0.2f);               // (how it turns is written for short steps: somebody who rested and sets off within a second's step - THE BRAIN)
    const glm::vec2 d(target.x - a.pos.x, target.z - a.pos.z);
    const float dist = std::max(glm::length(d), 1e-4f);
    const bool along = near_ < 0.0f;       // (following his planned way: the target is a point ahead on it, never reached)
    const bool stop_there = !along && near_ < 0.2f;
    // (at the very place, not a step short of it: it was left at a walk's last 0.4 m/s, a stop in one frame. Held off it - somebody is there - near is good enough)
    const bool there = stop_there ? dist <= std::min(near_, 0.035f) || (dist <= near_ && a.walk_v < 0.1f && a.stall_t > 0.4f) : dist <= near_;
    if (!along && there) { arrived = true; a.stall_t = 0.0f; a.stall_d = 1e9f; if (stop_there) { a.walk_v = 0.0f; a.speed = 0.0f; a.yaw_rate = 0.0f; } return; }
    arrived = false;
    // (A place it cannot get to - somebody stands on it, a car is parked over it: after four
    //  seconds without coming nearer, this is as near as it gets. Along a plan follow_plan watches the progress.)
    if (along) { a.stall_t = 0.0f; a.stall_d = 1e9f; }
    else if (dist < a.stall_d - 0.03f) { a.stall_d = dist; a.stall_t = 0.0f; }
    else if ((a.stall_t += dt) > 4.0f) { arrived = true; a.stall_t = 0.0f; a.stall_d = 1e9f; a.walk_v = 0.0f; a.speed = 0.0f; return; }
    if (run > 0.0f && hop_over(a, d / dist, run, dist)) return;      // (a rail in the way of who runs: npc_hop.cpp)
    a.pass_time = a.crowd ? std::max(0.f,a.pass_time-dt) : 0.f;
    glm::vec2 want = steer_clear(a, d / dist, !a.crowd);
    float v_cap = 1e9f;
    if (a.civic.resident && run<=0) {
        const float grade=std::clamp((target.y-a.pos.y)/std::max(.45f,dist),-.65f,.65f);
        a.civic.stair+=std::min(dt*5.f,1.f)*(grade-a.civic.stair);
    }
    const float gait=a.civic.resident ? (.88f+.12f*a.civic.energy)*(1.f-.09f*population.cold)*(1.f-.11f*a.street_caution)*(1.f-.28f*std::abs(a.civic.stair)) : 1.f;
    const float quick = run > 0.0f ? 1.0f : haste(a);
    static const bool one_line = std::getenv("VIBE_ONE_LINE") != nullptr;
    const float own = one_line ? 1.0f : walkpath::pace_of(uint32_t(&a - agents.data()));
    const float pace = std::min(run > 0.0f ? run : std::min(kWalk * kPace[a.look % 8] * own * gait * quick, std::max(kWalk * 1.35f, kWalk * gait)), v_plan * quick);
    if (a.crowd && dist > 0.45f) {                         // (one of the crowd: his velocity among the people round him - npc/avoid.h)
        const float vp = std::max(pace, 0.2f);
        const glm::vec2 v = crowd_avoid(a, want * vp, vp * 1.15f);
        const float lv = glm::length(v);
        // Matching pace is still following our route. Only a real detour
        // should replace the next bend with a passing trajectory.
        const bool abreast=a.mind.cue.intent==social::Intent::Together && a.mind.updated==clock &&
                           lv>.05f && glm::dot(v,want)>.995f*lv;
        if (!abreast && glm::distance(v,want*vp)>.1f) a.pass_time=1.15f;
        if (lv > 0.05f) want = v / lv;
        v_cap = lv;
    }
    // THE HEADING (2026-12-11): turned at a bounded rate with a bounded change of rate (walkpath::steer_yaw). Before, it swung
    // at up to 3 rad/s from the first step of a turn and stopped turning dead at its end.
    foot_obstacles.clear();
    if (space && run>0.f && dist>.1f) {
        const glm::vec2 p(a.pos.x,a.pos.z);
        space->around(p,16.f,foot_near);
        for (const auto* box:foot_near) {
            if ((box->flags & kVsPerson) || vs_stop_line(box->key) || std::abs(box->y-a.pos.y)>kVsHeight ||
                (vs_sys(box->key)==VSys::Traffic &&
                 (int(vs_index(box->key))==a.car || int(vs_index(box->key))==a.cm_bus))) continue;
            const float r=std::max(box->hl,box->hw)+std::min(7.f,pace*1.35f)+2.f;
            if (glm::dot(box->c-p,box->c-p)>r*r) continue;
            foot_obstacles.emplace_back(*box);
        }
        auto land=[&](glm::vec2 q) {
            return (!ground_ok || ground_ok(q.x,q.y)) &&
                std::none_of(no_walk.begin(),no_walk.end(),[&](const NoWalk& b){return b.crosses(p,q);});
        };
        auto steer=foot_traffic::steer(foot_obstacles,p,p+d,want,pace,a.foot_pass,land);
        if (glm::dot(steer,steer)<.01f) v_cap=0;
        else want=steer;
    } else a.foot_pass={};
    const float err = wrap_pi(yaw_of(want) - a.yaw);
    static const bool kOldTurns = std::getenv("VIBE_OLD_TURNS") != nullptr;      // VIBE_OLD_TURNS=1: as before 2026-12-11 (to compare)
    if (kOldTurns) a.yaw = wrap_pi(a.yaw + std::clamp(err * 5.0f, -3.0f, 3.0f) * dt); else
    a.yaw = walkpath::steer_yaw(a.yaw, a.yaw_rate, yaw_of(want), dt, run > 0.0f ? kTurnRun : kTurnWalk, run > 0.0f ? 10.0f : 7.0f);
    // (everybody has a pace of his own: npc.h kPace - the renderer plays the walk that goes with it. On a plan no faster than
    //  it says: slower into a bend, down to a stop)
    float v = pace * std::clamp(1.0f - (std::abs(err) - 0.25f) / 1.1f, 0.10f, 1.0f);
    if (stop_there) v = std::min(v, walkpath::arriving(dist));
    // Give standing civilians time to turn their hips before the first
    // stride, without weakening collision avoidance or urgent movement.
    if (a.civic.resident && run<=0 && a.walk_v<.18f && std::abs(err)>1.55f && dist>.6f)
        v=0.f;
    v = std::min(v, v_cap);
    const float brake=run>0.f && (std::abs(err)>.55f || v_cap<.1f) ? 8.f : 3.f;
    a.walk_v += std::clamp(v - a.walk_v, -brake * dt, walkpath::setting_off(a.walk_v, pace, run > 0.0f, walkpath::brisk_of(uint32_t(&a - agents.data()))) * dt);
    a.walk_v = a.foot_speed(a.walk_v);
    // (the last steps: straight to the place - it need not circle it)
    const glm::vec2 dir = (!along && dist < 0.45f) ? d / dist : glm::vec2(std::sin(a.yaw), -std::cos(a.yaw));
    float stepd = along ? a.walk_v * dt : std::min(a.walk_v * dt, dist);
    // (A ZEBRA - npc/crossing.h: asked before the step off the kerb; not his now: he stands there, and that is no stall. On it: briskly.)
    if (crossings && run <= 0.0f) {
        const float look = std::min(std::max(stepd, 0.35f), dist);
        if (!cross_ok(a, a.pos + glm::vec3(dir.x, 0.0f, dir.y) * look)) { a.walk_v = 0.0f; a.speed = 0.0f; a.pose = Pose::Stand; a.stall_t = 0.0f; return; }
        // (he sees it coming: asked as far ahead as he needs to stop in, and down to a stop at the kerb - it was full pace to none in one frame)
        const float far_ = std::min(0.5f * a.walk_v * a.walk_v / walkpath::kBrake + 0.45f, dist);
        if (far_ > look + 0.05f && !crossings->on_road(a.pos) && !cross_ok(a, a.pos + glm::vec3(dir.x, 0.0f, dir.y) * far_)) {
            float kerb = look;
            while (kerb < far_ && !crossings->on_road(a.pos + glm::vec3(dir.x, 0.0f, dir.y) * kerb)) kerb += 0.1f;
            a.walk_v = std::max(std::min(a.walk_v, walkpath::arriving(kerb - 0.35f)), a.walk_v - 3.0f * dt);
            stepd = std::min(stepd, a.walk_v * dt);
        }
        if (crossings->on_road(a.pos) && !a.injury_limit) { a.walk_v = std::max(a.walk_v, std::min(kCxWalk, dist / std::max(dt, 1e-3f))); stepd = std::min(a.walk_v * dt, dist); }
    }
    const glm::vec2 before(a.pos.x,a.pos.z);
    if (!foot_obstacles.empty()) stepd=foot_traffic::stride(foot_obstacles,before,dir,stepd,dt);
    stepd=player_stride(a,dir,stepd);
    a.pos.x += dir.x * stepd; a.pos.z += dir.y * stepd;
    a.pos.y += (target.y - a.pos.y) * std::min(1.0f, stepd / std::max(dist, 1e-3f));
    keep_apart(a);
    // If contact cancelled the step, do not report a full stride to the
    // renderer or to the next walker predicting our velocity.
    if ((a.crowd || run>0.f) && dt>1e-4f) {
        const float progress=glm::dot(glm::vec2(a.pos.x,a.pos.z)-before,dir);
        a.walk_v=std::min(a.walk_v,std::max(0.f,progress/dt));
        // A TIGHT PLACE. Between shelves there is no room to go round somebody: the solver above finds neither side open and says
        // wait - to both of them. Each stood until the other went: from the moment a player came near (only then people walk by the
        // solver) the station's shop filled up with people standing still for ever. So nobody waits longer than a second or two (each
        // his own patience): then he goes past close by, as people do.
        if (a.crowd && run<=0.f) {
            a.tight = a.walk_v < .08f && dist > .3f ? a.tight + dt : std::max(0.f, a.tight - 1.5f*dt);
            a.squeeze = std::max(0.f, a.squeeze - dt);
            if (a.tight > 1.1f + .35f*float((a.look*7u) % 5u)) a.squeeze = 1.8f;
        }
    }
    a.speed = a.walk_v;
    // Hysteresis keeps a short yield from alternating stand/walk each tick.
    const float stand = a.pose == Pose::Stand ? .095f : .035f;
    // Keep an urgent stride through the braking steps into shelter.
    const float jog = a.wary ? 9.f : a.mood==Mood::Flee ? (a.pose==Pose::Run ? .78f : .98f)
                                        : (a.pose==Pose::Run ? 1.85f : 2.05f);
    a.pose = run > 0.f && a.speed > jog ? Pose::Run : Pose::Walk;
    if ((a.crowd || run>0.f) && a.speed < (a.civic.resident ? stand : .04f)) a.pose = Pose::Stand;
}

bool World::Impl::turn_to(Agent& a, float yaw, float dt) {
    const float err = wrap_pi(yaw - a.yaw);
    if (a.civic.resident) {
        a.yaw=walkpath::steer_yaw(a.yaw,a.yaw_rate,yaw,dt,2.4f,8.f);
        if (std::abs(wrap_pi(yaw-a.yaw))<.03f) { a.yaw_rate=0; return true; }
        return false;
    }
    a.yaw_rate = std::abs(err) < 0.02f ? 0.0f : std::copysign(std::clamp(std::abs(err) * 3.5f, 0.35f, 2.4f), err);      // (turning: the brain keeps him stepped until he is round - npc_step.cpp person_need)
    a.yaw = std::abs(err) <= std::abs(a.yaw_rate * dt) ? yaw : wrap_pi(a.yaw + a.yaw_rate * dt);
    if (std::abs(err) < 0.02f) a.yaw_rate = 0.0f;
    return std::abs(err) < 0.02f;      // (0.12 until 2027-01-02: the last seven degrees were gone in one picture as he sat down)
}

void World::Impl::step_runner(Agent& a, float dt) {
    if (run_len <= 1.0f) return;
    const float v = a.foot_speed(3.4f);
    a.run_s += float(a.run_dir) * v * dt;
    if (a.run_s > run_len - 2.0f) { a.run_s = run_len - 2.0f; a.run_dir = -1; }
    if (a.run_s < 2.0f) { a.run_s = 2.0f; a.run_dir = 1; }
    glm::vec3 dir, d2;
    const glm::vec3 p = poly_at(run_path, a.run_s, dir);
    // (the way the path goes here: over four metres of it - a corner of the line is a bend to them)
    { const glm::vec3 pa = poly_at(run_path, std::max(a.run_s - 2.0f, 0.0f), d2), pb = poly_at(run_path, std::min(a.run_s + 2.0f, run_len), d2); if (glm::distance(pa, pb) > 0.5f) dir = glm::normalize(pb - pa); }
    const glm::vec2 f = glm::normalize(glm::vec2(dir.x, dir.z) + glm::vec2(1e-6f, 0.0f)) * float(a.run_dir);
    // (keeps to the right of its line, the way it is going)
    // (beside the line, on the right of the way it runs; turning back at an end it crosses over
    //  at a walk's pace sideways - it is not put on the other side)
    const glm::vec2 pd = glm::normalize(glm::vec2(dir.x, dir.z) + glm::vec2(1e-6f, 0.0f));
    const float lat_want = a.run_side * float(a.run_dir);
    a.run_lat += std::clamp(lat_want - a.run_lat, -1.2f * dt, 1.2f * dt);
    if (dt <= 0.0f) a.run_lat = lat_want;
    a.pos = p + glm::vec3(-pd.y, 0.0f, pd.x) * a.run_lat;
    const float want = yaw_of(f);
    a.yaw = wrap_pi(a.yaw + std::clamp(wrap_pi(want - a.yaw), -3.0f * dt, 3.0f * dt));
    a.speed = v; a.pose = v > 2.f ? Pose::Run : Pose::Walk; a.style = 0;
}

void World::Impl::respawn(Agent& a) {
    if (a.kind == Kind::Car && a.post >= 0 && post_again(a)) return;      // (THE POSTS: npc_posts.cpp)
    // somebody new: a local, walking on to the site
    const uint8_t look = uint8_t(rng.pick(256));
    const Kind k = a.kind;
    const bool police = k == Kind::Car && a.cls == Police;      // (the road keeps its police)
    const bool speeder = k == Kind::Car && a.cls == Speeder;    // (... and its one who is far too fast)
    const bool was_bus = k == Kind::Car && a.bus;             // (a bus taken by a player: a new bus - bus_taken)
    const int officer = police ? a.officer : -1;              // (... and its officer: made once, in populate)
    // (the station's staff and the shop's customers keep their part: a cashier who was shot left the till empty for good)
    const bool staff = k == Kind::Person && !a.zone && (a.role == Cashier || a.role == Cook || a.role == Server), patron = a.patron, barista = a.barista;
    const Role was = a.role;
    a = Agent();
    a.patron = patron; a.barista = barista;
    if (officer >= 0 && size_t(officer) < agents.size()) {
        // (THE POLICE ON A CALL: the new car has the same officer - in it. It was lost here: a police car taken, towed or
        //  jammed came back without one, drove off from its next scene and left him walking after it. 2026-12-05 review)
        a.officer = officer;
        Agent& o = agents[size_t(officer)];
        if (dress_of(o.look)==Dress::Soldier) o.look=driver_look(kSaloon,kCarPolice);
        // (one who was shot too - kOfficerDown, or still counting: the new car, put on the road out of sight, is where an officer is again)
        o.gone = 0.0f; o.cm_state = 0; o.hidden = true; o.car = -1; o.act = 0; o.act_t = 0.0f; o.fight = o.fight_back = false;
    }
    a.kind = k; a.look = look;
    if (k == Kind::Person) a.look = dressed(look, staff ? was : barista ? Clerk : Local);
    if (k == Kind::Person) {
        a.role = staff ? was : Local;
        if (home_nodes > 0) { const int nd = rng.pick(home_nodes); a.pos = nodes[size_t(nd)].p; a.at_node = nd; }
    } else {
        a.cs = Cruise; a.pose = Pose::Drive; a.dir = road.one_way || rng.chance(0.5f) ? 1 : -1;
        a.s = road_anywhere(rng); make_driver(a, police ? int(Police) : speeder ? int(Speeder) : -1); a.speed = a.v_want;
        if (was_bus) { a.bus = true; a.look = car_look(kTruck, look); a.cls = Slow; a.v_want = 15.0f; a.accel = 1.1f; a.side = 2.0f; a.gap_t = 1.9f; a.patience = 1e9f; a.speed = 0.0f; }
        // (not on top of the site, nor of another car)
        bool placed = false;
        for (int tries = 0; tries < 8 && !placed; ++tries) {
            bool clear = !(site && road_apart(a.s, s_in) < 400.0f);
            for (const Agent& o : agents) if (&o != &a && o.kind == Kind::Car && o.gone <= 0.0f && o.cs == Cruise && road_apart(o.s, a.s) < 40.0f) clear = false;
            if (clear && space) {                    // (nor on anything of another system's, nor where a player can see it appear: npc/vehicle_space.h)
                glm::vec3 p; glm::vec2 fw;
                if (lane_at(a, a.s, p, fw)) clear = !space->seen(p, 400.0f) && space->free(vs_box(vs_key_of(a), p, yaw_of(fw), 3.2f, 1.1f), 20.0f);
            }
            if (clear) { placed = true; break; }
            a.s = road_anywhere(rng);
        }
        car_on_road(a);
        if (!placed && space) { a.gone = 3.0f; a.hidden = true; a.pos.y -= 20000.0f; a.rear.y -= 20000.0f; }      // (no free place out of sight now: a little later)
    }
}

glm::vec3 World::Impl::bus_point(const Agent& b, float right, float fwd, float up) const {
    const glm::vec3 f(std::sin(b.yaw), 0.0f, -std::cos(b.yaw)), r(std::cos(b.yaw), 0.0f, std::sin(b.yaw));
    return b.pos + r * right + f * fwd + glm::vec3(0.0f, up, 0.0f);
}

int World::Impl::bus_stop_to_leave(int place, int other) const {
    float best = 1e18f; int at = bus_stop_of(place, 1);
    for (int dir : { 1, -1 }) {
        const float d = wrap_s((bus_stops[size_t(bus_stop_of(other, dir))].s - bus_stops[size_t(bus_stop_of(place, dir))].s) * float(dir));
        if (d < best) { best = d; at = bus_stop_of(place, dir); }
    }
    return at;
}

void World::Impl::bus_taken(Agent& c) {
    const int me = int(&c - agents.data());
    for (Agent& a : agents) {
        if (a.role != Commuter || a.cm_bus != me || a.gone > 0.0f) continue;
        if (a.cm_state != 1) {      // (all at once: he takes the wheel now)
            const glm::vec3 d = bus_door_out(c);
            a.pos = glm::vec3(d.x, ground_h ? ground_h(d.x, d.z) : c.pos.y, d.z);
            a.act = uint8_t(Act::None); a.act_t = 0.0f; a.pose = Pose::Stand; a.style = 0; a.hidden = false;
        }
        const bool at_stop = c.bus_at >= 0 && a.cm_state != 1;
        if (at_stop) a.cm_place = bus_stops[size_t(c.bus_at)].place;
        a.cm_bus = -1; a.cm_seat = -1; a.cm_leg = 0;
        if (at_stop) { a.cm_state = 3; commuter_plan(a); } else a.cm_state = 5;
    }
    c.bus_seats = 0u; c.bus_last = c.bus_at; c.bus_at = -1; c.bus_wait = 0.0f; c.bus_dwell = 0.0f;
}

void World::Impl::bus_depart(Agent& c) {
    const int me = int(&c - agents.data());
    for (Agent& a : agents) {
        if (!bus_holder(a, me)) continue;
        if (a.cm_state == 1) {                                  // (not at the door yet: he stays, and waits for the next)
            c.bus_seats &= ~(1u << a.cm_seat); a.cm_bus = -1; a.cm_seat = -1; a.cm_state = 5; ++n_bus_left_behind;
        } else if (a.cm_state == 7) {                           // (still on his way to his seat: on it)
            a.cm_leg = 0; a.cm_state = 2; a.cm_t = 0.0f;
        } else if (a.cm_state == 6) {                                                // (on his way out: out, by the door)
            const glm::vec3 d = bus_door_out(c);
            a.pos = glm::vec3(d.x, ground_h ? ground_h(d.x, d.z) : c.pos.y, d.z);
            a.act = uint8_t(Act::None); a.act_t = 0.0f; a.pose = Pose::Stand;
            c.bus_seats &= ~(1u << a.cm_seat);
            a.cm_place = bus_stops[size_t(c.bus_at >= 0 ? c.bus_at : a.cm_stop)].place;
            a.cm_bus = -1; a.cm_seat = -1; a.cm_leg = 0; a.cm_state = 3;
            commuter_plan(a);
        }
    }
    c.bus_last = c.bus_at; c.bus_at = -1; c.bus_wait = 0.0f; c.bus_dwell = 0.0f;
}

bool World::Impl::bus_stands(Agent& c, float dt) {
    c.bus_wait -= dt; c.bus_dwell += dt;
    // (the doors stay open while somebody is on his way in or out; then they close, and only then it goes)
    if (c.bus_wait <= kBusDoorsShut && c.bus_dwell < bus_dwell_max(c))
        for (const Agent& o : agents) if (bus_holder(o, int(&c - agents.data()))) { c.bus_wait = kBusDoorsShut + 0.5f; break; }
    return c.bus_wait > 0.0f;
}

float World::Impl::bus_speed(Agent& c, float v, float dt, float& lat_want) {
    if (bus_stops.empty()) return v;
    if (c.bus_wait > 0.0f) {
        bus_stands(c, dt);
        // (in a BAY it stands out of the lane: before it pulls out it lets by whoever comes up the lane behind it -
        //  within three seconds' drive - or is alongside; not for ever: twenty seconds over its longest stay)
        const float bay = c.bus_at >= 0 ? bus_stops[size_t(c.bus_at)].bay : 0.0f;
        if (c.bus_wait <= 0.0f && bay > 0.0f && c.bus_dwell < kBusDwellMax + 20.0f)
            for (const Agent& o : agents) {
                if (&o == &c || o.kind != Kind::Car || o.gone > 0.0f || o.dir != c.dir || (o.cs != Cruise && o.cs != Approach) || o.lat > c.lat - 1.5f) continue;
                const float back = wrap_s((c.s - o.s) * float(c.dir));
                if (back < 14.0f + 3.0f * std::max(o.speed, 0.0f) || back > road.length - 14.0f) { c.bus_wait = 0.5f; break; }
            }
        if (c.bus_wait <= 0.0f) bus_depart(c);
        lat_want = kLane + 1.0f + bay;
        c.bus_held = 0.0f;
        return 0.0f;
    }
    float to = 1e18f; int next = -1;
    for (size_t i = 0; i < bus_stops.size(); ++i) {
        if (bus_stops[i].dir != c.dir || int(i) == c.bus_last) continue;
        float d = wrap_s((bus_stops[i].s - c.s) * float(c.dir));
        if (d > road.length - 12.0f) d = 0.0f;                  // (a little past it: here will do)
        if (d < to) { to = d; next = int(i); }
    }
    // (how long it has stood where it would drive: short of its stop, or anywhere)
    c.bus_held = std::abs(c.speed) < 0.3f && v < 0.5f ? c.bus_held + dt : 0.0f;
    if (next >= 0 && !bus_stops[size_t(next)].lines.empty()) {        // (its next stop is a station: into the lane its way in begins in)
        if (station_enter(c, next, to)) return v;
        next = -1;
        v = std::min(v, std::sqrt(144.0f + 2.0f * 1.1f * to));
    }
    if (next >= 0 && (to < 1.5f || (to < 40.0f && c.bus_held > kBusHeldStop)) && std::abs(c.speed) < 0.8f) {
        c.bus_wait = kBusDwell; c.bus_dwell = 0.0f; c.bus_at = next; c.bus_held = 0.0f;
        lat_want = kLane + 1.0f + bus_stops[size_t(next)].bay;
        return 0.0f;
    }
    // (2026-12-01, "no ghosting. Never.": it no longer drives on THROUGH what holds it. Stood kBusStuck s with
    //  nobody near, it is put on along its lane past the hold-up, where there is room and nobody can see; in
    //  sight it waits - the traffic's own rules and the guard (npc/vehicle_space.h) clear the way)
    if (c.bus_held > kBusStuck && !watched(c.pos, 250.0f)) {
        for (float d = 20.0f; d < 600.0f; d += 10.0f) {
            glm::vec3 p; glm::vec2 fw;
            if (!lane_at(c, c.s + d * float(c.dir), p, fw)) break;
            if (watched(p, 250.0f)) continue;
            bool room = true;
            if (space) room = space->free(vs_box(vs_key_of(c), p, yaw_of(fw), body_of(c).half_l, body_of(c).half_w), 1.5f);
            else for (const Agent& o : agents) if (&o != &c && o.kind == Kind::Car && o.gone <= 0.0f && glm::distance(o.pos, p) < 14.0f) room = false;
            if (!room) continue;
            c.s = wrap_s(c.s + d * float(c.dir)); car_on_road(c);
            c.lat = c.lat_cmd = kLane; c.speed = 0.0f; c.ov = 0; c.bus_held = 0.0f; ++n_bus_pushed;
            vs_publish(c);
            break;
        }
    }
    if (next < 0) return v;
    lat_want = kLane + 1.0f * (1.0f - std::clamp((to - 15.0f) / 50.0f, 0.0f, 1.0f));      // (in to the kerb)
    // (a bay: across into it as its taper begins - 24 m before the stop, the bus's nose 6 m ahead of its middle -,
    //  asked all the way in 12 m out: it steers at a point ahead of it and is slow by then, the last metres add little)
    if (const float bay = bus_stops[size_t(next)].bay; bay > 0.0f) lat_want = kLane + (1.0f + bay) * (1.0f - std::clamp((to - 12.0f) / 26.0f, 0.0f, 1.0f));
    return std::min(v, std::sqrt(2.0f * 1.1f * std::max(to - 0.6f, 0.0f)) + 0.35f);
}

bool World::Impl::walk_ground(Agent& a, glm::vec3 goal, float dt, float v) {
    glm::vec2 p(a.pos.x, a.pos.z);
    const glm::vec3 to = round_bus(a.pos, goal);
    const bool there = to == goal;
    const glm::vec2 d = glm::vec2(to.x, to.z) - p;
    const float dl = glm::length(d);
    if (dl < 0.25f && there) { a.speed = 0.0f; a.walk_v = 0.0f; a.pose = Pose::Stand; return true; }
    if (dl < 1e-3f) return false;
    a.walk_v += std::clamp(std::min(v, 0.4f + (there ? dl : dl + 2.0f) * 1.5f) - a.walk_v, -3.0f * dt, walkpath::setting_off(a.walk_v, v) * dt);
    if (crossings && crossings->on_road(a.pos)) a.walk_v = std::max(a.walk_v, std::min(kCxWalk, 0.4f + dl * 1.5f));
    a.walk_v = a.foot_speed(a.walk_v);
    float step=a.walk_v*dt;
    if (crossings) {
        const auto land=[&](glm::vec2 q) {
            return (!ground_ok || ground_ok(q.x,q.y)) &&
                std::none_of(no_walk.begin(),no_walk.end(),[&](const NoWalk& b){return b.crosses(p,q);});
        };
        step=zebra_stride(*crossings,space,0x10000u+uint32_t(&a-agents.data()),a.pos,p+d,a.yaw,a.walk_v,
                          dt,a.foot_pass,foot_near,foot_obstacles,land);
        if (step<=0.f) { a.walk_v=0.f; a.speed=0.f; a.pose=Pose::Stand; return false; }
        a.walk_v=step/dt;
    } else a.yaw = wrap_pi(a.yaw + std::clamp(wrap_pi(yaw_of(d / dl) - a.yaw), -3.5f * dt, 3.5f * dt));
    p += glm::vec2(std::sin(a.yaw), -std::cos(a.yaw)) * step;
    a.pos = glm::vec3(p.x, stop_floor(p, ground_h ? ground_h(p.x, p.y) : to.y), p.y);
    a.speed = a.walk_v; a.pose = Pose::Walk; a.style = 0;
    return false;
}

bool World::Impl::cross_ok(const Agent& a, glm::vec3 to) {
    return !crossings || crossings->may_step(0x10000u + uint32_t(&a - agents.data()), a.pos, to);
}

float World::Impl::stop_floor(glm::vec2 p, float h) const {
    for (const BusStop& st : bus_stops) {
        const glm::vec2 q = p - glm::vec2(st.kerb.x, st.kerb.z);
        if (glm::dot(q,q)>36.f) continue;
        const float along = glm::dot(q, st.fwd), back = glm::dot(q, glm::vec2(-st.fwd.y, st.fwd.x));
        // tools/bus/make_bus.py stop(): both tops are level, including on
        // a sloping verge. The narrow kerbstone stands 2 cm above the tiles.
        if (std::abs(along)<=4.5f && back>=-.16f && back<=3.4f)
            h = std::max(h, st.kerb.y + (back<=0.f ? .16f : .14f));
    }
    return h;
}

float World::bus_floor(glm::vec2 point, float ground) const {
    return d_->stop_floor(point,ground);
}

bool World::bus_aid(glm::vec3 pos, float yaw, Aid& out) const {
    if (d_->is_replica) return false;
    for (const uint32_t i : d_->open_buses) {
        if (i >= d_->agents.size()) continue;
        const Agent& b = d_->agents[i];
        if (glm::distance(glm::vec2(pos.x, pos.z), glm::vec2(b.pos.x, b.pos.z)) > 5.f || std::abs(pos.y - b.pos.y) > 2.f) continue;
        if (!handholds::bus(d_->to_bus(b, pos), yaw - b.yaw, d_->bus_kerb(b).road, out)) continue;
        handholds::put(out, b.pos, b.yaw);
        return true;
    }
    return false;
}

float World::bus_step(glm::vec2 point, float footY, float under) const {
    if (d_->is_replica) return under;      // (a client steps nobody: its list is not kept)
    for (const uint32_t i : d_->open_buses) {
        if (i >= d_->agents.size()) continue;
        const Agent& b = d_->agents[i];
        const glm::vec2 q = point - glm::vec2(b.pos.x, b.pos.z);
        if (glm::dot(q, q) > 4.6f * 4.6f) continue;
        const float right = q.x * std::cos(b.yaw) + q.y * std::sin(b.yaw), ahead = q.x * std::sin(b.yaw) - q.y * std::cos(b.yaw);
        if (right < -1.2f || right > 1.21f || std::abs(ahead) > 4.38f) continue;
        const bool at_door = right > 0.70f && ahead > 2.05f && ahead < 3.25f;
        const float y = b.pos.y + (at_door ? 0.40f : 0.62f);      // (tools/bus/make_bus.py: the door's step, the floor)
        return y > under && y < footY + 0.6f ? y : under;
    }
    return under;
}

// The way of a place that begins nearest a stop of it (bus_routes), and walking it: point after point, forward (to where he
// goes) or back (to the stop). True at its end.
const std::vector<glm::vec3>* World::Impl::bus_route(int place, int stop) const {
    if (place < 0 || size_t(place) >= bus_routes.size() || stop < 0 || size_t(stop) >= bus_stops.size()) return nullptr;
    const std::vector<glm::vec3>* best = nullptr; float bd = 1e30f;
    for (const auto& r : bus_routes[size_t(place)]) {
        if (r.size() < 2) continue;
        const float d = glm::distance(glm::vec2(r.front().x, r.front().z), glm::vec2(bus_stops[size_t(stop)].kerb.x, bus_stops[size_t(stop)].kerb.z));
        if (d < bd) { bd = d; best = &r; }
    }
    return best;
}
bool World::Impl::walk_route(Agent& a, const std::vector<glm::vec3>& R, bool forward, float dt) {
    const int n = int(R.size());
    if (a.cm_leg <= 0) {      // (begun from wherever he is: the way's point nearest him - one whom the bus left behind is at the stop, not at the doors)
        a.cm_leg = 0; float bd = 1e30f;
        for (int k = 0; k < n; ++k) { const glm::vec3& w = R[size_t(forward ? k : n - 1 - k)]; const float d = glm::distance(glm::vec2(w.x, w.z), glm::vec2(a.pos.x, a.pos.z)); if (d < bd) { bd = d; a.cm_leg = k; } }
        a.cm_leg = std::max(a.cm_leg, 1);
    }
    while (a.cm_leg < n) {
        const glm::vec3& w = R[size_t(forward ? a.cm_leg : n - 1 - a.cm_leg)];
        const float d = glm::distance(glm::vec2(w.x, w.z), glm::vec2(a.pos.x, a.pos.z));
        if (d < (a.cm_leg + 1 < n ? 1.1f : 0.4f)) { ++a.cm_leg; continue; }
        walk_ground(a, w, dt, 1.4f);
        return false;
    }
    return true;
}

int World::Impl::bus_wish(const Agent& a) const {
    if (a.resident < 0 || size_t(a.resident) >= population.history.size() || population.minute < 0 || bus_places() < 2) return -1;
    return outings::ride_to(population, a.resident, hours, fair, bus_places(), bus_shops);
}

void World::Impl::commuter_plan(Agent& a) {      // (he has arrived at cm_place: where his work is there, and where he waits afterwards)
    // (his own day says where to: npc/outings.h. He is there already, or has no day of his own: anywhere else)
    const int wish = bus_wish(a);
    if (wish >= 0 && wish != a.cm_place) a.cm_to = wish;
    else if (bus_places() > 2) { a.cm_to = int(hrng.pick(uint32_t(bus_places() - 1))); if (a.cm_to >= a.cm_place) ++a.cm_to; } else a.cm_to = 1 - a.cm_place;
    const int st = bus_stop_to_leave(a.cm_place, a.cm_to);
    const BusStop& ns = bus_stops[size_t(st)];
    const float ang = hrng.range(0.0f, 2.0f * kPi), rr = hrng.range(1.0f, 7.0f);
    a.cm_work = ns.dest + glm::vec3(std::cos(ang) * rr, 0.0f, std::sin(ang) * rr);
    a.cm_stop = st;
    // Where he waits: on the stop's paved strip (tools/bus/make_bus.py stop(): its top 0.14 m
    // above the ground at the kerb's middle - he stood sunk in it at the ground's height), in
    // front of the shelter or under its roof clear of the bench, the glass ends at 2 m either
    // side, the bin and the sign post (both 2.9 .. 3.2 m along).
    // (at a station: somewhere along its platform, by one of its bays, before the row of columns)
    // (not in another's body: a few tries for a spot 0.75 m from those who wait there already)
    for (int k = 0; k < 12; ++k) {
        const bool yard = !ns.lines.empty();
        const float back = yard ? hrng.range(0.6f, 2.6f) : hrng.range(0.5f, 2.1f), along = hrng.range(-1.0f, 1.0f) * (yard ? 4.0f : back > 1.35f ? 1.75f : 2.6f);
        glm::vec3 kerb = ns.kerb;
        if (yard) {
            const auto homes = std::count_if(ns.lines.begin(), ns.lines.end(), [](const BusStation::Line* l) { return l->home; });
            uint32_t n = hrng.pick(uint32_t(std::max<std::ptrdiff_t>(homes, 1)));
            for (const BusStation::Line* l : ns.lines) if (l->home && n-- == 0) kerb += ns.fwd3() * glm::dot(l->in.back() - ns.kerb, ns.fwd3());
        }
        a.cm_spot = kerb + glm::vec3(ns.fwd.x, 0.0f, ns.fwd.y) * along + glm::vec3(-ns.fwd.y, 0.0f, ns.fwd.x) * back;
        bool clear = true;
        for (const Agent& o : agents)
            if (&o != &a && o.role == Commuter && o.cm_stop == st && glm::distance(glm::vec2(o.cm_spot.x, o.cm_spot.z), glm::vec2(a.cm_spot.x, a.cm_spot.z)) < 0.75f) { clear = false; break; }
        if (clear) break;
    }
    a.cm_spot.y = stop_floor(glm::vec2(a.cm_spot.x, a.cm_spot.z), ground_h ? ground_h(a.cm_spot.x, a.cm_spot.z) : ns.kerb.y);
}

void World::Impl::step_commuter(Agent& a, float dt) {
    if (bus_stops.size() < 4) { a.hidden = true; return; }
    const int me = int(&a - agents.data());
    if (a.gone > 0.0f) {                                    // (shot: after a while somebody new waits at that stop)
        a.gone -= dt;
        if (a.gone <= 0.0f) { if (a.cm_bus >= 0 && a.cm_seat >= 0) agents[size_t(a.cm_bus)].bus_seats &= ~(1u << a.cm_seat); a.cm_bus = -1; a.cm_seat = -1; a.look = dressed(uint8_t(hrng.pick(256)), Commuter); a.cm_state = 0; a.pos = a.cm_spot; a.hidden = false; a.act = uint8_t(Act::None); }
        return;
    }
    const BusStop& st = bus_stops[size_t(a.cm_stop)];
    switch (a.cm_state) {
    case 0: {       // waiting: looking up the road the bus comes down
        a.pose = Pose::Stand; a.speed = 0.0f; a.walk_v = 0.0f; a.style = 0;
        a.yaw = wrap_pi(a.yaw + std::clamp(wrap_pi(yaw_of(-st.fwd + glm::vec2(-st.fwd.y, st.fwd.x) * -0.5f) - a.yaw), -2.0f * dt, 2.0f * dt));
        bus_join(a);
        break; }
    case 1: case 7: case 2: case 6: step_bus_rider(a, dt); break;      // (the line at the door, in, his seat, out: npc_bus_ride.cpp)
    case 3:         // to his work at this end
        { a.ped = true; a.ped_at = a.pos; }
        // (a place with a way of its own - the shopping centre: along the pavement and over the zebras to its doors, and in)
        if (const std::vector<glm::vec3>* R = bus_route(a.cm_place, a.cm_from)) {
            if (walk_route(a, *R, true, dt)) { a.cm_state = 4; a.cm_leg = 0; a.cm_t = hrng.range(90.0f, 240.0f); a.style = 0; if (size_t(a.cm_place) < bus_inside.size() && bus_inside[size_t(a.cm_place)]) a.hidden = true; }
            break;
        }
        if (walk_ground(a, a.cm_work, dt)) { a.cm_state = 4; a.cm_t = hrng.range(50.0f, 140.0f); a.style = (me & 1) ? 6 : 0; }
        break;
    case 4:         // at work
        a.pose = Pose::Stand; a.speed = 0.0f; a.cm_t -= dt;
        if (a.cm_t <= 0.0f) {
            // (this is where he wants to be: he stays - by day three times as long at the most, so that the line keeps its riders;
            //  through the night he is indoors, out of sight, and comes out again in the morning, unseen too)
            const int wish = bus_wish(a);
            const bool night = hours < 5.5f || hours > 22.0f, unseen = !brain.seen(a.pos, 160.0f);
            if (wish == a.cm_place && (night || a.cm_stays < 2)) { ++a.cm_stays; a.cm_t = hrng.range(60.0f, 140.0f); if (night && unseen) a.hidden = true; break; }
            if (a.hidden && !unseen && !bus_route(a.cm_place, a.cm_from)) { a.cm_t = 5.0f; break; }
            if (wish >= 0 && wish != a.cm_place) {           // (his day has moved on since he came: the stop for that way)
                a.cm_to = wish; const int st = bus_stop_to_leave(a.cm_place, wish);
                if (st != a.cm_stop) { const glm::vec3 work = a.cm_work; commuter_plan(a); a.cm_work = work; }
            }
            a.cm_stays = 0; a.cm_state = 5; a.style = 0; a.cm_leg = 0; a.hidden = false;
        }
        break;
    default:        // to the stop for the way back
        { a.ped = true; a.ped_at = a.pos; }
        if (const std::vector<glm::vec3>* R = bus_route(a.cm_place, a.cm_stop); R && a.cm_leg >= 0) {
            if (!walk_route(a, *R, false, dt)) break;
            a.cm_leg = -1;      // (off the way's end: the last steps to his place at the stop)
        }
        // (his bus stands there already: straight to it)
        if (glm::distance(glm::vec2(a.pos.x, a.pos.z), glm::vec2(st.kerb.x, st.kerb.z)) < 16.0f && bus_join(a)) break;
        if (walk_ground(a, a.cm_spot, dt)) { a.cm_state = 0; a.cm_leg = 0; }
        break;
    }
}

// Hikers and people escaping across open ground share the same route checks.
// When facing a blocked strip, head along its edge toward the nearer way round.
bool World::Impl::free_heading(glm::vec2 p, glm::vec2 goal, float reach, glm::vec2& dir) const {
    glm::vec2 want = glm::normalize(goal-p);
    for (const auto& box:no_walk) {
        if (!box.crosses(p,p+want*reach)) continue;
        const int along = p.x<=box.lo.x || p.x>=box.hi.x ? 1 : 0;
        want = glm::vec2(0.f);
        want[along] = p[along]+goal[along] < box.lo[along]+box.hi[along] ? -1.f : 1.f;
        break;
    }
    for (int k=0;k<7;++k) {
        const float t = .5f * float((k+1)/2) * ((k&1) ? 1.f : -1.f);
        const glm::vec2 c(want.x*std::cos(t)-want.y*std::sin(t), want.x*std::sin(t)+want.y*std::cos(t));
        const auto near_p=p+c*2.5f, far_p=p+c*reach;
        if (std::any_of(no_walk.begin(),no_walk.end(),[&](const NoWalk& b){return b.crosses(p,far_p);})) continue;
        if (ground_ok && (!ground_ok(near_p.x,near_p.y) || !ground_ok(far_p.x,far_p.y))) continue;
        dir=c;
        return true;
    }
    return false;
}

// Turning, crowd separation and vehicle avoidance can still nudge a walker
// off their chosen path. Slide along the nearest edge before publishing.
void World::Impl::respect_no_walk(Agent& a) const {
    for (const auto& box:no_walk) {
        glm::vec2 p(a.pos.x,a.pos.z);
        if (!box.inside(p)) continue;
        const auto distance=glm::min(p-box.lo,box.hi-p);
        const int axis=distance.x<distance.y ? 0 : 1;
        p[axis]=p[axis]-box.lo[axis]<box.hi[axis]-p[axis] ? box.lo[axis] : box.hi[axis];
        a.pos.x=p.x; a.pos.z=p.y;
        if (a.ped) a.ped_at=a.pos;
    }
}

glm::vec2 World::Impl::on_trail(const Trail& t, float s, glm::vec2* way) const {
    s = std::clamp(s, 0.f, t.s.back());
    size_t i = size_t(std::upper_bound(t.s.begin(), t.s.end(), s) - t.s.begin());
    i = std::clamp(i, size_t(1), t.p.size() - 1);
    const glm::vec2 d = t.p[i] - t.p[i - 1];
    const float l = std::max(t.s[i] - t.s[i - 1], 1e-4f);
    if (way) *way = d / l;
    return t.p[i - 1] + d * ((s - t.s[i - 1]) / l);
}

// Every fourth hiker has a dog on a lead (2026-12-25), the same one whenever he is met.
uint8_t World::Impl::with_dog(const Agent& a) const { return (&a - agents.data()) % 4 == 1 ? uint8_t(Item::Leash) : uint8_t(0); }
// Where hiker `i` of the world is when it begins: every third walks with the one before him; the others are spread over all the
// trails by their length, a good way from each other.
void World::Impl::trail_begin(Agent& a, int i) {
    if (i % 3 == 2 && !agents.empty() && agents.back().role == Hiker) {
        const Agent& b = agents.back();
        a.hk_trail = b.hk_trail; a.hk_s = b.hk_s; a.hk_dir = b.hk_dir; a.hk_side = b.hk_side; a.hk_with = int(agents.size()) - 1;
    } else {
        float all = 0.f, best = -1.f;
        for (const Trail& t : trails) all += t.s.back();
        for (int k = 0; k < 6; ++k) {
            float at = hrng.range(0.f, all); int n = 0;
            while (n + 1 < int(trails.size()) && at > trails[size_t(n)].s.back()) at -= trails[size_t(n++)].s.back();
            const glm::vec2 p = on_trail(trails[size_t(n)], at);
            float near_ = 1e9f;
            for (const Agent& o : agents) if (o.role == Hiker && o.hk_trail >= 0) near_ = std::min(near_, glm::distance(p, on_trail(trails[size_t(o.hk_trail)], o.hk_s)));
            if (near_ > best) { best = near_; a.hk_trail = n; a.hk_s = at; }
        }
        a.hk_dir = hrng.chance(.5f) ? 1 : -1; a.hk_side = hrng.range(.05f, .30f);
    }
    a.hk_wait = 0.f;
}

void World::Impl::step_trail_hiker(Agent& a, float dt) {
    const Trail& T = trails[size_t(a.hk_trail) % trails.size()];
    const float len = T.s.back();
    const Agent* with = a.hk_with >= 0 && size_t(a.hk_with) < agents.size() ? &agents[size_t(a.hk_with)] : nullptr;
    if (with && (with->gone > 0.f || with->hk_trail != a.hk_trail)) with = nullptr;
    glm::vec2 way;
    glm::vec2 mid = on_trail(T, a.hk_s, &way);
    float dn = 1e9f;
    for (const glm::vec3& e : eyes) dn = std::min(dn, glm::distance(glm::vec2(e.x, e.z), a.hk_on ? glm::vec2(a.pos.x, a.pos.z) : mid));
    // Home before dark, out again by day: he comes and goes only where nobody sees it.
    const float hour = std::fmod(hours, 24.f);
    const bool day = hour > 7.f && hour < 20.5f;
    if (a.hk_on ? dn > 420.f || (!day && dn > 130.f) : !(day && dn > 130.f && dn < 380.f)) {
        // (nobody near: only his place along the trail goes on)
        a.hk_on = false; a.hidden = true; a.speed = a.walk_v = 0.f; a.pose = Pose::Stand;
        if (with) { a.hk_s = std::clamp(with->hk_s - 1.5f * float(with->hk_dir), 0.f, len); a.hk_dir = with->hk_dir; return; }
        if (a.hk_wait > 0.f) { a.hk_wait -= dt; return; }
        a.hk_s += float(a.hk_dir) * 1.2f * dt;
        if (a.hk_s <= 0.f || a.hk_s >= len) { a.hk_s = std::clamp(a.hk_s, 0.f, len); a.hk_dir = -a.hk_dir; a.hk_wait = hrng.range(20.f, 90.f); }
        return;
    }
    const auto place = [&](float s, float beside) {
        glm::vec2 w; const glm::vec2 p = on_trail(T, s, &w);
        w *= float(a.hk_dir);
        return p + glm::vec2(-w.y, w.x) * beside;
    };
    // (two of them: one a step behind the other's shoulder)
    const float beside = with ? -.32f : a.hk_side;
    if (!a.hk_on) {
        a.hk_on = true; a.hidden = false; a.style = 0; a.item = with_dog(a);
        const glm::vec2 p = place(a.hk_s, beside);
        a.pos = glm::vec3(p.x, ground_h(p.x, p.y), p.y);
        a.yaw = yaw_of(way * float(a.hk_dir));
    }
    const glm::vec2 p(a.pos.x, a.pos.z);
    if (with) a.hk_dir = with->hk_dir;
    const float back = with ? (with->hk_s - a.hk_s) * float(a.hk_dir) : 0.f;      // how far the other is ahead
    const bool rest = a.hk_wait > 0.f || (with && with->hk_wait > 0.f && back < 1.7f);
    if (rest) {
        a.hk_wait = std::max(0.f, a.hk_wait - dt); a.pose = Pose::Stand; a.speed = a.walk_v = 0.f; a.pos.y = ground_h(p.x, p.y);
        return;
    }
    if (!with && (a.hk_dir > 0 ? a.hk_s >= len - .5f : a.hk_s <= .5f)) {
        a.hk_dir = -a.hk_dir; a.hk_wait = hrng.range(20.f, 60.f);
        return;
    }
    const glm::vec2 goal = place(a.hk_s + float(a.hk_dir) * 2.2f, beside);
    glm::vec2 d = goal - p;
    const float dl = glm::length(d);
    d = dl > .05f ? d / dl : way * float(a.hk_dir);
    float v = 1.22f * (.92f + .16f * float(a.look & 7u) / 7.f);
    // Up a steep stretch they go slower, and a little down one.
    const float rise = (ground_h(p.x + d.x, p.y + d.y) - ground_h(p.x, p.y));
    v *= 1.f - .42f * std::clamp(rise / .5f, 0.f, 1.f) - .20f * std::clamp(-rise / .5f, 0.f, 1.f);
    if (with) v = std::clamp(with->walk_v + .7f * (back - 1.4f), 0.f, 1.9f);
    if (a.crowd) {
        const auto desired = crowd_avoid(a, d * v, v * 1.15f);
        v = glm::length(desired);
        if (v > .05f) d = desired / v;
    }
    a.yaw = wrap_pi(a.yaw + std::clamp(wrap_pi(yaw_of(d) - a.yaw), -2.5f * dt, 2.5f * dt));
    a.walk_v += std::clamp(v - a.walk_v, -3.f * dt, walkpath::setting_off(a.walk_v, v) * dt);
    a.walk_v = a.foot_speed(a.walk_v);
    const glm::vec2 dir(std::sin(a.yaw), -std::cos(a.yaw));
    const float stride = player_stride(a, dir, a.walk_v * dt);
    if (dt > 1e-4f) a.walk_v = stride / dt;
    const glm::vec2 next = p + dir * stride;
    a.pos = glm::vec3(next.x, ground_h(next.x, next.y), next.y);
    a.hk_s = std::clamp(a.hk_s + glm::dot(next - mid, way), a.hk_s - 1.f, a.hk_s + 1.f);
    a.hk_s = std::clamp(a.hk_s, 0.f, len);
    a.speed = a.walk_v; a.pose = a.speed < .04f ? Pose::Stand : Pose::Walk; a.style = 0;
    if (!with && hrng.chance(dt / 150.f)) a.hk_wait = hrng.range(6.f, 30.f);
}

// A CAMPER (2026-12-26): on his log at the fire, a mug in his hand or talking with who sits beside him. He is at the camp nearest to a
// player, moved there while nobody is near enough to see it. Driven off by a shot, he comes back round the fire and sits down again.
void World::Impl::step_camper(Agent& a, float dt) {
    int best = -1; float bd = 1e9f, here = 1e9f;
    for (size_t i = 0; i < camps.size(); ++i) {
        float d = 1e9f;
        for (const glm::vec3& e : eyes) d = std::min(d, glm::distance(glm::vec2(e.x, e.z), camps[i].fire));
        if (int(i) == a.hk_camp) here = d;
        if (d < bd) { bd = d; best = int(i); }
    }
    const float hour = std::fmod(hours, 24.f);
    // (from two in the morning until six they sleep; in the middle of the day two of the four are out walking)
    const bool home_ = !(hour > 2.f && hour < 6.f) && (a.hk_camper < 2 || hour < 10.5f || hour > 15.5f);
    if (a.hk_camp != best && here > 420.f) { a.hk_camp = best; a.hk_on = home_; a.hidden = true; here = bd; }
    if (a.hk_camp < 0 || camps[size_t(a.hk_camp)].seats.empty() || here > 420.f || (a.hk_on != home_ && here > 130.f)) a.hk_on = home_ && a.hk_camp >= 0 && here <= 420.f;
    if (!a.hk_on || a.hk_camp < 0 || camps[size_t(a.hk_camp)].seats.empty()) { a.hk_on = false; a.hidden = true; a.speed = a.walk_v = 0.f; a.pose = Pose::Stand; return; }
    const Camp& c = camps[size_t(a.hk_camp)];
    static constexpr int kPlace[kCampers] = { 0, 1, 3, 4 };      // (two side by side, the others each on a log of his own or the next)
    const glm::vec3 s = c.seats[size_t(kPlace[a.hk_camper % kCampers]) % c.seats.size()];
    const glm::vec2 fwd(std::sin(s.z), -std::cos(s.z)), seat(s.x, s.y), stand = seat + fwd * .50f;
    glm::vec2 p(a.pos.x, a.pos.z);
    if (a.hidden || (a.pose != Pose::Sit && glm::distance(p, stand) < .22f)) {
        a.hidden = false; a.pose = Pose::Sit; a.speed = a.walk_v = 0.f; a.yaw = s.z;
        a.pos = glm::vec3(seat.x, ground_h(seat.x, seat.y) + camp_top, seat.y);
        a.from = glm::vec3(stand.x, ground_h(stand.x, stand.y), stand.y);
        a.item = a.hk_camper % 2 ? uint8_t(Item::Cup) : uint8_t(0);
        return;
    }
    if (a.pose == Pose::Sit) {
        a.style = a.item ? 0 : (int(hours * 60.f / 3.f) + a.hk_camper) % 3 ? 3 : 0;
        return;
    }
    // back to the log, round the fire
    glm::vec2 d = stand - p; const float l = std::max(glm::length(d), 1e-3f); d /= l;
    const glm::vec2 q = p - c.fire; const float r = glm::length(q);
    if (l > 1.f && r < 2.2f && glm::dot(d, q) < 0.f) { const glm::vec2 t(-q.y, q.x); d = glm::normalize((glm::dot(t, d) < 0.f ? -t : t) / std::max(r, .1f) + q * (r < 1.2f ? .8f : .1f)); }
    a.style = 0; a.item = 0;
    a.yaw = wrap_pi(a.yaw + std::clamp(wrap_pi(yaw_of(d) - a.yaw), -3.5f * dt, 3.5f * dt));
    a.walk_v += std::clamp(std::min(1.15f, .2f + 1.6f * l) - a.walk_v, -3.f * dt, walkpath::setting_off(a.walk_v, 1.15f) * dt);
    p += d * std::min(a.walk_v * dt, l);
    a.pos = glm::vec3(p.x, ground_h(p.x, p.y), p.y); a.speed = a.walk_v; a.pose = Pose::Walk;
}

void World::Impl::step_hiker(Agent& a, float dt) {

    if (a.gone > 0.0f) { a.gone -= dt; if (a.gone <= 0.0f) { a.hk_on = false; a.look = dressed(uint8_t(hrng.pick(256)), Hiker); } return; }
    if (!ground_h || eyes.empty()) { a.hidden = true; a.hk_on = false; return; }
    if (a.hk_camper >= 0) { step_camper(a, dt); return; }
    if (a.hk_trail >= 0 && !trails.empty()) { step_trail_hiker(a, dt); return; }
    auto excluded = [&](glm::vec2 point) {
        return std::any_of(no_walk.begin(),no_walk.end(),[&](const NoWalk& b){return b.inside(point);});
    };
    float dn = 1e9f;
    for (const glm::vec3& e : eyes) dn = std::min(dn, glm::distance(glm::vec2(e.x, e.z), glm::vec2(a.pos.x, a.pos.z)));
    if (!a.hk_on || dn > 460.0f) {
        a.hidden = true; a.hk_on = false; a.speed = 0.0f; a.walk_v = 0.0f; a.pose = Pose::Stand;
        a.hk_wait -= dt;
        if (a.hk_wait > 0.0f) return;
        a.hk_wait = 1.5f;                      // (one try now and then: no searching every step)
        const glm::vec3& e = eyes[size_t(hrng.pick(int(eyes.size())))];
        const float ang = hrng.range(0.0f, 2.0f * kPi), r = hrng.range(110.0f, 280.0f);
        const float x = e.x + std::cos(ang) * r, z = e.z + std::sin(ang) * r;
        if (excluded({x,z}) || (ground_ok && !ground_ok(x,z)) ||
            pad.contains({x,pad.centre.y,z})) return;
        // (its first way leads past the player, within a hundred metres: a hiker is somebody one meets)
        const float pa = hrng.range(0.0f, 2.0f * kPi), pr = hrng.range(15.0f, 100.0f);
        a.pos = glm::vec3(x, ground_h(x, z), z);
        a.hk_goal = glm::vec2(e.x + std::cos(pa) * pr, e.z + std::sin(pa) * pr);
        a.yaw = yaw_of(a.hk_goal - glm::vec2(x, z));
        a.hk_on = true; a.hidden = false; a.hk_wait = 0.0f; a.style = 0; a.item = with_dog(a);
        return;
    }
    if (a.hk_wait > 0.0f) {                    // (a rest: standing, looking round)
        a.hk_wait -= dt; a.pose = Pose::Stand; a.speed = 0.0f; a.walk_v = 0.0f;
        a.pos.y = ground_h(a.pos.x, a.pos.z);
        return;
    }
    glm::vec2 p(a.pos.x, a.pos.z);
    const glm::vec2 to = a.hk_goal - p;
    const float dl = glm::length(to);
    // A destination chosen around the player can itself be behind a fence.
    // Pick a new one instead of circling an unreachable point.
    // (nor run against something for good: a jogger ran on the spot against a parked car, and a driver who wanted into the bay beside it
    //  waited for him to have passed; 2026-12-27)
    // (further by half a metre, not by a step: put back each time by the car's corner he ran to and fro over 23 cm)
    if (glm::distance(p, a.hk_was) > 0.5f) { a.hk_was = p; a.hk_still = 0.0f; }
    else if (a.walk_v > 0.3f) a.hk_still += dt;
    if (a.hk_still > 2.0f) {
        const float side = yaw_of(to) + (hrng.chance(0.5f) ? 1.0f : -1.0f) * hrng.range(1.2f, 2.8f);
        a.hk_goal = p + glm::vec2(std::sin(side), -std::cos(side)) * hrng.range(60.0f, 200.0f);
        a.hk_still = 0.0f; a.walk_v = 0.0f;
        return;
    }
    if (dl < 4.0f || excluded(a.hk_goal)) {
        const float ga = hrng.range(0.0f, 2.0f * kPi);
        a.hk_goal = p + glm::vec2(std::cos(ga), std::sin(ga)) * hrng.range(250.0f, 700.0f);
        a.hk_wait = jogs(a) ? hrng.range(8.0f, 26.0f) : hrng.range(6.0f, 40.0f);      // (long enough for a cigarette: npc/pastime.h)
        return;
    }
    glm::vec2 d;
    if (!free_heading(p,a.hk_goal,7.f,d)) {
        a.hk_goal = p - to / dl * hrng.range(200.0f,500.0f);
        a.hk_wait = 2.f;
        return;
    }
    // Hikers keep their cross-country goal and terrain checks. In a close
    // encounter use the same predicted pass or yield as a town pedestrian.
    const bool jog = jogs(a);
    float v = jog ? pastime::jog_pace(a.look) : 1.25f * (0.9f + 0.2f * float(a.look & 7u) / 7.0f);
    if (a.crowd) {
        const auto desired=crowd_avoid(a,d*v,v*1.15f);
        v=glm::length(desired);
        if (v>.05f) d=desired/v;
    }
    a.yaw = wrap_pi(a.yaw + std::clamp(wrap_pi(yaw_of(d) - a.yaw), -2.5f * dt, 2.5f * dt));
    a.walk_v += std::clamp(v - a.walk_v, -3.0f * dt, (jog ? 2.2f : walkpath::setting_off(a.walk_v, v)) * dt);
    a.walk_v = a.foot_speed(a.walk_v);
    const glm::vec2 dir(std::sin(a.yaw),-std::cos(a.yaw));
    const float stride=player_stride(a,dir,a.walk_v*dt);
    const auto next=p+dir*stride;
    const auto barred=[&](glm::vec2 q){return (ground_ok && !ground_ok(q.x,q.y)) || excluded(q);};
    if (a.crowd && barred(next) && !barred(p)) {
        a.walk_v=0.f;
        // (facing where he means to go and no step to be made there: somewhere else. One stood on the zebra of the shops' car park
        //  for the rest of the day, and every car of the ring road behind it; 2026-12-27)
        if (std::abs(wrap_pi(yaw_of(d)-a.yaw))<.3f) a.hk_goal=p-d*hrng.range(60.f,200.f);
    } else {
        if (dt>1e-4f) a.walk_v=stride/dt;
        a.pos = glm::vec3(next.x, ground_h(next.x,next.y), next.y);
    }
    a.speed = a.walk_v; a.pose = a.speed<.04f ? Pose::Stand : jog && a.speed>1.7f ? Pose::Run : Pose::Walk;
    a.style = jog ? sports::resting : 0;           // (that style wears sports clothes)
    // (a rest now and then - not on a zebra nor in front of a car)
    if (hrng.chance(dt / 90.0f) && !(crossings && crossings->on_road(a.pos))) {
        bool cars = false;
        if (space) { space->around(p, 9.0f, foot_near); for (const VBox* o : foot_near) cars = cars || !(o->flags & (kVsPerson | kVsParked)); }
        if (!cars) a.hk_wait = hrng.range(5.0f, 30.0f);
    }
}

bool World::fall(int id, unsigned look) {
    auto& w=*d_;
    if (w.is_replica || id<0) return false;
    if (id>=kMaxAgents) {
        if (!w.commute || !w.commute->fall(id-kMaxAgents,look)) return false;
    } else {
        if (size_t(id)>=w.agents.size()) return false;
        auto& a=w.agents[size_t(id)];
        if (a.kind!=Kind::Person || a.look!=look || a.fallen || a.hidden || a.gone>0 ||
            a.asleep || a.pose==Pose::Sit || a.act || a.indoors) return false;
        a.fallen=true;
        a.hidden=true;
        a.traffic_step={};
        a.speed=a.walk_v=a.aside=a.aside_go=0;
        a.pose=Pose::Stand;
        Threat t; t.pos=a.pos; t.loud=crowd::kFallDb; t.kind=ThreatKind::Fall;
        w.threats_in.push_back(t);
    }
    w.snapshot(w.cur);
    return true;
}

bool World::get_up(int id, unsigned look, glm::vec3 feet, float yaw, game::RecoveryCue cue) {
    if (!cue.active() || cue.elapsed!=0) return false;
    const float duration=cue.motion().duration;
    auto& w=*d_;
    if (w.is_replica || id<0 || !(duration>0) || !std::isfinite(feet.x+feet.y+feet.z+yaw+duration)) return false;
    if (id>=kMaxAgents) {
        if (!w.commute || !w.commute->get_up(id-kMaxAgents,look,feet,yaw,duration)) return false;
    } else {
        if (size_t(id)>=w.agents.size()) return false;
        auto& a=w.agents[size_t(id)];
        if (!a.fallen || a.look!=look) return false;
        a.fallen=a.hidden=false;
        a.pos=feet; a.yaw=yaw; a.yaw_rate=0;
        a.show_snap=true;
        // Don't copy the panic of witnesses fleeing this same fall.
        // A fresh close threat can still override the crowd cooldown.
        a.numb=std::max(a.numb,duration+2.f);
        a.traffic_step=game::TrafficStep::stand_up(duration);
    }
    w.recoveries.push_back({id,w.steps,look,cue});
    w.snapshot(w.cur);
    return true;
}

void World::leave_fallen(int id, unsigned look) {
    auto& w=*d_;
    if (w.is_replica || id<0) return;
    if (id>=kMaxAgents) {
        if (!w.commute || !w.commute->get_up(id-kMaxAgents,look,{},0,0)) return;
    } else {
        if (size_t(id)>=w.agents.size()) return;
        auto& a=w.agents[size_t(id)];
        if (!a.fallen || a.look!=look) return;
        a.fallen=a.hidden=false;
    }
    kill(id);
}

bool World::avoid_car(int id,const game::TrafficStep& move) {
    if (d_->is_replica || id<0 || !move.active()) return false;
    if (id>=kMaxAgents) return d_->commute && d_->commute->avoid_car(id-kMaxAgents,move);
    if (size_t(id)>=d_->agents.size()) return false;
    auto& a=d_->agents[size_t(id)];
    if (a.kind!=Kind::Person || a.hidden || a.gone>0 || a.act || a.pose==Pose::Sit || a.asleep ||
        (a.traffic_step.active() && (!move.struck || a.traffic_step.struck))) return false;
    a.traffic_step=move;
    a.aside=a.aside_go=0;
    return true;
}

void World::injury_pace(int id, float speed) {
    if (d_->is_replica || id < 0) return;
    if (id >= kMaxAgents) {
        if (d_->commute) d_->commute->injury_pace(id - kMaxAgents, speed);
    } else if (size_t(id) < d_->agents.size() && d_->agents[size_t(id)].kind == Kind::Person) {
        d_->agents[size_t(id)].injury_limit = speed;
    }
}

void World::Impl::step_person(Agent& a, float dt) {
    if (a.fallen) return;
    if (a.rider && a.tr==1 && a.gone<=0) return;      // (behind the lift: npc_train_ride.cpp)
    if ((pad.active || a.clearing_pad) && pad_step(a,dt)) return;
    if (a.indoors && a.gone<=0 && !a.fight && !a.taken && a.mood==Mood::Calm) return;
    if (a.asleep) return;                  // (of an added site nobody is near: not there)
    if (a.traffic_step.active() && !a.hidden && a.gone<=0 && !a.act && a.pose!=Pose::Sit) {
        EscapePath path(space,vs_key(VSys::People,uint32_t(&a-agents.data())),a.pos);
        a.traffic_step.advance(dt,a.pos,a.yaw,a.speed,a.injury_limit,[&](glm::vec3 from,glm::vec3& next) {
            if (ground_h && std::abs(ground_h(from.x,from.z)-from.y)<.45f) {
                next.y=ground_h(next.x,next.z);
                if (!std::isfinite(next.y) || std::abs(next.y-from.y)>.36f) return false;
            }
            for (const auto& area:no_walk)
                if (area.crosses({from.x,from.z},{next.x,next.z})) return false;
            return (!solid || !solid(next,.26f)) && path.clear(from,next);
        });
        a.walk_v=a.speed;
        a.pose=a.speed>.14f ? (a.speed>2.2f ? Pose::Run:Pose::Walk):Pose::Stand;
        a.yaw_rate=0;
        return;
    }
    a.traffic_step={};
    if (a.fight || a.fight_back) {         // (IN A FIGHT - World::fight: where the fight sends him; let go, back to where it took him from)
        const glm::vec3 to = a.fight ? a.fight_to : a.fight_home;
        const float v = a.foot_speed(a.fight ? a.fight_v : 1.3f);
        const glm::vec2 d(to.x - a.pos.x, to.z - a.pos.z);
        const float dist = glm::length(d);
        a.act = 0;
        if (v > 0.0f && dist > 0.25f) {
            const glm::vec2 u = d / dist;
            if (hop_over(a, u, v, dist)) return;
            // Blend into an officer's run and slow down on the last strides.
            // Report the distance actually travelled to the gait matcher.
            const glm::vec2 was(a.pos.x, a.pos.z);
            const bool barred = a.fight && a.held_up.tick(was, dt);      // (against a car: he stands, and tries on)
            float pace=v;
            // A DASH from cover to cover (2027-01-01): he turns to where he runs - at a body's rate, and while he is not yet turned he
            // is slow -, pushes off at what legs can do (13 m/s2 until then, and turned round in one picture), and over his last steps
            // brakes and turns to whom he fights.
            const bool dash = a.fight && v > 2.2f && (dist > 1.1f || a.fight_through);
            if (a.fight && a.role==Officer) {
                const float brake=a.fight_through ? 1e3f : std::sqrt(2.f*6.f*std::max(0.f,dist-.18f));
                const float turned=dash ? std::max(.3f,std::cos(std::remainder(yaw_of(u)-a.yaw,6.2831853f))) : 1.f;
                pace=std::min({v*turned,std::max(a.walk_v,0.f)+7.f*dt,std::max(brake,.5f)});
            }
            const float st = std::min(pace*dt,dist);
            glm::vec2 go = u;
            if (a.fight) {                 // (round the others, not through them: avoid.h run_round)
                glm::vec2 men[8]; int n = 0;
                for (const Agent& o : agents) {
                    if (&o == &a || o.kind != Kind::Person || o.hidden || o.gone > 0.0f) continue;
                    const glm::vec2 r(o.pos.x - a.pos.x, o.pos.z - a.pos.z);
                    if (glm::dot(r, r) > 6.3f || std::abs(o.pos.y - a.pos.y) > 1.5f) continue;
                    men[n] = glm::vec2(o.pos.x, o.pos.z);
                    if (++n == 8) break;
                }
                if (n) go = run_round(glm::vec2(a.pos.x, a.pos.z), u, dist, men, n);
                if (solid && go != u && go != glm::vec2(0.0f) && solid(a.pos + glm::vec3(go.x, 0.0f, go.y) * (st + 0.1f), 0.35f)) go = u;      // (a wall or the car's side there: straight on)
            }
            glm::vec3 next = a.pos + glm::vec3(go.x, 0.0f, go.y) * st;
            // (on the open land: its height, no climbing more than a step; on a floor - away from the land's height - level)
            const auto may_step = [&](glm::vec3& n) {
                if (ground_h) {
                    const float g0 = ground_h(a.pos.x, a.pos.z), g1 = ground_h(n.x, n.z);
                    if (std::abs(g0 - a.pos.y) < 0.5f) { n.y = g1; if (std::abs(g1 - a.pos.y) > 1.0f + 0.4f * st) return false; }      // (a step: as an officer's, npc/officer_scene.h kOfficerStep)
                }
                return !(solid && solid(n, 0.35f));
            };
            bool ok = go != glm::vec2(0.0f) && may_step(next);
            // SOMETHING STANDS THERE (a lamp post, a corner, a railing): along it, on one side - the same while he is at it - and on.
            a.slip_t -= dt;
            if (!ok && a.fight && go != glm::vec2(0.0f) && dist > 0.6f) {
                const glm::vec2 on = go;
                for (int k = 0; k < 2 && !ok; ++k) {
                    for (const float w : { 0.5f, 1.0f, 1.5f }) {
                        const float c = std::cos(w), s = std::sin(w) * a.slip;
                        go = glm::vec2(on.x * c - on.y * s, on.x * s + on.y * c);
                        next = a.pos + glm::vec3(go.x, 0.0f, go.y) * st;
                        if ((ok = may_step(next))) break;
                    }
                    if (ok) a.slip_t = 1.0f;
                    else { a.slip = -a.slip; if (a.slip_t > 0.0f) break; }      // (an inner corner: back the other way, from the next step)
                }
            }
            if (ok) {
                a.pos=next;
                a.speed=a.walk_v=a.fight && a.role==Officer && dt>0.f ? st/dt : v;
                a.pose=a.speed>(dash && a.role==Officer ? .6f : 2.2f) ? Pose::Run : Pose::Walk;
                const glm::vec2 face(a.fight_face.x - next.x, a.fight_face.z - next.z);
                if (a.fight && !dash && (a.pose == Pose::Walk || v > 2.2f) && !(a.injury_limit > 0.f && a.injury_limit < .8f) && glm::dot(face, face) > 0.01f)
                    a.yaw += std::clamp(std::remainder(yaw_of(face) - a.yaw, 6.2831853f), -5.0f * dt, 5.0f * dt);
                else if (!a.fight) a.yaw = yaw_of(u);
                else a.yaw += std::clamp(std::remainder(yaw_of(go) - a.yaw, 6.2831853f), -8.0f * dt, 8.0f * dt);
                a.held_up.stepped(was, st);
                if (barred) { a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f; }
            }
            else { a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f; if (!a.fight) { a.fight_back = false; a.style = a.fight_home_style; } }      // (on his way back and barred: his day goes on from here)
        } else {
            a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f;
            if (a.fight) {
                const glm::vec2 f(a.fight_face.x - a.pos.x, a.fight_face.z - a.pos.z);
                if (glm::dot(f, f) > 0.01f) a.yaw += std::clamp(std::remainder(yaw_of(f) - a.yaw, 6.2831853f), -4.0f * dt, 4.0f * dt);
            } else { a.yaw = a.fight_home_yaw; a.style = a.fight_home_style; a.fight_back = false; }      // (home: his day goes on)
        }
        // (a soldier who stands in the fight holds his rifle at the ready as a guard at his post: the renderer's kStyleGuard)
        if (a.fight && dress_of(a.look) == Dress::Soldier) a.style = a.pose == Pose::Stand ? kStyleGuard : uint8_t(0);
        a.mood = a.fight && a.fight_crouch && a.pose != Pose::Run ? Mood::Hide : Mood::Calm;      // (walking too: a step aside behind his cover, crouched)
        a.manner = a.fight ? a.fight_stance : 0;      // (npc/cover_stance.h)
        return;
    }
    // A civilian can break off a conversation or a wait at the kerb.
    // Finish a vehicle dodge or an armed response first.
    if ((a.mood==Mood::Flee || a.mood==Mood::Hide) && crowd_can(a)) {
        a.talk_hold=false;
        a.aside=a.aside_go=0.f;
    }
    if (a.talk_hold && a.talk_left > 0.0f && (a.talk_left -= dt) <= 0.0f) a.talk_hold = false;      // (whoever talked to him is gone without a word)
    if (a.talk_hold) {                     // (TALKING to a player - World::hold: where it is, turned to him at a person's pace; what it was doing waits)
        if (a.role==Athlete) a.style=0;
        a.pose = Pose::Stand; a.speed = 0.0f; a.walk_v = 0.0f;
        const glm::vec2 d(a.talk_to.x - a.pos.x, a.talk_to.z - a.pos.z);
        if (glm::dot(d, d) > 0.01f) a.yaw += std::clamp(std::remainder(yaw_of(d) - a.yaw, 6.2831853f), -2.6f * dt, 2.6f * dt);
        return;
    }
    if (a.aside > 0.0f) {                // (STEPPING ASIDE for a car that waits: off its way, a moment there, then on with what it did)
        a.aside -= dt;
        if (a.aside_go > 0.0f && a.act == 0 && a.pose != Pose::Sit) {
            const float d = std::min(a.foot_speed(1.3f) * dt, a.aside_go);
            a.pos.x += a.aside_dir.x * d; a.pos.z += a.aside_dir.y * d; a.aside_go -= d;
            // (turned toward it at the walkers' rate - walkpath::steer_yaw - not swung round in one step; 2026-12-11)
            static const bool kOldAside = std::getenv("VIBE_OLD_TURNS") != nullptr;      // VIBE_OLD_TURNS=1: as before 2026-12-11 (to compare)
            if (kOldAside) a.yaw = yaw_of(a.aside_dir); else
            a.yaw = walkpath::steer_yaw(a.yaw, a.yaw_rate, yaw_of(a.aside_dir), std::min(dt, 0.2f), kTurnRun, 10.0f); a.pose = Pose::Walk; a.speed = a.walk_v = a.foot_speed(1.3f);
            return;
        }
        if (a.pose == Pose::Walk) { a.pose = Pose::Stand; a.speed = 0.0f; a.walk_v = 0.0f; }
        if (a.aside > 0.0f) {
            // A spectator can look back while waiting clear of a passing car.
            if (a.mood==Mood::Gather) {
                if (const auto* b=body_of(a.body)) {
                    const glm::vec2 to(b->pos.x-a.pos.x,b->pos.z-a.pos.z);
                    if (glm::dot(to,to)>.01f) turn_to(a,yaw_of(to),dt);
                }
            }
            return;
        }
    }
    if (a.gone>0 && a.resident>=0) {
        const auto* record=population.continuity.find(a.resident);
        if (record && population.minute<record->care.discharge) return;
    }
    if (a.role == Officer) { step_officer(a, dt); return; }      // (THE POLICE ON A CALL)
    if (crowd_step(a, dt)) return;         // (THE CROWD has it: running, hiding, looking, standing round a body)
    if (a.role == Hiker) { step_hiker(a, dt); return; }
    if (a.role == Commuter) { step_commuter(a, dt); return; }
    if (a.zone && a.gone > 0.0f) {         // (shot: after a while somebody new is at that place)
        a.gone -= dt;
        if (a.gone <= 0.0f) {
            a.look = dressed(uint8_t(zrng.pick(256)), a.role);
            // (the site's own dress, as when he was made - a quarry worker's successor came back a visitor in plain clothes)
            if (std::find(worker_zones.begin(), worker_zones.end(), a.zone) != worker_zones.end()) a.look = uint8_t((a.look & 0x8F) | (uint8_t(Dress::Worker) << 4));
            if (std::find(medic_zones.begin(), medic_zones.end(), a.zone) != medic_zones.end()) a.look = uint8_t((a.look & 0x8F) | (uint8_t(Dress::Medic) << 4));
            a.pos.y += 20000.0f; zone_start(a);
        }
        return;
    }
    if (a.gone > 0.0f) { a.gone -= dt; if (a.gone <= 0.0f) respawn(a); return; }
    if (a.leave > 0.0f) {                  // (put out of a car out on the road - put_out: there is nowhere to walk to)
        a.leave -= dt; a.pose = Pose::Stand; a.speed = 0.0f;
        if (a.leave <= 0.0f) { a.hidden = true; a.gone = 45.0f; a.pos.y -= 20000.0f; }
        return;
    }
    if (a.role == Runner) { step_runner(a, dt); return; }
    if (a.role == Bather && !a.asleep && beach_step(a)) return;      // (THE BEACH: at home until his hour comes)
    if (a.hidden) { if (a.car >= 0) { a.pos = agents[size_t(a.car)].pos; a.yaw = agents[size_t(a.car)].yaw; } return; }
    if (companion.id && a.resident+1==companion.id && accompany(a,dt)) return;
    if (a.role==Athlete && a.home_spot>=0 && a.mood==Mood::Calm && !a.act) {
        const Place& p=spots[size_t(a.home_spot)];
        if (auto field=football::station(p.kind)) {
            // After a disturbance, jog back onto the grass before rejoining play.
            for (const auto& m:matches) if (m.style==field) {
                auto at=m.local(a.pos);
                if (std::abs(at.x)>m.width || std::abs(at.y)>m.length) {
                    bool arrived=false;
                    walk_toward(a,m.origin,dt,arrived,.15f,1.f);
                }
            }
            return;
        }
        const auto style=sports::station(p.kind);
        if (a.tennis_partner>=0) {
            const auto& partner=agents[size_t(a.tennis_partner)];
            if (partner.hidden || partner.fallen || partner.talk_hold || partner.gone>0 ||
                partner.fight || partner.mood!=Mood::Calm || partner.act || partner.indoors) {
                a.style=sports::resting; a.pose=Pose::Stand; a.walk_v=a.speed=0;
                return;
            }
        }
        const auto at=sports::position(p.p,p.yaw,style,clock);
        if (!sports::active(a.style) && glm::distance(a.pos,at)>.32f) {
            // Frightened off or called away, he comes back by the navmesh, through the gate: straight on led through
            // the fence round the court. Straight only where nothing stands between (a rally keeps moving his place).
            if (a.tasks.empty() && nav && p.node>=0 && nav->meshed(a.pos) && nav->meshed(at) && !nav->raycast_walkable(a.pos,at)) {
                a.tasks.push_back({GoPoint,-1,at});
                a.tasks.push_back({GoNode,p.node});
            }
            if (!a.tasks.empty()) {
                Task& t=a.tasks.back();
                if (t.type==GoNode && t.step!=9 && nav_walk(a,t,dt)) return;
                a.tasks.clear(); a.nav_pts.clear();
                drop_plan(a);
            }
            bool arrived=false;
            walk_toward(a,at,dt,arrived,.15f);
            return;
        }
        a.pos=at; a.aim=p.p; a.yaw=p.yaw;
        a.style=style; a.pose=Pose::Stand; a.walk_v=a.speed=0.f;
        return;
    }
    if (a.tasks.empty()) think(a);
    if (a.tasks.empty()) return;
    Task& t = a.tasks.back();
    switch (t.type) {
    case GoNode: {
        // (the people of a site that walks by the navmesh: World::set_nav, nav_walk below - unless it gave no way)
        if (nav && t.step != 9 && a.zone < 64 && ((nav_zones >> a.zone) & 1u) && a.route.empty()) { if (nav_walk(a, t, dt)) break; }
        if (a.route.empty()) {
            if (a.at_node < 0) a.at_node = nearest_node(a.pos);
            if (a.at_node == t.a || t.a < 0) { a.tasks.pop_back(); break; }
            a.route = route(a.at_node, t.a);
            if (a.route.empty()) { a.tasks.pop_back(); break; }      // (no way there: give it up)
            // (not standing on the graph: first to the node it is nearest)
            if (glm::distance(a.pos, nodes[size_t(a.at_node)].p) > 0.5f) a.route.push_back(a.at_node);
            drop_plan(a);
        }
        // (the graph's way as a curve through its nodes - npc/walk_path.h: no stop and turn at every node)
        if (!a.wp_on) {
            std::vector<glm::vec3> c;
            for (size_t i = a.route.size(); i-- > 0;) c.push_back(nodes[size_t(a.route[i])].p);
            plan_walk(a, c, 0);
        }
        if (!follow_plan(a, dt)) {      // (no curve to be made of it - he stands on the node: as before, straight at it)
            bool arrived = false;
            walk_toward(a, nodes[size_t(a.route.back())].p, dt, arrived, 0.4f);
            if (arrived) { a.at_node = a.route.back(); a.route.pop_back(); if (a.route.empty()) a.tasks.pop_back(); }
        }
        break; }
    case GoPoint: {
        // (THE STATION, 2026-12-26: straight to a point only where one can walk straight; somebody held up on the way and sent on "as near
        //  as it gets" cut through the end of a shelf. Once a task: round by the mesh.)
        if (nav && !a.zone && !a.wp_on && t.step == 0) {
            t.step = 1;
            const int n = glm::distance(a.pos, t.p) > 0.9f && !nav->raycast_walkable(a.pos, t.p) ? nearest_node(t.p, 0) : -1;
            if (n >= 0) { Task go; go.type = GoNode; go.a = n; a.route.clear(); a.tasks.push_back(go); break; }
        }
        if (!a.wp_on) plan_walk(a, {}, 0);
        if (!follow_plan(a, dt)) {      // (no curve to be made of it: straight at it, as before)
            bool arrived = false;
            walk_toward(a, t.p, dt, arrived, 0.1f);
            if (arrived) a.tasks.pop_back();
        }
        break; }
    case Sit: {
        // Sitting down: round to the way the seat faces, then the act of sitting down (the
        // renderer plays it: it stands where it stood and the body goes back and down on
        // to the seat), then it sits. Getting up: the act of standing up, back at the place
        // it sat down from.
        if (a.pose != Pose::Sit && a.act != uint8_t(Act::StandUp) && a.act != uint8_t(Act::PickUp)) {
            a.walk_v = 0.0f; a.speed = 0.0f; a.pose = Pose::Stand;
            if (a.act == 0 || a.act == uint8_t(Act::PutDown)) {
                if (a.act == 0 && !turn_to(a, t.yaw, dt)) break;
                // (what it carries first goes on the table, the desk or the bench beside it)
                if (a.act == 0 && a.item) { a.act = uint8_t(Act::PutDown); a.act_t = 0.0f; a.aim = seat_place(t.a, t.p, t.yaw); }
                if (a.act == uint8_t(Act::PutDown)) {
                    a.yaw = t.yaw; a.act_t += dt;
                    if (a.act_t < kActTime[int(Act::PutDown)]) break;
                    a.placed = a.item; a.item = 0;
                }
                a.act = uint8_t(Act::SitDown); a.act_t = 0.0f; a.from = a.pos; a.aim = t.p;
            }
            a.yaw = t.yaw;
            a.act_t += dt;
            if (a.act_t < kActTime[int(Act::SitDown)]) break;
            a.act = 0; a.act_t = 0.0f;
            a.pose = Pose::Sit; a.pos = t.p;
        }
        // (how it sits: at the bar on a stool; at a table eating or talking; plain on a bench)
        if (a.pose == Pose::Sit && t.a >= 0) {
            const std::string& k = seats[size_t(t.a)].kind;
            a.style = k == "sunbed" ? 5 : k == "towel" ? 6 : (k == "stool" || k == "cafe") ? 1 :(k == "booth" || k == "lounge" || k == "bistro" || k == "chair" || k == "picnic") ? uint8_t(2 + ((a.look >> 3) & 1)) : k == "desk" ? 4 : k == "meet" ? 3 : 0;
            if (a.civic.dining && (k=="chair" || k=="booth" || k=="picnic")) a.style=2;
            // (at a desk: where its keyboard is - the renderer puts the hands there)
            if (a.act == 0 && seats[size_t(t.a)].has_aim) a.aim = seats[size_t(t.a)].aim;
        }
        if (a.act == uint8_t(Act::PickUp)) {                   // (up, and what it set down taken again)
            a.pose = Pose::Stand; a.pos = a.from; a.yaw = t.yaw; a.speed = 0.0f;
            a.act_t += dt;
            if (a.act_t < kActTime[int(Act::PickUp)]) break;
            a.act = 0; a.act_t = 0.0f; a.item = a.placed; a.placed = 0;
            if (a.seat >= 0 && seats[size_t(a.seat)].user == int(&a - agents.data())) seats[size_t(a.seat)].user = -1;
            a.seat = -1;
            a.tasks.pop_back();
            if (a.tasks.empty()) release(a);
            break;
        }
        if (a.act == uint8_t(Act::StandUp)) {
            a.pose = Pose::Stand; a.pos = a.from; a.yaw = t.yaw; a.speed = 0.0f;
            a.act_t += dt;
            if (a.act_t < kActTime[int(Act::StandUp)]) break;
            a.act = 0; a.act_t = 0.0f;
            // VIBE_TEST_RESIT=<s>: whoever gets up sits straight down again on the same seat and gets up after <s> seconds
            // seated, over and over (captures of sitting down and getting up - 2026-12-08)
            if (kResit > 0.0f && t.a >= 0) { t.time = kResit; break; }
            if (a.placed && (a.zone ? zrng : rng).chance(0.75f)) { a.act = uint8_t(Act::PickUp); a.act_t = 0.0f; a.aim = seat_place(t.a, t.p, t.yaw); break; }
            a.placed = 0;
            if (a.seat >= 0 && seats[size_t(a.seat)].user == int(&a - agents.data())) seats[size_t(a.seat)].user = -1;
            a.seat = -1;
            a.tasks.pop_back();
            if (a.tasks.empty()) release(a);
            break;
        }
        a.pos = t.p; a.yaw = t.yaw; a.speed = 0.0f;
        t.time -= dt;
        if (kResit > 0.0f) t.time = std::min(t.time, kResit);
        // ONE COMMITTED STAY (2026-12-02, the owner: "somebody sitting down twice"). What comes next is
        // decided BEFORE getting up: somebody whose next choice would be this same seat again (a local's
        // own seat, a desk worker's desk) stays on it - before, half of all sit-downs at the station and
        // the pavilion were somebody who had just got up sitting straight down again on the same seat
        // (tests/test_npc.cpp "[transitions]"). Who does get up does not sit on it again for kResitGap.
        if (t.time <= 0.0f && a.tasks.size() == 1 && t.a >= 0 && kResit <= 0.0f) {
            float more = 0.0f;
            if (stays_on(a, t.a, more)) t.time = more;
        }
        if (t.time <= 0.0f) {
            a.left_seat = t.a; a.left_at = clock;
            // (where it gets up to: where it sat down from - or, if it began the world seated, in front of the seat)
            if (t.a >= 0 && glm::distance(a.from, t.p) > 1.6f) {
                const glm::vec3 np = nodes[size_t(std::max(seats[size_t(t.a)].node, 0))].p;
                a.from = seat_stand_point(t.a); a.from.y = np.y;
            }
            if (t.a >= 0) a.at_node = seats[size_t(t.a)].node;
            a.act = uint8_t(Act::StandUp); a.act_t = 0.0f; a.aim = t.p;
            // (on its feet at the place it gets up to in the SAME step, as every act has it - 2026-12-02: for one step
            //  the view said "seated, getting up", which the renderer showed as the bare seat pose between the seat's
            //  clip and the getting-up clip: the body dropped into the seat and back, hips at 13 - 32 m/s)
            a.pose = Pose::Stand; a.pos = a.from; a.yaw = t.yaw;
        }
        break; }
    case DoAct: {
        // (into a car: only at its door. Who was held up on the way - "as near as it gets" - got in from where he stood, twelve metres off)
        if (t.a == int(Act::CarEnter) && a.act != uint8_t(t.a) && a.car >= 0 && size_t(a.car) < agents.size() && !agents[size_t(a.car)].hidden &&
            glm::distance(glm::vec2(a.pos.x, a.pos.z), glm::vec2(agents[size_t(a.car)].pos.x, agents[size_t(a.car)].pos.z)) > 3.5f) {
            const Agent& c = agents[size_t(a.car)];
            Task go; go.type = GoPoint; go.p = beachcars::door(c.pos, c.yaw, a.car_seat); go.p.y = a.pos.y;
            a.tasks.push_back(go);
            if (c.b_car) {                   // (by the aisle: between him and the door others are parked)
                const beachcars::Park park{ bcars.mouth, bcars.into, bcars.length };
                for (const glm::vec3 by : { go.p, a.pos }) { Task w; w.type = GoPoint; w.p = beachcars::aisle_beside(park, by); a.tasks.push_back(w); }
            }
            break;
        }
        // (getting out of a car, or into one: it stands by the door meanwhile - and round to it first: he walked up to his car and stood the other way in the next picture)
        if (a.act != uint8_t(t.a) && t.a != int(Act::CarExit) && a.act == 0 && !a.hidden && !turn_to(a, t.yaw, dt)) { a.pose = Pose::Stand; a.walk_v = 0.0f; a.speed = 0.0f; break; }
        if (a.act != uint8_t(t.a)) { a.act = uint8_t(t.a); a.act_t = 0.0f; a.aim = t.p; }
        a.pose = Pose::Stand; a.walk_v = 0.0f; a.speed = 0.0f; a.yaw = t.yaw;
        a.act_t += dt;
        if (a.act_t >= kActTime[t.a]) { if (t.a == int(Act::PutDown)) a.item = 0; a.act = 0; a.act_t = 0.0f; a.tasks.pop_back(); }
        break; }
    case Stand: {
        // (as he gets to something to see to: up to it, or - nothing there - only a look at it: npc/work_reach.h. Judged once the
        //  walkable ground there is known - he may be at his work before the player's world has got that far)
        if (t.step == kUpToIt && (!nav || nav->meshed(a.pos))) {
            t.step = 0;
            if (nav) {
                const auto up = workreach::plan(a.pos, glm::vec3(std::sin(t.yaw), 0.0f, -std::cos(t.yaw)), [&](glm::vec3 p, glm::vec3 q) { return nav->line_clear(p, q); },
                                                [&](glm::vec3 p, glm::vec3 q) { return nav->raycast_walkable(p, q); });
                if (up.what == workreach::Do::LookOnly) { t.pose = Pose::Stand; t.style = 1; }
                if (up.what == workreach::Do::StepUp) { Task go; go.type = GoPoint; go.p = up.to; go.step = 1; t.p = up.to; a.tasks.push_back(go); break; }
            }
        }
        // WHAT PEOPLE CARRY (npc.h Item): somebody busy at a machine sets the toolbox down
        // beside it first and takes it up again when done (the acts; the renderer plays them).
        if (a.act == uint8_t(Act::PutDown) || a.act == uint8_t(Act::PickUp)) {
            a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f;
            a.act_t += dt;
            if (a.act_t < kActTime[a.act]) break;
            if (a.act == uint8_t(Act::PutDown)) { a.placed = a.item; a.item = 0; a.act = 0; a.act_t = 0.0f; t.step = 1; }
            else { a.item = a.placed; a.placed = 0; a.act = 0; a.act_t = 0.0f; a.tasks.pop_back(); if (a.tasks.empty()) release(a); break; }
        }
        if (t.step == 0 && t.pose == Pose::Work && (a.item == uint8_t(Item::Toolbox) || a.item == uint8_t(Item::Box))) {
            if (!turn_to(a, t.yaw, dt)) { a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f; break; }
            a.act = uint8_t(Act::PutDown); a.act_t = 0.0f; a.aim = item_place(a.pos, t.yaw, 0); t.step = 1;
            a.pose = Pose::Stand; break;
        }
        if (beach_play(a, dt)) break;                          // (WHAT FRIENDS DO TOGETHER: a game, down on the sand, a walk - npc_beach_life.cpp)
        // An obstructed path can skip the last approach point. Give up the
        // dance reservation instead of starting the animation in an aisle.
        if (t.style == 13 && glm::distance(glm::vec2(a.pos.x,a.pos.z), glm::vec2(t.p.x,t.p.z)) > .42f) {
            a.style = 0;
            a.tasks.pop_back();
            if (a.tasks.empty()) release(a);
            break;
        }
        a.pose = t.pose; a.style = t.style;
        if (t.step == kUpToIt) { a.pose = Pose::Stand; a.style = 1; }      // (not judged yet)
        if (t.has_aim) a.aim = t.aim;      // (what is pointed or looked at from here)
        float facing=t.yaw;
        const auto reaction=a.civic.reaction;
        if ((reaction==town::Reaction::Talk || reaction==town::Reaction::Listen) &&
            a.civic.partner>=0 && size_t(a.civic.partner)<agents.size()) {
            const auto& peer=agents[a.civic.partner];
            a.style=reaction==town::Reaction::Talk ? 6 : 0;
            a.aim=peer.pos+glm::vec3(0,1.55f,0);
            facing=yaw_of({peer.pos.x-a.pos.x,peer.pos.z-a.pos.z});
        } else if (reaction==town::Reaction::Greet && a.civic.partner<0) {
            a.aim=a.greeting.target;
            const glm::vec2 to(a.aim.x-a.pos.x,a.aim.z-a.pos.z);
            if (glm::dot(to,to)>.16f) facing=yaw_of(to);
        } else if (reaction==town::Reaction::Watch && a.civic.event==town::Event::Winter)
            a.style=1;
        turn_to(a,facing,dt);
        a.walk_v = 0.0f; a.speed = 0.0f;
        // The oldest reservation at this counter receives service first.
        if (a.civic.payment>0 && a.service>=0) break;
        if (a.service==-2) t.time=std::min(t.time,1.3f);
        if (reaction==town::Reaction::Queue && a.queue_rank>0 && clock-a.queue_since<45.f) break;
        t.time -= dt;
        if (a.shop_at && queue_moves(a)) t.time = 0.0f;           // (THE SHOP's queue: one place on)
        if (t.time <= 0.0f) {
            if (a.placed && t.pose == Pose::Work) { a.act = uint8_t(Act::PickUp); a.act_t = 0.0f; a.aim = item_place(a.pos, t.yaw, 0); a.pose = Pose::Stand; break; }
            if (a.porch>=0 && a.spot>=0 && glm::distance(a.pos,spots[a.spot].p)<1.1f) {
                if (a.spot==a.porch) {
                    a.item=0;
                    if (population.day(a.resident,hours_of(a),fair).routine==town::Routine::Home) rest_at_home(a);
                } else if (spots[a.spot].kind.starts_with("porch") && hours>=18 && hours<22) {
                    for (auto& host:agents) if (host.porch==a.spot && host.indoors && host.visiting<0) {
                        if (!population.can_visit(a.resident,host.resident,population.minute)) break;
                        population.doorstep_visit(a.resident,host.resident,clock);
                        a.hidden=a.indoors=true; a.visiting=a.spot;
                        a.visitEnd=population.minute+30;
                        break;
                    }
                } else if (spots[a.spot].kind=="produce" && hours>=8 && hours<19 &&
                           population.buy(a.resident,a.zone,clock)) a.item=uint8_t(Item::Bag);
            }
            fetched(a, t);
            a.tasks.pop_back();
            if (a.tasks.empty()) release(a);
        }
        break; }
    case EnterCar: {
        a.tasks.pop_back();
        if (a.car >= 0) { a.hidden = true; a.pose = Pose::Stand; a.speed = 0.0f; a.item = a.placed = 0; release(a); --agents[size_t(a.car)].out; }
        break; }
    }
}

}  // namespace vibe::npc

namespace vibe::npc {
// A WALK BY THE NAVMESH (World::set_nav; docs/ARCHITECTURE.md "Navigation"). Where the walk ends: the place it is for -
// the stand point of the GoPoint that follows the GoNode (a seat's, a spot's) - or the node itself. t.step: 0 to ask,
// 1 waiting for the answer (standing), 2 walking its corners, 9 the graph's way (no answer within a second, or none).
// True: this step is done here; false: the graph's way from now on (t.step 9).
// (No answer: the graph's way - from the nearest node he can walk straight to, not from the one he last stood on nor from one
//  behind a shelf; the station only, 2026-12-26.)
void World::Impl::graph_from_here(Agent& a) {
    if (a.zone) return;
    a.at_node = -1;
    float best = 1e9f;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const float d = glm::distance(nodes[i].p, a.pos);
        if (d < best && d < 12.0f && nav->raycast_walkable(a.pos, nodes[i].p)) { best = d; a.at_node = int(i); }
    }
}

bool World::Impl::nav_walk(Agent& a, Task& t, float dt) {
    if (t.a < 0 || size_t(t.a) >= nodes.size()) return false;
    if (t.step == 0) {
        glm::vec3 to = nodes[size_t(t.a)].p;
        if (a.tasks.size() >= 2 && &a.tasks.back() == &t && a.tasks[a.tasks.size() - 2].type == GoPoint) to = a.tasks[a.tasks.size() - 2].p;
        if (glm::distance(a.pos, to) < 0.5f) { a.at_node = t.a; a.tasks.pop_back(); return true; }
        a.nav_req = nav->request_path(a.pos, to, kBody);
        a.nav_pts.clear(); a.nav_i = 0; a.nav_wait = 0.0f;
        drop_plan(a);
        t.step = 1;
    }
    if (t.step == 1) {
        // (the answer takes a step or two: somebody who was walking - from one node on to the next - runs out his step
        //  instead of stopping dead; 2026-12-11)
        if (a.walk_v > 0.05f && a.pose == Pose::Walk) {
            const float d = std::min(dt, 0.2f);
            a.walk_v = std::max(0.0f, a.walk_v - 2.5f * d);
            a.pos += glm::vec3(std::sin(a.yaw), 0.0f, -std::cos(a.yaw)) * (a.walk_v * d);
            a.speed = a.walk_v; a.yaw_rate *= 0.5f;
            keep_apart(a);
        } else { a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f; a.yaw_rate = 0.0f; }
        std::vector<glm::vec3> pts;
        if (!nav->path_ready(a.nav_req, pts)) {
            a.nav_wait += std::min(dt, 0.2f);                                   // (a far walker steps seldom: at least five looks)
            if (a.nav_wait < 1.0f) return true;
            ++nav_n.late; t.step = 9; a.nav_req = 0; graph_from_here(a); return false;          // (no answer: the graph's way)
        }
        a.nav_req = 0;
        if (pts.size() < 2) { ++nav_n.no_way; t.step = 9; graph_from_here(a); return false; }
        ++nav_n.paths;
        // (a path that ends short of the place - the sea for a swimmer, a seat inside a booth: the last steps straight, as the graph went)
        glm::vec3 to = nodes[size_t(t.a)].p;
        if (a.tasks.size() >= 2 && a.tasks[a.tasks.size() - 2].type == GoPoint) to = a.tasks[a.tasks.size() - 2].p;
        const float tail = glm::length(glm::vec2(pts.back().x - to.x, pts.back().z - to.z));
        a.nav_tail = tail > 0.6f;
        // (THE STATION, 2026-12-26: a path that ends far off - he stands in a pocket between a bench and its table, cut off from the
        //  rest of the mesh - is no path: "the last steps straight" led clean through the shelves and the counter. By the site's nodes then.)
        if (!a.zone && tail > 3.0f && !nav->raycast_walkable(pts.back(), to)) { ++nav_n.no_way; t.step = 9; graph_from_here(a); return false; }
        if (a.nav_tail) pts.push_back(to);
        a.nav_pts = std::move(pts); a.nav_i = 1; a.nav_stuck = 0.0f; a.nav_best = 1e9f;
        t.step = 2;
    }
    // walking: along the corners as a curve (npc/walk_path.h), with the walker's own steering (walk_toward: round people and cars)
    if (a.nav_i >= a.nav_pts.size()) { a.nav_pts.clear(); a.at_node = -1; a.tasks.pop_back(); drop_plan(a); return true; }
    const bool last = a.nav_i + 1u >= a.nav_pts.size();
    if (!a.wp_on) {
        std::vector<glm::vec3> c(a.nav_pts.begin() + a.nav_i, a.nav_pts.end());
        // (the mesh's height is the floor's; the walker's is the site's - path_height below puts his feet on the floor)
        for (glm::vec3& q : c) q.y = a.pos.y + glm::clamp(q.y - a.pos.y, -0.5f, 0.5f);
        plan_walk(a, c, 1);
    }
    const float y_was = a.pos.y;
    if (!follow_plan(a, dt)) {     // (passes the corners - nav_i -, pops the task at the end, asks a new way when held up: t.step 0)
        ++a.nav_i;                 // (no curve to be made of it - he stands on that corner: the next)
        if (a.nav_i >= a.nav_pts.size()) { a.nav_pts.clear(); a.at_node = -1; a.tasks.pop_back(); }
    }
    // THE FEET ON THE FLOOR AS IT IS (npc/foot_height.h path_height): the path's height says which level; his own is what
    // lies under him where he is now - after his steering and the crowd's moved him. Not on the last bit off the mesh.
    static const bool no_floor = std::getenv("VIBE_NO_PATH_FLOOR") != nullptr;      // (as before 2026-12-10, to compare)
    if (ground_h && !no_floor && !(last && a.nav_tail))
        feet_on_path(a, y_was);
    return true;
}

// Who walks by the navmesh, his feet: on what lies under him on the path's level (foot_height.h path_height) - and out of a floor that was
// not there yet when he was put on the ground under it (out_of_floor: looked for eight times less often, each in his turn).
void World::Impl::feet_on_path(Agent& a, float y_was) const {
    a.pos.y = path_height(a.pos.y, stop_floor(glm::vec2(a.pos.x, a.pos.z), ground_h(a.pos.x, a.pos.z)), floor_top ? floor_top(a.pos) : kNoSolid, y_was);
    if (floor_top && (steps + int(&a - agents.data())) % 8 == 0)
        a.pos.y = out_of_floor(a.pos.y, [&](float dx, float dz) { return floor_top(a.pos + glm::vec3(dx, kSunkMost + 0.05f - kFootProbeUp, dz)); });
}
}  // namespace vibe::npc

namespace vibe::npc {
// HIS WAY AS A CURVE (2026-12-11; npc/walk_path.h - what and why; docs/ARCHITECTURE.md "Navigation", "Turning corners").
// THE PLAN covers the Go* tasks at the back of his list: the current one's corners (`first`; a GoPoint: its point), then
// each GoPoint that follows. What comes after them says how it ends: a seat, a spot, an act (a car door) - a stop, facing
// the way the task faces; another GoNode or nothing - a GoPoint's end a stop, a node's not (he walks on to his next way).
void World::Impl::plan_walk(Agent& a, const std::vector<glm::vec3>& first, uint8_t first_kind) {
    const auto t0 = std::chrono::steady_clock::now();
    drop_plan(a);
    if (a.tasks.empty()) return;
    std::vector<glm::vec3> c; c.reserve(first.size() + 4);
    c.push_back(a.pos);
    a.wp_marks.clear();
    size_t j = a.tasks.size() - 1;
    const Task& cur = a.tasks[j];
    if (cur.type == GoNode) {
        for (size_t i = 0; i < first.size(); ++i) { c.push_back(first[i]); a.wp_marks.push_back({ 0.0f, first_kind }); }
        if (first.empty()) return;
    } else if (cur.type == GoPoint) { c.push_back(cur.p); a.wp_marks.push_back({ 0.0f, 2 }); }
    else return;
    TaskType last = cur.type;
    while (j-- > 0 && a.tasks[j].type == GoPoint) { c.push_back(a.tasks[j].p); a.wp_marks.push_back({ 0.0f, 2 }); last = GoPoint; }
    const Task* after = (j < a.tasks.size()) ? &a.tasks[j] : nullptr;          // (j wrapped round: nothing after)
    walkpath::Params P;
    // (EVERYBODY HIS OWN LINE, pace and corners: npc/own_line.h. VIBE_ONE_LINE=1: all on one line, as before 2026-12-26)
    static const bool one_line = std::getenv("VIBE_ONE_LINE") != nullptr;
    const uint32_t me = uint32_t(&a - agents.data());
    P.v_cruise = kWalk * kPace[a.look % 8] * (one_line ? 1.0f : walkpath::pace_of(me));
    if (!one_line) P.wide = walkpath::corner_of(me);
    P.brisk = walkpath::brisk_of(me);
    P.v_start = a.walk_v;
    P.stop_end = after ? (after->type != GoNode) : (last == GoPoint);
    P.shift = first_kind == 1 ? 1.0f : 0.5f;       // (a navmesh's corner is the inside of the bend; a graph's node lies in the open)
    a.wp_face = (after && (after->type == Sit || after->type == Stand || after->type == DoAct)) ? walkpath::dir_of_yaw(after->yaw) : glm::vec2(0.0f);
    a.wp_near = last == GoPoint ? (P.stop_end ? 0.1f : 0.3f) : (first_kind == 1 ? 0.3f : 0.4f);
    walkpath::Walkable ok;
    if (nav) ok = [this](glm::vec3 p, glm::vec3 q) { return nav->raycast_walkable(p, q); };
    walkpath::build(a.wp, c, P, ok);
    if (!a.wp.valid()) { drop_plan(a); return; }
    if (nav && !one_line && nav->meshed(a.pos) && nav->meshed(a.wp.pts.back().p)) {
        // (a party that walks together: a place each beside the others)
        int row = -1;
        if (a.civic.leader >= 0) { row = 0; for (size_t i = 0; i < size_t(me); ++i) row += agents[i].kind == Kind::Person && agents[i].civic.leader == a.civic.leader; }
        walkpath::apply(a.wp, walkpath::own_line(row >= 0 ? uint32_t(a.civic.leader) : me, uint32_t(std::max(clock, 0.0f) / 300.0f), row), ok,
                        [&](glm::vec3 p) { return crossings && crossings->on_road(p) ? 0.5f : 2.0f; });
    }
    for (size_t i = 0; i < a.wp_marks.size(); ++i) a.wp_marks[i].s = a.wp.corner_s[i + 1];
    a.wp_on = true; a.wp_s = 0.0f; a.wp_best = 0.0f; a.wp_still = 0.0f; a.wp_mi = 0;
    ++walk_plans;
    walk_ns += double(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
}

void World::Impl::drop_plan(Agent& a) {
    a.pass_time=0.f;
    a.wp_on = false; a.wp.pts.clear(); a.wp.len = 0.0f; a.wp_marks.clear(); a.wp_mi = 0; a.wp_s = 0.0f; a.wp_still = 0.0f; a.wp_best = 0.0f;
}

// One mark of the plan passed: a graph node (kind 0), a navmesh corner (1), a GoPoint's end (2). False: his list is not what
// the plan was made for (it is dropped and made again).
bool World::Impl::pass_mark(Agent& a, uint8_t kind) {
    if (a.tasks.empty()) return false;
    Task& t = a.tasks.back();
    switch (kind) {
    case 0:
        if (t.type != GoNode || a.route.empty()) return false;
        a.at_node = a.route.back(); a.route.pop_back();
        if (a.route.empty()) a.tasks.pop_back();
        return true;
    case 1:
        if (t.type != GoNode || a.nav_pts.empty()) return false;
        ++a.nav_i; a.nav_best = 1e9f; a.nav_stuck = 0.0f;
        if (a.nav_i >= a.nav_pts.size()) { a.nav_pts.clear(); a.at_node = -1; a.tasks.pop_back(); }
        return true;
    default:
        if (t.type != GoPoint) return false;
        a.tasks.pop_back();
        return true;
    }
}

bool World::Impl::car_on(const Agent& a, glm::vec2 p) const {      // (within 2.5 m of a car's outline)
    for (const uint32_t i : cars_now) {
        const Agent& o = agents[i];
        if (int(i) == a.car) continue;
        if (std::abs(o.pos.x - p.x) > 5.5f || std::abs(o.pos.z - p.y) > 5.5f) continue;
        glm::vec2 n;
        if (car_gap(o, p, n) < 2.5f) return true;
    }
    return false;
}

bool World::Impl::follow_plan(Agent& a, float dt) {
    static const bool kOld = std::getenv("VIBE_OLD_TURNS") != nullptr;      // VIBE_OLD_TURNS=1: walkers go corner to corner and turn as before 2026-12-11 (to compare)
    if (kOld) { drop_plan(a); return false; }
    if (!a.wp_on) return false;
    const auto t0 = std::chrono::steady_clock::now();
    a.wp_used = true;
    a.wp_s = walkpath::project(a.wp, glm::vec2(a.pos.x, a.pos.z), a.wp_s);
    // (the marks passed on the way - not the last: that one is arriving)
    while (a.wp_mi + 1 < a.wp_marks.size() && a.wp_s >= a.wp_marks[a.wp_mi].s - 0.25f) {
        if (!pass_mark(a, a.wp_marks[a.wp_mi].kind)) { drop_plan(a); return true; }
        ++a.wp_mi;
    }
    float v_here = 0.0f, v_on = 0.0f;
    walkpath::at(a.wp, a.wp_s, nullptr, &v_here);
    walkpath::at(a.wp, std::min(a.wp_s + 0.4f, a.wp.len), nullptr, &v_on);
    const float v_plan = std::max({ v_here, v_on, 0.25f });
    const float L = walkpath::lookahead(std::max(v_here, 0.3f));
    // (the point he steers at: L ahead. With a car close by - standing on his way, waiting for him - the next corner of his
    //  way, as before 2026-12-11: steer_clear then takes him round the car's side toward where his way goes on; a point a
    //  metre ahead beside the car pulled him back into its push and he edged round it at a crawl while it waited for him)
    float s_aim = a.wp_s + L;
    if (a.crowd && a.pass_time>0.f && s_aim<a.wp.len) {
        const float mark=a.wp_mi<a.wp_marks.size() ? a.wp_marks[a.wp_mi].s : a.wp.len;
        const float reach=walkpath::passing_target(a.wp,a.wp_s,s_aim,mark,a.pass_time);
        if (reach>s_aim && (!nav || nav->raycast_walkable(a.pos,walkpath::at(a.wp,reach))))
            s_aim=reach;
    }
    if (car_on(a, glm::vec2(a.pos.x, a.pos.z)) && a.wp_mi < a.wp_marks.size()) s_aim = std::max(s_aim, a.wp_marks[a.wp_mi].s);
    // A longer steering target alone must not trigger early arrival.
    const bool end = a.wp.len-a.wp_s<=L || (s_aim>=a.wp.len && !(a.crowd && a.pass_time>0.f));
    const glm::vec3 target = s_aim>=a.wp.len ? a.wp.pts.back().p : walkpath::at(a.wp, s_aim);
    bool arrived = false;
    // (OFF THE MESH - his curve rounds a corner a hand's breadth outside it, a chair stands off it - there is no edge left that
    //  would stop a step aside: there he keeps to his curve, no further from it than he was. The station's shop, 2026-12-26:
    //  people who made way for each other at a shelf's end brushed through it.)
    const auto off_curve = [&](glm::vec3& on) {
        on = walkpath::at(a.wp, walkpath::project(a.wp, glm::vec2(a.pos.x, a.pos.z), a.wp_s));
        return glm::length(glm::vec2(a.pos.x - on.x, a.pos.z - on.z));
    };
    glm::vec3 on_curve;
    const bool leash = nav && !a.zone && a.crowd;
    const float off_was = leash ? off_curve(on_curve) : 0.0f;
    // (BESIDE HIS CURVE - he made way for somebody - the straight line to that point may lead through a shelf's corner: then he makes for a
    //  nearer one, round it as his curve goes. One shopper in eighty crowds walked through the corner, 2026-12-27)
    glm::vec3 to = target; bool nearer = false;
    if (leash && off_was > 0.15f && nav->raycast_walkable(a.pos, a.pos))
        for (float on = std::min(s_aim, a.wp.len) - a.wp_s; on > 0.1f && !nav->raycast_walkable(a.pos, to); nearer = true) to = walkpath::at(a.wp, a.wp_s + (on *= 0.6f));
    // (... and none of it in reach, further off it than a corner's rounding: it lies behind a shelf - pushed into the next aisle, one walked through
    //  the counter back to it. He finds a new way from where he is)
    if (nearer && off_was > 0.6f && !nav->raycast_walkable(a.pos, to) && !a.tasks.empty() && a.tasks.back().type == GoNode && !a.nav_pts.empty()) {
        a.tasks.back().step = 0; a.nav_pts.clear(); drop_plan(a);
        return true;
    }
    const bool stops = end && !nearer;
    walk_toward(a, to, dt, arrived, stops ? a.wp_near : -1.0f, 0.0f, stops ? 1e9f : v_plan);
    if (leash && !nav->raycast_walkable(a.pos, a.pos)) {
        const float off = off_curve(on_curve), most = std::max(0.08f, off_was);
        if (off > most) { a.pos.x = on_curve.x + (a.pos.x - on_curve.x) * most / off; a.pos.z = on_curve.z + (a.pos.z - on_curve.z) * most / off; }
    }
    // (held up - somebody stands on his way, a car parked over it: four seconds without getting on along it)
    // (half a metre on along it within four seconds - a crawl round a car that stands on his way and waits for him is no
    //  progress: the car waits, he edges round it, for ever)
    if (a.wp_s > a.wp_best + 0.5f) { a.wp_best = a.wp_s; a.wp_still = 0.0f; } else if (!end) a.wp_still += std::min(dt, 0.2f);
    if (arrived) {
        while (a.wp_mi < a.wp_marks.size()) { if (!pass_mark(a, a.wp_marks[a.wp_mi].kind)) break; ++a.wp_mi; }
        drop_plan(a);
    } else if (a.wp_still > 4.0f && !a.tasks.empty()) {
        Task& t = a.tasks.back();
        if (t.type == GoNode && !a.nav_pts.empty()) { t.step = 0; a.nav_pts.clear(); }      // (a new way from here)
        else if (nav && !a.zone && t.type == GoNode && !a.route.empty()) { t.step = 0; a.route.clear(); }      // (by the site's nodes: the mesh is asked again - the next node but one may lie behind a shelf)
        else if (a.wp_mi < a.wp_marks.size()) pass_mark(a, a.wp_marks[a.wp_mi].kind);      // (as near as it gets: on to the next)
        drop_plan(a);
    }
    walk_ns += double(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
    ++walk_calls;
    return true;
}

// What lies ahead of walker i (npc/walk_ahead.h), after his step: the six samples and the stop; a slot cleared once when he
// has no plan.
void World::Impl::publish_ahead(size_t i) {
    if (i >= size_t(kMaxAgents)) return;
    if (ahead_set.size() < agents.size()) ahead_set.resize(agents.size(), 0);
    const Agent& a = agents[i];
    if (!a.wp_on || a.hidden || a.gone > 0.0f) {
        if (ahead_set[i]) { ahead_slots[i].clear(); ahead_set[i] = 0; }
        return;
    }
    const auto t0 = std::chrono::steady_clock::now();
    WalkAhead wa; WalkStop st;
    const glm::vec2 here(a.pos.x, a.pos.z);
    walkpath::ahead(a.wp, walkpath::project(a.wp, here, a.wp_s), a.walk_v, a.wp_face, wa, st, &here);
    if (a.crowd && a.pass_time>0.f)
        walkpath::passing_ahead(wa,st,here,{std::sin(a.yaw),-std::cos(a.yaw)},a.walk_v,a.pass_time);
    st.step = uint32_t(steps);
    ahead_slots[i].write(wa, st);
    ahead_set[i] = 1;
    walk_ns += double(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
}
}  // namespace vibe::npc

namespace vibe::npc {
// CROWD AVOIDANCE (2026-12-10, navigation round 2; npc/avoid.h). THE BUDGET: the kCrowdAgents people nearest to a player
// (on foot, not sitting, not in a car) pick their velocity among the people round them; everybody else keeps the simple
// push of steer_clear. Picked again every kCrowdEvery steps; nobody when no player is given (the tests' worlds).
namespace { constexpr size_t kCrowdAgents = 64; constexpr int kCrowdEvery = 3; constexpr float kCrowdReach = 120.0f; }

void World::Impl::crowd_pick() {
    if (steps % kCrowdEvery != 0) return;
    std::array<std::pair<float,int>,kMaxAgents> candidates;
    int count=0;
    for (size_t i=0;i<agents.size();++i) {
        Agent& a=agents[i];
        const bool retained=a.crowd;
        a.crowd=false;
        if (a.kind!=Kind::Person || a.hidden || a.gone>0.f || a.asleep || a.regional ||
            a.pose==Pose::Sit || a.act!=0) continue;
        const bool moving=a.wp_on || a.walk_v>.01f || a.pose==Pose::Walk || a.pose==Pose::Run ||
            (a.role==Hiker && a.hk_on && a.hk_wait<=0.f) ||
            !a.route.empty() || (!a.tasks.empty() && (a.tasks.back().type==GoPoint || a.tasks.back().type==GoNode));
        if (!moving) continue;
        // The observers include drivers and passengers. Rank by view and
        // distance, with hysteresis at the edge of the detailed set.
        float d=brain.distance(a.pos);
        if (eyes.empty()) for (glm::vec3 e:walkers)
            d=std::min(d,glm::distance(glm::vec2(e.x,e.z),glm::vec2(a.pos.x,a.pos.z)));
        if (d<kCrowdReach) candidates[count++]={d-(retained?3.f:0.f),int(i)};
    }
    crowd_n=std::min(count,int(kCrowdAgents));
    if (count>crowd_n) std::nth_element(candidates.begin(),candidates.begin()+crowd_n,candidates.begin()+count);
    for (int k=0;k<crowd_n;++k) agents[candidates[k].second].crowd=true;
}

glm::vec2 World::Impl::crowd_avoid(Agent& a, glm::vec2 v_des, float v_max) {
    const auto t0 = std::chrono::steady_clock::now();
    WalkNeighbours near_people;
    const glm::vec2 p(a.pos.x, a.pos.z);
    for (int id : nearby(a.pos)) {
        const Agent& o=agents[id];
        if (&o == &a || o.kind != Kind::Person || o.hidden || o.gone > 0.0f) continue;
        near_people.add(a.pos,o.pos,{},o.pose==Pose::Sit ? (a.squeeze>0.f ? .05f : .30f) : apart(a, o, 2.f*kBody) - kBody,id);      // (his way goes round the seat itself: a squeeze only passes the sitter closer)
    }
    for (size_t i=0;i<walkers.size();++i)
        near_people.player(a.pos,walkers[i],walker_motion[i].velocity,walker_motion[i].id);
    // Resolve headings only for the NPCs that made the nearest ten.
    auto* nb=near_people.items;
    const int n=near_people.count;
    for (int i=0;i<n;++i) {
        if (nb[i].player()) continue;
        const auto& o=agents[nb[i].id];
        if (o.pose==Pose::Walk || o.pose==Pose::Run)
            nb[i].v=glm::vec2(std::sin(o.yaw),-std::cos(o.yaw))*o.speed;
    }
    const glm::vec2 v_cur = glm::vec2(std::sin(a.yaw), -std::cos(a.yaw)) * a.walk_v;
    const bool casual=a.squeeze<=0.f && a.mood==Mood::Calm && !a.taken && a.act==0 && (v_max<2.6f || jogs(a));      // (faster is fear or a hurry - but a jogger runs at ease)
    if (casual) {
        const auto style=social::traits(uint32_t(a.resident>=0?a.resident:int(&a-agents.data())),a.look);
        float pace=social::decide(a.mind,style,clock,p,v_des,nb,n);
        // Keep compatible parties together in open space. At a bottleneck
        // the avoidance solver takes priority and the group can split.
        if (a.civic.leader>=0 && n<=4 && pace>.35f && glm::length(v_des)>.35f) {
            const auto dir=glm::normalize(v_des);
            for (int j=0;j<n;++j) {
                const auto& o=nb[j];
                if (o.id<0 || size_t(o.id)>=agents.size() || agents[o.id].civic.leader!=a.civic.leader ||
                    glm::dot(dir,o.v)<.45f || std::abs(glm::dot(glm::vec2(-dir.y,dir.x),o.v))>.38f) continue;
                const float gap=glm::dot(dir,o.p-p);
                if (gap<-.7f && gap> -3.f) pace*=.86f;
                else if (gap>.7f && gap<3.f && std::abs(glm::dot(glm::vec2(-dir.y,dir.x),o.p-p))>.8f)
                    pace=std::min(v_max,pace*1.08f);
                break;
            }
        }
        v_des*=pace/std::max(.01f,glm::length(v_des));
    }
    AvoidParams preference;
    if (casual) preference.preferred_side=a.mind.pass_side;
    glm::vec2 v = avoid_velocity(p, v_cur, v_des, kBody, v_max, nb, n, preference);
    // The chosen path may be clear while the body still faces a person.
    // Slow the target pace during the turn, keeping enough motion to pass.
    if (casual && a.mind.cue.intent == social::Intent::Pass && a.civic.resident &&
        a.walk_v > .4f && glm::dot(v_cur, v) < .9f*a.walk_v*glm::length(v)) {
        const float safe = stride_limit(p, v_cur/a.walk_v, a.walk_v, kBody, nb, n);
        const float speed = glm::length(v);
        if (safe < a.walk_v && speed > .35f)
            v *= std::min(1.f, std::max(.35f, safe)/speed);
    }
    // A clear gap between people can still lead into a wall. Retry once
    // on the other side, then yield. No mesh checks for unobstructed paths.
    if (((nav && a.wp_on) || a.role==Hiker) && glm::distance(v,v_des)>.1f) {
        const auto open = [&](glm::vec2 d) {
            if (glm::length(d)<.05f) return true;
            const auto end=p+d*std::min(.55f,.85f/glm::length(d));
            if (a.role==Hiker)
                return (!ground_ok || ground_ok(end.x,end.y)) &&
                    std::none_of(no_walk.begin(),no_walk.end(),[&](const NoWalk& b){return b.crosses(p,end);});
            return nav->raycast_walkable(a.pos,{end.x,a.pos.y,end.y});
        };
        if (!open(v) || (a.squeeze>0.f && glm::length(v)<.05f)) {
            a.mind.pass_side=0;
            AvoidParams retry;
            retry.blocked_side=glm::dot(v,glm::vec2(-v_des.y,v_des.x))>0.f ? 1 : -1;
            v=avoid_velocity(p,v_cur,v_des,kBody,v_max,nb,n,retry);
            // (a squeeze: straight on, slowly, a shoulder turned - or two in an aisle wait for each other for ever)
            // (who got up from a chair stands off the mesh, where no way is "open": he may walk back on to it)
            // ("stand still" is open too, so it is asked for by itself: beside a taken stool the solver said it for ever)
            if (!open(v) || (a.squeeze>0.f && glm::length(v)<.05f)) v = a.squeeze>0.f && (open(v_des) || (a.tight>4.f && !nav->raycast_walkable(a.pos,a.pos))) ? v_des*.45f : glm::vec2(0.f);
        }
    }
    if (casual) {
        if (a.mind.cue.intent==social::Intent::Pass) {
            const float lateral=glm::dot(v,glm::vec2(-v_des.y,v_des.x));
            if (std::abs(lateral)>.08f) {
                a.mind.pass_side=lateral>0.f ? 1 : -1;
                a.mind.pass_peer=a.mind.cue.peer;
                a.mind.pass_until=clock+.55f;
            }
        }
        if (glm::length(v)<.05f && n) a.mind.cue.intent=social::Intent::Wait;
        else if (a.mind.cue.intent==social::Intent::Travel && glm::distance(v,v_des)>.1f)
            a.mind.cue.intent=social::Intent::Pass;
    }
    crowd_ns += double(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
    ++crowd_calls;
    return v;
}
}  // namespace vibe::npc
