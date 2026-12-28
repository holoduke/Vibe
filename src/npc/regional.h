#pragma once
#include "npc/timed_way.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::npc {
// Westbound runway 27. Positions are metres in the home island frame.
// Keep the runway through backtracking and the A connector. The passenger
// stand lies beyond the parallel taxiway, east of the S6 traffic.
struct Regional {
    enum Phase { Away, Approach, Missed, Roll, Turn, Backtrack, Exit, Apron,
                 Stand, Push, LineUp, Depart, Climb };
    Phase phase = Away;
    float t = 0, wait = 20, v = 0, yaw = 0, pitch = 0;
    glm::vec3 p{0};
    unsigned journey = 0, arrivals = 0;
    static constexpr int seats = 4, passengers = seats * 2;
    static constexpr float pi = 3.14159265f, ground = 66.04f;
    static constexpr float visit = 204;
    bool held() const { return (phase >= Approach && phase <= Apron) || phase == Push ||
                               phase == LineUp || phase == Depart || (phase == Climb && p.y < ground+65); }
    bool stairs() const { return phase == Stand && t > 1 && t < visit-1; }
    // The stand is level, facing north. Keep the final two seconds in
    // reserve while a visitor is in the cabin or on the folding steps.
    static constexpr float deck=1.447f, cushion=1.906f, seatX=.606f;
    bool visitor=false;
    // A committed passenger moves in aisle coordinates. A visitor on
    // the stairs still holds the aircraft at the stand.
    bool passenger=false;
    float aisle=0;
    bool inside(glm::vec3 centre) const {
        const auto d=centre-p;
        return stairs() && std::abs(d.y-(deck+.9f))<.32f &&
               std::abs(d.x)<.8f && d.z>-5.38f && d.z<2.48f;
    }
    bool board(glm::vec3 centre) {
        if (!inside(centre)) return false;
        aisle=std::clamp(centre.z-p.z,-5.f,2.1f);
        passenger=true;
        visitor=false;
        return true;
    }
    glm::vec3 world(glm::vec3 q) const {
        const float z=q.z*std::cos(pitch)+q.y*std::sin(pitch);
        return p+glm::vec3(q.x*std::cos(yaw)-z*std::sin(yaw),
                           q.y*std::cos(pitch)-q.z*std::sin(pitch),
                           q.x*std::sin(yaw)+z*std::cos(yaw));
    }
    glm::vec3 passenger_centre() const {
        return world({0,deck,aisle})+glm::vec3(0,.9f,0);
    }
    void walk(float forward, float right, float look, float dt) {
        const float speed=forward*std::cos(look-yaw)-right*std::sin(look-yaw);
        aisle=std::clamp(aisle-std::clamp(speed,-1.f,1.f)*1.6f*dt,-5.f,2.1f);
    }
    bool can_jump() const { return passenger && phase==Climb && p.y>ground+18; }
    void jump(glm::vec3& centre,glm::vec3& velocity) {
        passenger=false;
        centre=world({2.1f,deck+.9f,-5});
        velocity=glm::vec3(std::sin(yaw),.13f,-std::cos(yaw))*v+
                 glm::vec3(std::cos(yaw)*6.f,-2.f,std::sin(yaw)*6.f);
    }
    bool aboard(glm::vec3 foot) const {
        const auto d=foot-p;
        return stairs() && d.y>-.6f && d.y<4.f &&
            ((std::abs(d.x)<1.32f && d.z>-5.9f && d.z<3.f) ||
             (d.x>=0 && d.x<4.2f && std::abs(d.z+5)<.85f));
    }
    template<class Box> void walk_boxes(Box put) const {
        if (phase!=Stand) return;
        auto box=[&](float x,float y,float z,float X,float Y,float Z) {
            put(p+glm::vec3(x,y,z),p+glm::vec3(X,Y,Z));
        };
        box(-.82f,1.08f,-5.62f,.82f,deck,2.67f);
        box(-.73f,3.54f,-5.62f,.73f,3.72f,2.67f);
        box(-1.08f,1.1f,-5.62f,-.85f,3.18f,2.67f);
        box(.85f,1.1f,-4.52f,1.08f,3.18f,2.67f);
        box(-.88f,1.1f,-5.63f,.99f,3.52f,-5.57f);
        box(-.41f,deck,-5.59f,.44f,3.36f,-5.397f);
        box(-.88f,1.1f,2.63f,.88f,3.52f,2.71f);
        box(-.85f,deck,-5.5f,-.362f,2.9f,-4.47f);
        for (float x : {-seatX, seatX})
            box(x-.204f,deck,-4.11f,x+.204f,2.55f,2.22f);
        if (!stairs()) {
            box(.85f,1.1f,-5.62f,1.08f,3.18f,-4.52f);
            return;
        }
        box(.78f,1.4f,-5.48f,1.175f,deck,-4.52f);
        for (int k=0;k<treads;++k) {
            const float x=treadAt+going*k, y=1.44f-riser*k;
            box(x,0,-5.48f,x+going,y,-4.52f);
            for (float z : {-5.48f,-4.52f})
                box(x,0,z-.025f,x+going,y+.94f,z+.025f);
        }
    }
    // What a foot stands on there: a tread of the stairs or the cabin's
    // deck, `under` where the jet has neither within a step of the foot.
    static constexpr int treads=9;
    static constexpr float treadAt=.99f, going=.31f, riser=.16f;
    float floor(float x,float z,float footY,float under) const {
        if (!stairs()) return under;
        const float dx=x-p.x, dz=z-p.z;
        float y=-1;
        if (std::abs(dz+5)<.48f && dx>.82f && dx<treadAt+going*treads)
            y=dx<treadAt ? deck : 1.44f-riser*int((dx-treadAt)/going);
        else if (std::abs(dx)<=.82f && dz>-5.62f && dz<2.67f) y=deck;
        y+=p.y;
        return y>under && y<footY+.6f ? y : under;
    }
    bool wheels() const { return p.y < ground+180 && phase != Away; }
    // A circular shuttle route. At the aircraft the right doors face west,
    // at Operations they face east. Both stops have zero velocity.
    float shuttle_angle(float when) const {
        if (phase!=Stand) return 0;
        return pi*(ease((when-busOut)/busRide)+ease((when-busBack)/busRide));
    }
    float shuttle_angle() const { return shuttle_angle(t); }
    static constexpr float busOut=40, busBack=143, busRide=19;
    float shuttle_speed() const {
        const float u=std::clamp((t-(t<100 ? busOut : busBack))/busRide,0.f,1.f);
        return phase==Stand ? 13*pi*6*u*(1-u)/busRide : 0;
    }
    glm::vec3 shuttle() const { return shuttle(t); }
    glm::vec3 shuttle(float when) const {
        const float a=shuttle_angle(when);
        return {1331-13*std::cos(a),ground,-509+13*std::sin(a)};
    }
    bool doors() const {
        return phase==Stand && (t<busOut-1 || (t>busOut+busRide+1 && t<busBack-1) || (t>busBack+busRide+1 && t<200));
    }
    // Two groups alternate. Count actual arrivals so an aborted approach
    // cannot exchange the manifest or teleport people waiting landside.
    bool outbound(int id) const { return unsigned(id / seats) == (arrivals & 1u); }
    // Seconds into the visit: the first off the jet at its door, the last
    // aboard at its door, the first up from the seat in the shuttle at
    // Operations, the last down on one there. The others follow by `gap`.
    static constexpr float unloadAt=6.2f, boardAt=195.9f, hallAt=59.f, shuttleAt=138.f, gap=2.1f;
    struct Rider {
        glm::vec3 pos;
        float yaw, speed;
        bool visible;
        float seat_lift=0, progress=1;
        bool rising=false;
        glm::vec3 feet{}, aim{};
        bool own_floor=false;   // on the stairs, in the cabin or in the bus: `pos` is the floor there, whatever the ground is
        bool aboard=false;      // in the shuttle: moves with it
    };
    // FROM SEAT TO SEAT (2026-12-28, the owner: "people stepping in the airplane ... from walking instant at higher position").
    // A passenger gets up, turns, walks the whole way - along the cabin, down the treads, over the apron, up the bus's step and
    // into its aisle - turns again and sits down. Nobody is put anywhere. The other group makes the same way backwards.
    struct Trip {
        static constexpr float sit=2.4f, turn=.7f;
        Rider from, to;
        TimedWay way;
        float total() const { return 2*(sit+turn)+way.total(); }
        // Which moment of the trip passes point k of the way.
        float passes(int k) const { return sit+turn+way.when[k]; }
        Rider at(float s, bool back) const {
            if (s<=0) return from;
            if (s>=total()) return to;
            const float walked=s-sit-turn, left=way.total()-walked;
            const bool first=walked<=0;
            if (first || left<=0) {
                const Rider& seat=first ? from : to;
                const float off=(first ? -walked : -left);      // seconds away from the walk
                const float heading=way.facing(first ? 0 : way.total())+(back ? pi : 0);
                Rider r=seat;
                r.yaw=heading+std::remainder(seat.yaw-heading,2*pi)*ease(off/(turn+.35f*sit));
                r.feet=first ? way.at[0] : way.at[way.n-1];
                r.speed=0;
                if (off<=turn) {
                    r.pos=r.feet; r.seat_lift=0;
                    return r;
                }
                const float u=std::clamp((off-turn)/sit,0.f,1.f);
                r.aim=seat.pos+glm::vec3(0,seat.seat_lift,0);
                r.pos=glm::mix(r.feet,seat.pos,ease(u));
                r.rising=first!=back;
                r.progress=r.rising ? 1-u : u;
                return r;
            }
            const auto q=way.step(walked);
            Rider r{q.pos,way.facing(walked)+(back ? pi : 0),glm::length(q.velocity),true};
            return r;
        }
    };
    // Each manifest has a row in departure_hall.py. On the shorter gate
    // walk both groups can be in the lounge during a turnaround.
    static glm::vec3 pickup(int id) {
        return {1361.2f + .86f*(id%seats), 66.2f, -494.f - 3.f*(id/seats)};
    }
    static Rider waiting(int id) { return {pickup(id),0,0,true,.5f}; }

