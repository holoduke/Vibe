#pragma once
#include "npc/road_graph.h"
#include "npc/vehicle_space.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::npc {

struct FireCall {
    uint64_t id;
    glm::vec3 at;
    float intensity;
    bool vehicle;
};

// A continuous stream represented by parcels of known volume. The pump sets
// nozzle speed, gravity bends the stream and drag carries it with the wind.
// Solve the linear drag equation in both directions so the monitor aims at
// the same arc the water actually follows. Only contact transfers water.
struct PumpStream {
    static constexpr float step = 1.f/60, drag = .17f, speed = 31.f, litres_s = 32.f;
    struct Parcel { glm::vec3 p, v; float age; };
    std::array<Parcel,128> parcels{};
    unsigned head = 0, count = 0;
    float remainder = 0, wet = 0, hit = 0;
    glm::vec3 splash{};
    static float travel(float t) { return -std::expm1(-drag*t)/drag; }
    static glm::vec3 velocity(glm::vec3 offset, glm::vec3 wind) {
        const glm::vec3 terminal=wind+glm::vec3(0,-9.81f/drag,0);
        auto solve=[&](float t){return terminal+(offset-terminal*t)/travel(t);};
        float lo=.02f, hi=2.f;
        for(int i=0;i<11;++i) {
            float mid=(lo+hi)*.5f;
            if(glm::length(solve(mid))>speed) lo=mid;
            else hi=mid;
        }
        return solve(hi);
    }
    const Parcel& at(unsigned i) const {return parcels[(head+i)%parcels.size()];}
    template<class Blocked>
    float advance(float dt, glm::vec3 nozzle, glm::vec3 target, glm::vec3 wind, float& tank, Blocked blocked) {
        const auto terminal=wind+glm::vec3(0,-9.81f/drag,0);
        const float span=travel(step);
        const auto launch=velocity(target-nozzle,wind);
        float delivered=0;
        hit=std::max(0.f,hit-dt);
        remainder+=dt;
        while (remainder>=step) {
            remainder-=step;
            if (tank>=step*litres_s && count<parcels.size() && glm::length(launch)<=speed+.1f) {
                tank-=step*litres_s;
                parcels[(head+count++)%parcels.size()]={nozzle,launch,0};
            }
            unsigned keep=0;
            for (unsigned i=0;i<count;++i) {
                auto p=at(i);
                const auto next=p.p+terminal*step+(p.v-terminal)*span;
                const bool obstacle=blocked(p.p,next);
                if (obstacle || glm::distance(next,target)<1.15f) {
                    hit=.12f;
                    splash=next;
                    if(!obstacle) delivered+=step*litres_s;
                    continue;
                }
                p.v+=(terminal-p.v)*(span*drag);
                p.p=next;
                p.age+=step;
                if(p.age<2.f) parcels[(head+keep++)%parcels.size()]=p;
            }
            count=keep;
        }
        wet+=delivered;
        return delivered;
    }
};

class FireService {
public:
    enum Phase { Ready, Respond, Pump, Return, Reverse, Refill };
    static constexpr int fleet=2;
    static constexpr float capacity=4300.f;
    struct Truck {
        glm::vec3 p{}, bay{}, goal{};
        float yaw=-1.57079633f, speed=0, tank=capacity, blocked=0, elapsed=0, repath=0;
        float spray_time=0, look=0;
        uint64_t call=0;
        Phase phase=Ready;
        std::vector<glm::vec3> way;
        size_t next=0;
        PumpStream jet;
        glm::vec3 forward() const { return {std::sin(yaw),0,-std::cos(yaw)}; }
        glm::vec3 nozzle() const {
            // Outlet centre in assets/crashtender/body.mesh, relative to the axle midpoint.
            return p+forward()*1.725f+glm::vec3(-.35f*std::cos(yaw),4.105f,-.35f*std::sin(yaw));
        }
    };
    Truck trucks[fleet];
    glm::vec3 base{}, gate{};
    bool placed=false;
    size_t first=0;
    float dispatch=0;
    void init(glm::vec3 center) {
        base=center;
        gate=base-glm::vec3(24,0,0);
        for(int i=0;i<fleet;++i){
            auto& t=trucks[i];
            t.p=t.bay=base+glm::vec3(9,0,-6+i*8);
        }
        placed=true;
    }
    static VBox box(const Truck& t,int i) {
        VBox b;
        b.key=vs_key(VSys::Fire,i);
        b.y=t.p.y; b.yaw=t.yaw; b.hl=5.84f; b.hw=1.81f;
        const glm::vec2 f(std::sin(t.yaw),-std::cos(t.yaw));
        b.c=glm::vec2(t.p.x,t.p.z)-1.22f*f;
        b.vel=t.speed*f;
        b.flags=t.phase==Respond ? kVsSiren : t.speed==0 ? kVsParked : 0;
        return b;
    }
    static float distance(glm::vec3 a,glm::vec3 b){return glm::length(glm::vec2(a.x-b.x,a.z-b.z));}
    static void state(Truck& t,Phase p) {
        t.phase=p; t.elapsed=t.blocked=0;
        if(p!=Respond && p!=Return && p!=Reverse)t.speed=0;
    }
    bool route(Truck& t,const RoadGraph& roads,const FireCall* call) {
        const bool depart=t.phase==Ready;
        const auto dest=call ? call->at:gate;
        float off=0;
        const int to=roads.nearest(dest,&off),from=roads.nearest(depart?gate:t.p);
        if(to<0||from<0||off>39.f)return false;
        std::vector<int> nodes;
        if(!roads.route(from,to,nodes))return false;
        auto lane=roads.lane_points(nodes);
        t.way.clear();
        t.next=0;
        if(depart) {
            t.way.push_back({base.x-8,base.y,t.bay.z});
            t.way.push_back({gate.x+4,base.y,gate.z-1.6f});
            t.way.push_back(gate-glm::vec3(0,0,1.6f));
        }
        for(const auto& p:lane) {
            if(distance(t.way.empty()?t.p:t.way.back(),p)>.9f)t.way.push_back(p);
        }
        if(call) {
            // Stop short of the hazard, leaving room for the second engine.
            while(t.way.size()>1&&distance(t.way[t.way.size()-2],dest)<20.f)t.way.pop_back();
            t.goal=dest;
            t.call=call->id;
            state(t,Respond);
        } else {
            t.call=0;
            t.way.push_back(gate+glm::vec3(0,0,1.6f));
            t.way.push_back({base.x-12,base.y,t.bay.z});
            state(t,Return);
        }
        t.repath=2;
        return true;
    }

