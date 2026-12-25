#pragma once
#include "npc/crowd.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <queue>
#include <vector>

namespace vibe::npc::escape {

inline glm::vec2 flat(glm::vec3 p) { return {p.x,p.z}; }
inline glm::vec2 rotate(glm::vec2 v,float angle) {
    const float s=std::sin(angle), c=std::cos(angle);
    return {v.x*c-v.y*s,v.y*c+v.x*s};
}

// The shuttle platform starts inside the highway exclusion for hikers.
// Walk along its open front and around the glass before using the verge.
// Local coordinates match stop() in tools/bus/make_bus.py.
struct Platform {
    glm::vec2 origin, along, back;
    Platform(glm::vec3 kerb,glm::vec2 forward)
        : origin(flat(kerb)),along(forward),back(-forward.y,forward.x) {}
    glm::vec2 local(glm::vec2 p) const {
        return {glm::dot(p-origin,along),glm::dot(p-origin,back)};
    }
    glm::vec2 world(float x,float y) const { return origin+along*x+back*y; }
    bool near_stop(glm::vec2 p) const {
        const auto q=local(p);
        return std::abs(q.x)<6.f && q.y>=-.2f && q.y<4.2f;
    }
    // Steering and separation can carry a turning passenger over the
    // kerb or catch a shoulder on the glass. Retain tangential motion.
    glm::vec2 constrain(glm::vec2 p,glm::vec2 next) const {
        const auto before=local(p);
        auto q=local(next);
        q.y=std::max(q.y,std::min(before.y,.32f));
        if (std::abs(before.x)<2.35f) {
            q.y=std::min(q.y,std::max(before.y,1.15f));
            if (q.y>1.17f) q.x=std::clamp(q.x,std::min(before.x,-1.62f),std::max(before.x,1.62f));
        } else if (q.y>1.17f && std::abs(q.x)<2.35f) {
            q.x=std::copysign(2.35f,before.x);
        }
        return world(q.x,q.y);
    }
    glm::vec2 waypoint(glm::vec2 p,glm::vec2 goal) const {
        const auto q=local(p);
        const float side=local(goal).x<0 ? -1.f : 1.f;
        if (std::abs(q.x)<2.35f && q.y>1.17f) return world(q.x,.82f);
        if (side*q.x<3.6f) return world(side*4.05f,.98f);
        return world(side*4.35f,5.25f);
    }
};

// The direction of the first branch matters as much as the destination.
// Keep a small sample of nearby runners and people already crouched.
struct Choice {
    glm::vec2 start, danger, away, preferred;
    float initial;
    struct Claim { glm::vec2 shelter, direction; };
    std::array<Claim,24> claims{};
    int count=0;
    Choice(glm::vec3 pos,glm::vec3 threat,float yaw,uint32_t who,uint32_t event)
        : start(flat(pos)),danger(flat(threat)),initial(glm::distance(start,danger)) {
        away=initial>.1f ? (start-danger)/initial : glm::vec2(-std::sin(yaw),std::cos(yaw));
        preferred=rotate(away,(crowd::hash01(who,event)-.5f)*2.45f);
    }
    void claim(glm::vec3 shelter,glm::vec2 heading={0,0}) {
        if (count==int(claims.size())) return;
        claims[count++]={flat(shelter),heading/std::max(.01f,glm::length(heading))};
    }
    // Maximum loss of separation from the threat anywhere on a segment.
    float exposure(glm::vec2 p,glm::vec2 q) const {
        const glm::vec2 step=q-p;
        const float u=std::clamp(glm::dot(danger-p,step)/std::max(.001f,glm::dot(step,step)),0.f,1.f);
        return std::max(0.f,initial-glm::distance(danger,p+step*u));
    }
    float score(glm::vec2 q,glm::vec2 branch,float cost) const {
        const float gain=glm::distance(q,danger)-initial;
        const glm::vec2 dir=(q-start)/std::max(.01f,glm::length(q-start));
        branch/=std::max(.01f,glm::length(branch));
        float pressure=0.f;
        for (int i=0;i<count;++i) {
            const auto& c=claims[i];
            const auto d=q-c.shelter;
            const float d2=glm::dot(d,d);
            if (d2<2.25f) pressure+=36.f;
            else if (d2<25.f) pressure+=9.f*(1.f-d2/25.f);
            pressure+=4.f*std::clamp((glm::dot(branch,c.direction)-.72f)/.28f,0.f,1.f);
        }
        // Extra distance in open ground soon stops paying for a long detour.
        return .74f*std::min(32.f,gain)-.29f*cost+10.f*glm::dot(dir,preferred)
             + 5.f*glm::dot(branch,preferred)-pressure;
    }
};

// BEHIND SOMETHING (2026-12-25, the owner: "run from one place to another to hide, behind cars or trees"): the nearest of `spots`
// (npc/nav_query.h) with something between it and the threat that he reaches without running at the threat, that nobody else has,
// and that hides him (`hides`, asked of the best few only). Its number, or -1.
constexpr float kSpotReach=26.f;
template<class Spots,class Walkable,class Hides>
int hiding_spot(const Choice& plan,glm::vec3 feet,const Spots& spots,Walkable walkable,Hides hides) {
    struct Best { float score; int id; };
    std::array<Best,4> best;
    best.fill({-1e9f,-1});
    for (int i=0;i<int(spots.size());++i) {
        const auto& s=spots[size_t(i)];
        const auto q=flat(s.pos);
        const auto to=plan.danger-q;
        const float far_off=glm::length(to),run=glm::distance(q,plan.start);
        if (far_off<7.f || run>kSpotReach || std::abs(s.pos.y-feet.y)>2.5f) continue;
        const float between=glm::dot(flat(s.normal),to)/far_off;
        if (between<.75f || plan.exposure(plan.start,q)>2.f) continue;
        bool taken=false;
        for (int k=0;k<plan.count;++k) taken|=glm::distance(q,plan.claims[size_t(k)].shelter)<1.3f;
        if (taken) continue;
        Best b{8.f*between-run+.2f*std::min(far_off,40.f),i};
        for (auto& have:best) if (b.score>have.score) std::swap(b,have);
    }
    for (const auto& b:best)
        if (b.id>=0 && walkable(feet,spots[size_t(b.id)].pos) && hides(spots[size_t(b.id)])) return b.id;
    return -1;
}

// A workbench or loading bay may have only one link, back toward the
// shooter. Look for an escape along the building or across the yard.
// A candidate needs a walkable segment, not just an empty endpoint.
template<class Walkable,class Shelter>
bool site_exit(const Choice& plan,glm::vec3 feet,int& rays,Walkable walkable,Shelter shelter,glm::vec3& goal) {
    float best=-1e9f;
    const float side=plan.away.x*plan.preferred.y-plan.away.y*plan.preferred.x<0 ? -1.f : 1.f;
    for (float distance : {16.f,9.f,4.5f}) {
        for (float angle : {0.f,.72f,-.72f,1.23f,-1.23f,1.55f,-1.55f}) {
            if (rays<=0) return best>-1e9f;
            const auto dir=rotate(plan.away,angle*side);
            const auto end=plan.start+distance*dir;
            const glm::vec3 to(end.x,feet.y,end.y);
            --rays;
            if (!walkable(feet,to)) continue;
            const float score=plan.score(end,dir,distance)+.5f*distance+std::max(0.f,shelter(to));
            if (score>best) { best=score; goal=to; }
        }
        if (best>-1e9f) return true;
    }
    return false;
}

// One bounded search over the site's links. Keep a near and a high-scoring
// option on each side so a screen nearby survives the distance shortlist.
template<class Nodes,class Cover>
std::vector<int> route(const Nodes& nodes,int here,const Choice& plan,Cover cover,int blocked=-1) {
    struct Path { float cost=1e9f; int prev=-1, first=-1; };
    std::vector<Path> paths(nodes.size());
    using Entry=std::pair<float,int>;
    std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> queue;
    paths[here].cost=0;
    queue.emplace(0,here);
    struct Candidate { float score=-1e9f; int id=-1; };
    std::array<Candidate,10> options{};
    int visited=0;
    while (!queue.empty() && visited<256) {
        const auto [cost,i]=queue.top(); queue.pop();
        if (cost!=paths[i].cost) continue;
        ++visited;
        const auto p=flat(nodes[i].p);
        const auto delta=p-plan.start;
        const float distance=glm::length(delta);
        const float gain=glm::distance(p,plan.danger)-plan.initial;
        if (i!=here && distance>=3.f && gain>=1.f && plan.exposure(plan.start,p)<.65f) {
            const auto branch=flat(nodes[paths[i].first].p)-flat(nodes[here].p);
            const float score=plan.score(p,branch,cost);
            const float lateral=(plan.away.x*delta.y-plan.away.y*delta.x)/distance;
            const int sector=std::clamp(int(2.5f+2.5f*lateral),0,4);
            auto& best=options[sector];
            auto& near=options[sector+5];
            if (score>best.score) best={score,i};
            if (near.id<0 || cost<paths[near.id].cost) near={score,i};
        }
        for (int j:nodes[i].adj) {
            if (nodes[j].zone!=nodes[here].zone || (i==here && j==blocked)) continue;
            const float exposure=plan.exposure(p,flat(nodes[j].p));
            if (exposure>1.5f) continue;
            const float next=cost+glm::distance(nodes[i].p,nodes[j].p)+exposure*6.f;
            if (next>92.f || next>=paths[j].cost) continue;
            paths[j]={next,i,i==here ? j : paths[i].first};
            queue.emplace(next,j);
        }
    }
    std::sort(options.begin(),options.end(),[](auto a,auto b) {
        return a.score==b.score ? a.id<b.id : a.score>b.score;
    });
    Candidate best;
    int previous=-1;
    for (auto c:options) {
        if (c.id<0 || c.id==previous) continue;
        previous=c.id;
        c.score+=cover(c.id);
        if (c.score>best.score) best=c;
    }
    std::vector<int> result;
    for (int i=best.id;i>=0 && i!=here;i=paths[i].prev) result.push_back(i);
    return result;
}
} // namespace vibe::npc::escape
