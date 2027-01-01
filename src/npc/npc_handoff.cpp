#include "npc/npc_impl.h"
#include <cstdio>
#include "npc/moving_car.h"
#include "game/live_archive.h"

namespace vibe::npc {
namespace {
// Pitch layout and roster size belong to the receiving site. Carry across
// the moving ball, decisions, animation timing and random sequence.
template<class IO,class Match>
void play(IO& io,Match& m) {
    io(m.ball,m.velocity,m.aim,m.height,m.vz,m.control,m.wind,m.restart,m.free_time,
       m.owner,m.receiver,m.last,m.pass_to,m.restart_team,m.shot,m.scored,m.goals,
       m.passes,m.shots,m.interceptions,m.saves,m.seed);
    auto valid=[&](int i) { return i>=-1 && i<m.side*2; };
    live::check(valid(m.owner) && valid(m.receiver) && valid(m.last) && valid(m.pass_to) &&
                (m.restart_team==0 || m.restart_team==1) && glm::length(m.ball)<100 &&
                glm::length(m.velocity)<50 && m.height>=0 && m.height<20);
    for (int i=0;i<2*m.side;++i) {
        auto& p=m.players[i];
        io(p.pos,p.vel,p.face,p.stride,p.age,p.lock,p.recovery,p.move,p.active);
        live::check(p.move>=football::Move::Run && p.move<=football::Move::Guard &&
                    glm::length(p.pos)<100 && glm::length(p.vel)<20 && p.age>=0 && p.lock>=0);
    }
}

// Decisions and the lane cursor are authoritative. Nav worker handles, pointers,
// rendering history and path-planner jobs belong to the receiving process.
template<class IO,class A>
void decisions(IO& io,A& a) {
    io(a.kind,a.role,a.zone,a.look,a.style,a.item,a.placed,a.pos,a.yaw,a.speed,a.pose,a.hidden,
        a.gone,a.regional,a.indoors,a.porch,a.mattress,a.visiting,a.visitEnd,a.resident,a.asleep,
        a.timer,a.at_node,a.seat,a.spot,a.home_seat,a.home_spot,a.tennis_partner,
        a.car,a.car_seat,a.act,a.act_t,a.aim,a.from,a.settle,a.walk_v,a.injury_limit,a.convalescent,
        a.run_s,a.run_dir,a.run_side,a.run_lat,a.hk_goal,a.hk_wait,a.hk_on,a.hk_trail,a.hk_s,a.hk_side,a.hk_dir,a.hk_with,a.cm_from,a.cm_state,
        a.cm_stop,a.cm_place,a.cm_to,a.cm_bus,a.cm_seat,a.cm_leg,a.cm_t,a.cm_spot,a.cm_work,
        a.stall_t,a.stall_d,a.fallen,a.aside,a.aside_dir,a.aside_go,a.fight,a.fight_back,a.fight_crouch,
        a.fight_homed,a.fight_to,a.fight_face,a.fight_home,a.fight_v,a.fight_home_yaw,a.fight_home_style,
        a.b_who,a.b_num,a.b_away,a.b_leave,a.b_ride,a.b_bay,a.b_car,a.b_st,a.b_f0,a.b_f1,
        a.left_seat,a.left_at,a.crowd,a.mood,a.manner,a.fear,a.since,a.mood_t,a.afraid_t,
        a.close_t,a.stuck_t,a.numb,a.threat,a.safe,a.free_run,a.body,a.ring,a.stay,a.looked,
        a.taken,a.rising,a.spook,a.v_base,a.chase_walk,a.gun_out,a.chase,a.chase_near,
        a.street_caution,a.service,a.server_id,a.bump_at,a.bump_peer,a.social_until,a.social_start,
        a.social_cool,a.recognition,a.queue_since,a.queue_rank,a.pass_time,a.mind.activity_at,
        a.mind.updated,a.mind.pass_peer,a.mind.pass_side,a.mind.pass_until,a.mind.bump_until);
    for(auto& e:a.mind.recent) io(e.id,e.first,e.last,e.at);
    io.list(a.tasks,512,[&](auto& t) {
        io(t.type,t.a,t.p,t.yaw,t.time,t.pose,t.style,t.aim,t.has_aim,t.step);
    });
    io.list(a.route,8192);
    io.list(a.nav_pts,8192);
    io(a.nav_i,a.nav_wait,a.nav_stuck,a.nav_best,a.nav_tail,a.yaw_rate);
    if(a.kind==Kind::Car) {
        moving_car(io,a);
        io(a.post,a.mate,a.post_dir,a.posted,a.quiet,a.next_on,a.next_pos,a.next_hold,a.next_off,a.next_rad,a.post_cool);
        io(a.bus,a.bus_seats,a.riders,a.out,a.call_out,a.officer,a.turning,a.turn_blocked,
           a.turn_adv,a.turn_p,a.turn_d,a.turn_half,a.turn_held,a.turn.on,a.turn.reverse,
           a.turn.moves,a.turn.side,a.turn.goal,a.turn.pause,a.turn.moved,a.turn.t,a.turn.stuck,
           a.turn.radius,a.park_on,a.park_cool,a.park_fail,a.still_p,a.still_t);
    }
}
}
std::vector<uint8_t> World::save_handoff() const {
    const auto& w=*d_;
    if(w.is_replica || w.agents.empty()) return {};
    try {
        live::Writer out;
        uint32_t version=4;      // (4: the posts)
        out(version,w.population.seed,w.road.length,w.clock,w.steps,w.rng.s,w.hrng.s,w.hours);
        out.list(w.agents,kMaxAgents,[&](const auto& a){decisions(out,a);});
        auto owners=[&](const auto& list) {
            out.list(list,65536,[&](const auto& p){out(p.user);});
        };
        owners(w.seats); owners(w.spots); owners(w.stops); owners(w.bays);
        out.list(w.bcar_user,kMaxAgents);
        auto town=w.population.history.empty()?std::string{}:w.population.encode();
        auto cars=w.commute?w.commute->moving():std::string{};
        out(town,cars);
        out.count(w.matches.size(),kMaxAgents);
        for (auto& m:w.matches) play(out,m);
        // The transfer envelope checks the complete image on the worker.
        return {out.bytes.begin(),out.bytes.end()};
    } catch(const std::exception&) { return {}; }
}

bool World::Impl::restore_handoff(const std::vector<uint8_t>& data) {
    if(data.size()<8 || data.size()>live::limit) return false;
    try {
        live::Reader in({reinterpret_cast<const char*>(data.data()),data.size()});
        uint32_t version=0,seed=0,r=0,h=0;
        float length=0,at=0,hour=0;
        int tick=0;
        in(version,seed,length,at,tick,r,h,hour);
        live::check((version==4) && seed==population.seed && std::abs(length-road.length)<.1f &&
            at>=0 && tick>=0 && tick<2000000000 && hour>=0 && hour<=24);
        std::vector<Agent> next;
        in.list(next,kMaxAgents,[&](auto& a){decisions(in,a);});
        live::check(!next.empty());
        auto ref=[](int id,size_t n){return id==-1 || size_t(id)<n;};
        auto agent=[&](int id){return ref(id,next.size());};
        for(auto& a:next) {
            live::check(a.kind<=Kind::Car && a.role<=Athlete && a.pose<=Pose::Run &&
                a.act<=uint8_t(Act::PickUp) && a.mood<=Mood::Gather && glm::length(a.pos)<1.e6f &&
                std::abs(a.speed)<250 && ref(a.seat,seats.size()) && ref(a.spot,spots.size()) &&
                ref(a.at_node,nodes.size()) && ref(a.home_seat,seats.size()) && ref(a.home_spot,spots.size()) &&
                agent(a.tennis_partner) && agent(a.hk_with) && a.hk_trail>=-1 && std::isfinite(a.hk_s+a.hk_side) && agent(a.car) && agent(a.officer) && agent(a.mate) && ref(a.post,posts.size()) &&
                a.zone<=zones.size() && ref(a.resident,population.history.size()) &&
                ref(a.bay,bays.size()) && ref(a.stop,stops.size()) &&
                a.cs<=OnRoute && a.cls<=Police && a.legs.size()==a.legs_rev.size() &&
                (a.cs!=OnPath || a.path.size()>=2));
            if(a.bus) live::check(ref(a.bus_at,bus_stops.size()) && ref(a.bus_last,bus_stops.size())
                && size_t(a.bus_next)<bus_stops.size());
            for(int rider:a.riders) live::check(agent(rider));
            for(int node:a.route) live::check(size_t(node)<nodes.size());
            for(auto& t:a.tasks) {
                live::check(t.type<=DoAct && t.pose<=Pose::Run);
                if(t.type==GoNode) live::check(ref(t.a,nodes.size()));
                if(t.type==DoAct) live::check(size_t(t.a)<std::size(kActTime));
                if(t.type==Sit) live::check(ref(t.a,seats.size()));
            }
            a.show_snap=true;
        }
        auto owners=[&](const auto& list) {
            std::vector<int> ids;
            in.list(ids,65536);
            live::check(ids.size()==list.size());
            for(int id:ids) live::check(agent(id));
            return ids;
        };
        auto seat=owners(seats),spot=owners(spots),stop=owners(stops),bay=owners(bays);
        std::vector<int> beach;
        in.list(beach,kMaxAgents);
        // The occupancy array is allocated lazily on the first guest's arrival.
        live::check(beach.empty() || beach.size()==bcars.bays.size());
        for(int id:beach) live::check(agent(id));
        std::string residentsData,cars;
        in(residentsData,cars);
        auto games=matches;
        {
            live::check(in.count(0,kMaxAgents)==games.size());
            for (auto& m:games) {
                live::check(m.first+2*m.side<=int(next.size()));
                play(in,m);
            }
        }
        in.end();
        auto people=population;
        if(!residentsData.empty()) live::check(people.restore(residentsData));
        if(!cars.empty()) live::check(commute && commute->restore_moving(cars));
        // Commit only after checking every table against the receiving island.
        population=std::move(people);
        matches=std::move(games);
        for(size_t i=0;i<seat.size();++i) seats[i].user=seat[i];
        for(size_t i=0;i<spot.size();++i) spots[i].user=spot[i];
        for(size_t i=0;i<stop.size();++i) stops[i].user=stop[i];
        for(size_t i=0;i<bay.size();++i) bays[i].user=bay[i];
        bcar_user=std::move(beach);
        suspended=std::move(next);
        steps=tick; clock=at; hours=hour; rng.s=r; hrng.s=h;
        shown.clear(); car_shown.clear(); shown_step=-1;
        return true;
    } catch(const std::exception& e) {
        std::fprintf(stderr,"[npc] incomplete handoff at %s\n",e.what());
        return false;
    }
}
}
