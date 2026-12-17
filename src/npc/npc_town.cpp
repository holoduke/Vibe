#include "npc/npc_impl.h"
#include <chrono>
#include <sstream>
#include <cstdio>
#include <filesystem>
#include <iterator>

namespace vibe::npc {
using town::Event;
using town::Reaction;

void World::configure_town(std::string path,town::Parallel parallel,int residents) {
    d_->town_file=std::move(path);
    d_->population.parallel=std::move(parallel);
    d_->residents=residents;

}
void World::set_cold(float cold) { d_->population.cold=std::clamp(cold,0.f,1.f); }
void World::set_street_conditions(float puddles,const std::vector<glm::vec3>& works) {
    d_->puddles=std::clamp(puddles,0.f,1.f);
    d_->work_sites.assign(works.begin(),works.begin()+std::min<size_t>(16,works.size()));
}
const town::Windows& World::windows() const { return d_->population.windows; }
void World::sample_frame(float dt) {
    if (d_->is_replica) return;
    auto& p=d_->population;
    p.budget.sample(dt,p.stats.active);
    auto& config=d_->brain.config();
    config.full_background=96-16*p.budget.tier;
    config.medium_budget=96-12*p.budget.tier;
    config.far_budget=24-4*p.budget.tier;
}
town::Stats World::town_stats() const { return d_->population.stats; }

namespace {
bool write_town(const std::string& path,const std::string& data) {
    const auto temp=path+".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    out.write(data.data(),std::streamsize(data.size()));
    out.close();
    if (!out) return false;
    std::error_code ec;
    std::filesystem::rename(temp,path,ec);
    return !ec;
}
bool leisure(const Agent& a) {
    return a.role==Visitor || a.role==Floater || a.role==Shopper ||
           a.role==Local || a.role==GalleryGuest || a.role==Spotter;
}
bool available(const Agent& a) {
    return a.kind==Kind::Person && !a.indoors && !a.hidden && !a.regional && !a.asleep && a.gone<=0 &&
        !a.act && a.mood==Mood::Calm && !a.taken && !a.fight && !a.fight_back &&
        !a.aside && leisure(a) && a.resident>=0;
}
}

void World::Impl::town_save(bool wait) {
    if (town_write.valid()) {
        if (!wait && town_write.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        try { population.stats.save_error=!town_write.get(); } catch (...) { population.stats.save_error=true; }
        if (population.stats.save_error) population.dirty=true;
    }
    if (!population.dirty || town_file.empty() || is_replica || (!wait && clock<save_after)) return;
    save_after=clock+60.f;
    try {
        if (wait) population.stats.save_error=!write_town(town_file,population.encode());
        else {
            // Snapshot only persistent data on the simulation thread. Numeric
            // formatting of a large town belongs on the save worker.
            town::Population snapshot;
            snapshot.seed=population.seed; snapshot.history=population.history;
            snapshot.minute=population.minute; snapshot.lastHour=population.lastHour;
            snapshot.shops=population.shops; snapshot.community=population.community;
            town_write=std::async(std::launch::async,[path=town_file,state=std::move(snapshot)] {
                return write_town(path,state.encode());
            });
        }
        population.dirty=wait && population.stats.save_error;
    } catch (...) { population.stats.save_error=true; }
}

void World::Impl::town_begin(uint32_t seed, const std::string& shoreNav) {
    town_save(true);
    companion={}; profile_check=0; profile_text.clear();
    town::Housing housing;
    if (!residents && shoreZone>0 && shoreZone<=int(zones.size())) {
        housing=town::read_housing(std::filesystem::path(shoreNav).parent_path().string());
        housing.shoreZone=shoreZone;
    }
    population.init(seed,residents ? residents : housing.target(),int(zones.size())+1);
    population.housing=std::move(housing);
    population.tower=!residents || (residential_tower && population.stats.population>=2048);
    if (population.tower) population.stats.residentsHome=town::kFlats;
    event_cursor=0; reunion_pending=false;
    save_after=clock+60.f;
    population.director.until=clock+8.f;
    if (town_file.empty()) return;
    std::ifstream in(town_file,std::ios::binary|std::ios::ate);
    if (!in) {
        std::error_code ec;
        if (std::filesystem::exists(town_file,ec) || ec) {
            population.stats.save_error=true;
            town_file.clear();
        }
        return;
    }
    const auto length=in.tellg();
    if (length>=0 && length<32000000) {
        in.seekg(0);
        const std::string data{std::istreambuf_iterator<char>(in),{}};
        if (!residents) {
            // Keep historical IDs in legacy saves without assigning excess
            // households to invented buildings or simulating absent people.
            std::istringstream header(data);
            int n; uint32_t world; std::string version;
            if (header>>version>>world>>n && world==seed && n>=kMaxAgents && n<=100000)
                population.history.resize(n);
        }
        const bool restored=population.restore(data);
        if (population.history.size()<size_t(population.stats.population)) {
            // Newcomers arrive now. Do not charge decades of back rent,
            // simulate retroactive meals or replay historical encounters.
            town::History newcomer;
            newcomer.life.through=population.minute;
            population.history.resize(population.stats.population,newcomer);
            population.dirty=restored;
        }
        if (restored) {
            // An archived issuer cannot be visited. Release the single quest
            // slot and retain the bond, so another resident can ask for help.
            auto& social=population.community;
            if (social.issuer>population.stats.population) {
                social.issuer=social.first=social.goal=0;
                population.dirty=true;
            }
            return;
        }
    }
    // Never replace an unreadable save or a different world's history.
    population.stats.save_error=true;
    town_file.clear();
}

void World::Impl::town_bind(Agent& a) {
    const int slot=int(&a-agents.data());
    a.resident=slot;
    // Each visitor slot has a disjoint pool. Only change identity while
    // the site is asleep, never while a player can watch the transition.
    if (a.zone && leisure(a) && !population.history.empty()) {
        const auto& party=population.parties[slot];
        const int last=party.last<0 ? slot : party.last;
        const int count=a.zone==shoreZone && a.role==Local ? 1 : 1+(population.stats.population-1-last)/kMaxAgents;
        const int shift=int(std::clamp(hours,0.f,24.f)/4.f);
        float best=-1e9f;
        for (int j=0;j<count;++j) {
            // Reserve one complete cohort for the commuter fleet.
            if (population.tower && j==1) continue;
            const int id=slot+j*kMaxAgents;
            const int head=population.household(id);
            const auto key=population.key(head);
            const auto day=population.day(head,hours,fair);
            const auto& h=population.history[head];
            const float score=(day.routine!=town::Routine::Home ? 1.f:0.f)+
                .35f*(population.destination(id,day.routine)==a.zone)+
                .12f*(h.meetings>0)+
                .001f*float(town::hash(key+shift)%400);
            if (score>best) { best=score; a.resident=id; }
        }
    }
    if (population.minute>=0 && a.resident>=0 && a.resident<population.stats.population)
        population.settle(a.resident,population.minute);
    a.civic={}; a.civic.resident=uint32_t(a.resident+1);
    a.service=-1; a.server_id=-1;
    a.bump_at=-100.f; a.bump_peer=-1;
    a.mind={}; a.street_caution=0; a.audit={};
    a.social_start=a.social_until=a.social_cool=a.recognition=0;
    a.queue_since=-1; a.queue_rank=0;
}

int World::Impl::serving_clerk(const Place& queue) const {
    if (queue.counter<0 || size_t(queue.counter)>=spots.size()) return -1;
    const auto& desk=spots[queue.counter];
    if (desk.user<0 || size_t(desk.user)>=agents.size()) return -1;
    const auto& b=agents[desk.user];
    if (b.role!=Clerk || b.hidden || b.asleep || b.gone>0 || b.mood!=Mood::Calm ||
        b.pose!=Pose::Stand || b.spot!=queue.counter || glm::distance(b.pos,desk.p)>.55f) return -1;
    return desk.user;
}

void World::Impl::town_tick() {
    auto& pop=population;
    if (pop.history.empty()) return;
    if (!town_file.empty() && clock>=profile_check) {
        profile_check=clock+3.f;
        std::ifstream file("assets/residents.cfg",std::ios::binary|std::ios::ate);
        if (file && file.tellg()>=0 && file.tellg()<262144) {
            const auto length=file.tellg();
            file.seekg(0);
            std::string text{std::istreambuf_iterator<char>(file),{}};
            if (std::streamoff(text.size())==length && text!=profile_text) {
                std::istringstream input(text);
                if (!pop.community.configure(input)) std::fprintf(stderr,"Invalid assets/residents.cfg, keeping previous profiles\n");
                profile_text=std::move(text);
            }
        }
    }
    pop.advance(hours,fair);
    auto& stats=pop.stats;
    stats.overlaps=stats.jumps=stats.hovering=0;
    stats.anomalies=0; stats.commuters=0; stats.indoors=stats.residentsHome;
    stats.budget=pop.budget.searches();
    if (pop.tower) {
        std::array<bool,town::kFlats> occupied{};
        auto counts=pop.inside;
        if (pop.homes.empty()) for (int i=0;i<town::kFlats;++i)
            counts[i]=pop.routine[1024+i]==town::Routine::Home;
        for (size_t i=kMaxAgents+1;i<cur.size();i+=2) if (cur[i].civic.apartment) {
            ++stats.commuters;
            const int unit=int((i-kMaxAgents-1)/2);
            counts[unit]+=int(cur[i].civic.atHome);
            if (!pop.homes.empty()) counts[unit]-=pop.routine[kMaxAgents+unit]==town::Routine::Home;
        }
        // A person seen in the street cannot simultaneously light up
        // their apartment. The small materialised set overrides estimates.
        if (!pop.homes.empty()) for (const auto& a:agents) {
            if (a.kind!=Kind::Person || a.resident<0 || a.asleep || a.gone>0 ||
                (a.hidden && !(companion.riding && companion.id==a.resident+1))) continue;
            const int unit=pop.unit(a.resident);
            if (unit>=0 && pop.routine[a.resident]==town::Routine::Home && counts[unit]>0) --counts[unit];
        }
        stats.indoors=0;
        for (int i=0;i<town::kFlats;++i) {
            occupied[i]=counts[i]>0;
            stats.indoors+=counts[i];
        }
        stats.residentsHome=stats.indoors;
        pop.windows.update(hours,occupied,pop.seed);
        stats.lit=pop.windows.count;
    }
    if (pop.homes.empty()) stats.tenants=(pop.tower?town::kFlats:0)+stats.commuters;
    stats.closed=stats.audience=0;
    for (const auto& entry:zone_shoppers) stats.closed+=!pop.shops[entry.first].stock;
    stats.sales=stats.stock=stats.misses=0;
    for (const auto& shop:pop.shops) {
        stats.sales+=std::min(shop.sales,1000000000-stats.sales);
        stats.misses+=std::min(shop.missed,1000000000-stats.misses);
        stats.stock+=shop.stock;
    }
    const auto& bc=brain.counts();
    stats.full=bc.level[0]; stats.medium=bc.level[1]; stats.distant=bc.level[2];
    stats.dormant=bc.dormant; stats.borrowed=bc.borrowed; stats.deferred=bc.deferred;
    pop.bus.read(event_cursor,[&](const town::Signal& signal) {
        pop.director.hear(signal);
        if (signal.what==town::Change::Reunion) reunion_pending=true;
    });
    auto& director=pop.director;
    director.pressure=std::min(1.f,(stats.chats*2+stats.queues+stats.pairs)/18.f);
    if (clock>=director.until) {
        int site=-1, alternative=-1; bool shopping=false;
        float altDistance=121.f;
        float best=1e9f;
        for (const auto& a:agents) if (available(a)) {
            const float d=brain.distance(a.pos);
            if (d>120.f) continue;
            if (a.zone!=director.lastZone && a.spot>=0 && size_t(a.spot)<spots.size() &&
                spots[a.spot].kind=="group" && !a.item && d<altDistance) {
                alternative=a.zone; altDistance=d;
            }
            const float score=d-(director.market==a.zone && clock<=director.expires?120.f:0.f)-.02f*std::min(500,pop.demand[a.zone])+
                (a.zone==director.lastZone?14.f:0.f);
            if (score<best) { best=score; site=a.zone; shopping=a.role==Shopper; }
        }
        director.route(alternative,clock);
        if (director.nextSite>=0 && director.nextSite==alternative && director.market<0) {
            site=alternative; shopping=false;
        }
        director.tick(clock,hours,fair,pop.cold,site,shopping,reunion_pending,pop.bus);
        if (director.phase==town::Phase::Invite) reunion_pending=false;
    }
    stats.festival=director.festival;
    stats.event=director.event; stats.phase=director.phase; stats.zone=director.zone;
    stats.remaining=std::max(0.f,director.until-clock);
    stats.active=stats.chats=stats.pairs=stats.queues=stats.friends=0;
    stats.groups=stats.stories=stats.checks=stats.skipped=0;
    const auto waiting=[&](const Agent& a) {
        return a.pose==Pose::Stand && a.spot>=0 && size_t(a.spot)<spots.size() &&
            spots[a.spot].kind=="queue";
    };
    for (auto& a:agents) {
        if (a.kind!=Kind::Person || a.resident<0) continue;
        if (a.indoors && !a.asleep && a.porch>=0 && a.gone<=0 && a.mood==Mood::Calm && !a.fight && !a.taken) {
            if (a.visiting>=0) {
                if (pop.minute>=a.visitEnd) {
                    a.hidden=a.indoors=false; a.visiting=-1; a.yaw+=3.14159265f;
                }
            } else if (pop.plan(a.resident,hours,fair,pop.cold).routine!=town::Routine::Home)
                zone_start(a);
            else if (a.hidden && (hours<7 || hours>=22)) rest_at_home(a);
        }
        if (!a.hidden && !a.asleep && a.gone<=0) {
            ++stats.active;
            const size_t slot=size_t(&a-agents.data());
            if ((a.pose==Pose::Walk || a.pose==Pose::Stand) && !a.act && a.car<0 &&
                brain.watched(a.pos,35.f)) {
                if (steps%5==int(slot%5)) {
                    const float floor=floor_top ? floor_top(a.pos) : a.pos.y;
                    a.audit.sample(unsigned(steps),a.pos.x,a.pos.y,a.pos.z,floor);
                    for (int j:nearby(a.pos)) {
                        if (j<=int(slot)) continue;
                        const Agent& b=agents[j];
                        if (b.kind==Kind::Person && !b.hidden && !b.asleep && b.gone<=0 && !b.act &&
                            b.pose!=Pose::Sit && glm::distance(a.pos,b.pos)<.38f) ++stats.overlaps;
                    }
                }
                stats.hovering+=a.audit.floating>=3;
                stats.jumps+=a.audit.jump;
            } else a.audit={};
            if (a.stall_t>3.f || (a.queue_since>=0 && clock-a.queue_since>45.f) ||
                !std::isfinite(a.pos.x+a.pos.y+a.pos.z)) ++stats.anomalies;
        }
        if (!available(a)) { a.audit={}; a.civic={}; a.service=-1; a.server_id=-1; a.social_until=0; a.bump_peer=-1; a.passing.peer=-1; a.queue_since=-1; continue; }
        auto& c=a.civic;
        c.resident=uint32_t(a.resident+1);
        const auto& party=pop.parties[&a-agents.data()];
        c.group=party.kind; c.leader=int16_t(party.leader);
        stats.groups+=party.leader==int(&a-agents.data());
        c.payment=0; c.performing=false; c.watching=false;
        if (a.pose!=Pose::Walk) c.stair=0;
        // Spread noncritical observations across five ticks. Near moving
        // traffic, standing water and active road crews shorten a stride.
        if (steps%5==int((&a-agents.data())%5)) {
            a.street_caution=0;
            if ((a.role==Local || a.role==Spotter || a.role==GalleryGuest) && brain.watched(a.pos,75.f)) {
                a.street_caution=puddles*.55f;
                for (const auto& site:work_sites) if (glm::distance(site,a.pos)<16.f) a.street_caution=1;
                for (int j:nearby(a.pos)) {
                    const auto& car=agents[j];
                    if (car.kind==Kind::Car && !car.hidden && std::abs(car.speed)>3.f &&
                        glm::distance(car.pos,a.pos)<5.f) { a.street_caution=1; break; }
                }
            }
        }
        c.apartment=pop.apartment(a.resident);
        c.home=pop.address(a.resident); c.job=pop.job(a.resident);
        c.arrival=-1;
        if (a.pose==Pose::Walk && a.speed>.15f) {
            const Place* goal=a.seat>=0 && size_t(a.seat)<seats.size()?&seats[a.seat]:
                a.spot>=0 && size_t(a.spot)<spots.size()?&spots[a.spot]:nullptr;
            if (goal && goal->user==int(&a-agents.data())) {
                const auto delta=goal->p-a.pos;
                const float dist=glm::length(delta);
                if (dist<1.6f && std::abs(delta.y)<.45f &&
                    delta.x*std::sin(a.yaw)-delta.z*std::cos(a.yaw)>.8f*dist) {
                    c.arrival=dist/a.speed;
                    c.heading=goal->yaw;
                }
            }
        }
        if (a.social_until<=clock) c.event=director.invites(a.zone)?director.event:Event::None;
        // The near field catches up immediately, even halfway through a
        // background sweep. A later visit from the sweep cannot pay twice.
        pop.settle(a.resident,pop.minute);
        const auto day=pop.day(a.resident,hours,fair);
        c.dining=day.routine==town::Routine::Lunch;
        if (c.dining && a.pose==Pose::Sit && a.seat>=0 && seats[a.seat].kind=="chair")
            pop.history[a.resident].life.table=pop.minute;
        c.energy=std::clamp(1.f-.45f*day.fatigue+.12f*day.mood,0.f,1.f);
        auto& h=pop.history[a.resident];
        c.feeling=std::clamp(h.feeling/8.f-.06f*h.life.stress,-1.f,1.f);
        c.gossip=h.news!=0;
        c.energy=std::clamp(c.energy+.12f*c.feeling-.25f*a.street_caution,.35f,1.f);
        c.reputation=h.standing;
        stats.friends+=h.meetings>=2;
        if (waiting(a)) {
            if (a.queue_since<0) {
                a.queue_since=clock;
                pop.bus.send({town::Change::Queue,uint32_t(a.resident),0,clock});
            }
        } else { a.queue_since=-1; a.service=-1; a.server_id=-1; }
    }
    // Read a common frame of neighbourhoods before any individual moves.
    // Cast the performance in stable slot order, independent of the
    // rotating budget for conversation searches.
    int performers=0;
    if (director.phase==town::Phase::Active && director.event==Event::Sunset) {
        for (auto& a:agents) {
            if (performers==4) break;
            if (!available(a) || a.zone!=director.zone || a.pose!=Pose::Stand || a.item ||
                a.social_until>clock || a.tasks.empty() || a.tasks.back().type!=Stand ||
                a.tasks.back().time<1.f || a.spot<0 || size_t(a.spot)>=spots.size() ||
                spots[a.spot].kind!="group" || !brain.watched(a.pos,65.f) ||
                (!director.festival && pop.key(a.resident)%3!=0)) continue;
            a.civic.performing=true;
            ++performers;
        }
    }
    for (size_t offset=0;offset<agents.size();++offset) {
        const size_t i=(offset+size_t(steps/10)*31)%agents.size();
        auto& a=agents[i];
        if (!available(a)) continue;
        auto& c=a.civic;
        const int peer=c.partner;
        const bool chatting=a.social_until>clock && peer>=0 && size_t(peer)<agents.size() &&
            agents[peer].civic.partner==int(i) && agents[peer].social_until>clock &&
            a.pose==Pose::Stand && agents[peer].pose==Pose::Stand &&
            glm::distance(a.pos,agents[peer].pos)<3.f;
        c.line=0;
        if (chatting) {
            c.phase=clock-a.social_start;
            const bool speaker=(int(c.phase/3.5f)%2==0)==(int(i)<peer);
            c.reaction=speaker?Reaction::Talk:Reaction::Listen;
            if (speaker && c.phase<7.f)
                c.line=uint8_t((c.story==town::Story::None ? 1+2*int(c.event) :
                    20+2*(int(c.story)-1))+(int(i)>peer));
            if (speaker && c.phase<7.f && c.topic) c.line=uint8_t(c.topic+(int(i)>peer));
            if (int(i)<peer && c.story!=town::Story::None) ++stats.stories;
            if (int(i)<peer) ++stats.chats;
            continue;
        }
        a.social_until=0; c.topic=0; c.story=town::Story::None; c.partner=-1; c.reaction=Reaction::None; c.phase=0;
        if (c.performing) {
            c.phase=48.f-stats.remaining;
            continue;
        }
        a.queue_rank=0;
        if (a.queue_since>=0) {
            ++stats.queues;
            c.reaction=Reaction::Queue;
            for (int j:nearby(a.pos)) {
                const auto& o=agents[j];
                if (o.queue_since<0 || o.zone!=a.zone || glm::distance(o.pos,a.pos)>4.f ||
                    glm::distance(spots[a.spot].aim,spots[o.spot].aim)>.4f) continue;
                if (o.queue_since<a.queue_since || (o.queue_since==a.queue_since && j<int(i))) ++a.queue_rank;
            }
            if (a.role==Shopper && !pop.shops[a.zone].stock) a.service=-2;
            if (a.role==Shopper && a.queue_rank==0 && a.service!=-2) {
                int clerk=serving_clerk(spots[a.spot]);
                if (clerk>=0 && (agents[clerk].civic.payment>0 ||
                    glm::distance(agents[clerk].pos,a.pos)>3.1f)) clerk=-1;
                if (clerk<0) { a.service=-1; a.server_id=-1; }
                else {
                    if (a.server_id!=clerk) { a.server_id=clerk; a.service=clock; }
                    const float elapsed=clock-a.service;
                    auto& b=agents[clerk];
                    c.payment=b.civic.payment=std::clamp(.01f+elapsed/2.5f,.01f,1.f);
                    c.partner=int16_t(clerk); b.civic.partner=int16_t(i);
                    if (elapsed>=2.5f) {
                        if (pop.buy(a.resident,a.zone,clock) && !a.item && !a.placed)
                            a.item=uint8_t(Item::Bag);
                        a.service=-2;
                    }
                }
            }
            continue;
        }
        // React to an actual close pass only. Never force a collision or
        // pause path following. Both sides use the same contact time.
        if (a.pose==Pose::Walk && clock-a.bump_at>25.f && clock-a.mind.updated<.3f &&
            std::abs(a.mind.cue.shoulder)>.7f && brain.watched(a.pos,18.f)) {
            for (int j:nearby(a.pos)) {
                if (int(i)==j) continue;
                auto& o=agents[j];
                if (!available(o) || o.pose!=Pose::Walk || clock-o.bump_at<=25.f) continue;
                if (!town::shoulder_contact(glm::distance(a.pos,o.pos),std::abs(a.pos.y-o.pos.y),
                                            std::cos(a.yaw-o.yaw),a.speed+o.speed)) continue;
                a.bump_at=o.bump_at=clock;
                a.bump_peer=j; o.bump_peer=int(i);
                pop.bus.send({town::Change::Bump,uint32_t(a.resident),uint32_t(o.resident),clock});
                break;
            }
        }
        if (clock-a.bump_at<1.6f && a.bump_peer>=0 && size_t(a.bump_peer)<agents.size() &&
            available(agents[a.bump_peer]) && agents[a.bump_peer].bump_peer==int(i)) {
            c.phase=clock-a.bump_at;
            c.partner=int16_t(a.bump_peer); c.reaction=Reaction::Bump;
            if (int(i)<a.bump_peer) { c.line=28; ++stats.stories; }
            continue;
        }
        if (a.pose==Pose::Walk && a.mind.cue.intent==social::Intent::Together &&
            clock-a.mind.updated<.35f && a.mind.cue.peer>=0) {
            c.reaction=Reaction::Pair; c.partner=a.mind.cue.peer; ++stats.pairs;
        }
        if (a.pose!=Pose::Stand || a.tasks.empty() || a.tasks.back().type!=Stand ||
            a.tasks.back().time<9.f || !brain.watched(a.pos,65.f)) continue;
        if (clock>=a.recognition && brain.watched(a.pos,2.8f)) {
            const bool crowded=brain.watched(a.pos,.58f);
            pop.reputation(a.resident,crowded?-1:1,clock);
            a.recognition=clock+55.f;
            c.reputation=pop.history[a.resident].standing;
        }
        if (a.recognition-clock>52.f && brain.watched(a.pos,4.f)) {
            // A personal encounter takes priority over hearsay and passing proximity.
            if (const auto bond=pop.community.bonds.find(int(c.resident));bond!=pop.community.bonds.end())
                c.reputation=int8_t(bond->second.trust);
            else if (auto local=pop.community.reputation.find(a.zone);local!=pop.community.reputation.end() && local->second)
                c.reputation=int8_t(local->second);
            c.reaction=Reaction::Greet;
            c.phase=clock+55.f-a.recognition;
            c.line=c.reputation<0?18:c.reputation>1?17:19;
            continue;
        }
        if (c.event!=Event::None) c.reaction=Reaction::Watch;
        if (clock<a.social_cool || steps%10!=int(i%10)) continue;
        // Rotate the scan origin below so a saturated block cannot starve the same residents.
        if (stats.checks>=stats.budget) { ++stats.skipped; continue; }
        ++stats.checks;
        int choice=-1;
        float best=3.5f;
        for (int j:nearby(a.pos)) {
            const Agent& o=agents[j];
            if (int(i)==j || o.civic.performing || !available(o) || o.zone!=a.zone || o.queue_since>=0 ||
                o.pose!=Pose::Stand || o.social_cool>clock || o.social_until>clock ||
                o.tasks.empty() || o.tasks.back().type!=Stand || o.tasks.back().time<9.f ||
                o.recognition-clock>52.f || std::abs(a.pos.y-o.pos.y)>.45f) continue;
            const float d=glm::distance(a.pos,o.pos);
            if (d<.8f || d>2.65f) continue;
            const auto& memory=pop.history[a.resident];
            const float rank=d-.1f*memory.affinity*(memory.contact==uint32_t(o.resident+1))-.75f*(memory.friend_id==uint32_t(o.resident+1))
                -.65f*(memory.life.companion==o.resident+1)-.4f*(pop.colleagues[a.resident]==o.resident)
                -1.5f*(memory.contact==uint32_t(o.resident+1))-.5f*(c.leader>=0 && c.leader==o.civic.leader);
            if (rank<best && (!nav || nav->raycast_walkable(a.pos,o.pos))) { choice=j; best=rank; }
        }
        if (choice<0) continue;
        auto& other=agents[choice];
        c.partner=int16_t(choice); other.civic.partner=int16_t(i);
        c.reaction=i<size_t(choice)?Reaction::Talk:Reaction::Listen;
        other.civic.reaction=i<size_t(choice)?Reaction::Listen:Reaction::Talk;
        a.social_start=other.social_start=clock;
        a.social_until=other.social_until=clock+7.5f;
        a.social_cool=other.social_cool=clock+30.f;
        const bool dispute=c.event==Event::Market && stats.queues>=2 &&
            pop.key(a.resident)%3==0 && c.home!=other.civic.home;
        c.story=other.civic.story=pop.encounter(a.resident,other.resident,dispute,clock);
        const auto& memory=pop.history[a.resident];
        c.topic=other.civic.topic=c.story!=town::Story::None ? 0 :
            director.festival && director.invites(a.zone) ? 33 :
            memory.news<0 ? 29 : memory.news>0 ? 31 :
            memory.meetings>=3 && memory.friend_id==uint32_t(other.resident+1) ? 35 : 0;
    }
    // Spend only spare conversation searches. Look for an acquaintance
    // approaching on this path, after queues, bumps and partners are known.
    const auto walking=[&](const Agent& a) {
        return a.pose==Pose::Walk && a.speed>.35f && a.car<0 && available(a) &&
            a.civic.reaction==Reaction::None && a.street_caution<.8f &&
            a.civic.arrival<0 && a.social_until<=clock;
    };
    const size_t lanes=(agents.size()+3)/4;
    for (size_t step=0; step<lanes && stats.checks<stats.budget; ++step) {
        const size_t i=4*((step+size_t(steps/4)*17)%lanes)+size_t(steps%4);
        if (i>=agents.size()) continue;
        auto& a=agents[i];
        if (!a.passing.ready(clock) || !walking(a) || !brain.watched(a.pos,32.f)) continue;
        ++stats.checks;
        const auto& h=pop.history[a.resident];
        for (int j:nearby(a.pos)) {
            auto& o=agents[j];
            if (j==int(i) || a.zone!=o.zone || !o.passing.ready(clock) || !walking(o)) continue;
            const auto& other=pop.history[o.resident];
            const bool known=h.friend_id==o.civic.resident || other.friend_id==a.civic.resident ||
                h.life.companion==o.resident+1 || pop.colleagues[a.resident]==o.resident ||
                (h.contact==o.civic.resident && h.affinity>0) ||
                (a.civic.home!=0 && a.civic.home==o.civic.home);
            // Occasional courtesy among strangers, stable for the pair
            // throughout a day so repeated scans cannot force a greeting.
            const uint32_t pair=pop.key(a.resident)^pop.key(o.resident)^uint32_t(pop.minute/1440);
            if (!known && pair%7!=0) continue;
            const auto d=o.pos-a.pos;
            if (!town::face_to_face(d.x,d.y,d.z,a.yaw,o.yaw) ||
                (nav && !nav->raycast_walkable(a.pos,o.pos))) continue;
            a.passing={j,clock};
            o.passing={int(i),clock+.24f+.04f*float(pair%4)};
            break;
        }
    }
    for (size_t i=0; i<agents.size(); ++i) {
        auto& a=agents[i];
        if (!a.passing.active(clock)) continue;
        const int j=a.passing.peer;
        if (size_t(j)>=agents.size() || agents[j].passing.peer!=int(i) ||
            !walking(a) || (!walking(agents[j]) && agents[j].civic.reaction!=Reaction::Greet)) {
            a.passing.peer=-1;
            continue;
        }
        const auto delta=agents[j].pos-a.pos;
        if (glm::dot(delta,delta)>36.f ||
            delta.x*std::sin(a.yaw)-delta.z*std::cos(a.yaw)<.1f) { a.passing.peer=-1; continue; }
        a.civic.partner=int16_t(j);
        a.civic.reaction=Reaction::Greet;
        a.civic.phase=clock-a.passing.start;
    }
    // A spectator can look up without abandoning a route, queue or conversation.
    int spectators=0;
    for (size_t i=0;i<agents.size() && spectators<8;++i) {
        const auto& speaker=agents[i];
        const auto& cue=speaker.civic;
        if (!cue.performing && !(cue.story==town::Story::Dispute && cue.reaction==Reaction::Talk)) continue;
        for (int j:nearby(speaker.pos)) {
            auto& guest=agents[j];
            if (spectators>=8 || !available(guest) || guest.zone!=speaker.zone || guest.pose!=Pose::Stand ||
                guest.civic.performing || guest.civic.watching || guest.queue_since>=0 ||
                guest.civic.partner>=0 || guest.civic.line || guest.social_until>clock) continue;
            const float distance=glm::distance(speaker.pos,guest.pos);
            if (distance<1.f || distance>5.5f || std::abs(speaker.pos.y-guest.pos.y)>.45f ||
                (nav && !nav->raycast_walkable(speaker.pos,guest.pos))) continue;
            guest.civic.watching=true; guest.civic.partner=int16_t(i);
            guest.civic.reaction=Reaction::Watch; ++spectators;
        }
    }
    stats.audience=spectators;
    stats.anomalies+=stats.jumps+stats.overlaps+stats.hovering;
    stats.signals=pop.bus.written;
    town_save(false);
}
}

namespace vibe::npc {
void World::local_player(glm::vec3 feet,bool seated,bool driving) {
    d_->local_feet=feet;
    d_->local_seated=seated;
    d_->local_driving=driving;
}

town::Contact World::contact(int slot,int resident) const {
    if (d_->is_replica || slot<0 || size_t(slot)>=d_->agents.size()) return {};
    auto& a=d_->agents[slot];
    auto& p=d_->population;
    if (!available(a) || resident!=a.resident+1 || size_t(a.resident)>=p.history.size()) return {};
    auto c=p.community.describe(resident,p.key(a.resident),a.zone,p.job(a.resident));
    const auto& life=p.history[a.resident].life;
    if (!p.homes.empty() && !p.employed(a.resident,p.minute/1440) && !p.community.custom.count(resident))
        c.person.job="Looking for work";
    if (a.porch>=0 && a.home_spot>=0) c.person.job="Greengrocer";
    if (life.arrears) c.topic="Rent is due again. I'm trying to keep enough aside for food.";
    else if (life.moves) c.topic="I found a more affordable apartment in the tower.";
    c.following=d_->companion.id==resident && d_->clock<d_->companion.until;
    if (p.director.zone==a.zone && p.director.phase==town::Phase::Active) {
        switch (p.director.event) {
        case Event::Market: c.topic="The market is open. Shall we see what's left?"; break;
        case Event::Shelter: c.topic="Everyone's trying to find shelter."; break;
        case Event::Sunset: c.topic="The sunset drew quite a crowd today."; break;
        default: c.topic="Have you seen the gathering nearby?"; break;
        }
    } else if (p.history[a.resident].news<0) c.topic="I've heard the shops are running out of supplies.";
    else if (p.history[a.resident].news>0) c.topic="Word is the shops have fresh stock.";
    else if (p.history[a.resident].feeling<0) c.topic="It's been a rough day. Thanks for asking.";
    if (c.topic.empty()) {
        const auto& l=p.history[a.resident].life;
        if (l.stress>=6) c.topic="I could use a quiet evening. It's been a long day.";
        else if (l.lastGathering>=0 && p.minute-l.lastGathering<150)
            c.topic="I just caught up with a friend. We really needed that.";
        else if (l.lastMeal>=0 && p.minute-l.lastMeal<90)
            c.topic=p.colleagues[a.resident]>=0 && l.lastMeal%1440>660 && l.lastMeal%1440<870 ?
                "I had lunch with someone from work." : "I've just eaten. How about a walk?";
    }
    return c;
}

bool World::interact(int slot,int resident,town::Interaction action) {
    auto c=contact(slot,resident);
    if (c.person.name.empty()) return false;
    auto& p=d_->population;
    auto& a=d_->agents[slot];
    if (d_->companion.riding) return false;
    if (!p.community.interact(resident,a.zone,p.district(a.resident),action,c)) return false;
    if (action==town::Interaction::Invite) {
        d_->companion={resident,d_->clock+300.f};
        d_->companion.slot=slot;
    }
    else if (c.following && (action==town::Interaction::Leave || action==town::Interaction::Reject)) d_->companion={};
    p.dirty=true;
    return true;
}

// Leave the pedestrian simulation while seated. Use the actual passenger
// transform each render frame so the passenger never lags behind the car.
int World::companion_slot(bool riding) const {
    const auto& f=d_->companion;
    if (f.slot<0 || size_t(f.slot)>=d_->agents.size() || f.riding!=riding || d_->is_replica) return -1;
    const auto& a=d_->agents[f.slot];
    if (!riding && (f.until<=d_->clock || !available(a) || a.talk_hold || a.pose==Pose::Sit || a.car>=0)) return -1;
    return a.resident+1==f.id ? f.slot : -1;
}

void World::companion_ride(const glm::mat4* seat,std::vector<View>& shown) {
    auto& w=*d_;
    auto& f=w.companion;
    if (f.slot<0 || size_t(f.slot)>=w.agents.size() || w.is_replica) return;
    auto& a=w.agents[f.slot];
    if (a.resident+1!=f.id) { f={}; return; }
    if (!seat || !w.local_driving) {
        if (!f.riding) return;
        f.riding=false;
        if (a.zone && !w.zones[a.zone-1].awake) { a.asleep=true; f={}; return; }
        a.hidden=false;
        const int node=w.nearest_node(w.local_feet,a.zone);
        if (node>=0 && glm::distance(w.nodes[node].p,w.local_feet)<5.f &&
            (!w.solid || !w.solid(w.nodes[node].p,.35f))) {
            a.pos=w.nodes[node].p; a.at_node=node;
            f.started=false; f.next=0;
        } else f={}; // Outside the walking network, resume the original daily route.
        return;
    }
    if (size_t(f.slot)>=shown.size() || shown[f.slot].id!=f.slot) return;
    const glm::vec3 hip=glm::vec3((*seat)[3]);
    if (!f.riding) {
        if (w.clock>=f.until || !available(a) || a.talk_hold || a.car>=0 ||
            a.pose==Pose::Sit || glm::distance(a.pos,hip)>3.6f) return;
        w.release(a); w.drop_plan(a);
        a.tasks.clear(); a.route.clear(); a.nav_pts.clear(); a.nav_req=0; a.at_node=-1;
        a.pose=Pose::Stand; a.hidden=true; a.speed=a.walk_v=0; a.civic={};
        f.riding=true;
    }
    auto& v=shown[f.slot];
    v.hidden=false; v.pose=Pose::Sit; v.style=kStyleRider; v.car=kNoCar;
    v.pos=v.aim=hip; v.yaw=std::atan2(-(*seat)[2].x,(*seat)[2].z);
    v.act=Act::None; v.speed=0; v.item=0; v.civic={}; v.pedestrian={};
}

// Only one local companion. Use the same reservations, routes, avoidance and
// sit transitions as ordinary errands. Never pull someone through a wall.
bool World::Impl::accompany(Agent& a,float dt) {
    auto& f=companion;
    const float distance=glm::distance(local_feet,a.pos);
    if (!std::isfinite(distance) || clock>=f.until || distance>28.f) { f={}; return false; }
    if (a.act || a.pose==Pose::Sit || local_driving) return false;
    if (!available(a)) { f={}; return false; }
    if (f.activity && !a.tasks.empty()) return false;
    auto clear=[&] {
        release(a); drop_plan(a);
        a.tasks.clear(); a.route.clear(); a.nav_pts.clear(); a.nav_req=0; a.at_node=-1;
        a.social_until=0; a.style=0;
    };
    if (!f.started || f.activity) { clear(); f.started=true; f.activity=false; }
    if (clock>=f.next) {
        f.next=clock+.8f;
        if (distance<4.f) {
            const auto& places=local_seated ? seats : spots;
            int best=-1;
            float radius=local_seated ? 2.4f : 1.8f;
            for (size_t i=0;i<places.size();++i) {
                const auto& place=places[i];
                if (place.zone!=a.zone || place.user>=0 ||
                    (local_seated ? (place.kind!="chair" && place.kind!="bench" && place.kind!="sofa") : place.kind!="browse")) continue;
                float d=glm::distance(place.p,local_feet);
                if (d>.6f && d<radius) { best=int(i); radius=d; }
            }
            if (best>=0) {
                clear();
                std::vector<Task> plan;
                if (local_seated) zone_sit(a,plan,best,8.f,16.f);
                else {
                    spots[best].user=int(&a-agents.data()); a.spot=best;
                    plan_stay(a,plan,false,best,zrng.range(6.f,10.f),Pose::Stand);
                }
                set_plan(a,plan);
                f.activity=true;
                return false;
            }
        }
        if (distance>2.f && (a.tasks.empty() || glm::distance(local_feet,f.target)>1.6f)) {
            // Finish beside the player even in large rooms with sparse graph nodes.
            const auto stop=local_feet+(a.pos-local_feet)*(1.32f/distance);
            if (nav && distance<8.f && a.zone<64 && ((nav_zones>>a.zone)&1u) &&
                nav->raycast_walkable(a.pos,stop)) {
                clear(); f.target=local_feet;
                a.tasks.push_back({GoPoint,-1,stop});
            } else {
                const int node=nearest_node(local_feet,a.zone);
                if (node>=0 && glm::distance(nodes[node].p,local_feet)<6.f) {
                    clear(); f.target=local_feet;
                    a.tasks.push_back({GoNode,node});
                }
            }
        }
    }
    if (distance>1.45f && !a.tasks.empty()) return false;
    if (!a.tasks.empty()) clear();
    a.pose=Pose::Stand; a.walk_v=a.speed=0;
    const glm::vec2 dir(local_feet.x-a.pos.x,local_feet.z-a.pos.z);
    if (glm::length(dir)>.1f)
        a.yaw=walkpath::steer_yaw(a.yaw,a.yaw_rate,yaw_of(dir),std::min(dt,.2f),kTurnWalk,7.f);
    return true;
}
}
