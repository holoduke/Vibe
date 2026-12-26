#pragma once
// The two Westvale rounds. The road graph supplies the right-hand lanes
// between sites. The service drives inside each gate are in that site's frame.
#include "npc/road_graph.h"
#include "npc/vehicle_space.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vibe::npc::collection {

constexpr int fleet = 2;
constexpr float pickupTime = 10.5f, unloadTime = 12.f, armZ = 1.53f;
constexpr float firstHour[fleet] = {6.f,7.f}, period = 4.f;
constexpr int departures = 3;
constexpr float pi = 3.14159265f;
using P = glm::vec3;
inline glm::vec2 flat(P p) { return {p.x,p.z}; }
inline P forward(float yaw) { return {std::sin(yaw),0,-std::cos(yaw)}; }
inline P right(float yaw) { return {std::cos(yaw),0,std::sin(yaw)}; }
inline float heading(P p) { return std::atan2(p.x,-p.z); }

struct Sites {
    P yard, mall, depot, town;
};

struct Bin {
    P at;           // wheel contact, facing the street
    float yaw;
    float start;
};
struct Pose {
    P at{};
    float yaw=0, speed=0;
    int bin=-1, collected=0;
    float cycle=0, unload=0;
};

// A run is cached as a continuous, timed path. A late start can seek directly
// to the correct job without simulating the hours since the depot opened.
struct Route {
    struct Key {
        P p;
        float speed, yaw, time;
        int stop;     // -1 through point, -2 unloading, otherwise a bin
        bool reverse;
    };
    std::vector<Key> keys;
    std::vector<Bin> bins;
    float duration=0, unloadAt=0;

    // Round corners with a quadratic arc, keeping the stops and the
    // change of gear fixed. Use short chords for the collision sweeps.
    void finish() {
        auto raw=std::move(keys);
        keys.clear();
        auto add=[&](Key k) {
            if(!keys.empty()) {
                auto from=keys.back();
                int n=int(glm::ceil(glm::length(k.p-from.p)/2.5f));
                for(int i=1;i<n;++i)
                    keys.push_back({glm::mix(from.p,k.p,float(i)/n),std::min(from.speed,k.speed),0,0,-1,k.reverse});
            }
            keys.push_back(k);
        };
        for(size_t i=0;i<raw.size();++i) {
            auto k=raw[i];
            if(!i || i+1==raw.size() || k.stop!=-1 || k.reverse!=raw[i+1].reverse) {
                add(k);
                continue;
            }
            P in=raw[i-1].p-k.p, out=raw[i+1].p-k.p;
            float radius=std::min(k.speed<=5.f?7.f:5.f,.48f*std::min(glm::length(in),glm::length(out)));
            if(radius<.15f || glm::dot(glm::normalize(in),glm::normalize(out))<-.9996f) {add(k);continue;}
            P a=k.p+radius*glm::normalize(in), b=k.p+radius*glm::normalize(out);
            for(int j=0;j<=6;++j) {
                float t=j/6.f;
                add({glm::mix(glm::mix(a,k.p,t),glm::mix(k.p,b,t),t),k.speed,0,0,-1,k.reverse});
            }
        }
        // Speed at every sample respects its turning radius, then the
        // acceleration and braking distance to both neighbouring samples.
        for(size_t i=0;i<keys.size();++i) {
            Key& k=keys[i];
            P a=i ? k.p-keys[i-1].p : keys[1].p-k.p;
            P b=i+1<keys.size()?keys[i+1].p-k.p:a;
            bool gear=i+1<keys.size() && k.reverse!=keys[i+1].reverse;
            if(gear) b=a;
            k.yaw=heading((glm::normalize(a)+glm::normalize(b))*(k.reverse?-1.f:1.f));
            float bend=glm::length(glm::normalize(a)-glm::normalize(b));
            if(bend>.001f)
                k.speed=std::min(k.speed,std::sqrt(1.35f*(glm::length(a)+glm::length(b))/bend));
            if(!i || i+1==keys.size() || gear || k.stop!=-1) k.speed=0;
        }
        for(size_t i=keys.size()-1;i>0;--i) {
            auto& a=keys[i-1]; const auto& b=keys[i];
            a.speed=std::min(a.speed,std::sqrt(b.speed*b.speed+7.f*glm::length(b.p-a.p)));
        }
        duration=0;
        for(size_t i=1;i<keys.size();++i) {
            const Key& a=keys[i-1]; Key& b=keys[i];
            float d=glm::length(b.p-a.p);
            b.speed=std::min(b.speed,std::sqrt(a.speed*a.speed+3.4f*d));
            duration+=2*d/std::max(.1f,a.speed+b.speed);
            b.time=duration;
            if(b.stop>=0) {
                bins[b.stop].start=duration;
                duration+=pickupTime;
            } else if(b.stop==-2) {
                unloadAt=duration;
                duration+=unloadTime;
            }
        }
    }