    void move(Truck& t,int i,float dt,VehicleSpace* space) {
        const bool reverse=t.phase==Reverse;
        while(t.next<t.way.size()&&distance(t.way[t.next],t.p)<.15f)++t.next;
        if(t.next==t.way.size()){
            t.speed=0;
            if(t.phase==Respond) state(t,Pump);
            else if(t.phase==Return){
                state(t,Reverse);
                t.way={t.bay}; t.next=0;
            } else state(t,Refill);
            return;
        }
        // A stopped engine can occupy most of one lane. Reserve a passing
        // path before getting nose-to-tail. The normal guard still checks
        // every step, including traffic that arrives during the pass.
        if (space && !reverse && distance(t.p,base)>40 && (t.look-=dt)<=0) {
            t.look=.22f;
            const auto self=box(t,i);
            const auto ahead=self.fwd();
            const auto left=-self.right();
            const auto hit=space->sweep(self,[&](float d,glm::vec2& c,float& a) {
                c=self.c+ahead*d; a=t.yaw; return true;
            },32.f,1.5f,.2f);
            if(hit.hit && !(hit.flags&kVsPerson) && std::abs(hit.v_along)<.8f && hit.d>11.f) {
                const auto* obstacle=space->get(hit.key);
                if(obstacle && std::abs(glm::dot(obstacle->fwd(),ahead))>.94f) {
                    std::vector<glm::vec3> pass;
                    for(size_t j=t.next;j<t.way.size();++j) {
                        auto p=t.way[j];
                        const glm::vec2 c(p.x,p.z);
                        const float along=glm::dot(c-obstacle->c,ahead);
                        if(along>32) break;
                        if(std::abs(glm::dot(c-self.c,left))>4.5f) {pass.clear();break;}
                        const float side=glm::dot(c-obstacle->c,left);
                        const float shift=std::max(0.f,4.18f-side)*(1.f-glm::smoothstep(12.f,31.f,std::abs(along)));
                        p+=glm::vec3(left.x,0,left.y)*shift;
                        auto probe=self;
                        probe.c=c+left*shift;
                        probe.y=p.y;
                        if(!space->may_move(probe)){pass.clear();break;}
                        pass.push_back(p);
                    }
                    std::copy(pass.begin(),pass.end(),t.way.begin()+t.next);
                }
            }
        }
        glm::vec3 target=t.way[t.next];
        const float d=distance(target,t.p);
        auto delta=target-t.p;
        const bool yard=distance(t.p,base)<34;
        float limit=reverse ? 2.8f : yard ? 6.f : t.phase==Respond ? 31.f : 19.f;
        // Look through the next two bends. Slow down before changing lanes
        // or turning into a junction, and brake to a stop on the final leg.
        float left=d;
        for(size_t j=t.next;j<t.way.size() && left<58.f;++j) {
            if(j+1==t.way.size()) {limit=std::min(limit,std::sqrt(9.f*left));break;}
            const auto leg=t.way[j+1]-t.way[j];
            if(glm::length(leg)<.1f)continue;
            const float bend=1-std::clamp(glm::dot(glm::normalize(leg),glm::normalize(delta)),-1.f,1.f);
            if(bend>.025f) limit=std::min(limit,std::sqrt(12.f/(.06f+bend)+10*left));
            left+=distance(t.way[j+1],t.way[j]);
        }
        float v=std::abs(t.speed);
        v+=std::clamp(limit-v,-dt*7.5f,dt*4.4f);
        const float k=std::min(1.f,v*dt/d);
        auto facing=delta;
        if(t.next+1<t.way.size()&&d<6.f)
            facing=glm::mix(delta/d,(t.way[t.next+1]-target)/std::max(.1f,distance(t.way[t.next+1],target)),(6.f-d)/12);
        if(reverse)facing=-facing;
        const float yaw=std::atan2(facing.x,-facing.z);
        const float turn=std::remainder(yaw-t.yaw,6.2831853f);
        const auto old=t.p;
        const auto oldYaw=t.yaw;
        t.yaw+=std::clamp(turn,-dt*1.1f,dt*1.1f);
        // Turn on the apron before backing straight into the assigned bay.
        const bool turning=std::abs(turn)>1.05f;
        if(!turning)t.p+=delta*k;
        t.speed=turning ? 0 : reverse ? -v : v;
        if(space){
            const auto b=box(t,i);
            if(!space->may_move(b)){
                t.yaw=oldYaw; t.p=old; t.speed=0;
                t.blocked+=dt;
            }else t.blocked=0;
            space->note_blocked(b.key,t.blocked>0,dt);
            space->put(box(t,i));
        }
    }

