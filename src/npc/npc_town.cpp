#include "npc/npc_impl.h"
#include <chrono>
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
    return a.kind==Kind::Person && !a.hidden && !a.regional && !a.asleep && a.gone<=0 &&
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
        else town_write=std::async(std::launch::async,write_town,town_file,population.encode());
        population.dirty=wait && population.stats.save_error;
    } catch (...) { population.stats.save_error=true; }
}

void World::Impl::town_begin(uint32_t seed) {
    town_save(true);
    population.init(seed,residents,int(zones.size())+1);
    population.tower=residential_tower && population.stats.population>=2048;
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
    if (length>=0 && length<4000000) {
        in.seekg(0);
        const std::string data{std::istreambuf_iterator<char>(in),{}};
        if (population.restore(data)) return;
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
        const int count=1+(population.stats.population-1-last)/kMaxAgents;
        const int shift=int(std::clamp(hours,0.f,24.f)/4.f);
        float best=-1e9f;
        for (int j=0;j<count;++j) {
            // Reserve one complete cohort for the commuter fleet.
            if (population.tower && j==1) continue;
            const int id=slot+j*kMaxAgents;
            const int head=population.household(id);
            const auto key=population.key(head);
            const auto day=town::schedule(key,hours,fair,population.cold);
            const auto& h=population.history[head];
            const float score=(day.routine!=town::Routine::Home ? 1.f:0.f)+
                .35f*(population.destination(id,day.routine)==a.zone)+.12f*(h.meetings>0)+
                .001f*float(town::hash(key+shift)%400);
            if (score>best) { best=score; a.resident=id; }
        }
    }
    a.civic={}; a.civic.resident=uint32_t(a.resident+1);
    a.service=-1; a.server_id=-1;
    a.bump_at=-100.f; a.bump_peer=-1;
    a.mind={}; a.street_caution=0;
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
    pop.advance(hours,fair);
    auto& stats=pop.stats;
    stats.anomalies=0; stats.commuters=0; stats.indoors=stats.residentsHome;
    if (pop.tower) {
        for (size_t i=kMaxAgents+1;i<cur.size();i+=2) if (cur[i].civic.apartment) {
            ++stats.commuters;
            stats.indoors+=cur[i].civic.atHome;
        }
    }
    stats.tenants=(pop.tower?town::kFlats:0)+stats.commuters;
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
        if (signal.what==town::Change::Reunion) reunion_pending=true;
    });
    auto& director=pop.director;
    director.pressure=std::min(1.f,(stats.chats*2+stats.queues+stats.pairs)/18.f);
    if (clock>=director.until) {
        int site=-1; bool shopping=false;
        float best=1e9f;
        for (const auto& a:agents) if (available(a)) {
            const float d=brain.distance(a.pos);
            if (d>120.f) continue;
            const float score=d-.02f*std::min(500,pop.demand[a.zone])+
                (a.zone==director.lastZone?14.f:0.f);
            if (score<best) { best=score; site=a.zone; shopping=a.role==Shopper; }
        }
        director.tick(clock,hours,fair,pop.cold,site,shopping,reunion_pending,pop.bus);
        if (director.phase==town::Phase::Invite) reunion_pending=false;
    }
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
        if (!a.hidden && !a.asleep && a.gone<=0) {
            ++stats.active;
            if (a.stall_t>3.f || (a.queue_since>=0 && clock-a.queue_since>45.f) ||
                !std::isfinite(a.pos.x+a.pos.y+a.pos.z)) ++stats.anomalies;
        }
        if (!available(a)) { a.civic={}; a.service=-1; a.server_id=-1; a.social_until=0; a.bump_peer=-1; a.queue_since=-1; continue; }
        auto& c=a.civic;
        c.resident=uint32_t(a.resident+1);
        const auto& party=pop.parties[&a-agents.data()];
        c.group=party.kind; c.leader=int16_t(party.leader);
        stats.groups+=party.leader==int(&a-agents.data());
        c.payment=0; c.performing=false;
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
        const auto day=town::schedule(pop.key(a.resident),hours,fair,pop.cold);
        c.energy=std::clamp(1.f-.45f*day.fatigue+.12f*day.mood,0.f,1.f);
        auto& h=pop.history[a.resident];
        c.feeling=h.feeling/8.f;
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
            if (int(i)<peer && c.story!=town::Story::None) ++stats.stories;
            if (int(i)<peer) ++stats.chats;
            continue;
        }
        a.social_until=0; c.story=town::Story::None; c.partner=-1; c.reaction=Reaction::None; c.phase=0;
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
            c.reaction=Reaction::Greet;
            c.phase=clock+55.f-a.recognition;
            c.line=c.reputation<0?18:c.reputation>1?17:19;
            continue;
        }
        if (c.event!=Event::None) c.reaction=Reaction::Watch;
        if (c.event==Event::Sunset && director.phase==town::Phase::Active &&
            a.spot>=0 && size_t(a.spot)<spots.size() && spots[a.spot].kind=="group" &&
            !a.item && pop.key(a.resident)%3==0) {
            c.performing=true; c.phase=48.f-stats.remaining;
            continue;
        }
        if (clock<a.social_cool || steps%10!=int(i%10)) continue;
        // Rotate the scan origin below so a saturated block cannot starve the same residents.
        if (stats.checks>=24) { ++stats.skipped; continue; }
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
                -1.5f*(memory.contact==uint32_t(o.resident+1))-.5f*(c.leader>=0 && c.leader==o.civic.leader);
            if (rank<best && (!nav || nav->raycast_walkable(a.pos,o.pos))) { choice=j; best=rank; }
        }
        if (choice<0) continue;
        auto& other=agents[choice];
        c.partner=int16_t(choice); other.civic.partner=int16_t(i);
        c.reaction=i<size_t(choice)?Reaction::Talk:Reaction::Listen;
        other.civic.reaction=i<size_t(choice)?Reaction::Listen:Reaction::Talk;
        a.service=-1; a.server_id=-1;
    a.bump_at=-100.f; a.bump_peer=-1;
    a.mind={}; a.street_caution=0;
    a.social_start=other.social_start=clock;
        a.social_until=other.social_until=clock+7.5f;
        a.social_cool=other.social_cool=clock+30.f;
        const bool dispute=c.event==Event::Market && stats.queues>=2 &&
            pop.key(a.resident)%3==0 && c.home!=other.civic.home;
        c.story=other.civic.story=pop.encounter(a.resident,other.resident,dispute,clock);
    }
    stats.signals=pop.bus.written;
    town_save(false);
}
}