    bool build(const RoadGraph& graph, const Sites& s, int truck) {
        keys.clear(); bins.clear(); duration=0;
        auto point=[&](P p,float speed=4.2f,int stop=-1,bool reverse=false) {
            if(!keys.empty() && glm::distance(p,keys.back().p)<.06f) return;
            keys.push_back({p,speed,0,0,stop,reverse});
        };
        auto road=[&](P a,P b) {
            std::vector<int> nodes;
            float da=0,db=0;
            int start=graph.nearest(a,&da), end=graph.nearest(b,&db);
            if(start<0 || end<0 || da>15 || db>15 || !graph.route(start,end,nodes)) return false;
            auto pts=graph.lane_points(nodes);
            if(pts.size()<2) return false;
            for(size_t i=0;i<pts.size();++i)
                point(pts[i],(i<4 || i+4>=pts.size())?6.f:17.f);
            return true;
        };
        P floor=s.yard;
        auto go=[&](float x,float z,bool reverse=false) {
            point(floor+P(x,0,z),reverse?2.1f:4.2f,-1,reverse);
        };
        auto stop=[&](float x,float z,float yaw,float reach,float curb=0) {
            P at=floor+P(x,0,z);
            point(at,4.2f,int(bins.size()));
            bins.push_back({at-forward(yaw)*armZ+right(yaw)*reach+P(0,curb,0),yaw,0});
        };
        const float bay=truck?-24.f:-33.f;
        const P yard=s.yard+P(0,0,80), works=s.depot+P(-36,0,0);
        const P town=s.town+P(-54,0,-33);
        go(bay,57); go(bay,69); go(-3.75f,69); go(-3.75f,80);
        if(!truck) {
            if(!road(yard,s.mall+P(-78,0,-1.1f))) return false;
            floor=s.mall+P(0,.06f,0);
            go(-77,.25f); go(-73.6f,.25f);
            stop(-73.6f,19,pi,3.3f);
            stop(-73.6f,46,pi,3.3f);
            go(-73.6f,77.1f);
            stop(-44,77.1f,pi*.5f,3.05f);
            stop(12,77.1f,pi*.5f,3.05f);
            go(58.1f,77.1f); go(58.1f,81);
            if(!road(s.mall+P(60,0,81),works)) return false;
        } else if(!road(yard,works)) return false;
        floor=s.depot+P(0,.06f,0);
        go(-35,1.4f); go(-23,1.4f); go(-15,10.8f);
        if(!truck) {
            stop(-4,10.8f,pi*.5f,3.2f);
            stop(9,10.8f,pi*.5f,3.2f);
        }
        go(18.5f,10.8f); go(18.5f,-8.7f);
        if(truck) {
            stop(10,-8.7f,-pi*.5f,3.2f);
            stop(-3,-8.7f,-pi*.5f,3.2f);
        }
        go(-15,-8.7f); go(-24,-1.45f); go(-35,-1.45f);
        if(truck) {
            if(!road(works,town)) return false;
            floor=s.town+P(0,.06f,0);
            go(-53,-31.6f);
            stop(-13,-31.6f,pi*.5f,2.38f,.14f);
            stop(10,-31.6f,pi*.5f,2.38f,.14f);
            go(25.6f,-31.6f);
            stop(25.6f,-15,pi,2.34f,.14f);
            stop(25.6f,12,pi,2.34f,.14f);
            go(25.6f,31.6f);
            stop(11,31.6f,-pi*.5f,2.36f,.14f);
            stop(-11,31.6f,-pi*.5f,2.36f,.14f);
            go(-25.6f,31.6f);
            stop(-25.6f,15,0,2.34f,.14f);
            stop(-25.6f,-12,0,2.34f,.14f);
            go(-25.6f,-34.4f); go(-53,-34.4f);
        }
        if(!road(truck?town:works,yard)) return false;
        floor=s.yard;
        go(3.75f,80); go(3.75f,66); go(3.75f,44); go(3.75f,29);
        go(-65,29); go(-65,45); go(-50.5f,45); go(-50.5f,35);
        point(floor+P(-50.5f,0,50.7f),2.f,-2,true);
        go(-50.5f,29); go(-22.8f,29); go(-22.8f,44); go(bay,51); go(bay,57);
        finish();
        return true;
    }

