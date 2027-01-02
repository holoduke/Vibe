#include "npc/npc_impl.h"
#include "engine/resource.h"
#include <chrono>
#include <map>
#include "game/live_archive.h"
#include "npc/moving_car.h"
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
void World::driven_car(uint32_t car) { d_->local_car=car; }

void World::road_incident(int victim,float closing,bool fatal,uint32_t driver,uint32_t car) {
    auto& w=*d_;
    auto& p=w.population;
    if (w.is_replica || victim<0 || size_t(victim)>=w.cur.size() ||
        !std::isfinite(closing) || closing<.5f || p.history.empty()) return;
    const auto& v=w.cur[victim];
    if (v.kind!=Kind::Person || v.hidden) return;
    const bool regular=size_t(victim)<w.agents.size();
    if (!regular && (victim<kMaxAgents || (victim-kMaxAgents)%2!=1)) return;
    const int id=regular ? w.agents[victim].resident : kTownSlots+(victim-kMaxAgents)/2;
    if (id<0 || id>=p.stats.population) return;
    int zone=regular ? int(w.agents[victim].zone) : p.district(id);
    // Road traffic has no site of its own. Only a nearby district can lose stock.
    if (!zone) {
        float closest=125.f;
        for (const auto& entry:w.zone_shoppers) {
            if (entry.first<=0 || size_t(entry.first)>w.zones.size()) continue;
            const float dist=glm::distance(w.zones[entry.first-1].centre,v.pos);
            if (dist<closest) { closest=dist; zone=entry.first; }
        }
    }
    if (driver==1 && !car) car=w.local_car;
    const int severity=fatal ? 4 : closing>=5.5f ? 3 : closing>=3.65f ? 2 : 1;
    // At most eight eyewitnesses per impact. Distant observers must be looking
    // towards the impact. Check for intervening solids only on this short list.
    std::vector<std::pair<float,int>> candidates;
    for (const auto& a:w.agents) {
        if (a.kind!=Kind::Person || a.hidden || a.asleep || a.gone>0 || a.indoors ||
            a.fallen || a.car>=0 || a.resident<0 || a.resident==id || a.resident>=p.stats.population) continue;
        const auto delta=v.pos-a.pos;
        const float d=glm::length(delta);
        if (std::abs(delta.y)>2.6f || d>(severity==1 ? 7.f : 26.f) ||
            (d>5 && delta.x*std::sin(a.yaw)-delta.z*std::cos(a.yaw)<d*.12f)) continue;
        candidates.emplace_back(d,int(&a-w.agents.data()));
    }
    std::sort(candidates.begin(),candidates.end());
    std::vector<int> nearby;
    for (size_t j=0;j<std::min<size_t>(12,candidates.size()) && nearby.size()<8;++j) {
        const auto& a=w.agents[candidates[j].second];
        bool seen=true;
        if (w.solid) for (float f:{.25f,.5f,.75f}) {
            if (w.solid(glm::mix(a.pos,v.pos,f)+glm::vec3(0,1.35f,0),.1f)) { seen=false; break; }
        }
        if (seen) nearby.push_back(a.resident);
    }
    p.incident({0,zone,id,severity,driver,car,v.pos.x,v.pos.z},nearby,w.clock);
    // Coalesce a pile-up into a single asynchronous save soon after impact.
    w.save_after=std::min(w.save_after,w.clock+3.f);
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
bool write_town(const std::string& path,const std::string& data,bool recovered) {
    if (data.size()>=32000000) return false;
    const auto temp=path+".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    out.write(data.data(),std::streamsize(data.size()));
    out.close();
    if (!out) return false;
    std::error_code ec;
    // Never rotate a broken primary over the backup we just recovered from.
    if (!recovered && std::filesystem::exists(path,ec)) {
        const auto backup=path+".bak";
        std::filesystem::copy_file(path,backup+".tmp",std::filesystem::copy_options::overwrite_existing,ec);
        if (ec) return false;
        std::filesystem::rename(backup+".tmp",backup,ec);
    }
    if (ec) return false;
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

namespace {
template<class IO,class S> void moving_display(IO& io,S& states) {
    io.list(states,kMaxViews,[&](auto& s){
        io(s.p,s.vel,s.at,s.yaw,s.yaw_at,s.w_path,s.w_yaw,s.acc,s.acc_for,
           s.mean,s.mean_dt,s.chord,s.spd,s.back,s.back_yaw,s.lead,s.have,s.hidden);
    });
}

}

std::string World::moving() const {
    return capture_moving()();
}

std::function<std::string()> World::capture_moving() const {
    const auto& w=*d_;
    if (w.is_replica) return []{ return std::string{}; };
    live::Writer out;
    out(w.population.seed,w.population.minute,w.road.length);
    for (size_t i=0;i<w.agents.size();++i) {
        const auto& a=w.agents[i];
        if (a.kind!=Kind::Car) continue;
        int id=int(i);
        out(id,a.bus,a.b_car);
        moving_car(out,a);
    }
    int end=-1;
    out(end);
    const auto offset=out.bytes.size();
    moving_display(out,w.car_shown);
    // A reinforcement adds its car and then its officer to the agent list.
    // Retain these pairs even though they did not exist at populate time.
    const int count=int(w.agents.size());
    out(count);
    for (int id=0;id+1<count;++id) {
        const auto& a=w.agents[id];
        const auto& officer=w.agents[id+1];
        if (a.kind==Kind::Car && a.cls==Police && a.officer==id+1 && officer.role==Officer)
            out(id,officer.look,officer.gone);
    }
    out(end);
    // Insert the length-prefixed journeys at the same point in the archive
    // as before. They can span millions of coordinates on a busy road.
    std::function<std::string()> journeys;
    if (w.commute) journeys=w.commute->capture_moving();
    return [data=std::move(out.bytes),offset,journeys=std::move(journeys)] {
        const auto routes=journeys ? journeys() : std::string{};
        live::check(data.size()+sizeof(uint32_t)+routes.size()<=live::limit);
        live::Writer result;
        result.bytes.reserve(data.size()+sizeof(uint32_t)+routes.size());
        result.bytes.append(data,0,offset);
        result(routes);
        result.bytes.append(data,offset);
        return std::move(result.bytes);
    };
}

bool World::restore_moving(const std::string& data,double game_minutes,double seconds) {
    auto& w=*d_;
    if (w.is_replica || data.empty()) return false;
    try {
        live::Reader in(data);
        uint32_t seed=0;
        int minute=0;
        float length=0;
        in(seed,minute,length);
        live::check(seed==w.population.seed && std::abs(w.road.length-length)<.1f &&
            minute>=-1 && minute<1000000000 && game_minutes>=0 && game_minutes<=525600.);
        std::vector<std::pair<int,Agent>> restored;
        int previous=-1;
        for (;;) {
            int id=-1;
            in(id);
            if (id==-1) break;
            live::check(id>previous && id<kMaxAgents);
            previous=id;
            bool bus=false, beach=false;
            in(bus,beach);
            Agent a=size_t(id)<w.agents.size() ? w.agents[id] : Agent{};
            moving_car(in,a);
            a.recovery_watch={};
            if (size_t(id)<w.agents.size()) {
                const auto& orig=w.agents[id];
                if (orig.post>=0) continue;      // (a post's car is at its post when a game begins: npc_posts.cpp)
                if (orig.kind!=Kind::Car || orig.bus!=bus || orig.b_car!=beach ||
                    (a.cls==Police)!=(orig.cls==Police)) continue;
            } else if (bus || beach || a.depot) continue;
            auto fits=[](int n,size_t size) {return n==-1 || size_t(n)<size;};
            live::check(a.cs<=OnRoute && a.cls<=Police && a.pose<=Pose::Run && (a.dir==1 || a.dir==-1) &&
                std::abs(a.speed)<250 && glm::length(a.pos)<1000000 && a.legs.size()==a.legs_rev.size() &&
                fits(a.bay,w.bays.size()) && fits(a.stop,w.stops.size()) &&
                (!bus || (fits(a.bus_at,w.bus_stops.size()) && fits(a.bus_last,w.bus_stops.size()) &&
                 size_t(a.bus_next)<w.bus_stops.size())) && (a.cs!=OnPath || a.path.size()>=2));
            // The new world's agent already owns its seats and rider handles.
            a.kind=Kind::Car;
            if (a.call==2) a.call_hold=0.f;
            restored.emplace_back(id,std::move(a));
        }
        std::string commuters;
        in(commuters);
        decltype(w.car_shown) display;
        moving_display(in,display);
        int count=int(w.agents.size());
        std::map<int,Agent> officers;
        if (!in.input.empty()) {
            in(count);
            live::check(count>=0 && count<=kMaxAgents);
            for (;;) {
                int id=-1;
                in(id);
                if (id==-1) break;
                live::check(id>=0 && id<count-1 && !officers.contains(id));
                auto& officer=officers[id];
                officer.role=Officer; officer.hidden=true; officer.cm_place=id;
                in(officer.look,officer.gone);
            }
        }
        in.end();
        std::vector<Agent> extra;
        for (auto& [id,a]:restored) {
            if (id<int(w.agents.size())) continue;
            if (id!=int(w.agents.size()+extra.size()) || id>=count) break;
            extra.emplace_back();
            if (a.cls==Police && officers.contains(id)) {
                a.officer=id+1;
                extra.push_back(std::move(officers.at(id)));
            }
        }
        if (!commuters.empty() && w.commute) live::check(w.commute->restore_moving(commuters));
        if (int(w.agents.size()+extra.size())==count)
            for (auto& a:extra) w.agents.push_back(std::move(a));
        for (auto& [id,a]:restored) {
            if (size_t(id)>=w.agents.size()) continue;
            if (a.bay>=0) w.bays[a.bay].user=id;
            if (a.stop>=0) w.stops[a.stop].user=id;
            if (a.b_car && size_t(a.b_bay)<w.bcar_user.size()) w.bcar_user[a.b_bay]=id;
            if (a.officer>=0 && size_t(a.officer)<w.agents.size()) w.agents[a.officer].pos=a.pos;
            w.agents[id]=std::move(a);
        }
        auto& pop=w.population;
        if (minute>=0 && pop.minute>=0) {
            const int target=minute+int(game_minutes);
            if (target>pop.minute) {
                if (target-pop.minute>=1440) {
                    for (auto& shop:pop.shops) shop.stock=40;
                    pop.lastHour=-1;
                }
                pop.minute=target;
                pop.continuity.expire(target);
                pop.dirty=true;
            }
            pop.director.until-=float(seconds);
            pop.director.expires-=float(seconds);
        }
        w.car_shown=std::move(display);
        w.brain.recovery_zones={};
        w.shown_step=w.steps;
        w.snapshot(w.cur);
        w.prev=w.cur;
        return true;
    } catch (...) { return false; }
}

bool World::save_now() {
    // Capture parked cars and the remaining event duration even with a paused clock.
    if (!d_->is_replica && !d_->town_file.empty() && !d_->population.history.empty()) d_->population.dirty=true;
    d_->town_save(true);
    return !d_->population.stats.save_error;
}

void World::Impl::town_save(bool wait) {
    if (town_write.valid()) {
        if (!wait && town_write.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        try { population.stats.save_error=!town_write.get(); } catch (...) { population.stats.save_error=true; }
        if (population.stats.save_error) population.dirty=true;
        else recovered_save=false;
    }
    if (!population.dirty || town_file.empty() || is_replica || (!wait && clock<save_after)) return;
    save_after=clock+60.f;
    try {
        population.referenceClock=clock;
        if (commute) commute->checkpoint(population.continuity);
        auto& stays=population.continuity.stays;
        stays.clear();
        if (population.minute<=stays_until) stays=pending_stays;
        for (const auto& a:agents) {
            if (!available(a) || !a.zone || a.tasks.empty() || a.porch>=0) continue;
            const auto& task=a.tasks.back();
            const bool sit=task.type==Sit && a.pose==Pose::Sit;
            if ((!sit && (task.type!=Stand || a.pose!=Pose::Stand)) || task.time<=0) continue;
            const int index=sit ? a.seat : a.spot;
            const auto& places=sit ? seats : spots;
            if (size_t(index)>=places.size()) continue;
            const auto& anchor=places[index];
            const int slot=int(&a-agents.data());
            if (anchor.user!=slot || anchor.zone!=a.zone || glm::distance(a.pos,anchor.p)>.65f) continue;
            stays[slot]={a.resident,a.zone,int(a.role),index,a.look,a.item,a.placed,sit,
                         anchor.p.x,anchor.p.y,anchor.p.z,std::min(task.time,3600.f)};
        }
        if (wait) {
            population.stats.save_error=!write_town(town_file,population.encode(),recovered_save);
            if (!population.stats.save_error) recovered_save=false;
        }
        else {
            // Snapshot only persistent data on the simulation thread. Numeric
            // formatting of a large town belongs on the save worker.
            town::Population snapshot;
            snapshot.seed=population.seed; snapshot.history=population.history;
            snapshot.minute=population.minute; snapshot.lastHour=population.lastHour;
            snapshot.shops=population.shops; snapshot.community=population.community;
            snapshot.continuity=population.continuity;
            snapshot.director=population.director;
            snapshot.referenceClock=clock;
            town_write=std::async(std::launch::async,[path=town_file,recovered=recovered_save,state=std::move(snapshot)] {
                return write_town(path,state.encode(),recovered);
            });
        }
        population.dirty=wait && population.stats.save_error;
    } catch (...) { population.stats.save_error=true; }
}

void World::Impl::town_begin(uint32_t seed, const std::string& shoreNav) {
    town_save(true);
    pending_stays.clear(); stays_until=-1;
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
    recovered_save=false;
    const auto initial=population.history.size();
    auto load=[&](const std::string& path) {
        std::ifstream in(path,std::ios::binary|std::ios::ate);
        if (!in || in.tellg()<0 || in.tellg()>=32000000) return false;
        in.seekg(0);
        const std::string data{std::istreambuf_iterator<char>(in),{}};
        if (!residents || initial==kTownSlots) {
            std::istringstream header(data);
            int n; uint32_t world; std::string version;
            if (header>>version>>world>>n && world==seed && n>=town::kPreFootballSlots &&
                n<=(residents?kTownSlots:100000))
                population.history.resize(n);
        }
        if (!population.restore(data)) {
            population.history.resize(initial);
            return false;
        }
        if (population.history.size()<initial) {
            town::History newcomer;
            newcomer.life.through=population.minute;
            population.history.resize(initial,newcomer);
            population.dirty=true;
        }
        auto& social=population.community;
        if (social.issuer>population.stats.population) {
            social.issuer=social.first=social.goal=0;
            population.dirty=true;
        }
        pending_stays=std::move(population.continuity.stays);
        stays_until=population.minute+30;
        population.director.until+=clock;
        population.director.expires+=clock;
        population.referenceClock=clock;
        return true;
    };
    if (load(town_file)) return;
    if (load(town_file+".bak")) {
        recovered_save=population.dirty=true;
        std::fprintf(stderr,"[town] recovered previous world from %s.bak\n",town_file.c_str());
        return;
    }
    std::error_code ec;
    for (const auto& file:{town_file,town_file+".bak"}) {
        if (std::filesystem::exists(file,ec) || ec) {
            std::fprintf(stderr,"[town] cannot read %s, leaving saves untouched\n",file.c_str());
            population.stats.save_error=true;
            town_file.clear();
            break;
        }
    }
}

void World::Impl::town_bind(Agent& a) {
    const int slot=int(&a-agents.data());
    a.resident=slot;
    // Each visitor slot has a disjoint pool. Only change identity while
    // the site is asleep, never while a player can watch the transition.
    if (a.zone && leisure(a) && !population.history.empty()) {
        const auto& party=population.parties[slot];
        const int last=party.last<0 ? slot : party.last;
        const int count=a.zone==shoreZone && a.role==Local ? 1 : 1+(population.stats.population-1-last)/kTownSlots;
        const int shift=int(std::clamp(hours,0.f,24.f)/4.f);
        float best=-1e9f;
        for (int j=0;j<count;++j) {
            // Reserve one complete cohort for the commuter fleet.
            if (population.tower && j==1) continue;
            const int id=slot+j*kTownSlots;
            const int head=population.household(id);
            const auto key=population.key(head);
            const auto day=population.day(head,hours,fair);
            const auto& h=population.history[head];
            const float score=(day.sleeping || day.intent==town::Intent::Recover ? -4.f :
                day.intent==town::Intent::Work ? -.8f : day.routine!=town::Routine::Home ? 1.f:0.f)+
                .65f*(a.role==Spotter && day.hobby==town::Hobby::Photography)+
                .6f*(a.role==Shopper && day.intent==town::Intent::Shop)+
                .35f*(population.destination(id,day.routine)==a.zone)+
                .12f*(h.meetings>0)+
                // (somebody who is dear to him is here already: he comes along - npc/lives.h)
                .45f*std::any_of(agents.begin(),agents.end(),[&](const Agent& o) {
                    return &o!=&a && o.zone==a.zone && o.kind==Kind::Person && !o.asleep && o.resident>=0 &&
                        (population.hearts[id]==o.resident || population.club[id]==o.resident) &&
                        town::drawn(population.kin(id,o.resident,std::max(0,population.minute)/1440))>.5f; })+
                .001f*float(town::hash(key+shift)%400);
            if (score>best) { best=score; a.resident=id; }
        }
    }
    if (const auto it=pending_stays.find(slot); it!=pending_stays.end() && population.minute<=stays_until) {
        const auto& saved=it->second;
        if (a.zone==saved.zone && int(a.role)==saved.role && saved.id<population.stats.population &&
            !(population.tower && saved.id>=kTownSlots && saved.id<2*kTownSlots)) a.resident=saved.id;
    }
    if (population.minute>=0 && a.resident>=0 && a.resident<population.stats.population)
        population.settle(a.resident,population.minute);
    a.civic={}; a.civic.resident=uint32_t(a.resident+1);
    a.service=-1; a.server_id=-1;
    a.bump_at=-100.f; a.bump_peer=-1;
    a.mind={}; a.street_caution=0; a.audit={};
    a.greeting={}; a.conversation={};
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
        std::ifstream file(res::where("asset:world/residents.cfg"),std::ios::binary|std::ios::ate);
        if (file && file.tellg()>=0 && file.tellg()<262144) {
            const auto length=file.tellg();
            file.seekg(0);
            std::string text{std::istreambuf_iterator<char>(file),{}};
            if (std::streamoff(text.size())==length && text!=profile_text) {
                std::istringstream input(text);
                if (!pop.community.configure(input)) std::fprintf(stderr,"Invalid residents.cfg, keeping previous profiles\n");
                else { pop.pair_interests(); pop.pair_hearts(); }
                profile_text=std::move(text);
            }
        }
    }
    pop.referenceClock=clock;
    pop.advance(hours,fair);
    if (commute && steps%10==0) commute->update_drivers(pop,std::max(puddles,1.f-fair),hours);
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
            if (!pop.homes.empty()) counts[unit]-=pop.routine[kTownSlots+unit]==town::Routine::Home;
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
        if (signal.what==town::Change::Reunion || signal.what==town::Change::Care) reunion_pending=true;
    });
    auto& director=pop.director;
    director.pressure=std::min(1.f,(stats.chats*2+stats.queues+stats.pairs)/18.f);
    if (clock>=director.until) {
        int site=-1, alternative=-1; bool shopping=false;
        float altDistance=121.f;
        float best=1e9f;
        for (const auto& a:agents) if (available(a)) {
            const float d=brain.distance(a.pos);
            if (d>120.f || pop.continuity.delayed(a.zone,pop.minute)) continue;
            if (a.zone!=director.lastZone && a.spot>=0 && size_t(a.spot)<spots.size() &&
                spots[a.spot].kind=="group" && !a.item && d<altDistance) {
                alternative=a.zone; altDistance=d;
            }
            const float score=d-(director.market==a.zone && clock<=director.expires?120.f:0.f)-.02f*std::min(500,pop.demand[a.zone])+
                (a.zone==director.lastZone?14.f:0.f);
            if (score<best) { best=score; site=a.zone; shopping=a.role==Shopper; }
        }
        pop.dirty=true;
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
        a.convalescent=pop.limping(a.resident);
        // Visitors without a walkable home go off duty out of sight.
        // Leave staffed posts, ongoing conversations and emergencies alone.
        if (pop.tower && !a.asleep && a.zone && !a.regional && a.car<0 &&
            (a.role==Shopper || a.role==Visitor || a.role==Floater || a.role==Spotter) &&
            (steps+int(&a-agents.data()))%20==0 && !a.act && !a.fight && !a.taken &&
            a.gone<=0 && !a.fallen && a.mood==Mood::Calm && a.social_until<=clock &&
            companion.id!=a.resident+1 && (a.indoors || !a.hidden)) {
            const bool rest=pop.plan(a.resident,hours,fair,pop.cold).sleeping ||
                            pop.on_leave(a.resident,pop.minute);
            const bool returning=a.indoors && !rest;
            if (returning) zone_start(a);
            if ((returning && brain.seen(a.pos,200.f)) ||
                (!a.indoors && rest && !brain.seen(a.pos,200.f))) {
                drop_plan(a); release(a);
                a.tasks.clear(); a.route.clear(); a.speed=a.walk_v=0.f;
                a.hidden=a.indoors=true;
            }
        }
        if (a.indoors && !a.asleep && a.porch>=0 && a.gone<=0 && a.mood==Mood::Calm && !a.fight && !a.taken) {
            if (a.visiting>=0) {
                if (pop.minute>=a.visitEnd) {
                    a.hidden=a.indoors=false; a.visiting=-1; a.yaw+=3.14159265f;
                }
            } else {
                const auto day=pop.plan(a.resident,hours_of(a),fair,pop.cold);
                if (day.routine!=town::Routine::Home) zone_start(a);
                else if (a.hidden && (day.sleeping || pop.on_leave(a.resident,pop.minute))) rest_at_home(a);
            }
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
        c.resident=uint32_t(a.resident+1); c.canChat=true;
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
                const auto traits=pop.character(a.resident);
                a.street_caution=puddles*(.35f+.4f*traits.caution);
                if (local_driving && local_car && glm::distance(local_feet,a.pos)<18.f) {
                    if (const auto* m=pop.continuity.recall(a.resident,pop.minute,0,local_car))
                        a.street_caution=std::max(a.street_caution,m->strength(pop.minute));
                }
                for (const auto& site:work_sites) if (glm::distance(site,a.pos)<16.f) a.street_caution=1;
                for (int j:nearby(a.pos)) {
                    const auto& car=agents[j];
                    if (car.kind==Kind::Car && !car.hidden && std::abs(car.speed)>3.f &&
                        glm::distance(car.pos,a.pos)<4.f+traits.caution*2.f) { a.street_caution=1; break; }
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
        if (const auto* m=pop.continuity.recall(a.resident,pop.minute,1)) {
            const float recall=m->strength(pop.minute);
            if (glm::distance(a.pos,local_feet)<12.f) {
                c.feeling=std::max(-1.f,c.feeling-.45f*recall);
                a.street_caution=std::max(a.street_caution,.65f*recall);
            }
        }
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
    // Only on-foot players can begin a personal encounter. Use the same
    // bounded search allowance as conversations for the navigation check.
    const auto greet = [&](Agent& a) {
        auto& visit = a.greeting;
        if (walkers.empty() || !brain.watched(a.pos, 4.f)) return false;
        size_t chosen = walkers.size();
        float distance2 = 17.f;
        for (size_t n = 0; n < walkers.size(); ++n) {
            const auto delta = walkers[n] - a.pos;
            const auto& player = walker_motion[n];
            if (!visit.notice(delta, player.velocity, a.yaw, player.id, clock)) continue;
            const bool same = visit.same(player.id, clock);
            const float d2 = delta.x * delta.x + delta.z * delta.z;
            if (same || d2 < distance2) { chosen = n; distance2 = d2; }
            if (same) break;
        }
        if (chosen == walkers.size()) return false;
        const auto id = walker_motion[chosen].id;
        const bool crowded = distance2 < .58f * .58f;
        if (visit.ready(id, walkers[chosen], clock, pop.character(a.resident).sociability, crowded) &&
            clock >= a.recognition && stats.checks < stats.budget) {
            ++stats.checks;
            if (nav && !nav->line_clear(a.pos + glm::vec3(0, 1.55f, 0), visit.target)) {
                visit.since = clock;
                return false;
            }
            // One welcome per small group. Nobody else in the group earns
            // trust merely because the same player is still standing there.
            visit.answered = true;
            for (int j : nearby(a.pos)) {
                const auto& other = agents[j];
                if (&other != &a && other.greeting.player == id && clock - other.greeting.greeted < 4.f &&
                    std::abs(other.pos.y - a.pos.y) < .65f && glm::distance(other.pos, a.pos) < 4.f)
                    return false;
            }
            visit.greeted = clock;
            a.recognition = clock + 55.f;
            const auto* memory = pop.continuity.recall(a.resident, pop.minute, 1);
            if (crowded || !memory || memory->strength(pop.minute) < .3f)
                pop.reputation(a.resident, crowded ? -1 : 1, clock);
            a.civic.reputation = pop.history[a.resident].standing;
        }
        return clock - visit.greeted < 3.f;
    };
    const auto update_turn = [&](Agent& speaker) {
        auto& cue = speaker.civic;
        const float elapsed = clock - speaker.social_start;
        cue.phase = speaker.conversation.turn(elapsed);
        cue.reaction = speaker.conversation.speaking(elapsed) ? Reaction::Talk : Reaction::Listen;
        const auto first = cue.topic ? cue.topic : uint8_t(cue.story == town::Story::None ?
            1 + 2 * int(cue.event) : 20 + 2 * (int(cue.story) - 1));
        cue.line = speaker.conversation.line(elapsed, first);
    };
    for (size_t offset=0;offset<agents.size();++offset) {
        const size_t i=(offset+size_t(steps/10)*31)%agents.size();
        auto& a=agents[i];
        if (clock-a.asked_at<2.2f) {      // (npc/unease.h: he has turned round to who follows him)
            a.asking=true; a.civic.line=63; a.civic.phase=clock-a.asked_at; a.civic.partner=-1; a.civic.reaction=Reaction::Talk;
            continue;
        }
        if (a.asking) { a.asking=false; a.civic.line=0; a.civic.phase=0; a.civic.reaction=Reaction::None; }
        if (!available(a)) continue;
        auto& c=a.civic;
        const int peer=c.partner;
        const bool chatting=a.social_until>clock && peer>=0 && size_t(peer)<agents.size() &&
            agents[peer].civic.partner==int(i) && agents[peer].social_until>clock &&
            a.pose==Pose::Stand && agents[peer].pose==Pose::Stand &&
            a.queue_since<0 && agents[peer].queue_since<0 &&
            glm::distance(a.pos,agents[peer].pos)<3.f;
        c.line=0;
        if (chatting) {
            update_turn(a);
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
            a.tasks.back().style>7 || !brain.watched(a.pos,65.f)) continue;
        if (a.tasks.back().time<9.f && clock-a.greeting.greeted>=3.f) continue;
        if (greet(a)) {
            // A personal encounter takes priority over hearsay and passing proximity.
            if (const auto bond=pop.community.bonds.find(int(c.resident));bond!=pop.community.bonds.end())
                c.reputation=int8_t(bond->second.trust);
            else if (auto local=pop.community.reputation.find(a.zone);local!=pop.community.reputation.end() && local->second)
                c.reputation=int8_t(local->second);
            if (glm::distance(local_feet,a.pos)<4.f) {
                if (const auto* m=pop.continuity.recall(a.resident,pop.minute,1);
                    m && m->strength(pop.minute)>.35f && m->response!=town::Response::Visit)
                    c.reputation=int8_t(std::min(-1,int(c.reputation)));
            }
            c.reaction=Reaction::Greet;
            c.phase=clock-a.greeting.greeted;
            c.line=c.reputation<0?18:c.reputation>1?17:19;
            continue;
        }
        if (c.event!=Event::None) c.reaction=Reaction::Watch;
        if (a.tasks.back().time<9.f || clock<a.social_cool || steps%10!=int(i%10)) continue;
        // Rotate the scan origin below so a saturated block cannot starve the same residents.
        if (stats.checks>=stats.budget) { ++stats.skipped; continue; }
        ++stats.checks;
        int choice=-1;
        float best=3.5f;
        const auto& memory=pop.history[a.resident];
        const auto* record=pop.continuity.find(a.resident);
        const auto interest=pop.hobby(a.resident);
        for (int j:nearby(a.pos)) {
            const Agent& o=agents[j];
            if (int(i)==j || o.civic.performing || !available(o) || o.zone!=a.zone || o.queue_since>=0 ||
                o.pose!=Pose::Stand || o.social_cool>clock || o.social_until>clock ||
                o.tasks.empty() || o.tasks.back().type!=Stand || o.tasks.back().style>7 || o.tasks.back().time<9.f ||
                o.recognition-clock>52.f || std::abs(a.pos.y-o.pos.y)>.45f) continue;
            const float d=glm::distance(a.pos,o.pos);
            if (d<.8f || d>2.65f) continue;
            const float bond=record && record->helper==o.resident ? .25f*record->bond : 0.f;
            const bool shared=interest!=town::Hobby::Other && interest==pop.hobby(o.resident);
            const float mutual=.5f*(social::interest(memory,o.civic.resident,c.energy,a.street_caution)+
                social::interest(pop.history[o.resident],c.resident,o.civic.energy,o.street_caution));
            const auto kin=pop.kin(a.resident,o.resident,pop.minute/1440);
            const float rank=d-bond-(kin==town::Kin::Rival && memory.contact==o.civic.resident ? 0.f : town::drawn(kin))-.4f*shared-mutual-.4f*(pop.colleagues[a.resident]==o.resident)
                -.5f*(c.leader>=0 && c.leader==o.civic.leader);
            if (rank<best && (!nav || nav->raycast_walkable(a.pos,o.pos))) { choice=j; best=rank; }
        }
        if (choice<0) continue;
        auto& other=agents[choice];
        c.partner=int16_t(choice); other.civic.partner=int16_t(i);
        const auto traits=pop.character(a.resident);
        const auto theirs=pop.character(other.resident);
        const bool familiar=memory.friend_id==other.civic.resident ||
            pop.history[other.resident].friend_id==c.resident || pop.colleagues[a.resident]==other.resident;
        const bool dispute=c.event==Event::Market && stats.queues>=2 &&
            traits.aggression>.45f+.45f*traits.patience && c.home!=other.civic.home;
        c.story=other.civic.story=pop.encounter(a.resident,other.resident,dispute,clock);
        a.conversation=social::conversation(traits,theirs,pop.key(a.resident),pop.key(other.resident),
            uint32_t(steps),familiar,c.story);
        other.conversation=a.conversation;
        other.conversation.opens=!a.conversation.opens;
        other.civic.event=c.event;
        a.social_start=other.social_start=clock;
        a.social_until=other.social_until=clock+a.conversation.finish;
        a.social_cool=clock+40.f-18.f*traits.sociability+8.f*(1.f-c.energy);
        other.social_cool=clock+40.f-18.f*theirs.sociability+8.f*(1.f-other.civic.energy);
        c.topic=other.civic.topic=c.story!=town::Story::None ? 0 :
            director.festival && director.invites(a.zone) ? 33 :
            pop.small_talk(a.resident,other.resident) ? pop.small_talk(a.resident,other.resident) :
            memory.news<0 ? 29 : memory.news>0 ? 31 :
            memory.meetings>=3 && memory.friend_id==uint32_t(other.resident+1) ? 35 : 0;
        update_turn(a);
        update_turn(other);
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
                pop.club[a.resident]==o.resident ||
                town::drawn(pop.kin(a.resident,o.resident,pop.minute/1440))>.5f ||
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
    if (auto words=p.home_words(a.resident);!words.empty()) c.topic=std::move(words);
    c.following=d_->companion.id==resident && d_->clock<d_->companion.until;
    c.aim=p.aim_words(a.resident); c.people=p.people_words(a.resident);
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
    const auto& h=p.history[a.resident];
    const auto day=p.day(a.resident,d_->hours,d_->fair);
    auto name=[&](int person) {
        return p.community.describe(person+1,p.key(person),p.district(person),p.job(person)).person.name;
    };
    if (h.pending==town::Story::Dispute && h.contact && h.contact<=uint32_t(p.stats.population))
        c.topic="I had a row with "+name(int(h.contact)-1)+". I should talk to them.";
    else if (!life.pantry && h.cash<4) c.topic="The cupboards are empty. I'm short of grocery money.";
    else if (c.topic.empty() && (p.key(a.resident)+uint32_t(p.minute/180))%4!=0) c.topic=p.own_words(a.resident);      // (his own affairs: npc/lives.h)
    if (c.topic.empty()) {
        const int peer=life.companion-1;
        if (day.intent==town::Intent::Shop) c.topic="I'm running low on food. I need to pick some up today.";
        else if (life.stress>=6) c.topic="I could use a quiet evening. It's been a long day.";
        else if (life.lastGathering>=0 && p.minute-life.lastGathering<150 &&
                 peer>=0 && peer<p.stats.population && life.lastGathering>=life.lastMeal)
            c.topic="I just caught up with "+name(peer)+". We really needed that.";
        else if (life.lastMeal>=0 && p.minute-life.lastMeal<90)
            c.topic=peer>=0 && peer==p.colleagues[a.resident] && life.lastMeal%1440>660 && life.lastMeal%1440<870 ?
                "I had lunch with "+name(peer)+"." : "I've just eaten. How about a walk?";
        else if (day.intent==town::Intent::Hobby && p.club[a.resident]>=0)
            c.topic=name(p.club[a.resident])+" is into "+c.person.hobby+" too. That's how we met.";
    }
    if (const auto* m=p.continuity.recall(a.resident,p.minute,1)) {
        const bool recent=m->strength(p.minute)>.55f;
        if (m->response==town::Response::Victim) {
            c.topic=m->event.severity==1 ? "You nearly knocked me down. Please slow down." :
                p.limping(a.resident) ? "I remember you. My leg still hurts after that crash." :
                "I'm back on my feet now. Please watch for people crossing.";
        } else if (m->response==town::Response::Visit)
            c.topic="I've been checking in on someone you hit. It's been a hard few days.";
        else if (recent) c.topic="I saw you hit someone. Slow down around here, please.";
        else c.topic="I still think about that accident sometimes.";
    } else if (p.limping(a.resident)) c.topic="I'm still recovering. I'll take it slowly today.";
    else if (p.continuity.delayed(a.zone,p.minute)) c.topic="There's been a crash. We're still waiting for the delivery.";
    return c;
}

bool World::interact(int slot,int resident,town::Interaction action) {
    auto c=contact(slot,resident);
    if (c.person.name.empty()) return false;
    auto& p=d_->population;
    auto& a=d_->agents[slot];
    if (d_->companion.riding) return false;
    if (!p.community.interact(resident,a.zone,p.district(a.resident),action,c)) return false;
    if (action==town::Interaction::Help) {
        // Repair trust through a real interaction. Keep the event but soften
        // the response, especially for minor accidents.
        auto record=p.continuity.people.find(a.resident);
        if (record!=p.continuity.people.end()) {
            for (auto& m:record->second.memories)
                if (m.event.driver==1 && m.until>p.minute)
                    m.until=p.minute+std::max(1,(m.until-p.minute)/2);
            auto& stress=p.history[a.resident].life.stress;
            stress=std::max(0,stress-2);
        }
    }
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