    // The shuttle where it stands for its passengers, in its own metres
    // (tools/bus/make_bus.py): at the jet it looks south, its doors west.
    static glm::vec3 in_bus(bool atHall, float right, float ahead, float up) {
        const float s=atHall ? 1.f : -1.f;
        return {(atHall ? 1344.f : 1318.f)+s*right,ground+up,-509.f-s*ahead};
    }
    static constexpr float busFloor=.62f, busStep=.40f, busCushion=1.06f;
    // The first in goes to the back and comes out last, each to the aisle
    // seat of a row of its own: nobody has to climb past a neighbour.
    static float bus_row(int i) { return -1.f+.8f*i; }
    static float bus_side(int i) { return i%2 ? 1.f : -1.f; }
    static Rider bus_seat(int i, bool atHall) {
        Rider r{in_bus(atHall,.40f*bus_side(i),bus_row(i),busFloor),atHall ? 0 : pi,0,true,busCushion-busFloor};
        r.own_floor=r.aboard=true;
        return r;
    }
    // Between the bus's aisle and the pavement: `out` from the seat to the
    // door, else from the door to the seat.
    static void bus_way(TimedWay& w, int i, bool atHall, bool out) {
        const float row=bus_row(i);
        const glm::vec3 q[]={
            {2.2f,2.65f,0},{1.46f,2.65f,0},{.95f,2.65f,busStep},{.45f,2.65f,busFloor},
            {0,2.40f,busFloor},{0,row,busFloor},{.17f*bus_side(i),row,busFloor}};
        const float pace[]={1.42f,1.15f,.75f,.75f,.95f,1.0f,.8f};
        constexpr int n=int(sizeof(q)/sizeof(q[0]));
        for (int k=0;k<n;++k) {
            const auto& c=q[out ? n-1-k : k];
            const auto at=in_bus(atHall,c.x,c.y,c.z);
            if (!w.n) w.begin(at);
            else w.to(at,out ? pace[n-k] : pace[k]);
        }
    }

