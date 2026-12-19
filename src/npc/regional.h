#pragma once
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
        for (int k=0;k<9;++k) {
            const float x=.99f+.31f*k, y=1.44f-.16f*k;
            box(x,0,-5.48f,x+.31f,y,-4.52f);
            for (float z : {-5.48f,-4.52f})
                box(x,0,z-.025f,x+.31f,y+.94f,z+.025f);
        }
    }
    bool wheels() const { return p.y < ground+180 && phase != Away; }
    // A circular shuttle route. At the aircraft the right doors face west,
    // at Operations they face east. Both stops have zero velocity.
    float shuttle_angle() const {
        if (phase!=Stand) return 0;
        return pi*(ease((t-34)/19)+ease((t-143)/19));
    }
    glm::vec3 shuttle() const {
        const float a=shuttle_angle();
        return {1331-13*std::cos(a),ground,-509+13*std::sin(a)};
    }
    bool doors() const { return phase==Stand && (t<33 || (t>54 && t<142) || (t>163 && t<200)); }
    // Two groups alternate. Count actual arrivals so an aborted approach
    // cannot exchange the manifest or teleport people waiting landside.
    bool outbound(int id) const { return unsigned(id / seats) == (arrivals & 1u); }
    static constexpr float unloadAt=5.f, boardAt=198.f, shuttleAt=124.f;
    bool riding(int id) const {
        if (phase != Stand) return false;
        const float gap = 2.1f * (id % seats);
        return outbound(id) ? t >= shuttleAt-gap && t <= boardAt-gap-20/1.35f
                            : t >= unloadAt+gap+20/1.35f && t <= 55+gap;
    }
    struct Rider {
        glm::vec3 pos;
        float yaw, speed;
        bool visible;
        float seat_lift=0, progress=1;
        bool rising=false;
        glm::vec3 feet{}, aim{};
    };
    // Drive the existing sit/stand clips from the service clock. The actor
    // stays on the floor during a clip and the hips aim at the cushion.
    static Rider change_seat(Rider seat,glm::vec3 feet,float seconds,bool rising) {
        constexpr float transition=1.8f;
        if (seconds>=transition) return seat;
        seat.feet=feet;
        seat.aim=seat.pos+glm::vec3(0,seat.seat_lift,0);
        const float u=std::clamp(seconds/transition,0.f,1.f);
        seat.pos=glm::mix(feet,seat.pos,ease(u));
        seat.progress=rising ? 1-u : u;
        seat.rising=rising;
        return seat;
    }
    // Each manifest has a row in departure_hall.py. On the shorter gate
    // walk both groups can be in the lounge during a turnaround.
    static glm::vec3 pickup(int id) {
        return {1361.2f + .86f*(id%seats), 66.2f, -494.f - 3.f*(id/seats)};
    }
    static Rider waiting(int id) { return {pickup(id),0,0,true,.5f}; }

    // Positions from make_regional.py. Keep the same people in the window
    // seats through taxi and departure, using the aircraft's pitch and yaw.
    Rider cabin(int i, bool boarding, float seconds) const {
        const float side=i%2 ? -1.f : 1.f, row=3.88f-1.46f*i;
        constexpr float speed=1.22f;
        float d=seconds*speed;
        constexpr float beside=.244f;
        const float walk=1.05f+5-row+beside;
        if (d>=walk) {
            const float h=cushion*std::cos(pitch)+row*std::sin(pitch);
            const float f=row*std::cos(pitch)-cushion*std::sin(pitch);
            const float x=seatX*side;
            Rider seat{p+glm::vec3(x*std::cos(yaw)+f*std::sin(yaw),h-(cushion-deck),
                                   x*std::sin(yaw)-f*std::cos(yaw)),yaw,0,true,cushion-deck};
            return change_seat(seat,p+glm::vec3(side*beside,deck,-row),(d-walk)/speed,!boarding);
        }
        const float turn=boarding ? pi : 0;
        if (d<1.05f) return {p+glm::vec3(1.05f-d,deck,-5),turn+pi*.5f,speed,true};
        d-=1.05f;
        if (d<5-row) return {p+glm::vec3(0,deck,d-5),turn,speed,true};
        return {p+glm::vec3(side*(d-5+row),deck,-row),turn-side*pi*.5f,speed,true};
    }
    static Rider terminal(int id, bool leaving, float seconds) {
        // Pass through the automatic gate, then around the end of the seat rails.
        const float side = leaving ? -.46f : .46f;
        const float hall = -501.5f + side, front = 1366.5f-side;
        const auto seat=pickup(id);
        constexpr float floor = 66.2f;
        const auto feet=seat-glm::vec3(0,0,.65f);
        const glm::vec3 path[] = {
            {1345.5f,ground,-511.65f}, {1347.f+side,ground,hall-1.f},
            {1348.f,ground,hall}, {1349.7f,floor,hall}, {front-1,floor,hall},
            {front,floor,hall+1}, {front,floor,seat.z-2.25f},
            {front-.75f,floor,seat.z-1.5f}, {seat.x,floor,seat.z-1.5f}, feet
        };
        constexpr float speed = 1.42f;
        float d = seconds * speed;
        for (int k = 1; k < int(sizeof(path)/sizeof(path[0])); ++k) {
            glm::vec3 delta = path[k] - path[k-1];
            float len = glm::length(delta);
            if (d < len) {
                const float yaw = std::atan2(delta.x, -delta.z);
                return {path[k-1]+delta*(d/len),yaw+(leaving ? pi : 0),speed,true};
            }
            d -= len;
        }
        return change_seat(waiting(id),feet,d/speed,leaving);
    }
    Rider rider(int id) const {
        const int i = id % seats;
        const Rider absent{{0,0,0},0,0,false};
        if (phase != Stand) {
            if (!outbound(id)) return waiting(id);
            return phase>=Roll && (passenger || p.y<ground+180) ? cabin(i,true,10) : absent;
        }
        const bool leaving = outbound(id);
        const float gap = 2.1f*i;
        const float walk = leaving ? shuttleAt-t-gap : t-55-gap;
        if (walk >= 0) return terminal(id,leaving,walk);
        if (riding(id)) return absent; // seat placement belongs to the bus
        const float s = (leaving ? boardAt-t : t-unloadAt) - gap;
        if (s <= 0) return cabin(i,leaving,-s);
        const glm::vec3 door(1301.05f,ground+deck,-519), foot(1303.8f,ground,-519);
        const glm::vec3 stop(1316.5f,ground,-506.35f);
        const float rise = glm::distance(door,foot), level = glm::distance(foot,stop);
        const float speed = (rise + level) * (1.35f/20.f);
        const float d = std::min(s*speed,rise+level);
        const bool stairs = d < rise;
        const glm::vec3 from = stairs ? door : foot, to = stairs ? foot : stop;
        const float u = stairs ? d/rise : (d-rise)/level;
        const float facing = std::atan2(to.x-from.x,from.z-to.z);
        return {glm::mix(from,to,u),facing+(leaving ? pi : 0),speed,true};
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