    Pose sample(float t) const {
        Pose p;
        if(keys.empty()) return p;
        t=std::clamp(t,0.f,duration);
        auto it=std::upper_bound(keys.begin(),keys.end(),t,[](float x,const Key& k){return x<k.time;});
        const auto& a=*(it-1);
        p.at=a.p; p.yaw=a.yaw;
        for(const auto& bin:bins) p.collected+=t>=bin.start+pickupTime*.52f;
        float elapsed=t-a.time;
        if(a.stop>=0) {
            if(elapsed<pickupTime) {p.bin=a.stop;p.cycle=elapsed/pickupTime;return p;}
            elapsed-=pickupTime;
        }
        if(a.stop==-2) {
            p.unload=std::clamp(elapsed/unloadTime,0.f,1.f);
            if(elapsed<unloadTime) return p;
            elapsed-=unloadTime;
        }
        if(it==keys.end()) return p;
        const auto& b=*it;
        float f=std::clamp(elapsed/std::max(.001f,b.time-t+elapsed),0.f,1.f);
        float v=glm::mix(a.speed,b.speed,f);
        float u=f*(a.speed+v)/std::max(.001f,a.speed+b.speed);
        p.at=glm::mix(a.p,b.p,u);
        p.yaw+=std::remainder(b.yaw-a.yaw,2*pi)*u;
        p.speed=b.reverse?-v:v;
        return p;
    }
};

struct Truck {
    Route route;
    Pose pose;
    // Negative elapsed is in the yard awaiting the first departure.
    float elapsed=-1, lastHour=-1, rate=1, probe=0, sync=0;
    int slot=-1;
    uint32_t met=0;          // what it stops for: the look ahead's, or the guard's
    float held=0;            // seconds it has stood for that on the road

    bool empty(int bin) const {
        return elapsed>=route.bins[bin].start+pickupTime*.52f;
    }
    // PARKED (vehicle_space.h: the others drive round it, the traffic lights do
    // not count it) is only the truck at its work or in its yard. One that waits
    // on the road is traffic: standing at a red light it was overtaken into what
    // came the other way, and the light never saw it.
    bool parked(const Pose& p) const {
        return p.bin>=0 || (p.unload>0 && p.unload<1) || elapsed<0 || elapsed>=route.duration;
    }
    VBox box(int id,const Pose& p) const {
        VBox b;
        // The extra heavy service vehicles occupy a disjoint range after
        // the quarry's ten tippers in the same fleet channel.
        b.key=vs_key(VSys::Quarry,40+id);
        b.c=flat(p.at-forward(p.yaw)*.26f); b.y=p.at.y; b.yaw=p.yaw;
        b.hw=1.22f; b.hl=3.24f; b.vel=flat(forward(p.yaw))*p.speed;
        b.flags=std::abs(p.speed)<.01f && parked(p)?kVsParked:0;
        return b;
    }