    // Positions from make_regional.py. Keep the same people in the window
    // seats through taxi and departure, using the aircraft's pitch and yaw.
    static float cabin_row(int i) { return 3.88f-1.46f*i; }
    Rider cabin_seat(int i) const {
        const float side=i%2 ? -1.f : 1.f, row=cabin_row(i);
        const float h=cushion*std::cos(pitch)+row*std::sin(pitch);
        const float f=row*std::cos(pitch)-cushion*std::sin(pitch);
        const float x=seatX*side;
        Rider r{p+glm::vec3(x*std::cos(yaw)+f*std::sin(yaw),h-(cushion-deck),
                            x*std::sin(yaw)-f*std::cos(yaw)),yaw,0,true,cushion-deck};
        r.own_floor=true;
        return r;
    }
    // Cabin seat to bus seat. Points 3 and 4 are the head and the foot of
    // the stairs: a body's height runs through the middles of the treads.
    static constexpr int doorPoint=3;
    Trip apron_trip(int i) const {
        const float side=i%2 ? -1.f : 1.f, row=cabin_row(i);
        const float head=treadAt+.5f*going-(deck-1.44f)*going/riser;
        Trip r;
        r.from=cabin_seat(i);
        r.to=bus_seat(i,false);
        r.way.begin(p+glm::vec3(side*.244f,deck,-row));
        r.way.to(p+glm::vec3(0,deck,-row),.8f);
        r.way.to(p+glm::vec3(0,deck,-5),1.22f);
        r.way.to(p+glm::vec3(head,deck,-5),.9f);
        r.way.to(p+glm::vec3(head+deck*going/riser,0,-5),.56f);
        bus_way(r.way,i,false,false);
        return r;
    }
    static Trip hall_trip(int id, bool leaving) {
        // Pass through the automatic gate, then around the end of the seat rails.
        const float side = leaving ? -.46f : .46f;
        const float hall = -501.5f + side, front = 1366.5f-side;
        const auto seat=pickup(id);
        constexpr float floor = 66.2f, pace = 1.42f;
        Trip r;
        r.from=bus_seat(id%seats,true);
        r.to=waiting(id);
        bus_way(r.way,id%seats,true,true);
        for (glm::vec3 q : {glm::vec3(1347.f+side,ground,hall-1.f),glm::vec3(1348.f,ground,hall),
                            glm::vec3(1349.7f,floor,hall),glm::vec3(front-1,floor,hall),glm::vec3(front,floor,hall+1),
                            glm::vec3(front,floor,seat.z-2.25f),glm::vec3(front-.75f,floor,seat.z-1.5f),
                            glm::vec3(seat.x+.2f,floor,seat.z-1.5f)})
            r.way.to(q,pace);
        r.way.to(seat-glm::vec3(0,0,.65f),.9f);
        return r;
    }
    // Both walks of passenger `id` in this visit, and where the visit's
    // clock is along them (from the jet's side to the hall's; before the
    // start and past the end: seated).
    struct Itinerary { Trip apron, hall; bool back; };
    Itinerary itinerary(int id) const {
        return {apron_trip(id%seats),hall_trip(id,outbound(id)),outbound(id)};
    }
    struct Clock { float apron, hall; };
    static Clock clock(const Itinerary& w, int id, float t) {
        const float off=gap*(id%seats), last=gap*(seats-1)-off, door=w.apron.passes(doorPoint);
        if (!w.back) return {t-unloadAt-off+door,t-hallAt-last};
        return {boardAt-off-t+door,shuttleAt-last-t};
    }
    // Seated in the shuttle between the two walks.
    bool riding(int id) const {
        if (phase != Stand) return false;
        const auto w=itinerary(id);
        const Clock c=clock(w,id,t);
        return c.apron>=w.apron.total() && c.hall<=0;
    }
    Rider rider(int id) const {
        if (phase == Stand) return rider(itinerary(id),id,t);
        if (!outbound(id)) return waiting(id);
        if (phase>=Roll && (passenger || p.y<ground+180)) return cabin_seat(id%seats);
        return {{0,0,0},0,0,false};
    }
    // The same at another moment of the visit.
    Rider rider(const Itinerary& w, int id, float when) const {
        const Clock c=clock(w,id,when);
        const bool inHall=c.hall>0;
        Rider r=inHall ? w.hall.at(c.hall,w.back) : w.apron.at(c.apron,w.back);
        if (!inHall && c.apron>=w.apron.total()) {      // riding: the seat goes round with the bus
            const float a=shuttle_angle(when), s=std::sin(pi-a), k=std::cos(pi-a);
            const float right=.40f*bus_side(id%seats), ahead=bus_row(id%seats);
            r.pos=shuttle(when)+glm::vec3(k*right+s*ahead,busFloor,s*right-k*ahead);
            r.yaw=pi-a;
        }
        const float up=r.pos.y-ground;
        r.aboard=r.aboard || (std::abs(r.pos.x-(inHall ? 1344.f : 1318.f))<1.9f && r.pos.z>-513.5f && r.pos.z<-504.5f);
        r.own_floor=up>.01f && (r.aboard || !inHall);
        r.yaw=std::remainder(r.yaw,2*pi);
        return r;
    }
    void start(Phase s) {
        if (s == Stand && phase != Stand) {
            ++arrivals;
            p={1300,ground,-514}; yaw=pitch=v=0;
        }
        phase=s; t=0;
    }
    static float ease(float x) { x=std::clamp(x,0.f,1.f); return x*x*(3-2*x); }
    void step(float dt, float hour, bool occupied, bool apronBlocked) {
        while (dt > 0) {
            float h = std::min(dt,.05f);
            dt -= h;
            tick(h,hour,occupied,apronBlocked);
            // Match engine/airfield.h level along the sloped runway.
            if (phase>=Roll && phase<=Depart)
                p.y=ground+.01f*std::clamp(1000-p.x,0.f,900.f);
        }
    }
    void tick(float h, float hour, bool occupied, bool blocked) {
        constexpr float west=-pi*.5f, east=pi*.5f;
        t += h;
        switch (phase) {
        case Away:
            wait -= h;
            if (wait<=0 && hour>=6 && hour<21 && !occupied && !blocked) {
                ++journey;
                p={21380,ground+1053,-330}; v=112; yaw=west; pitch=-.052f;
                start(Approach);
            }
            break;
        case Approach: {
            if (occupied || (blocked && p.x<2400)) { start(Missed); break; }
            v=61+51*ease((p.x-2100)/14500);
            p.x=std::max(1120.f,p.x-v*h);
            const float d=p.x-1120;
            p.y=ground+.052f*d*(d<160 ? d/160 : 1);
            pitch=.055f-.107f*ease(d/220);
            if (d<=0) start(Roll);
            break;
        }
        case Missed:
            pitch=std::min(.15f,pitch+.12f*h);
            v=std::min(120.f,v+3*h); p.x-=v*h;
            p.y=std::max(ground+.01f*std::clamp(1000-p.x,0.f,900.f),p.y+v*std::sin(pitch)*h);
            if (p.x<-19000) { wait=30; start(Away); }
            break;
        case Roll:
            pitch=std::max(0.f,pitch-.025f*h);
            v=std::max(5.f,v-h*3.1f); p.x-=v*h;
            if (v<=5) start(Turn);
            break;
        case Turn: {
            const float a=std::min(pi,t*.5f), prev=std::max(0.f,(t-h)*.5f);
            p.x-=10*(std::sin(a)-std::sin(prev)); p.z=-320-10*std::cos(a); yaw=west-a;
            if (a>=pi) { yaw=east; start(Backtrack); }
            break;
        }
        case Backtrack:
            v=std::min({v+h,14.f,6.f+.35f*(1280-p.x)});
            p.x=std::min(1280.f,p.x+h*v);
            p.z=std::max(-330.f,p.z-h*.75f);
            if (p.x>=1280) start(Exit);
            break;
        case Exit: {
            float a=std::min(east,t*.30f);
            p.x=1280+20*std::sin(a); p.z=-350+20*std::cos(a); yaw=east-a;
            if (a>=east) start(Apron);
            break;
        }
        case Apron:
            if (blocked && p.z < -380) break;
            p.z=std::max(-514.f,p.z-h*std::min(6.f,std::sqrt(3.f*(514+p.z))));
            if (p.z<=-514) start(Stand);
            break;
        case Stand:
            if (visitor) t=std::min(t,visit-2);
            if (t>=visit && !occupied && !blocked) start(Push);
            break;
        case Push: {
            // Reverse, turn nose east, then pull forward onto connector A.
            if (blocked || occupied) { t-=h; break; }
            if (t<=8) { p.z=-514+3*t; break; }
            yaw=std::min(east,(t-8)*.25f);
            p.x=1289+11*std::cos(yaw); p.z=-490+11*std::sin(yaw);
            if (yaw>=east) start(LineUp);
            break;
        }
        case LineUp:
            if (occupied || blocked) break;
            if (yaw<pi) {
                yaw=std::min(pi,yaw+h*.25f);
                p.x=1289-11*std::cos(yaw); p.z=-468-11*std::sin(yaw);
                break;
            }
            if (p.z < -350) { p.z=std::min(-350.f,p.z+5*h); break; }
            yaw=std::min(pi+east,yaw+h*.25f);
            p.x=1280+20*std::cos(yaw-pi); p.z=-350+20*std::sin(yaw-pi);
            if (yaw>=pi+east) { yaw=west; v=5; start(Depart); }
            break;
        case Depart:
            v=std::clamp(v+h*(occupied && v<40 ? -5.f : 3.45f),0.f,65.f);
            p.x-=h*v; pitch=.12f*ease((v-51)/14);
            if (v>=63) start(Climb);
            break;
        case Climb:
            v=std::min(133.f,v+h*2); p.x-=v*h; p.y+=h*v*.13f;
            pitch=.13f;
            if (p.x<-19000) { wait=150; start(Away); }
            break;
        }
    }
};
} // namespace vibe::npc
