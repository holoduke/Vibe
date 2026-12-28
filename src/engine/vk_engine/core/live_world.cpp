#include "anim/character_animator.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/car_damage.h"
#include "engine/vk_engine/state/medic.h"
#include "engine/vk_engine/state/quarry.h"
#include "engine/vk_engine/state/works.h"
#include "engine/net/net.h"
#include "engine/globe.h"
#include "engine/level_swap.h"
#include "engine/live_damage.h"
#include "engine/live_checkpoint.h"
#include "game/resume.h"
#include "game/showcase.h"
#include <glm/gtc/matrix_transform.hpp>
#include <map>

namespace vibe {
namespace {
struct SavedCar {
    int id=-1;
    uint32_t model=0;
    glm::vec3 at{};
    float yaw=0;
    uint8_t look=0;
    std::string damage;
    double parked_at=0;
    template<class IO> void fields(IO& io) { io(id,model,at,yaw,look,damage); }
};
template<class IO,class Taken> void transfer(IO& io,Taken& t) {
    io(t.agent,t.car,t.kind,t.look,t.p,t.yaw,t.paint);
    live::check(net::taken_is_sane(t,net::kMaxCars));
}
template<class IO,class Body> void body_fields(IO& io,Body& c) {
    auto& a=c.av;
    auto& f=c.fall;
    io(c.age,c.went,c.fastest,c.pelvis_last,c.origin,c.on_build,c.q0,c.p0,c.eye0,c.half0,
       c.rad,c.mass,c.wet,c.vel,c.medic_case,c.source_agent,c.fallen,c.fallen_look,c.blow,c.fate,c.walk,
       f.launch,f.drop,f.later_speed,f.still,f.seed,a.person,a.dress,a.build,a.outfit,a.view_inv,
       a.eye,a.wound_next);
    io.list(c.R0,1024);
    io.list(c.P0,1024);
    // The first three slots are part of the original fixed prefix.
    for (int i=0;i<3;++i) {
        auto& w=a.wounds[i];
        io(w.bone,w.c,w.n,w.born,w.size);
    }
    live::check(c.age>=0 && c.R0.size()==c.P0.size() &&
        glm::length(c.pelvis_last)<1000000 && c.fallen>=-1 && c.fallen<npc::kMaxViews);
}
template<class IO> void part_fields(IO& io,PhysicsWorld::RagdollPart& p,PhysicsWorld::RagPose& s,int i) {
    io(p.a,p.b,p.radius,p.mass,p.parent,p.hinge,p.axis,p.lim_min,p.lim_max,p.cone,
       p.twist1,p.plane1,p.twist2,p.plane2,p.cone_side,p.twist_min,p.twist_max,p.friction,
       p.box,p.box_center,p.box_half,p.box_rot,s.centre,s.velocity,s.spin,s.rotation);
    live::check(p.parent>=-1 && p.parent<i && p.mass>0 && p.mass<1000 &&
        p.radius>0 && p.radius<2 && glm::length(p.a-p.b)<4 &&
        glm::length(s.velocity)<500 && glm::length(s.spin)<1000 &&
        std::abs(glm::length(s.rotation)-1.f)<.01f);
}
template<class Car> std::string damage_of(const Car& c) {
    if (!c.changes && !c.st.gen && !c.st.fire && !c.st.lost && !c.st.windows &&
        !c.st.flat && !c.st.exploded && c.engine>=1.f && c.st.marks.empty() && !c.st.has_history() &&
        c.running_gear.repair_need()==0 && c.running_gear.heat==0) return {};
    live::Writer out;
    live::car_fields(out,c);
    return std::move(out.bytes);
}
template<class Car> void apply_damage(Car& c,const std::string& data,double seconds) {
    if (data.empty()) return;
    live::Reader in(data);
    Car restored;
    restored.st.reset(c.model->cage);
    live::car_fields(in,restored);
    in.end();
    live::advance_heat(restored.st,c.model->pieces,restored.since_blast,seconds);
    restored.st.parked(float(seconds));
    // Give unloaded cars the same cooling and fluid loss as parked cars.
    restored.engine=restored.running_gear.step(float(seconds),false,0,0,restored.engine);
    c.st=std::move(restored.st);
    c.running_gear=restored.running_gear;
    c.engine=restored.engine;
    c.engine_gen=~0u;
    c.exhaust_leak=restored.exhaust_leak;
    c.fire_decided=restored.fire_decided;
    c.fire_check_t=restored.fire_check_t;
    c.since_blast=restored.since_blast;
    // Detached panels and old explosions must not emit another impact.
    c.lost_seen=c.st.lost;
    for (auto& m:c.debris_xf) m[3].y=-20000.f;
    for (auto& m:c.wdebris_xf) m[3].y=-20000.f;
    c.windows_seen=c.st.windows;
    c.exploded_seen=c.st.exploded;
    c.placed_dirty=true;
    c.physics_synced=~0u;
    c.net_sent=~0u;
    ++c.changes;
}
}

struct VulkanEngine::LiveWorld {
    live::Snapshot saved;
    live::Elapsed away;
    double played=0;
    live::CheckpointWriter writer;
    bool protect=false, traffic=false, fleet=false;
    std::map<int,SavedCar> pool;
    std::vector<SavedCar> cars;
    std::vector<net::NpcCarTaken> taken;
};

void VulkanEngine::live_read() {
    if (live_ || showcase::active || (opts_.max_frames && !std::getenv("VIBE_CFG"))) return;
    live_=std::make_shared<LiveWorld>();
    auto& w=*live_;
    const std::string path=level_swap::save_path(kSettingsPath,".live");
    try {
        if (!w.saved.load(path)) {
            if (!w.saved.load(path+".bak")) {
                w.protect=std::filesystem::exists(path) || std::filesystem::exists(path+".bak");
                if (w.protect) log::warnf("[live] invalid snapshots, keeping both files");
                return;
            }
            w.writer.recovered=true;
        }
        live::Reader in(w.saved.cars);
        in.list(w.taken,net::kMaxCars,[&](auto& t){transfer(in,t);});
        in.list(w.cars,65536,[&](auto& c){c.fields(in);});
        const auto count=in.count(0,65536);
        for (size_t i=0;i<count;++i) {
            SavedCar c;
            c.fields(in);
            live::check(c.id>=0 && c.id<65536);
            c.parked_at=-live::take_parked_time(c.damage);
            w.pool[c.id]=std::move(c);
        }
        in.end();
        w.away=live::elapsed(w.saved.stamp,live::now(),rt_.day_night_enabled,rt_.day_length_minutes);
        for (auto& [id,entry]:w.pool) entry.parked_at-=w.away.seconds;
        if (w.away.minutes>0) {
            rt_.time_of_day=live::hours(rt_.time_of_day,w.away.minutes);
            if (rt_.moon_phases) rt_.moon_phase=float(std::fmod(rt_.moon_phase+w.away.minutes/(1440.*8.),1.));
        }
        log::infof("[live] %.1f s away, advanced %.2f game minutes to %.4f, backup %d",
            w.away.seconds,w.away.minutes,double(rt_.time_of_day),int(w.writer.recovered));
    } catch (...) {
        w=LiveWorld{};
        w.protect=true;
        log::warnf("[live] incompatible snapshot, keeping original");
    }
}

void VulkanEngine::live_release_car(const JeepState& car,int agent) {
    if (!live_ || !cdmg_ || agent<0 || !npc_ || npc_->replica() || sys<SectorPeopleSys>().here()) return;
    const auto it=cdmg_->cars.find(&car);
    if (it==cdmg_->cars.end() || !it->second || size_t(agent)>=npc_views_.size()) return;
    const auto& v=npc_views_[agent];
    if (v.hidden || v.kind!=npc::Kind::Car) { live_->pool.erase(agent); return; }
    try {
        auto data=damage_of(*it->second);
        if (!data.empty()) live_->pool[agent]={agent,game::Resume::key(car.dir),v.pos,v.yaw,v.look,std::move(data),live_->played};
    } catch (...) { log::warnf("[live] skipped invalid vehicle %d",agent); }
}

bool VulkanEngine::live_finish_save(bool wait) const {
    if (!live_) return true;
    using Result=live::CheckpointWriter::Result;
    const auto result=live_->writer.finish(wait);
    if (result==Result::Failed) {
        autosave_.failed();
        log::warnf("[live] autosave failed, previous snapshot retained");
    }
    return result!=Result::Busy;
}

bool VulkanEngine::live_save(bool autosave) const {
    if (!live_ || !npc_ || npc_->replica() || (net_ && net_->role()==net::Role::Client) ||
        !globe::current().home || !live_->traffic || const_cast<VulkanEngine*>(this)->sys<SectorPeopleSys>().here()) return true;
    // Saving is deliberately disabled for an unreadable world. Report this to
    // a manual save, but keep the normal settings cadence during play.
    if (live_->protect) return autosave;
    const char* section="traffic";
    try {
        live::Snapshot s;
        s.stamp=live::now();
        s.hour=rt_.time_of_day;
        auto traffic=npc_->capture_moving();
        section="medic";
        if (medic_ && medic_->sim) s.medic=medic_->sim->moving();
        section="quarry";
        if (quarry_ && quarry_->sim) s.quarry=quarry_->sim->moving();
        section="works";
        if (works_ && works_->sim) s.works=works_->sim->moving();
        section="cars";
        live::Writer cars;
        auto get_damage=[&](const JeepState* car)->std::string {
            if (!cdmg_) return {};
            const auto it=cdmg_->cars.find(car);
            if (it==cdmg_->cars.end() || !it->second) return {};
            return damage_of(*it->second);
        };
        auto taken=npc_taken_;
        std::vector<SavedCar> fleet;
        for (size_t i=0;i<jeep_all_.size();++i) {
            const auto* j=jeep_all_[i];
            if (!j || !j->posed) continue;
            const auto& b=j->st.body;
            SavedCar c{int(i),game::Resume::key(j->dir),glm::vec3(b[3]),std::atan2(b[2].x,b[2].z),0,get_damage(j)};
            for (auto& t:taken) if (size_t(t.car)==i) {
                t.taker=0;
                t.p[0]=c.at.x; t.p[1]=c.at.y; t.p[2]=c.at.z; t.yaw=c.yaw;
            }
            if (j->net_mine || !c.damage.empty()) fleet.push_back(std::move(c));
        }
        cars.list(taken,net::kMaxCars,[&](auto& t){transfer(cars,t);});
        cars.list(fleet,65536,[&](auto& c){c.fields(cars);});
        auto pool=live_->pool;
        for (const auto& p:npc_cars_) {
            if (size_t(p.agent)>=npc_views_.size() || !p.car || !p.car->posed) continue;
            const auto& v=npc_views_[p.agent];
            auto damage=get_damage(p.car);
            if (damage.empty() || v.hidden) { pool.erase(p.agent); continue; }
            pool[p.agent]={p.agent,game::Resume::key(p.car->dir),v.pos,v.yaw,v.look,std::move(damage),live_->played};
        }
        cars.count(pool.size(),65536);
        for (auto& [id,c]:pool) {
            // Only the checkpoint copy receives the accumulated age. An
            // active model already advanced its own damage through this frame.
            live::save_parked_time(c.damage,live_->played-c.parked_at);
            c.fields(cars);
        }
        s.cars=std::move(cars.bytes);
        section="bodies";
        live::Writer bodies;
        int n=0;
        if (physics_) for (const auto& c:corpses_) if (c.rag) {
            live::Writer one;
            body_fields(one,c);
            bool valid=true;
            for (int i=0;i<kCorpseParts;++i) {
                PhysicsWorld::RagdollPart part;
                PhysicsWorld::RagPose pose;
                if (!physics_->ragdoll_capture(c.rag,i,part,pose)) { valid=false; break; }
                part_fields(one,part,pose,i);
            }
            // The body is a length-prefixed record. Old saves end after the last part.
            const auto& av=c.av;
            const bool damage=av.head_damage.hits || av.loss.any() ||
                std::any_of(av.wounds.begin()+3,av.wounds.end(),[](const auto& w){return w.bone>=0;});
            if (av.cabin_char>0.f || damage) one(av.cabin_char);
            if (damage) {
                one(av.head_damage.hits);
                for (size_t j=3;j<av.wounds.size();++j) {
                    const auto& w=av.wounds[j];
                    one(w.bone,w.c,w.n,w.born,w.size);
                }
                if (av.loss.any()) one(av.loss.off);          // (limbs shot off: older saves end before it)
            }
            if (valid) { bodies(one.bytes); ++n; }
        }
        s.bodies=std::move(bodies.bytes);
        section="snapshot";
        const double hour=s.hour;
        if (!live_->writer.write(std::move(s),level_swap::save_path(kSettingsPath,".live"),autosave,std::move(traffic))) return false;
        log::infof("[live] %s %zu fleet, %zu damaged in traffic, %d bodies, %.4f h",
            autosave ? "queued":"saved",fleet.size(),pool.size(),n,hour);
        return true;
    } catch (const std::exception& e) { log::warnf("[live] save failed in %s: %s",section,e.what()); return false; }
}

void VulkanEngine::live_traffic() {
    if (!live_ || live_->traffic || !npc_ || npc_->replica() ||
        (net_ && net_->role()==net::Role::Client)) return;
    auto& w=*live_;
    w.traffic=true;
    if (!w.saved.traffic.empty()) {
        const bool ok=npc_->restore_moving(w.saved.traffic,w.away.minutes,w.away.seconds);
        log::infof("[live] road traffic %s (%zu bytes)",ok ? "restored":"incompatible",w.saved.traffic.size());
        if (!ok) w.pool.clear();
        w.saved.traffic.clear();
    }
}

void VulkanEngine::live_fleet() {
    if (!live_ || live_->fleet || (net_ && net_->role()==net::Role::Client) || (npc_ && npc_->replica())) return;
    auto& w=*live_;
    if (!w.taken.empty() && npc_cars_.empty()) return;
    for (auto& t:w.taken) {
        if (t.car!=jeep_all_.size() || !sys<CarSeatsSys>().npc_car_make(t)) break;
    }
    w.fleet=true;
    const auto resume=game::Resume::load(kSettingsPath);
    for (const auto& c:w.cars) {
        if (size_t(c.id)>=jeep_all_.size()) continue;
        auto& car=*jeep_all_[c.id];
        if (!car.loaded || car.net_owner || game::Resume::key(car.dir)!=c.model) continue;
        if (resume.slot!=c.id && !car.driving && !car.spawned) {
            glm::vec3 at=c.at;
            at.y=sys<CarGroundSys>().car_ground(at.x,at.z);
            if (at.y>rt_.water_level && std::abs(at.y-c.at.y)<3.f) sys<CarGroundSys>().car_settle(car,at,c.yaw);
        }
        if (!c.damage.empty() && cdmg_) {
            try {
                if (auto* C=cdmg_->car(car,true)) {
                    apply_damage(*C,c.damage,w.away.seconds);
                    log::infof("[live] fleet %d restored %zu marks, lost %u, fire %u age %.1f",
                        c.id,C->st.marks.size(),unsigned(C->st.lost),unsigned(C->st.fire),double(C->st.fire_age));
                }
            } catch (...) { log::warnf("[live] skipped changed car model %d",c.id); }
        }
    }
    w.saved.cars.clear();
    w.cars.clear();
    w.taken.clear();
}

void VulkanEngine::live_tick() {
    if (!live_ || !live_->traffic || !npc_ || npc_->replica() || !globe::current().home || sys<SectorPeopleSys>().here()) return;
    auto& w=*live_;
    w.played+=std::clamp(last_frame_dt_,0.f,.25f);
    if (!w.fleet && jeep_ && jeep_->posed && !npc_cars_.empty()) live_fleet();
    auto service=[](auto* state,std::string& data,const char* name) {
        if (!state || !state->sim || data.empty()) return;
        log::infof("[live] %s %s",name,state->sim->restore_moving(data) ? "restored":"incompatible");
        data.clear();
    };
    service(medic_,w.saved.medic,"ambulances");
    service(quarry_,w.saved.quarry,"lorries");
    service(works_,w.saved.works,"road crews");
    if (cdmg_ && !w.pool.empty()) for (const auto& p:npc_cars_) {
        if (!p.car || !p.car->posed || size_t(p.agent)>=npc_views_.size()) continue;
        auto it=w.pool.find(p.agent);
        if (it==w.pool.end()) continue;
        const auto& c=it->second;
        const auto& v=npc_views_[p.agent];
        if (v.look==c.look && game::Resume::key(p.car->dir)==c.model) {
            try {
                if (auto* C=cdmg_->car(*p.car,true)) {
                    apply_damage(*C,c.damage,w.played-c.parked_at);
                    log::infof("[live] restored traffic damage %d, fire %u",p.agent,unsigned(C->st.fire));
                }
            } catch (...) { log::warnf("[live] skipped changed traffic model %d",p.agent); }
        }
        w.pool.erase(it);
    }
    if (w.saved.bodies.empty() || !physics_ || body_bones_.empty() || npc_views_.empty()) return;
    auto bytes=std::move(w.saved.bodies);
    w.saved.bodies.clear();
    try {
        live::Reader bodies(bytes);
        for (auto& slot:corpses_) {
            if (bodies.input.empty()) break;
            if (slot.rag) continue;
            std::string one;
            bodies(one);
            live::Reader in(one);
            Corpse c{};
            body_fields(in,c);
            PhysicsWorld::RagdollPart bind[kCorpseParts]{};
            PhysicsWorld::RagPose pose[kCorpseParts]{};
            for (int i=0;i<kCorpseParts;++i) part_fields(in,bind[i],pose[i],i);
            if (!in.input.empty()) {
                in(c.av.cabin_char);
                live::check(c.av.cabin_char>=0.f && c.av.cabin_char<=1.f);
                if (!in.input.empty()) {
                    in(c.av.head_damage.hits);
                    live::check(c.av.head_damage.hits<=3);
                    for (size_t j=3;j<c.av.wounds.size();++j) {
                        auto& w=c.av.wounds[j];
                        in(w.bone,w.c,w.n,w.born,w.size);
                    }
                    if (!in.input.empty()) in(c.av.loss.off);
                }
            }
            in.end();
            if (c.R0.size()!=body_bones_.size()) continue;
            const auto centre=pose[0].centre;
            const bool survivor=c.fallen>=0;
            if (survivor && (size_t(c.fallen)>=npc_views_.size() ||
                npc_views_[c.fallen].look!=c.fallen_look)) continue;
            // Enough time to get up while away. The town retains the injury.
            if (survivor && w.away.seconds>20.) continue;
            if (!survivor && c.age+w.away.seconds>120. && glm::distance(centre,player_.position)>95.f) continue;
            const glm::vec2 org(centre.x-16,centre.z-16);
            std::vector<float> ground(64*64);
            for (int y=0;y<64;++y) for (int x=0;x<64;++x)
                ground[y*64+x]=sys<CarGroundSys>().people_ground(org.x+.5f*x,org.y+.5f*y);
            c.rag=physics_->add_ragdoll(bind,kCorpseParts,glm::vec3(0),nullptr,{0,1,0},ground.data(),64,org,.5f,60.f);
            if (!c.rag) continue;
            if (survivor && !npc_->fall(c.fallen,c.fallen_look)) {
                physics_->remove_ragdoll(c.rag);
                continue;
            }
            if (!survivor && size_t(c.source_agent)<npc_views_.size()) {
                const auto& v=npc_views_[c.source_agent];
                if (v.kind==npc::Kind::Person && !v.hidden && v.look==c.fallen_look)
                    npc_->kill(c.source_agent);
            }
            for (int i=0;i<kCorpseParts;++i) physics_->ragdoll_pose(c.rag,i,pose[i]);
            c.av.id=1; c.av.corpse=true; c.av.drawn=true; c.av.unarmed=true;
            c.av.model=c.av.prev_model=glm::translate(glm::mat4(1),c.origin);
            c.av.palette=-1;
            c.pelvis_last=centre;
            c.age+=float(w.away.seconds);
            c.told=true;
            slot=std::move(c);
            for (int k=gore::kFirstLimb;k<kCorpseParts;++k) if (slot.av.loss.cut(k)) sys<InjurySys>().gore_cut(slot,k,{},false);
            log::infof("[live] restored body %d at %.2f %.2f, %d joints",slot.source_agent,
                double(centre.x),double(centre.z),kCorpseParts-1);
        }
    } catch (...) { log::warnf("[live] invalid body record skipped"); }
}
} // namespace vibe