    // Only the clock dispatches a run. Once on the road, delays in traffic
    // cost real time. If a truck is late, skip any overlapping departure.
    void update(int id,float hour,float dayMinutes,float dt,VehicleSpace* space) {
        if(route.keys.empty()) return;
        int now=std::min(departures-1,int(std::floor((hour-firstHour[id])/period)));
        now=std::max(-1,now);
        float change=std::remainder(hour-lastHour,24.f);
        if(lastHour<0 || change<-.01f || change>.25f) {
            slot=now;
            float secondsPerHour=(dayMinutes>0 ? dayMinutes:107.f)*2.5f;
            elapsed=now<0?-1.f:std::min(route.duration,(hour-firstHour[id]-now*period)*secondsPerHour);
            pose=route.sample(elapsed);
            rate=1; probe=0;
        } else if(now!=slot) {
            if(elapsed<0 || elapsed>=route.duration) elapsed=now<0?-1.f:0.f;
            slot=now;
        }
        lastHour=hour;
        if(elapsed<0 || elapsed>=route.duration) {
            if(elapsed>=route.duration && slot<0) elapsed=-1;
            pose=route.sample(elapsed);
            if(space) space->put(box(id,pose));
            return;
        }
        // Slow for vehicles along the actual path. Recheck every movement
        // with the shared guard, including the reversing manoeuvre.
        const P was=pose.at;
        if(space && (probe-=dt)<=0.f) {
            probe=.16f;
            rate=1;
            const auto self=box(id,pose);
            const float planned=std::abs(route.sample(elapsed).speed);
            if(planned>.15f) {
                auto ahead=space->sweep(self,[&](float d,glm::vec2& c,float& yaw){
                    Pose next=route.sample(elapsed+d/std::max(2.f,planned));
                    c=box(id,next).c; yaw=next.yaw;
                    return true;
                },std::min(40.f,planned*2.2f+4),1.f,.2f);
                if(ahead.hit) {
                    met=ahead.key;
                    const float allowed=follow_speed(ahead.d,ahead.v_along,1.f,4.f,1.3f);
                    rate=std::clamp(allowed/planned,0.f,1.f);
                }
            }
        }
        float advance=std::min(dt,10.f);
        while(advance>0) {
            float step=std::min(advance,.05f);
            advance-=step;
            const float scale=pose.bin>=0 || pose.unload>0 || !space?1:rate;
            float goal=std::min(route.duration,elapsed+step*scale);
            auto next=route.sample(goal);
            next.speed*=scale;
            if(space) {
                // The general guard permits brushing parked paint. Reserve a
                // little extra bumper clearance here, even at crawling speed.
                auto probeBox=box(id,next);
                probeBox.hl+=.12f;
                bool blocked=(scale==0 || !space->may_move(probeBox,&met));
                space->note_blocked(box(id,next).key,blocked,step);
                if(blocked) {
                    pose.speed=0;
                    space->put(box(id,pose));
                    break;
                }
                space->put(box(id,next));
            }
            elapsed=goal;
            pose=next;
        }
        held=pose.bin<0 && glm::distance(was,pose.at)<.002f ? held+dt : 0;
    }
};

struct Service {
    std::array<Truck,fleet> trucks;
    bool ready=false;
    size_t first=0;
    bool init(const RoadGraph& graph, const Sites& sites) {
        ready=false;
        for(int i=0;i<fleet;++i) {
            if(!trucks[i].route.build(graph,sites,i)) return false;
            trucks[i].pose=trucks[i].route.sample(0);
        }
        return ready=true;
    }
    // Append two run clocks to the unmodified quarry packet. Older
    // readers ignore the trailer. The shared bake supplies the paths.
    void append(std::vector<uint8_t>& bytes) const {
        if(!ready || bytes.empty()) return;
        bytes.push_back('W'); bytes.push_back(1);
        for(const auto& t:trucks) {
            uint8_t raw[sizeof(float)];
            std::memcpy(raw,&t.elapsed,sizeof(raw));
            bytes.insert(bytes.end(),raw,raw+sizeof(raw));
        }
    }
    bool receive(const std::vector<uint8_t>& bytes) {
        if(!ready || bytes.size()<3 || bytes[0]!='Q' || bytes[1]!=1) return false;
        size_t pos=3+size_t(bytes[2])*19;
        if(bytes.size()!=pos+2+fleet*sizeof(float) || bytes[pos]!='W' || bytes[pos+1]!=1) return false;
        std::array<float,fleet> times{};
        std::memcpy(times.data(),bytes.data()+pos+2,sizeof(float)*fleet);
        for(int i=0;i<fleet;++i)
            if(!std::isfinite(times[i]) || times[i]<-1 || times[i]>trucks[i].route.duration+.1f) return false;
        for(int i=0;i<fleet;++i) {
            auto& t=trucks[i];
            t.sync=times[i];
            if(t.lastHour<0 || std::abs(t.elapsed-t.sync)>2.f || t.sync<0) t.elapsed=t.sync;
            t.lastHour=0;
        }
        return true;
    }
    void replica(float dt) {
        for(auto& t:trucks) if(t.lastHour>=0) {
            if(t.elapsed<t.sync) t.elapsed=std::min(t.sync,t.elapsed+dt*std::clamp((t.sync-t.elapsed)*4,.65f,3.f));
            t.pose=t.route.sample(t.elapsed);
        }
    }
};
} // namespace vibe::npc::collection