    template<class Blocked,class Cool>
    void update(float dt,const RoadGraph& roads,VehicleSpace* space,const std::vector<FireCall>& calls,
                glm::vec3 wind,Blocked blocked,Cool cool) {
        if(!placed||roads.empty()||dt<=0)return;
        dt=std::min(dt,.25f);
        dispatch-=dt;
        const bool page=dispatch<=0;
        if(page)dispatch=.45f;
        for(int i=0;i<fleet;++i){
            auto& t=trucks[i];
            t.elapsed+=dt;
            t.repath-=dt;
            if(space)space->put(box(t,i));
            if(t.phase==Refill) {
                t.tank=std::min(capacity,t.tank+dt*76.f);
                if(t.elapsed>=4 && t.tank>=capacity) state(t,Ready);
            }
            if(t.phase==Ready && page && !calls.empty()) {
                const auto& other=trucks[1-i];
                if(other.phase==Respond && distance(other.p,base)<37)continue;
                // Reserve one truck per incident. Urgent fuel fires and nearby
                // calls rank first. Ignore inaccessible sites without losing
                // the next call in the queue.
                std::vector<const FireCall*> queue;
                for(auto& c:calls)if(c.id && c.id!=other.call)queue.push_back(&c);
                auto score=[&](const FireCall* c){return distance(t.p,c->at)/(1+c->intensity+(c->vehicle?.5f:0.f));};
                std::stable_sort(queue.begin(),queue.end(),[&](auto a,auto b){return score(a)<score(b);});
                for(auto c:queue)if(route(t,roads,c))break;
            }
            if(t.phase==Respond || t.phase==Pump){
                const FireCall* call=nullptr;
                for(auto& c:calls)if(t.call==c.id){call=&c;break;}
                if(!call || t.tank<1 || (t.phase==Pump&&t.elapsed>22.f)){
                    t.jet={};
                    route(t,roads,nullptr);
                } else {
                    if(t.repath<=0 && distance(t.goal,call->at)>9.f) {
                        t.jet={};
                        if(!route(t,roads,call))route(t,roads,nullptr);
                    }
                    const float range=glm::distance(t.nozzle(),call->at);
                    if(t.phase==Respond && (range<18.f || (t.blocked>.65f&&range<38.f)))state(t,Pump);
                    if(t.phase==Pump){
                        const auto water=t.jet.advance(dt,t.nozzle(),call->at,wind,t.tank,blocked);
                        if(water>0)cool(*call,water);
                        if((range>44.f || (t.elapsed>4 && t.jet.wet==0))&&t.repath<=0) {
                            // No impact through a wall. Move towards a closer
                            // stop, then release the unit if it still cannot hit.
                            if(distance(t.p,call->at)>10.f && t.next<t.way.size()){
                                state(t,Respond);
                                t.repath=3;
                                t.jet={};
                            }else route(t,roads,nullptr);
                        }
                    }
                }
            }
            if(t.phase==Respond || t.phase==Return || t.phase==Reverse) {
                const int steps=std::max(1,int(std::ceil(dt*30.f)));
                for(int s=0;s<steps;++s) {
                    move(t,i,dt/steps,space);
                    if(t.phase!=Respond && t.phase!=Return && t.phase!=Reverse)break;
                }
            }
        }
    }
};
} // namespace vibe::npc
