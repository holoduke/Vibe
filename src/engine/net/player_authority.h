#pragma once
#include "engine/net/net_state.h"
#include "npc/hit_physics.h"
#include <deque>
#include <unordered_map>

namespace vibe::net {
// A short history of accepted samples is kept in planet coordinates. A hit is
// reported against an interpolated target, usually before its most recent pose.
class PlayerAuthority {
    using V=glm::vec3;
    struct Sample { double at; PlayerState s; };
    struct Shot { double at; V origin, dir; int left; };
    struct Track {
        std::deque<Sample> samples;
        std::deque<Shot> shots;
        double contact=-1e9, corrected=-1e9, damaged=-1e9;
        int health=100;
        bool respawn=false;
    };
    std::unordered_map<uint32_t,Track> tracks;
    static V pos(const PlayerState& s) {return {s.px,s.py,s.pz};}
    static V vel(const PlayerState& s) {return {s.vx,s.vy,s.vz};}
    static bool foot(const PlayerState& s) {
        return s.health && !s.ride_key && !(s.seat&128) && (s.flags&kFlagGround);
    }
    static void park(Track& t,const PlayerState& s,double now) {
        // A 240 Hz host need not store every display frame.
        auto& h=t.samples;
        if(!h.empty() && now-h.back().at<.012) h.back()={now,s};
        else h.push_back({now,s});
        while(h.size()>36 || now-h.front().at>.7) h.pop_front();
    }
public:
    void forget(uint32_t id) { tracks.erase(id); }
    // Unchanged poses use the receipt-only heartbeat. Refresh their age
    // without replacing them with a client prediction or inferring motion.
    void heartbeat(uint32_t id,double now) {
        auto it=tracks.find(id);
        if(it!=tracks.end() && !it->second.samples.empty()) {
            auto last=it->second.samples.back().s;
            park(it->second,last,now);
        }
    }
    void local(uint32_t id,const PlayerState& s,double now) {
        auto& t=tracks[id]; t.health=s.health;
        park(t,s,now);
    }
    // Bound a ground step by elapsed server time. Explicit travel, airborne
    // motion, boarding and the first pose after a gap establish new origins.
    bool move(uint32_t id,PlayerState& s,double now) {
        auto& t=tracks[id];
        bool correct=false;
        if(t.samples.empty() || t.respawn || now-t.damaged>1.5) t.health=s.health;
        else t.health=std::min(t.health,int(s.health));
        s.health=uint8_t(t.health);
        if(t.respawn || (s.flags&kFlagTeleport)) {
            t.samples.clear(); t.shots.clear(); t.respawn=false;
        }
        if(!t.samples.empty() && foot(s)) {
            const auto& prev=t.samples.back();
            const auto& old=prev.s;
            float dt=float(now-prev.at);
            if(foot(old) && dt>=0 && dt<.45f) {
                V q=pos(s);
                const V a=pos(old);
                const float speed=std::min(55.f,std::max(glm::length(vel(old)),glm::length(vel(s))));
                float allowance=1.1f+std::max(16.f,speed+5.f)*dt;
                if(glm::distance(q,a)>allowance) {
                    q=a; s.vx=s.vy=s.vz=0; correct=true;
                }
                // Yield to a capsule already occupying the contact. Leave
                // stationary spawn groups alone. Test the swept centre, too.
                if(glm::distance(q,a)>.001f) for(auto& [key,other]:tracks) {
                    if(key==id || other.samples.empty()) continue;
                    const auto& p=other.samples.back();
                    if(now-p.at>.25 || !foot(p.s) || std::abs(q.y-p.s.py)>1.45f) continue;
                    V c=pos(p.s); c.y=q.y;
                    V start=a; start.y=q.y;
                    V delta=q-start;
                    float l=glm::dot(delta,delta);
                    if(l<1.e-6f || glm::dot(delta,c-start)<=0) continue;
                    V close=start+delta*glm::clamp(glm::dot(c-start,delta)/l,0.f,1.f);
                    if(glm::distance(close,c)>=.53f) continue;
                    if(glm::distance(start,c)<.01f) continue;
                    V n=glm::normalize(start-c);
                    q+=n*std::max(0.f,.53f-glm::dot(q-c,n));
                    const float into=std::min(0.f,glm::dot(vel(s),n));
                    s.vx-=into*n.x; s.vz-=into*n.z; correct=true;
                    break;
                }
                if(correct) {s.px=q.x;s.py=q.y;s.pz=q.z;s.fine_x=s.fine_z=0;}
            }
        }
        park(t,s,now);
        if(!correct || now-t.corrected<.12) return false;
        t.corrected=now;
        return true;
    }
    // Actor and target are bound by the session. A player hit needs either
    // one unspent round from a matching shot or a corroborated vehicle impact.
    bool accept(Event& e,double now,float vehicleClosing=0) {
        if(e.kind!=Event::Fire && e.kind!=Event::Hit && e.kind!=Event::Death) return true;
        auto src=tracks.find(e.from);
        if(src==tracks.end() || src->second.samples.empty()) return false;
        auto& shooter=src->second;
        if(e.kind==Event::Death) {
            shooter.respawn=true; shooter.shots.clear(); return true;
        }
        V point{e.a[0],e.a[1],e.a[2]}, dir{e.b[0],e.b[1],e.b[2]};
        if(!(glm::length(dir)>.75f && glm::length(dir)<1.25f)) return false;
        dir=glm::normalize(dir);
        auto& shots=shooter.shots;
        while(!shots.empty() && now-shots.front().at>3.0) shots.pop_front();
        if(e.kind==Event::Fire) {
            bool closeEnough=false;
            for(const auto& p:shooter.samples) if(now-p.at<.5 && glm::distance(point,pos(p.s))<(p.s.ride_key?8.f:4.f)) closeEnough=true;
            if(!closeEnough || (!shots.empty() && now-shots.back().at<.015)) return false;
            if(shots.size()>=48) shots.pop_front();
            shots.push_back({now,point,dir,e.v==2.f?12:1});
            return true;
        }
        auto dst=tracks.find(e.to);
        if(dst==tracks.end() || e.to==e.from || dst->second.health<=0) return false;
        auto& target=dst->second;
        const PlayerState* victim=nullptr;
        float best=1.e6f;
        for(auto it=target.samples.rbegin();it!=target.samples.rend() && now-it->at<=.55;++it) {
            V d=point-pos(it->s);
            if(std::abs(d.y)>1.35f || std::hypot(d.x,d.z)>(it->s.ride_key?3.5f:1.03f)) continue;
            if(glm::length(d)<best) {best=glm::length(d);victim=&it->s;}
        }
        if(!victim) return false;
        bool matched=false;
        for(auto it=shots.rbegin();it!=shots.rend();++it) {
            V delta=point-it->origin;
            float range=glm::dot(delta,it->dir);
            if(it->left<=0 || range<-.15f || glm::dot(dir,it->dir)<.94f ||
               glm::length(delta-range*it->dir)>.85f+range*(it->left>1?.12f:.038f)) continue;
            --it->left;
            float y=point.y-victim->py+.49f*victim->crouch;
            // Only a head-height intersection can cause a one-shot kill.
            const float cap=y>.49f?100.f:y>-.02f?32.f:y>-.36f?20.f:12.f;
            e.v=std::min(cap,e.v);
            matched=true; break;
        }
        if(!matched) {
            if(vehicleClosing<2.f || now-target.contact<.45 || victim->ride_key) return false;
            target.contact=now;
            e.v=std::clamp(hit::car_damage(vehicleClosing),1.f,100.f);
        }
        target.damaged=now;
        target.health=std::max(0,target.health-int(e.v));
        return true;
    }
};
}
