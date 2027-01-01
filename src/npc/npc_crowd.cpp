// npc_crowd.cpp - The NPC engine's crowd: fear, running, hiding, gathering round a body.
// (World::Impl's functions of this subject; the struct, its state and the map of the files: npc/npc_impl.h.)
#include "npc/npc_impl.h"
#include "npc/escape_plan.h"
#include "npc/foot_height.h"
#include "game/launch_alarm.h"

namespace vibe::npc {

PadClearance& World::launch_pad() { return d_->pad; }

bool World::launch_clear() const {
    for (const auto& a:d_->agents)
        if (a.kind==Kind::Person && !a.hidden && !a.asleep && a.gone<=0 && !a.fallen &&
            launch_alarm::in_plume(a.pos-d_->pad.centre)) return false;
    return true;
}

// An orderly withdrawal, independent of the panic rules. A guard or a
// passer-by entering the apron during the count receives the same order.
bool World::Impl::pad_step(Agent& a,float dt) {
    if (!pad.active || a.hidden || a.gone>0.f || a.asleep) {
        if (a.clearing_pad) {
            a.clearing_pad=false;
            crowd_resume(a);
        }
        return false;
    }
    if (!a.clearing_pad) {
        if (!pad.contains(a.pos)) return false;
        crowd_take(a);
        a.clearing_pad=true;
        a.at_node=-1;
        a.rising=false;
        a.manner=0;
        a.traffic_step={};
    }
    const auto p=pad.local(a.pos);
    if (PadClearance::extent(p)>=66.f) {
        a.pose=Pose::Stand;
        a.speed=a.walk_v=0.f;
        a.style=7;
        a.aim=pad.centre+glm::vec3(0,46,0);
        turn_to(a,yaw_of(-p),dt);
        keep_apart(a);
        return true;
    }
    const auto destination=pad.target(p);
    const auto before=a.pos;
    a.style=0;
    bool arrived=false;
    const float speed=std::min(run_speed(a)+1.4f,std::sqrt(10.f*(67.f-PadClearance::extent(p))));
    walk_toward(a,pad.centre+glm::vec3(destination.x,.35f,destination.y),dt,arrived,-1.f,speed);
    if (!pad.clear(p,pad.local(a.pos))) {
        a.pos=before;
        a.speed=a.walk_v=0.f;
        a.pose=Pose::Stand;
    }
    a.ped=true;
    a.ped_at=a.pos;
    return true;
}

const char* World::Impl::role_name(Role r) {
    static const char* k[] = { "cashier", "cook", "server", "local", "traveller", "runner", "desk", "floater", "visitor", "crew", "guard", "pilot", "drill", "hiker", "bus rider" };
    return uint8_t(r) < sizeof(k) / sizeof(k[0]) ? k[r] : "?";
}

bool World::Impl::crowd_can(const Agent& a) const {
    if (a.kind != Kind::Person || a.asleep || a.gone > 0.0f || a.hidden || a.leave > 0.0f) return false;
    if (a.role == Runner || a.role == Guard || a.role == Drill || a.role == Officer || a.role == Copper) return false;
    if (a.role == Hiker && !a.hk_on) return false;
    if (a.role == Commuter && !(a.cm_state == 0 || a.cm_state == 1 || a.cm_state == 3 || a.cm_state == 4 || a.cm_state == 5)) return false;
    return true;
}

void World::Impl::crowd_set(Agent& a, Mood m) {
    if (m == a.mood) return;
    const int me = int(&a - agents.data());
    clog << "person " << me << " (" << role_name(a.role) << ") " << mood_name(a.mood) << " -> " << mood_name(m) << " fear " << int(a.fear * 100.0f + 0.5f) << "%\n";
    a.mood = m; a.mood_t = 0.0f; a.manner = 0; a.stuck_t=0;
    if (m == Mood::Flee && a.taken) crowd_flee(a);
    if (m != Mood::Gather) { a.body = 0; a.ring = -1; }
}

void World::Impl::crowd_take(Agent& a) {
    if (a.pose == Pose::Sit || a.act == uint8_t(Act::SitDown) || a.act == uint8_t(Act::StandUp)) {
        if (a.seat >= 0) { const glm::vec3 sp = seat_stand_point(a.seat); a.pos = (glm::distance(a.from, sp) < 1.6f) ? a.from : sp; }
        else if (glm::dot(a.from, a.from) > 1.0f && glm::distance(a.from, a.pos) < 1.6f) a.pos = a.from;
    }
    a.act = 0; a.act_t = 0.0f; a.placed = 0;               // (what it had set down stays where it was)
    release(a);
    a.tasks.clear(); a.route.clear(); a.free_run = a.flee_due = false;
    a.nav_pts.clear(); a.nav_i = 0; a.nav_req = 0;
    a.pose = Pose::Stand; a.style = 0; a.stall_t = 0.0f; a.stall_d = 1e9f;
    if (a.role == Commuter && a.cm_state == 1) {           // (the seat on the bus it was walking to: given up)
        if (a.cm_bus >= 0 && a.cm_seat >= 0) agents[size_t(a.cm_bus)].bus_seats &= ~(1u << a.cm_seat);
        a.cm_bus = -1; a.cm_seat = -1; a.cm_state = 5;
    }
    a.taken = true;
}

void World::Impl::crowd_resume(Agent& a) {
    a.taken = false; a.body = 0; a.ring = -1; a.free_run = false;
    a.nav_pts.clear(); a.nav_i=0; a.nav_req=0;
    a.tasks.clear(); a.route.clear(); a.at_node = -1;
    a.pose = Pose::Stand; a.style = 0; a.speed = a.walk_v = 0.0f; a.aim = glm::vec3(0.0f);
    if (a.role == Commuter && a.cm_state == 0) a.cm_state = 5;
    if (a.role == Hiker) a.hk_wait = 0.0f;
}

void World::Impl::crowd_flee(Agent& a) {
    const auto me=uint32_t(&a-agents.data());
    const bool retry=a.stuck_t>=1.f;
    a.flee_due = flee_left <= 0 && !retry;
    if (a.flee_due) return;      // (npc_impl.h kFleePerStep: crowd_step asks again)
    --flee_left;
    escape::Choice plan(a.pos,a.threat,a.yaw,me,uint32_t(n_threats)+uint32_t(retry));
    const auto p=plan.start;
    const int here=nearest_node(a.pos,a.zone ? int(a.zone) : -1);
    int blocked=-1;
    if (retry) {
        plan.claim(a.safe,escape::flat(a.safe)-p);
        for (auto i=a.route.rbegin();i!=a.route.rend();++i)
            if (*i!=here) { blocked=*i; break; }
    }
    a.route.clear(); a.free_run=false; a.safe=a.pos;
    a.nav_pts.clear(); a.nav_req=0; a.nav_i=0; a.nav_wait=0.f;
    a.stall_t=0.f; a.stall_d=1e9f;
    for (const Agent& other:agents) {
        if (&other==&a || !other.taken || other.hidden || other.gone>0 ||
            (other.mood!=Mood::Flee && other.mood!=Mood::Hide)) continue;
        const auto d=other.pos-a.pos;
        if (glm::dot(d,d)>30.f*30.f) continue;
        if (other.mood==Mood::Hide) plan.claim(other.pos);
        else {
            glm::vec2 heading=escape::flat(other.safe)-escape::flat(other.pos);
            for (auto i=other.route.rbegin();i!=other.route.rend();++i) {
                const auto leg=escape::flat(nodes[*i].p)-escape::flat(other.pos);
                if (glm::dot(leg,leg)>1.f) { heading=leg; break; }
            }
            plan.claim(other.safe,heading);
        }
        if (plan.count==int(plan.claims.size())) break;
    }
    // Probe at crouching head height. Sites share the result across
    // runners from the same threat. Keep the existing per-step budget.
    int queries=0;
    auto shelter=[&](glm::vec3 at) {
        if ((!cover && !hearing) || probes_left<=0 || queries>=6) return -1.f;
        ++queries; ++n_probes; --probes_left;
        const auto head=at+glm::vec3(0,1.08f,0);
        if (cover) return cover(a.threat,head) ? 29.f : 0.f;
        return std::clamp(hearing(a.threat,head),0.f,29.f);
    };
    // Two in three make for something to hide behind when there is one near;
    // the others, and whoever is close to the gun or was barred, run.
    a.hidden_from={0,0};
    if (cover_spots && !retry && probes_left>4 && plan.initial>8.f && crowd::hash01(me,uint32_t(n_threats)*7u+3u)<.67f) {
        hide_spots.clear();
        cover_spots(a.pos,escape::kSpotReach,hide_spots);
        const int k=escape::hiding_spot(plan,a.pos,hide_spots,[&](glm::vec3 from,glm::vec3 to) {
            for (const auto& area:no_walk) if (area.crosses(p,escape::flat(to))) return false;
            return (!ground_ok || ground_ok(to.x,to.z)) && (!nav || nav->raycast_walkable(from,to)) && (!solid || !solid(to,.25f));
        },[&](const CoverPoint& c) { return c.vehicle>=0 || shelter(c.pos)>=20.f; });
        if (k>=0) {
            a.safe=hide_spots[size_t(k)].pos; a.free_run=true;
            a.hidden_from=escape::flat(hide_spots[size_t(k)].normal);
            return;
        }
    }
    if (a.role==Commuter && size_t(a.cm_stop)<bus_stops.size() && ground_h) {
        const auto& stop=bus_stops[a.cm_stop];
        const escape::Platform platform(stop.kerb,stop.fwd);
        if (platform.near_stop(p)) {
            float best=-1e9f;
            for (float side : {-1.f,1.f}) for (float out : {6.f,10.f,15.f}) {
                const auto goal=platform.world(side*out,4.f+out*.6f);
                const auto turn=platform.world(side*4.f,1.f);
                if (plan.exposure(p,turn)>1.5f || plan.exposure(turn,goal)>1.5f ||
                    (ground_ok && !ground_ok(goal.x,goal.y))) continue;
                if (std::any_of(no_walk.begin(),no_walk.end(),[&](const NoWalk& b){
                    return b.crosses(p,turn) || b.crosses(turn,goal);
                })) continue;
                const glm::vec3 at(goal.x,ground_h(goal.x,goal.y),goal.y);
                if (!std::isfinite(at.y) || (solid && solid(at,.3f))) continue;
                const float score=plan.score(goal,turn-p,glm::distance(p,turn)+glm::distance(turn,goal))
                                +std::max(0.f,shelter(at));
                if (score>best) { best=score; a.free_run=true; a.safe=at; }
            }
            return;
        }
    }
    // At the end of a site's links the only graph exit may lead
    // straight back into the shooting. Try both flanks on its floor.
    // Some worker sites use authored routes for their daily jobs
    // but still ship a navigation mesh for emergency movement.
    const bool site_mesh=nav && a.role!=Hiker && a.role!=Commuter &&
        ((a.zone<64 && ((nav_zones>>a.zone)&1u)) ||
         std::find(worker_zones.begin(),worker_zones.end(),a.zone)!=worker_zones.end());
    auto by_mesh=[&] {
        auto open=[&](glm::vec3 from,glm::vec3 to) {
            for (const auto& area:no_walk)
                if (area.crosses(p,escape::flat(to))) return false;
            return nav->raycast_walkable(from,to) && (!solid || !solid(to,kBody));
        };
        if (!retry && escape::site_exit(plan,a.pos,escape_rays,open,shelter,a.safe)) {
            a.nav_pts.push_back(a.safe);
            a.route.clear();
            return true;
        }
        // A bench can be just outside the walkable mesh. Ask the same
        // path service used for work trips to get out through the aisle.
        float best=-1e9f;
        for (const auto& node:nodes) {
            if (node.zone!=a.zone) continue;
            const auto q=escape::flat(node.p);
            const float d=glm::distance(q,p);
            if (d<8.f || d>45.f || plan.exposure(p,q)>std::min(5.f,.14f*plan.initial)) continue;
            const float score=plan.score(q,q-p,d)+.42f*d;
            if (score>best) { best=score; a.safe=node.p; }
        }
        if (best<=-1e9f) return false;
        a.nav_req=nav->request_path(a.pos,a.safe,kBody);
        a.route.clear();
        return true;
    };
    if (here>=0 && glm::distance(escape::flat(nodes[here].p),p)<12.f) {
        if (flee_heard_step!=steps || flee_heard_from!=a.threat || flee_heard.size()!=nodes.size()) {
            flee_heard.assign(nodes.size(),-1.f);
            flee_heard_from=a.threat; flee_heard_step=steps;
        }
        a.route=escape::route(nodes,here,plan,[&](int i) {
            float& value=flee_heard[i];
            if (value<0) value=shelter(nodes[i].p);
            return std::max(0.f,value);
        },blocked);
        // (a fence or a wall between him and the first node: the graph would lead him through it)
        auto fenced=[&]{ return nav->meshed(a.pos) && nav->meshed(nodes[here].p) && !nav->raycast_walkable(a.pos,nodes[here].p); };
        if (site_mesh && (a.route.empty() || plan.exposure(p,escape::flat(nodes[here].p))>1.5f || fenced()) && by_mesh()) return;
        if (a.route.empty()) return;
        a.safe=nodes[a.route.front()].p;
        // A walker already partway along the chosen link should not first
        // run back through the same junction as everybody else.
        const auto anchor=escape::flat(nodes[here].p);
        const auto edge=escape::flat(nodes[a.route.back()].p)-anchor;
        const float u=glm::dot(p-anchor,edge)/std::max(.01f,glm::dot(edge,edge));
        if (glm::distance(p,anchor)>.5f && !(u>0 && u<1 && glm::distance(p,anchor+edge*u)<.65f))
            a.route.push_back(here);
        return;
    }
    // (inside a site but far from its nodes, as on a fenced court: over its floor, not in a line over open ground)
    if (site_mesh && nav->meshed(a.pos) && by_mesh()) return;
    if (!ground_h) return;
    float best=-1e9f;
    // Open ground has no links. Try both flanks, checking land and
    // exclusion zones on the way as well as at the prospective refuge.
    const float range=30.f+crowd::hash01(me,91u)*15.f;
    for (float distance : {12.f,range}) for (float arc : {0.f,-.62f,.62f,-1.22f,1.22f}) {
        const auto dir=escape::rotate(plan.away,arc);
        const auto goal=p+dir*distance;
        if (std::any_of(no_walk.begin(),no_walk.end(),[&](const NoWalk& b){return b.crosses(p,goal);})) continue;
        bool clear=true;
        if (ground_ok) for (float step=0;step<distance;step+=4.f) {
            const auto sample=goal-dir*step;
            if (!ground_ok(sample.x,sample.y)) { clear=false; break; }
        }
        if (!clear) continue;
        const glm::vec3 at(goal.x,ground_h(goal.x,goal.y),goal.y);
        if (!std::isfinite(at.y) || (solid && solid(at,.3f))) continue;
        const float score=plan.score(goal,dir,distance)+std::max(0.f,shelter(at));
        if (score>best) { best=score; a.free_run=true; a.safe=at; }
    }
}

bool World::Impl::crowd_run_free(Agent& a, glm::vec3 to, float dt, float v) {
    glm::vec2 p(a.pos.x, a.pos.z);
    const glm::vec2 d = glm::vec2(to.x, to.z) - p;
    const float dl = glm::length(d);
    if (dl < (v > 2.0f ? 0.45f : 0.35f)) { a.speed = a.walk_v = 0.0f; a.pose = Pose::Stand; return true; }
    glm::vec2 dir;
    float reach=std::min(6.f,dl);
    bool on_platform=false;
    if (a.mood==Mood::Flee && a.role==Commuter && size_t(a.cm_stop)<bus_stops.size()) {
        const auto& stop=bus_stops[a.cm_stop];
        const escape::Platform platform(stop.kerb,stop.fwd);
        if (platform.near_stop(p)) {
            const auto leg=platform.waypoint(p,escape::flat(to))-p;
            reach=glm::length(leg);
            dir=leg/std::max(.001f,reach);
            on_platform=true;
        }
    }
    if (!on_platform && !free_heading(p,{to.x,to.z},reach,dir)) { a.speed = a.walk_v = 0.0f; a.pose = Pose::Stand; return true; }
    // Use the same avoidance, turn acceleration and stride feedback
    // off the path as on it. The terrain still owns the final foot height.
    bool arrived=false;
    walk_toward(a,a.pos+glm::vec3(dir.x,0,dir.y)*reach,dt,arrived,-1.f,
                std::min(v,.4f+dl*1.5f));
    if (on_platform) {
        const auto& stop=bus_stops[a.cm_stop];
        const escape::Platform platform(stop.kerb,stop.fwd);
        const auto next=platform.constrain(p,escape::flat(a.pos));
        a.pos.x=next.x; a.pos.z=next.y;
        a.speed=a.walk_v=std::min(a.speed,glm::distance(p,next)/std::max(.001f,dt));
        if (a.speed<.04f) a.pose=Pose::Stand;
    }
    p={a.pos.x,a.pos.z};
    if (ground_h) a.pos.y=stop_floor(p,ground_h(p.x,p.y));
    a.style=0;
    { a.ped = true; a.ped_at = a.pos; }                            // (the traffic brakes for somebody running near the road)
    return false;
}

bool World::Impl::crowd_step(Agent& a, float dt) {
    if (a.mood == Mood::Calm || !crowd_can(a)) { a.rising = false; return false; }
    if (!a.taken) {
        // (somebody who only looks up from a seat or a job stays at it; getting into or out of a car or
        //  a seat is finished first)
        if (a.mood == Mood::Alert && (a.pose == Pose::Sit || a.pose == Pose::Work || a.act != 0)) return false;
        if (a.act == uint8_t(Act::CarEnter) || a.act == uint8_t(Act::CarExit)) return false;
        // UP FROM THE SEAT FIRST (2026-12-02): somebody sitting, or sitting down, who runs, hides or goes to
        // look was put on his feet beside the seat in one step - the seat pose to a standing run in a frame.
        // Now he gets up: the StandUp act at twice its pace (a sit-down under way turns round where it is),
        // then the crowd has him.
        if (!a.rising && ((a.pose == Pose::Sit && a.act == 0) || a.act == uint8_t(Act::SitDown))) {
            const glm::vec3 seat = a.act == uint8_t(Act::SitDown) ? a.aim : a.pos;
            if (a.seat >= 0 && (glm::dot(a.from, a.from) < 1.0f || glm::distance(a.from, seat) > 1.6f)) {
                a.from = seat_stand_point(a.seat); a.from.y = nodes[size_t(std::max(seats[size_t(a.seat)].node, 0))].p.y;
            }
            const float u = a.act == uint8_t(Act::SitDown) ? std::clamp(a.act_t / kActTime[int(Act::SitDown)], 0.0f, 1.0f) : 1.0f;
            if (glm::dot(a.from, a.from) > 1.0f && glm::distance(a.from, seat) < 1.6f) {
                a.act = uint8_t(Act::StandUp); a.act_t = (1.0f - u) * kActTime[int(Act::StandUp)];
                a.aim = seat; a.pos = a.from; a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f; a.rising = true;
            }
        }
        if (a.rising && a.act != uint8_t(Act::StandUp)) a.rising = false;
        if (a.rising) {
            a.act_t += 2.0f * dt;
            if (a.act_t < kActTime[int(Act::StandUp)]) return true;
            a.rising = false;
        }
        crowd_take(a);
        if (a.mood == Mood::Flee) crowd_flee(a);
    }
    const glm::vec2 to_th(a.threat.x - a.pos.x, a.threat.z - a.pos.z);
    switch (a.mood) {
    case Mood::Alert:              // (stops, turns to the sound, looks; the first seconds startled)
        a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f; a.style = 0;
        a.manner = a.mood_t < 3.0f && !a.wary ? 1 : 0;
        if (glm::dot(to_th, to_th) > 0.01f) turn_to(a, yaw_of(to_th), dt);
        break;
    case Mood::Hide:               // (down where it is, the back to the threat)
        a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f; a.style = 0; a.manner = 0;
        if (glm::dot(to_th, to_th) > 0.01f) turn_to(a, yaw_of(-to_th), dt);
        break;
    case Mood::Flee: {
        const float v = run_speed(a);
        // Brief, staggered shoulder check on the side of the sound.
        const float glance=.6f+1.4f*crowd::hash01(uint32_t(&a-agents.data()),37u);
        a.manner=0;
        if (a.mood_t>=glance && a.mood_t<glance+.46f && a.speed>2.f)
            a.manner=glm::dot(to_th,glm::vec2(std::cos(a.yaw),std::sin(a.yaw)))>0 ? 2 : 3;
        if (a.flee_due) {
            crowd_flee(a);
            if (a.flee_due && !a.nav_req && a.nav_i >= a.nav_pts.size() && a.route.empty() && !a.free_run) {      // (no way yet: startled, where he is)
                a.walk_v = a.speed = 0.0f; a.pose = Pose::Stand; a.manner = 1;
                break;
            }
        }
        bool there = false;
        if (a.nav_req) {
            std::vector<glm::vec3> path;
            if (nav && !nav->path_ready(a.nav_req,path) && (a.nav_wait+=dt)<.8f) {
                a.walk_v=a.speed=0.f;
                a.pose=Pose::Stand;
                break;
            }
            a.nav_req=0;
            // A small retreat around equipment is fine. Never cut across
            // the shooter to get to the other side of a wall.
            const escape::Choice plan(a.pos,a.threat,a.yaw,0,0);
            auto prev=plan.start;
            for (const auto& point:path) {
                const auto q=escape::flat(point);
                if (plan.exposure(prev,q)>std::min(9.f,.25f*plan.initial) ||
                    std::any_of(no_walk.begin(),no_walk.end(),[&](const NoWalk& b){return b.crosses(prev,q);})) break;
                if (glm::distance(prev,q)>.32f) {
                    a.nav_pts.push_back(point);
                    prev=q;
                }
            }
        }
        if (a.nav_i<a.nav_pts.size()) {
            const auto target=a.nav_pts[a.nav_i];
            const bool final=a.nav_i+1u==a.nav_pts.size();
            const float d=glm::distance(escape::flat(a.pos),escape::flat(target));
            const float y=a.pos.y;
            bool arrived=false;
            walk_toward(a,target,dt,arrived,final ? .4f : .32f,final ? std::min(v,.4f+d*1.5f) : v);
            if (ground_h) feet_on_path(a,y);
            if (arrived) { ++a.nav_i; there=final; }
        } else if (!a.route.empty()) {
            bool arrived = false;
            const auto target=nodes[size_t(a.route.back())].p;
            const bool final=a.route.size()==1;
            const float remain=glm::distance(escape::flat(a.pos),escape::flat(target));
            const float pace=final ? std::min(v,std::sqrt(std::max(0.f,10.f*(remain-.2f)))) : v;
            walk_toward(a,target,dt,arrived,final ? .35f : .8f,pace);
            if (arrived) { a.at_node = a.route.back(); a.route.pop_back(); there = a.route.empty(); }
        } else if (a.free_run) there = crowd_run_free(a, a.safe, dt, v);
        else there = true;
        // (held up - a car, a wall, a crowd in a doorway - for kFleeStuck s: it hides where it is)
        const float before=a.stuck_t;
        a.stuck_t = a.speed < 0.4f ? a.stuck_t + dt : 0.0f;
        if (!there && before<1.f && a.stuck_t>=1.f) crowd_flee(a);
        if (a.stuck_t > crowd::kFleeStuck) { there = true; clog << "person " << int(&a - agents.data()) << " cannot run on: hides where it is\n"; }
        if (there) { a.speed = a.walk_v = 0.0f; a.pose = Pose::Stand; a.route.clear(); a.free_run = false; a.stuck_t = 0.0f; crowd_set(a, a.wary ? Mood::Alert : Mood::Hide); }      // (who only walked off looks round once)
        break; }
    case Mood::Gather: {
        const BodyAt* b = body_of(a.body);
        if (!b) { a.stay = 0.0f; a.pose = Pose::Stand; a.speed = 0.0f; break; }
        glm::vec2 room(0.0f); float rd = b->wreck ? 0.0f : crowd::kMakeRoom;
        for (const glm::vec3& m : make_room) { const float d = glm::distance(glm::vec2(m.x, m.z), glm::vec2(b->pos.x, b->pos.z)); if (d < rd) { rd = d; room = glm::vec2(m.x - b->pos.x, m.z - b->pos.z); } }
        if (glm::dot(room, room) > 1e-6f) room = glm::normalize(room);
        glm::vec3 slot = b->wreck ? crowd::wreck_slot(b->pos, a.ring, b->id) : crowd::ring_slot(b->pos, a.ring, b->id, room);
        const float r = glm::distance(glm::vec2(slot.x, slot.z), glm::vec2(b->pos.x, b->pos.z));
        a.manner = b->wreck ? crowd::wreck_manner(a.ring, b->id) : crowd::ring_manner(a.ring, b->id, r, glm::dot(room, room) > 0.0f);
        if (const auto* m=b->wreck ? nullptr : population.continuity.recall(a.resident,population.minute)) {
            const auto& e=m->event;
            if (population.minute-e.when<=20 && glm::distance(glm::vec2(b->pos.x,b->pos.z),glm::vec2(e.x,e.z))<14.f) {
                if (m->response==town::Response::Call) a.manner=kRingPhone;
                if (m->response==town::Response::Alarm) a.manner=kRingUpset;
                if (m->response==town::Response::Help)
                    a.manner=r<=3.4f && glm::dot(room,room)==0.f ? kRingKneel : kRingPoint;
            }
        }
        const bool on_land = a.role == Hiker || a.role == Commuter || nearest_node(a.pos, a.zone ? int(a.zone) : -1) < 0
                          || glm::distance(nodes[size_t(nearest_node(a.pos, a.zone ? int(a.zone) : -1))].p, a.pos) > 15.0f;
        slot.y = on_land && ground_h ? stop_floor(glm::vec2(slot.x, slot.z), ground_h(slot.x, slot.z)) : a.pos.y;
        bool arrived = false;
        if (glm::distance(glm::vec2(slot.x, slot.z), glm::vec2(a.pos.x, a.pos.z)) > 0.45f) {
            if (on_land) arrived = crowd_run_free(a, slot, dt, 1.3f);
            else walk_toward(a, slot, dt, arrived, 0.1f);
        } else arrived = true;
        if (arrived) {
            const glm::vec2 to_b(b->pos.x - a.pos.x, b->pos.z - a.pos.z);
            a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f;
            if (glm::dot(to_b, to_b) > 0.01f) turn_to(a, yaw_of(to_b), dt);
            a.style = a.manner == kRingWatch ? 7 : a.manner == kRingPhone ? 3 : a.manner == kRingPoint ? 5 : 0;
            a.aim = b->pos + glm::vec3(0.0f, b->wreck ? 0.8f : 0.2f, 0.0f);
        }
        break; }
    default: break;
    }
    return true;
}

void World::Impl::crowd_unease() {
    if (steps % 2 != 0 || presence.empty()) return;
    static const bool off = std::getenv("VIBE_NO_UNEASE") != nullptr;      // VIBE_NO_UNEASE=1: nobody minds a gun that is only carried or aimed, or being followed
    if (off) return;
    constexpr float dt = 2.0f * kStep;
    for (Agent& a : agents) {
        if (a.kind != Kind::Person || a.hidden) continue;
        const Presence* p = nullptr; float bd = unease::kReach + 4.0f;
        for (const Presence& q : presence) if (const float d = glm::distance(q.pos, a.pos); d < bd) { bd = d; p = &q; }
        if (!p) { if (a.uneasy.gun > 0.0f || a.uneasy.tail > 0.0f) a.uneasy = {}; continue; }
        if (!crowd_can(a) || a.mood == Mood::Flee || a.mood == Mood::Hide || a.indoors || (companion.id && a.resident + 1 == companion.id)) continue;
        unease::Person me{ a.pos, a.yaw, a.speed, a.pose == Pose::Walk && a.mood == Mood::Calm, 0.5f };
        if (a.resident >= 0) { const auto t = population.character(a.resident); me.courage = 0.5f + 0.5f * (t.confidence - t.caution); }
        else me.courage = crowd::hash01(a.look, 53u);
        const auto what = unease::step(a.uneasy, *p, me, dt, [&] {
            if (!cover) return true;
            if (probes_left <= 0) return false;
            --probes_left; ++n_probes;
            return !cover(p->pos + glm::vec3(0.0f, 1.6f, 0.0f), a.pos + glm::vec3(0.0f, 1.4f, 0.0f)); });
        if (what == unease::Do::Nothing) continue;
        a.threat = p->pos; a.since = 0.0f; a.numb = 0.0f;
        static const char* kDo[] = { "", "looks at the gun", "asks who follows him", "walks off", "cowers", "runs" };
        clog << "person " << int(&a - agents.data()) << " (" << role_name(a.role) << ") " << kDo[int(what)] << ": a player at " << int(bd) << " m\n";
        switch (what) {
        case unease::Do::Look: a.fear = std::max(a.fear, 0.16f); a.wary = true; if (a.mood == Mood::Calm) crowd_set(a, Mood::Alert); break;
        case unease::Do::Ask: a.fear = std::max(a.fear, 0.18f); a.wary = true; a.asked_at = clock; if (a.mood == Mood::Calm) crowd_set(a, Mood::Alert); break;
        case unease::Do::Leave: a.fear = std::max(a.fear, 0.18f); a.wary = true; crowd_set(a, Mood::Flee); break;
        case unease::Do::Cower: a.fear = 0.65f; a.wary = false; a.close_t = 0.0f; crowd_set(a, Mood::Hide); break;
        case unease::Do::Run: a.fear = 0.85f; a.wary = false; a.close_t = 0.0f; crowd_set(a, Mood::Flee); break;
        default: break;
        }
    }
    if (commute) commute->aimed_at(presence, dt);
}

// One of them hears it, with that much lost on the way: what it does to him.
bool World::Impl::crowd_hears(const Heard& h, float loss) {
    const Threat& t = h.t;
    Agent& a = agents[size_t(h.who)];
    const float dist = glm::distance(a.pos, t.pos);
    float f = crowd::fear_of(t.kind, t.loud, glm::distance(a.pos + glm::vec3(0.0f, 1.6f, 0.0f), t.pos), loss);
    if (t.kind==ThreatKind::Crash && a.resident>=0) {
        const auto traits=population.character(a.resident);
        f=std::min(crowd::kCrashMax,f*(1.f+.26f*(traits.caution-traits.confidence)));
    }
    if (h.air) f = std::min(f, crowd::kCrashMax);
    if (h.old_burst && f < crowd::kFlee) return false;          // (a gun that has gone on for long: only who it is close to is frightened anew)
    if (f < 0.01f || !crowd::rearms(a.fear, f) || (a.numb > 0.0f && f < crowd::kFlee)) return false;      // (much weaker than the fear it has, or worn out lately: got used to)
    const glm::vec3 was = a.threat;
    a.fear = crowd::add_fear(a.fear, f); a.since = 0.0f; a.threat = t.pos;
    if (f >= crowd::kAlert) a.wary = false;               // (a real fright)
    if (f >= crowd::kFlee) { a.close_t = 0.0f; a.numb = 0.0f; }      // (close: it counts, used to it or not)
    const Mood m = crowd::react(a.fear, a.mood == Mood::Gather ? Mood::Calm : a.mood);
    // Another shot from behind the same wall renews the fear
    // without making the person abandon a good hiding place.
    if (const auto to=escape::flat(t.pos-a.pos); a.mood==Mood::Hide && dist>4.f && glm::dot(a.hidden_from,to)>.6f*glm::length(to)) return true;      // (still behind his car, his tree)
    if (a.mood==Mood::Hide && m==Mood::Flee && t.kind==ThreatKind::Shot &&
        cover && probes_left>0 && dist>4.f) {
        ++n_probes; --probes_left;
        if (cover(t.pos,a.pos+glm::vec3(0,1.08f,0))) return true;
    }
    if (m != a.mood && !(a.mood == Mood::Gather && m == Mood::Calm)) crowd_set(a, m);
    else if (a.mood == Mood::Flee && a.taken && glm::distance(was, t.pos) > 15.0f) crowd_flee(a);      // (from somewhere else now)
    return true;
}

void World::Impl::crowd_threats() {
    escape_rays = kEscapeRays;
    probes_left = kProbesPerStep;          // (a new step: npc_impl.h)
    flee_left = kFleePerStep;
    int at_once = kHearAtOnce;
    between.resize(agents.size());
    const auto known_loss = [&](int who, glm::vec3 from, glm::vec3 ear) {
        for (const crowd::Between& b : between[size_t(who)]) if (b.holds(from, ear, clock)) return b.loss;
        return -1.0f;
    };
    const auto ask_loss = [&](int who, glm::vec3 from, glm::vec3 ear) {
        auto& mine = between[size_t(who)];
        crowd::Between& b = *std::min_element(mine.begin(), mine.end(), [](const auto& x, const auto& y) { return x.until < y.until; });
        --probes_left;
        b = { from, ear, std::max(hearing(from, ear), 0.0f), clock + crowd::Between::kKeepS };
        return b.loss;
    };
    // (those of the steps before who have not been asked yet: the sound gets to them now)
    size_t asked = 0;
    for (; asked < heard_later.size() && at_once > 0; ++asked) {
        const Heard h = heard_later[asked];
        if (size_t(h.who) >= agents.size() || !hearing) continue;
        const Agent& a = agents[size_t(h.who)];
        const glm::vec3 ear = a.pos + glm::vec3(0.0f, 1.6f, 0.0f);
        if (!crowd_can(a) || !crowd::worth_asking(h.t.kind, h.t.loud, glm::distance(ear, h.t.pos), a.fear, a.numb > 0.0f, h.old_burst)) continue;
        float loss = known_loss(h.who, h.t.pos, ear);
        if (loss < 0.0f) { --at_once; ++n_probes; loss = ask_loss(h.who, h.t.pos, ear); }
        crowd_hears(h, loss);
    }
    heard_later.erase(heard_later.begin(), heard_later.begin() + std::ptrdiff_t(asked));
    for (const Threat& t : threats_in) {
        ++n_threats;
        const bool gun = t.kind == ThreatKind::Shot || t.kind == ThreatKind::Blast;
        if (gun) for (BodyAt& b : bodies) if (glm::distance(b.pos, t.pos) < 200.0f) b.last_shot = clock;
        // WHERE IT COMES FROM (one source: the same place within 10 m, heard again within 3 s). A burst's next
        // rounds within 0.8 s of the last full hearing only keep the fear up - no new hearing for each - and a
        // source that has gone on for kBurstHold s frightens only those it is close to (kFlee): got used to.
        Src* src = nullptr;
        // An impact or fall beside a shooter must not swallow the first shot.
        for (Src& s : srcs) if (s.kind==t.kind && glm::distance(s.p, t.pos) < 10.0f && clock - s.last < 3.0f) { src = &s; break; }
        if (!src) { srcs.push_back({ t.pos, clock, -1e9f, clock, t.kind }); src = &srcs.back(); }
        src->last = clock;
        const bool old_burst = clock - src->t0 > crowd::kBurstHold;
        if (t.kind == ThreatKind::Shot && clock - src->full < 0.8f) {
            if (!old_burst)
                for (Agent& a : agents) if (a.kind == Kind::Person && a.fear > 0.05f && glm::distance(a.threat, t.pos) < 12.0f) { a.since = 0.0f; a.fear = std::min(1.0f, a.fear + 0.02f); }
            continue;
        }
        src->full = clock;
        // (a blast high in the sky - flak, a rocket's stage - makes people look up, not run)
        const bool air = t.kind == ThreatKind::Blast && ground_h && t.pos.y - ground_h(t.pos.x, t.pos.z) > crowd::kAirBurst;
        const float reach = t.kind == ThreatKind::Blast ? 2500.0f : t.kind == ThreatKind::Shot ? 1200.0f : t.kind == ThreatKind::Crash ? 300.0f : 80.0f;
        std::vector<std::pair<float, int>> near;
        for (size_t i = 0; i < agents.size(); ++i) {
            const Agent& a = agents[i];
            if (!crowd_can(a)) continue;
            const float d = glm::distance(a.pos, t.pos);
            if (d < reach) near.push_back({ d, int(i) });
        }
        std::sort(near.begin(), near.end());
        int heard = 0, probes = 0;
        for (size_t k = 0; k < near.size(); ++k) {
            const Agent& a = agents[size_t(near[k].second)];
            const Heard h{ t, near[k].second, old_burst, air };
            const glm::vec3 ear = a.pos + glm::vec3(0.0f, 1.6f, 0.0f);
            if (!crowd::worth_asking(t.kind, t.loud, glm::distance(ear, t.pos), a.fear, a.numb > 0.0f, old_burst)) continue;
            // (the nearest 48 are asked what is between, a few a step; further ones are taken as half hidden)
            float loss = !hearing ? 0.0f : 10.0f;
            if (hearing && k < 48) {
                if (const float known = known_loss(h.who, t.pos, ear); known >= 0.0f) loss = known;
                else if (at_once > 0) { --at_once; ++probes; loss = ask_loss(h.who, t.pos, ear); }
                else if (heard_later.size() < 48) { heard_later.push_back(h); continue; }
            }
            heard += crowd_hears(h, loss) ? 1 : 0;
        }
        n_probes += probes;
        // the drivers: on the road the foot goes down; on the site they stop and duck
        int spooked = 0;
        if (gun) {
            const float cr = t.kind == ThreatKind::Blast ? 400.0f : 150.0f;
            for (Agent& c : agents) {
                if (c.kind != Kind::Car || c.gone > 0.0f || c.driverless || c.hidden || glm::distance(c.pos, t.pos) > cr) continue;
                if (c.cs == Cruise || c.cs == Approach) { if (c.spook <= 0.0f) { c.v_base = c.v_want; c.v_want = c.v_base * 1.3f; } c.spook = 20.0f; ++spooked; }
                else if (c.cs == OnPath) { if (c.v_base > 0.0f) c.v_want = c.v_base; c.spook = 15.0f; c.v_base = 0.0f; ++spooked; }
            }
            if (commute) commute->scare(t.pos, t.kind == ThreatKind::Blast ? 500.0f : 180.0f, 25.0f);
        }
        static const char* kKind[4] = { "shot", "blast", "crash", "fall" };
        clog << "threat " << kKind[int(t.kind) & 3] << " at (" << int(t.pos.x) << ", " << int(t.pos.z) << "): " << near.size() << " within " << int(reach) << " m, " << heard << " frightened, " << probes << " probes, " << spooked << " drivers spooked\n";
    }
    threats_in.clear();
    srcs.erase(std::remove_if(srcs.begin(), srcs.end(), [&](const Src& s) { return clock - s.last > 3.0f; }), srcs.end());
}

void World::Impl::crowd_tick(float dt) {
    clock += dt;
    // (who sees somebody run takes on part of his fear - twice a second)
    if (steps % 5 == 0) {
        std::vector<int> run;
        for (size_t i = 0; i < agents.size(); ++i) if (agents[i].mood == Mood::Flee && !agents[i].wary && agents[i].taken && agents[i].fear > 0.3f && agents[i].speed > 1.5f) run.push_back(int(i));
        for (int r : run)
            for (Agent& o : agents) {
                if (&o == &agents[size_t(r)] || o.mood == Mood::Flee || o.mood == Mood::Hide || !crowd_can(o) || o.numb > 0.0f) continue;
                const float d = glm::distance(o.pos, agents[size_t(r)].pos);
                const float f = crowd::spread(agents[size_t(r)].fear, d);
                if (f <= o.fear + 0.05f) continue;
                o.fear = f; o.since = 0.0f; o.threat = agents[size_t(r)].threat;
                const Mood m = crowd::react(o.fear, o.mood == Mood::Gather ? Mood::Calm : o.mood);
                if (m != o.mood && !(o.mood == Mood::Gather && m == Mood::Calm)) { clog << "  (seen running: person " << r << ")\n"; crowd_set(o, m); }
            }
    }
    for (Agent& a : agents) {
        if (a.kind != Kind::Person) continue;
        if (a.mood == Mood::Calm && a.fear <= 0.0f) { a.numb = std::max(0.0f, a.numb - dt); a.afraid_t = 0.0f; continue; }
        if (!crowd_can(a)) { if (a.role != Officer) { a.mood = Mood::Calm; a.fear = 0.0f; a.taken = false; a.body = 0; a.ring = -1; } continue; }      // (an officer at a scene stands as the crowd does round a body: his own - npc_traffic.cpp step_officer)
        a.since += dt; a.mood_t += dt; a.close_t += dt; a.numb = std::max(0.0f, a.numb - dt);
        a.afraid_t = (a.mood == Mood::Calm || a.mood == Mood::Gather) ? 0.0f : a.afraid_t + dt;
        a.fear = crowd::decay(a.fear, dt, a.since);
        if (a.fear < 0.01f) a.fear = 0.0f;
        Mood n = crowd::next_mood(a.mood, a.fear, a.mood_t, false);
        if (a.wary && (n == Mood::Hide || (a.mood == Mood::Alert && a.mood_t > 4.0f))) { n = Mood::Calm; a.fear = 0.0f; }
        if (n == Mood::Calm) a.wary = false;
        // (WORN OUT: afraid long enough with nothing close - calm, whatever else it still hears)
        if (crowd::worn_out(a.afraid_t, a.close_t)) {
            clog << "person " << int(&a - agents.data()) << " (" << role_name(a.role) << ") worn out after " << int(a.afraid_t) << " s " << mood_name(a.mood) << ": calm\n";
            a.fear = 0.0f; n = Mood::Calm; a.numb = crowd::kNumb;
        }
        if (a.mood == Mood::Gather) { a.stay -= dt; if (a.stay <= 0.0f || !body_of(a.body)) { n = Mood::Calm; a.looked = a.body; } }      // (looked: it does not come back to the same body)
        if (n != a.mood) {
            crowd_set(a, n);
            if (n == Mood::Calm && a.taken) crowd_resume(a);
        }
    }
}

bool World::Impl::stroll_ok(glm::vec3 a, glm::vec3 b) const {
    if (nav && nav->raycast_walkable(a, b)) return true;
    if (!ground_ok) return !nav;
    const glm::vec2 p(a.x, a.z), q(b.x, b.z);
    const int n = std::max(1, int(glm::distance(p, q) / 1.5f));
    for (int i = 0; i <= n; ++i) { const glm::vec2 m = glm::mix(p, q, float(i) / float(n)); if (!ground_ok(m.x, m.y)) return false; }
    for (const NoWalk& w : no_walk) if (w.crosses(p, q)) return false;
    return !cover || !cover(b + glm::vec3(0.0f, 1.1f, 0.0f), a + glm::vec3(0.0f, 1.1f, 0.0f));
}

void World::Impl::crowd_gather() {
    if (steps % 10 != 0) return;
    for (BodyAt& b : bodies) {
        const int lim = b.wreck ? (clock - b.last_shot < crowd::kGatherQuiet && b.last_shot > b.t0 ? 0 : crowd::wreck_limit(clock - b.t0, b.delay))
                                : crowd::gather_limit(clock - b.t0, b.delay, clock - b.last_shot);
        if (lim <= 0 || clock < b.next) continue;
        int have = 0;
        for (const Agent& a : agents) have += (a.kind == Kind::Person && a.mood == Mood::Gather && a.body == b.id) ? 1 : 0;
        if (have >= lim) continue;
        int best = -1; const float reach = b.wreck ? crowd::kWreckReach : crowd::kGatherReach; float bd = reach;
        for (size_t i = 0; i < agents.size(); ++i) {
            const Agent& a = agents[i];
            if (!crowd_can(a) || a.fear > (b.wreck ? crowd::kCrashMax : 0.15f) || !(a.mood == Mood::Calm || a.mood == Mood::Alert) || a.looked == b.id) continue;
            if (a.act == uint8_t(Act::CarEnter) || a.act == uint8_t(Act::CarExit) || (a.role == Commuter && a.cm_state == 1)) continue;
            float d = glm::distance(a.pos, b.pos);
            if (d>=reach) continue;
            if (b.wreck && (a.pose == Pose::Sit || a.pose == Pose::Work || a.act || a.indoors)) continue;      // (who sits or works only looks up)
            if (const auto* m=b.wreck ? nullptr : population.continuity.recall(a.resident,population.minute)) {
                const auto& e=m->event;
                if (population.minute-e.when<=20 && glm::distance(glm::vec2(b.pos.x,b.pos.z),glm::vec2(e.x,e.z))<14.f) {
                    if (m->response==town::Response::Alarm || m->response==town::Response::Victim) continue;
                    if (m->response==town::Response::Help) d*=.32f;
                    if (m->response==town::Response::Call) d*=.55f;
                }
            }
            if (d < bd) { bd = d; best = int(i); }
        }
        if (best < 0) continue;
        Agent& a = agents[size_t(best)];
        if (b.wreck) {      // (his place: the nearest to him that he gets to without a road or a wall between; none: he stays where he is, and is not asked again)
            int at = -1; float sd = 1e9f;
            for (int k = 0; k < crowd::kWreckTries; ++k) {
                glm::vec3 p = crowd::wreck_slot(b.pos, k, b.id);
                if (ground_h) p.y = ground_h(p.x, p.z);
                const float d = glm::distance(p, a.pos);
                if (d >= sd || std::abs(p.y - a.pos.y) > 4.0f) continue;
                bool taken = false;
                for (const Agent& o : agents) taken = taken || (o.mood == Mood::Gather && o.body == b.id && o.ring == k);
                if (!taken && stroll_ok(a.pos, p)) { sd = d; at = k; }
            }
            if (at < 0) { a.looked = b.id; continue; }
            a.fear = 0.0f;
            crowd_set(a, Mood::Gather);
            a.body = b.id; a.ring = at; a.stay = crng.range(crowd::kWreckStayMin, crowd::kWreckStayMax);
            b.next = clock + crng.range(1.0f, 5.0f);
            clog << "person " << best << " (" << role_name(a.role) << ") comes to look at wreck " << b.id << " (" << int(bd) << " m off, place " << at << ")\n";
            continue;
        }
        a.fear = 0.0f;
        crowd_set(a, Mood::Gather);
        a.body = b.id; a.ring = b.slots++; a.stay = crng.range(crowd::kStayMin, crowd::kStayMax);
        b.next = clock + crng.range(2.0f, 6.0f);
        clog << "person " << best << " (" << role_name(a.role) << ") comes to look at body " << b.id << " (" << int(bd) << " m off, place " << a.ring << ", " << (have + 1) << " of " << lim << " now)\n";
    }
}

}  // namespace vibe::npc
