// WHO TAKES THE BUS, FROM THE PAVEMENT TO HIS SEAT AND BACK (2026-12-28; npc/bus_ride.h has the ways, tests/test_bus_ride.cpp)
//
// A commuter's states 1, 7, 2 and 6 (npc_people.cpp step_commuter has the others). Who gets off goes first, the front rows first and
// one after another; those who get on wait in line beside the door meanwhile. Each has a clock (cm_t) along his own way from then
// on: over the step, along the aisle, a turn, down on the seat. The bus waits for them (bus_holder), closes its doors, and goes.
#include "npc/npc_impl.h"

namespace vibe::npc {

busride::Kerb World::Impl::bus_kerb(const Agent& bus) const {
    busride::Kerb k;
    const glm::vec2 right(std::cos(bus.yaw),std::sin(bus.yaw));
    if (bus.bus_at>=0)
        for (const int i : {bus.bus_at,bus.bus_at^1}) {      // (at a station it may stand at the platform of the other way round)
            if (size_t(i)>=bus_stops.size()) continue;
            const glm::vec3 d=bus_stops[size_t(i)].kerb-bus.pos;
            const float edge=glm::dot(glm::vec2(d.x,d.z),right);
            if (edge<1.6f || edge>3.2f) continue;
            k.edge=edge;
            break;
        }
    const auto up=[&](float x) {
        const glm::vec3 p=bus_point(bus,x,-busride::kDoor,0);
        return stop_floor({p.x,p.z},ground_h ? ground_h(p.x,p.z) : bus.pos.y)-bus.pos.y;
    };
    k.road=std::clamp(up(1.46f),-.25f,.25f);
    k.top=std::clamp(up(k.edge+.4f),k.road-.1f,k.road+.35f);
    return k;
}

// In the bus's metres (npc/bus_ride.h) and in the world.
glm::vec3 World::Impl::from_bus(const Agent& bus, glm::vec3 p) const { return bus_point(bus,p.x,-p.z,p.y); }
glm::vec3 World::Impl::to_bus(const Agent& bus, glm::vec3 p) const {
    const glm::vec3 d=p-bus.pos;
    const float s=std::sin(bus.yaw), c=std::cos(bus.yaw);
    return {d.x*c+d.z*s,d.y,-d.x*s+d.z*c};
}

// Straight to `to`, unless a bus stands in between: then round its nearer end, corner by corner. (Whoever came from across the road
// walked into its side and stayed there until it left.)
glm::vec3 World::Impl::round_bus(glm::vec3 from, glm::vec3 to) const {
    constexpr float hw=1.25f+.42f, hl=4.45f+.42f, off=.30f;
    for (const uint32_t i : open_buses) {
        if (i>=agents.size()) continue;
        const Agent& bus=agents[i];
        if (glm::distance(glm::vec2(bus.pos.x,bus.pos.z),glm::vec2(from.x,from.z))>16.f || std::abs(bus.pos.y-from.y)>2.f) continue;
        const glm::vec3 a=to_bus(bus,from), b=to_bus(bus,to);
        float in=0, out=1;      // (which part of the way lies in its outline)
        for (const auto& [p,q,h] : {std::array<float,3>{a.x,b.x,hw},std::array<float,3>{a.z,b.z,hl}}) {
            if (std::abs(q-p)<1e-4f) { if (std::abs(p)>=h) in=2; continue; }
            const float u=(-h-p)/(q-p), v=(h-p)/(q-p);
            in=std::max(in,std::min(u,v)); out=std::min(out,std::max(u,v));
        }
        if (in>=out) continue;
        // (behind it when it is much the same: nobody steps out before a bus)
        const float end=std::abs(a.z-hl)+std::abs(b.z-hl)<std::abs(a.z+hl)+std::abs(b.z+hl)+1.5f ? 1.f : -1.f;
        const float side=a.z*end<hl+.1f ? (a.x<0 ? -1.f : 1.f) : (b.x<0 ? -1.f : 1.f);
        const glm::vec3 p=from_bus(bus,{side*(hw+off),0,end*(hl+off)});
        return {p.x,to.y,p.z};
    }
    return to;
}

// The way of somebody who is getting in (cm_state 7; `from`: where in the world he set off) or out (6).
busride::Ride World::Impl::bus_ride(const Agent& a, const Agent& bus) const {
    const auto kerb=bus_kerb(bus);
    return a.cm_state==7 ? busride::way_in(a.cm_seat,to_bus(bus,a.from),kerb) : busride::way_out(a.cm_seat,kerb);
}
bool World::Impl::bus_gets_off(const Agent& a, const Agent& bus) const {
    return a.cm_state==2 && bus.bus_at>=0 && size_t(bus.bus_at)<bus_stops.size() && bus_stops[size_t(bus.bus_at)].place==a.cm_to;
}

void World::Impl::passenger_put(Agent& a, const Passenger& r) {
    a.pos=r.pos; a.yaw=wrap_pi(r.yaw); a.speed=a.walk_v=r.speed; a.style=0;
    a.own_floor=r.own_floor;
    a.act=uint8_t(Act::None); a.act_t=0;
    if (r.progress<1) {
        a.pos=r.feet; a.aim=r.aim; a.pose=Pose::Stand;
        a.act=uint8_t(r.rising ? Act::StandUp : Act::SitDown);
        a.act_t=kActTime[a.act]*r.progress;
    } else if (r.seat_lift>0) {
        a.pos.y+=r.seat_lift; a.pose=Pose::Sit; a.style=kStyleRider;
    } else a.pose=a.speed>.05f ? Pose::Walk : Pose::Stand;
}

bool World::Impl::bus_doors(const Agent& c) const { return c.bus && std::abs(c.speed)<.1f && c.bus_wait>(c.regional ? 0.f : kBusDoorsShut); }

bool World::Impl::bus_join(Agent& a) {
    const int me=int(&a-agents.data());
    const BusStop& st=bus_stops[size_t(a.cm_stop)];
    for (size_t b=0;b<agents.size();++b) {
        Agent& bus=agents[b];
        if (!bus.bus || bus.bus_at!=a.cm_stop || bus.gone>0) continue;
        // (not when it is about to go. At a station: with the time to walk to its bay, and only to one on this platform)
        float walk=glm::distance(bus.pos,a.pos)/1.f;
        for (const Agent& o : agents) if (o.role==Commuter && o.cm_bus==int(b) && o.gone<=0 && (o.cm_state==1 || bus_gets_off(o,bus))) walk+=busride::kApart;      // (and the line before him)
        if (st.lines.empty() ? bus.bus_wait<4.f || bus.bus_dwell+walk>kBusDwellMax-14.f : bus.bus_wait<4.f+walk || !station_line(bus)->home) continue;
        const int k=busride::pick_seat(bus.bus_seats,uint32_t(me)+uint32_t(steps));
        if (k<0) return false;
        bus.bus_seats|=1u<<k;
        a.cm_bus=int(b); a.cm_seat=k; a.cm_state=1; a.cm_leg=0; a.cm_t=.25f*float(me%5);
        return true;
    }
    return false;
}

void World::Impl::step_bus_rider(Agent& a, float dt) {
    const int me=int(&a-agents.data());
    Agent& bus=agents[size_t(a.cm_bus)];
    const auto world=[&](Passenger r) {
        r.pos=from_bus(bus,r.pos); r.feet=from_bus(bus,r.feet); r.aim=from_bus(bus,r.aim);
        r.yaw+=bus.yaw; r.own_floor=true;
        return r;
    };
    // The way ahead, for the body: it leans into a turn before it is there, and stops with its feet together.
    const auto walk_on=[&](const busride::Ride& w) {
        passenger_put(a,world(w.trip.at(a.cm_t)));
        passenger_ahead(size_t(me),[&](float t) { return world(w.trip.at(a.cm_t+t)); });
    };
    const auto others=[&](auto&& f) {      // everybody else who has to do with this bus
        for (const Agent& o : agents) if (&o!=&a && o.role==Commuter && o.cm_bus==a.cm_bus && o.gone<=0) f(o);
    };
    switch (a.cm_state) {
    case 1: {       // in line beside the door; in when he is the first, the door is open and everybody who gets off is out of it
        const bool late=bus.bus_dwell>bus_dwell_max(bus)-11.f;
        if (!bus.bus || bus.bus_at!=a.cm_stop || late) {      // (it left without him, or is about to: the next one)
            bus.bus_seats&=~(1u<<a.cm_seat); a.cm_state=5; a.cm_bus=-1; a.cm_seat=-1;
            n_bus_left_behind+=late;
            break;
        }
        a.ped=true; a.ped_at=a.pos;
        if (a.cm_t>0) { a.cm_t-=dt; break; }
        const auto kerb=bus_kerb(bus);
        // (the line forms by how far from the door they waited, so that nobody walks round another)
        const glm::vec3 head=from_bus(bus,busride::queue(0,kerb));
        const auto way_to=[&](const Agent& o) { return glm::distance(glm::vec2(o.cm_spot.x,o.cm_spot.z),glm::vec2(head.x,head.z)); };
        const float mine=way_to(a);
        int before=0;
        float next=-1e9f;      // s until the last one before him was in the doorway, and the gap after that
        bool leaving=false;
        others([&](const Agent& o) {
            if (o.cm_state==1) { const float d=way_to(o); before+=d<mine || (d==mine && &o<&a); }
            else if (o.cm_state==7) next=std::max(next,bus_ride(o,bus).door-o.cm_t+busride::kApart);
            else if (o.cm_state==6) leaving=leaving || o.cm_t<bus_ride(o,bus).clear;
            else if (bus_gets_off(o,bus)) leaving=true;
        });
        const glm::vec3 local=to_bus(bus,a.pos), spot=busride::queue(before,kerb);
        const float off=glm::distance(glm::vec2(local.x,local.z),glm::vec2(spot.x,spot.z));
        if (!before && !leaving && off<1.4f && bus_doors(bus) && bus.bus_dwell>1.5f) {
            const auto start=busride::set_off(a.cm_seat,local,a.walk_v,kerb);
            const auto way=busride::way_in(a.cm_seat,start.from,kerb);
            const bool time=bus.bus_dwell+way.trip.total()-start.at<bus_dwell_max(bus);
            if (time && way.door-start.at>=next) {
                a.cm_state=7; a.cm_leg=0; a.cm_t=start.at; a.from=from_bus(bus,start.from);
                break;
            }
        }
        if (walk_ground(a,from_bus(bus,spot),dt)) {
            const glm::vec2 d=glm::vec2(bus_door_out(bus).x,bus_door_out(bus).z)-glm::vec2(a.pos.x,a.pos.z);
            a.yaw=wrap_pi(a.yaw+std::clamp(wrap_pi(yaw_of(d)-a.yaw),-2.5f*dt,2.5f*dt));
        }
        break; }
    case 7: {       // up the step, along the aisle and down on his seat
        const auto way=bus_ride(a,bus);
        const float yaw=a.yaw;
        a.cm_t+=dt;
        walk_on(way);
        if (a.cm_t<1.5f) a.yaw=wrap_pi(yaw+std::clamp(wrap_pi(a.yaw-yaw),-5.f*dt,5.f*dt));      // (from how he stood in the line)
        if (a.cm_t>=way.trip.total()) { a.cm_state=2; a.cm_t=0; }
        break; }
    case 2: {       // riding: in his seat, carried
        passenger_put(a,world(busride::seated(a.cm_seat)));
        passenger_ahead(size_t(me),[&](float) { return world(busride::seated(a.cm_seat)); });
        a.cm_t=0;
        if (!bus_gets_off(a,bus) || !bus_doors(bus) || bus.bus_dwell<.5f) break;
        // His turn? The front rows first; and never two in the doorway.
        bool wait=false;
        float next=-1e9f;
        others([&](const Agent& o) {
            if (bus_gets_off(o,bus)) wait=wait || busride::turn_out(o.cm_seat)*32+o.cm_seat<busride::turn_out(a.cm_seat)*32+a.cm_seat;
            else if (o.cm_state==6) next=std::max(next,bus_ride(o,bus).door-o.cm_t+busride::kApart);
        });
        if (!wait && busride::way_out(a.cm_seat,bus_kerb(bus)).door>=next) a.cm_state=6;
        break; }
    case 6: {       // up from the seat, along the aisle, down the step and away
        const auto way=bus_ride(a,bus);
        a.cm_t+=dt;
        walk_on(way);
        if (a.cm_t<way.clear) break;
        bus.bus_seats&=~(1u<<a.cm_seat);
        a.cm_place=bus_stops[size_t(bus.bus_at>=0 ? bus.bus_at : a.cm_stop)].place;
        a.cm_from=bus.bus_at>=0 ? bus.bus_at : a.cm_stop;
        if (!bus_stops[size_t(a.cm_from)].lines.empty() && !station_line(bus)->home) a.cm_from^=1;      // (it stands at the platform of the other way round)
        a.cm_bus=-1; a.cm_seat=-1; a.cm_leg=0; a.cm_state=3;
        commuter_plan(a);
        break; }
    default: break;
    }
}

}  // namespace vibe::npc
