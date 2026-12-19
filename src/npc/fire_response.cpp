#include "npc/fire_response.h"

namespace vibe::npc {
namespace {

using Truck = FireService::Truck;
constexpr float still = .8f;

glm::vec2 xz(glm::vec3 p) { return {p.x,p.z}; }

// Sample the actual drive, including its turns. The path locates the axle
// midpoint, while both the search and VehicleSpace use the body's centre.
struct Sample {
    glm::vec2 c, f;
    float yaw;
    size_t next;
};
bool sample(const Truck& t,float d,Sample& out) {
    auto p=t.p;
    for(size_t j=t.next;j<t.way.size();++j) {
        const auto q=t.way[j];
        const float len=FireService::distance(p,q);
        if(len<.01f)continue;
        if(d<=len) {
            const auto f=xz(q-p)/len;
            const auto a=glm::mix(p,q,d/len);
            out={xz(a)-FireService::bodyOffset*f,f,std::atan2(f.x,-f.y),j+(len-d<1.f)};
            return true;
        }
        d-=len;
        p=q;
    }
    return false;
}

bool stationary(const VBox* b) {
    return b && !(b->flags&kVsPerson) && vs_sys(b->key)!=VSys::None &&
           glm::dot(b->vel,b->vel)<still*still;
}

// On a straight, keep moving if the entire lane change is clear. Check the
// truck's heading between waypoints, including the tail as it returns.
bool rolling_pass(Truck& t,const VBox& me,const VBox& obstacle,const RoadGraph& roads,
                  VehicleSpace& space,const PlanLand& land) {
    const auto f=me.fwd(), left=-me.right();
    if(std::abs(glm::dot(f,obstacle.fwd()))<.97f)return false;
    const float shift=glm::dot(obstacle.c-me.c,left)+me.hw+obstacle.hw+.58f;
    if(shift<.1f || shift>4.4f)return false;
    Truck pass;
    pass.p=t.p;
    float length=0;
    for(size_t j=t.next;j<t.way.size();++j) {
        auto p=t.way[j];
        const float along=glm::dot(xz(p)-obstacle.c,f);
        if(std::abs(glm::dot(xz(p)-xz(t.p),left))>.5f)return false;
        const float offset=shift*(1.f-glm::smoothstep(12.f,32.f,std::abs(along)));
        p+=glm::vec3(left.x,0,left.y)*offset;
        if(offset>0 && roads.off_road_at(p)>0)return false;
        const float leg=FireService::distance(pass.way.empty()?pass.p:pass.way.back(),p);
        if(leg>11.f)return false;
        length+=leg;
        pass.way.push_back(p);
        if(along>=32.f)break;
    }
    if(pass.way.empty() || glm::dot(xz(pass.way.back())-obstacle.c,f)<32.f)return false;
    std::vector<LandBox> solids;
    if(land.boxes)land.boxes({obstacle.c.x,obstacle.y,obstacle.c.y},45.f,solids);
    auto probe=me;
    probe.hw+=.25f;
    probe.hl+=.25f;
    bool blocked=false;
    const auto hit=space.sweep(probe,[&](float s,glm::vec2& c,float& yaw){
        Sample at;
        if(!sample(pass,s,at))return false;
        c=at.c; yaw=at.yaw;
        auto body=probe;
        body.c=c; body.yaw=yaw;
        for(const auto& b:solids) {
            if(vs_overlap(body,VBox{b.c,me.y,b.yaw,b.hl,b.hw})) {
                blocked=true;
                return false;
            }
        }
        return true;
    },length,.75f,length/std::max(t.speed,9.f)+1.f);
    if(hit.hit || blocked)return false;
    std::copy(pass.way.begin(),pass.way.end(),t.way.begin()+t.next);
    return true;
}

// The same planner used by the ambulances. A truck can back out of a tight
// gap, pass on either side and straighten on its original route.
bool ask_pass(Truck& t,const VBox& me,VehicleSpace& space,Manoeuvre& planner) {
    Sample mid;
    if(!sample(t,18.f,mid) && !sample(t,0,mid))return false;
    auto grid=std::make_shared<PlanGrid>();
    grid->reset(mid.c,41.f,.4f,kSurfNoGo);
    auto road=[&](glm::vec2 c,glm::vec2 f) {
        const auto centre=c+glm::vec2(f.y,-f.x)*1.8f;
        grid->lay_disc(centre,9.f,kSurfGrass);
        grid->lay_disc(centre,7.f,kSurfVerge);
        grid->lay_disc(centre,5.5f,kSurfRoad);
    };
    for(float s=-18;s<0;s+=1.5f)road(me.c+s*me.fwd(),me.fwd());
    Sample at;
    for(float s=0;s<=62.f && sample(t,s,at);s+=1.5f)road(at.c,at.f);
    paint_land(*grid,planner.land(),me.y);
    grid->block_space(space,me.key,me.y,still);
    grid->finish();

    PlanRequest rq;
    rq.car={5.45f,.6f,me.hl,me.hw}; // assets/crashtender/car.json
    rq.start={me.c,me.yaw};
    rq.max_nodes=16000;
    auto request=[&](glm::vec2 c,size_t rejoin) {
        rq.goal={c,at.yaw};
        if(!grid->free(rq.goal,rq.car,.25f))return false;
        t.detour.rejoin=rejoin;
        t.detour.ticket=planner.ask(grid,rq);
        return true;
    };
    for(float s=t.detour.gap+26.f;s<=51.f && sample(t,s,at);s+=3.f) {
        if(request(at.c,at.next))return true;
    }
    // At a fire the drive ends short of the hazard. If there is no room
    // to merge back, pull alongside and work from within monitor range.
    if(t.phase==FireService::Respond && sample(t,t.detour.gap+9.f,at)) {
        for(float offset:{5.4f,-5.4f}) {
            const auto c=at.c+glm::vec2(at.f.y,-at.f.x)*offset;
            if(glm::distance(c,xz(t.goal))<35.f && request(c,t.way.size()))return true;
        }
    }
    return false;
}
} // namespace

bool FireService::traffic(Truck& t,int i,float dt,const RoadGraph& roads,VehicleSpace& space,Manoeuvre& planner) {
    auto& d=t.detour;
    const auto me=box(t,i);
    if(d.drive.on) {
        const float speed=std::abs(t.speed);
        const auto look=man_look(space,me,d.drive,speed);
        const auto& car=d.drive.plan->car;
        const auto cmd=man_step(d.drive,me.c,t.yaw,speed,car,t.blocked>0,dt);
        d.wait=(look.held_still && speed<.2f)?d.wait+dt:0;
        if(cmd.done || cmd.failed || d.wait>3.f) {
            if(cmd.done)t.next=d.rejoin;
            else {
                // A new obstruction can interrupt a pass beyond the original
                // road cursor. Do not retrace waypoints already passed.
                while(t.next<d.rejoin && glm::dot(t.way[t.next]-t.p,t.forward())<0.f)++t.next;
            }
            clear_detour(t,planner);
            t.speed=t.blocked=0;
            space.note_blocked(me.key,false,dt);
            space.put(box(t,i));
            return true;
        }
        const float v=speed+std::clamp(std::min(cmd.v,look.cap)-speed,-7.5f*dt,3.f*dt);
        d.steer+=std::clamp(cmd.steer-d.steer,-1.5f*dt,1.5f*dt);
        const auto old=t.p;
        const float yaw=t.yaw;
        t.speed=cmd.reverse?-v:v;
        const float travel=t.speed*dt;
        const float axle=car.wheelbase*.5f+FireService::bodyOffset;
        const auto rear=t.p-t.forward()*axle;
        t.yaw+=travel*std::tan(d.steer)/car.wheelbase;
        t.p=rear+t.forward()*(axle+travel);
        if(const auto& ground=planner.land().ground)t.p.y=ground(t.p.x,t.p.z);
        if(!space.may_move(box(t,i))) {
            t.p=old; t.yaw=yaw; t.speed=0;
            t.blocked+=dt;
        } else t.blocked=0;
        space.note_blocked(me.key,t.blocked>0,dt);
        space.put(box(t,i));
        return true;
    }

    if(d.ticket) {
        if(!stationary(space.get(d.obstacle))) {
            clear_detour(t,planner);
            return false;
        }
        std::shared_ptr<const Plan> plan;
        auto status=planner.poll(d.ticket,plan);
        if(status==Manoeuvre::St::Wait)return true;
        d.ticket=0;
        if(plan) {
            d.drive.begin(plan);
            planner.show(me.key,plan,true);
            t.blocked=0;
        } else d.retry=3.f;
        return true;
    }

    d.retry=std::max(0.f,d.retry-dt);
    if((d.look-=dt)<=0) {
        const auto hit=space.sweep(me,[&](float s,glm::vec2& c,float& yaw){
            Sample at;
            if(!sample(t,s,at))return false;
            c=at.c; yaw=at.yaw;
            return true;
        },92.f,1.f);
        const auto* blocker=hit.hit?space.get(hit.key):nullptr;
        if(blocker && t.phase==Respond)space.mark_in_way(hit.key);
        const uint32_t key=stationary(blocker)?hit.key:0;
        if(key!=d.obstacle)d={};
        d.look=.2f;
        d.obstacle=key;
        d.gap=hit.d;
    }
    if(!d.obstacle)return false;
    d.stopped+=dt;
    const auto* obstacle=space.get(d.obstacle);
    if(!stationary(obstacle)) { d={}; return false; }
    if(t.phase==Respond)space.mark_in_way(d.obstacle);

    // Check before passing the last turn-off. A failed search leaves the
    // current drive intact, including its call and its assigned bay.
    if(!d.checked && distance(t.p,base)>26.f && d.gap>10.f &&
       (d.stopped>.65f || (obstacle->flags&kVsParked))) {
        d.checked=true;
        // Graph edges follow the centre line, up to 1.9 m from our lane.
        const float span=std::hypot(obstacle->hl,obstacle->hw)+me.hw+1.9f;
        const RoadGraph::Obstruction avoid{{obstacle->c.x,obstacle->y,obstacle->c.y},span};
        const auto key=d.obstacle;
        if(route(t,roads,planner,t.call,t.goal,&avoid)) {
            // A new route can still brush the same obstacle at a bend.
            // Let the local planner handle it instead of routing in a loop.
            d.obstacle=key;
            d.checked=true;
            return true;
        }
    }
    if(d.gap>=26.f && d.gap<=38.f && d.stopped>.5f && d.retry<=0 && t.speed>3.f) {
        if(rolling_pass(t,me,*obstacle,roads,space,planner.land())) {
            d={};
            return false;
        }
        d.retry=1.f;
    }
    if(d.gap>12.5f || std::abs(t.speed)>.5f)return false;
    t.speed=0;
    t.blocked+=dt;
    space.note_blocked(me.key,true,dt);
    space.put(box(t,i));
    if(d.stopped>.8f && d.retry<=0 && planner.may_build() && !ask_pass(t,me,space,planner))
        d.retry=3.f;
    return true;
}
} // namespace vibe::npc
