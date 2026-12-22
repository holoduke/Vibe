#include "npc/npc_impl.h"
#include <algorithm>

namespace vibe::npc::football {
using glm::vec2;
using glm::vec3;
namespace {
float sq(vec2 v) { return glm::dot(v,v); }
vec2 unit(vec2 v,vec2 fallback={0,1}) {
    float q=sq(v);
    return q>.00001f?v/std::sqrt(q):fallback;
}
vec2 limit(vec2 v,float n) { return sq(v)>n*n?unit(v)*n:v; }
vec2 right(vec2 d) { return {-d.y,d.x}; }
float distance_to_lane(vec2 p,vec2 a,vec2 b) {
    auto line=b-a;
    return glm::distance(p,a+line*std::clamp(glm::dot(p-a,line)/std::max(.01f,sq(line)),0.f,1.f));
}
void start(Player& p,Move m,float duration) {
    p.move=m; p.age=0; p.lock=duration;
}
}

float Player::cue() const {
    float t=lock>0 ? age/(age+lock) : stride;
    return int(move)+std::clamp(t,0.f,.949f);
}
Match::Match(int base,uint8_t field,vec3 centre,uint32_t random)
    : first(base),side(field==pitch?11:5),style(field),origin(centre),
      width(field==pitch?30.f:13.5f),length(field==pitch?48.f:26.f),
      goal(field==pitch?3.66f:2.1f),bar(field==pitch?2.44f:2.05f),seed(random) {
    kick_off();
}
float Match::random() {
    seed=1664525u*seed+1013904223u;
    return float(seed>>8)*(1.f/16777216.f);
}
vec3 Match::world(vec2 p,float h) const {
    return origin+(style==pitch ? vec3(p.x,h,p.y) : vec3(p.y,h,-p.x));
}
vec2 Match::local(vec3 p) const {
    p-=origin;
    return style==pitch ? vec2(p.x,p.z) : vec2(-p.z,p.x);
}
float Match::yaw(int i) const {
    const auto f=players[i].face;
    return style==pitch ? std::atan2(f.x,-f.y) : std::atan2(f.y,f.x);
}

// 4-3-3 on the large pitch and a diamond on the short one. Slide the
// formation up with the ball but keep a back line behind the passing lanes.
vec2 Match::shape(int i,bool attacking) const {
    constexpr vec2 full[]={{0,-.96f},{-.74f,-.5f},{-.25f,-.55f},{.25f,-.55f},{.74f,-.5f},
        {-.50f,-.05f},{0,-.16f},{.50f,-.05f},{-.68f,.32f},{.68f,.32f},{0,.4f}};
    constexpr vec2 small[]={{0,-.94f},{0,-.47f},{-.64f,.02f},{.64f,.02f},{0,.42f}};
    float d=i<side?1.f:-1.f;
    auto home=side==11?full[i%side]:small[i%side];
    if (i%side==0) {
        float step=std::clamp(.065f*(length+d*ball.y),.85f,length*.13f);
        return {std::clamp(ball.x*.38f,-goal*.75f,goal*.75f),d*(step-length)};
    }
    float z=home.y*length+(attacking?.16f:-.07f)*length;
    float x=home.x*width*(attacking?1.f:.77f);
    z+=std::clamp(d*ball.y,-length,length)*.64f;
    if (home.y>.25f && attacking) {
        z=std::min(z,length-3.f);
        x*=1.f-.53f*std::clamp(d*ball.y/length,0.f,1.f);
    }
    return {std::clamp(x+.24f*ball.x,-width+1.f,width-1.f),
            d*std::clamp(z,-length+2.5f,length-2.5f)};
}

void Match::kick_off() {
    ball=velocity={}; height=radius; vz=control=wind=free_time=restart=0;
    shot=scored=false;
    last=receiver=pass_to=-1;
    owner=restart_team*side+side-1;
    for (int i=0;i<2*side;++i) {
        auto& p=players[i];
        p=Player{};
        float d=i<side?1.f:-1.f;
        p.pos=shape(i,false);
        p.pos.y=d*std::min(d*p.pos.y,-.22f*length);
        if (i%side==side-1) p.pos.y=-d*(i==owner?.60f:.24f*length);
        if (i==owner-1) p.pos={-d*4.f,-d*1.3f};
        p.target=p.pos;
        p.face={0,d};
        p.stride=random();
    }
}

void Match::possess(int i) {
    if (last>=0 && last/side!=i/side) {
        ++interceptions;
        if (i%side==0 && shot) ++saves;
    }
    owner=i; receiver=last=pass_to=-1; shot=false;
    velocity={}; vz=control=wind=0;
    if (players[i].lock<=0) start(players[i],Move::Trap,.32f);
}
void Match::stop(int team,bool goal_scored) {
    restart_team=team;
    scored=goal_scored;
    if (scored) {
        ++goals[1-team];
        for (int i=0;i<2*side;++i)
            if (i/side!=team && (i==last || glm::distance(players[i].pos,ball)<13.f))
                start(players[i],Move::Cheer,2.1f);
    }
    restart=scored?3.2f:1.45f;
    owner=receiver=pass_to=-1; velocity={}; control=wind=vz=0;
    height=radius;
}

// One presser per defending side. The nearest teammate meets a free ball
// ahead of its path. Everyone else offers width, marks or covers the goal.
void Match::tactics(float dt) {
    const int attack=owner>=0 ? owner/side : last>=0 ? last/side : -1;
    for (int team=0;team<2;++team) {
        const float d=team?-1.f:1.f;
        const int base=team*side;
        const bool attacking=team==attack;
        int closest=-1;
        float best=1.e6f;
        for (int i=base+1;i<base+side;++i) {
            auto& p=players[i];
            if (!p.active || p.recovery>0) continue;
            float cost=glm::distance(p.pos,ball+velocity*.28f);
            if (i==receiver) cost-=4.f;
            if (i==last && free_time<.5f) cost+=9.f;
            if (cost<best) { best=cost; closest=i; }
        }
        for (int i=base;i<base+side;++i) {
            auto& p=players[i];
            if (!p.active) continue;
            p.age+=dt;
            p.lock=std::max(0.f,p.lock-dt);
            p.recovery=std::max(0.f,p.recovery-dt);
            if (p.lock<=0) p.move=i==owner?Move::Dribble:i==base?Move::Guard:Move::Run;
            vec2 target=shape(i,attacking);
            if (last<0 && owner<0 && receiver>=0) {
                if (i==receiver) target=ball;
                else if (glm::distance(target,ball)<3.f) target=ball+unit(p.pos-ball)*3.f;
            } else if (restart>0) {
                if (scored) {
                    target=shape(i,false);
                    target.y=d*std::min(d*target.y,-2.f);
                    if (team==restart_team && i==base+side-1) target={0,-d*.6f};
                } else if (team==restart_team && i==closest) target=ball;
            } else if (i==owner) {
                target={ball.x*.58f,d*(length-1.f)};
                // Carry the ball around an opponent blocking the direct route.
                for (int j=(1-team)*side;j<(2-team)*side;++j) if (players[j].active) {
                    auto delta=players[j].pos-p.pos;
                    if (std::abs(delta.x)<2.4f && d*delta.y>0 && d*delta.y<5.f)
                        target.x+=(delta.x>=0?-1.f:1.f)*.43f*glm::distance(target,p.pos);
                }
                if (wind>0 || i==base) target=p.pos;
            } else if (i==base) {
                if (owner<0 && d*velocity.y<-.01f && d*ball.y<0) {
                    float eta=(p.pos.y-ball.y)/velocity.y;
                    float x=ball.x+velocity.x*eta;
                    if (eta>0 && eta<.81f) target={std::clamp(x,-goal,goal),p.pos.y};
                    if (shot && eta>0 && eta<.32f && p.lock<=0 && std::abs(x-p.pos.x)>.45f &&
                        std::abs(x)<goal+.6f) {
                        start(p,(x-p.pos.x)*d>0?Move::DiveLeft:Move::DiveRight,.94f);
                        p.vel={std::copysign(4.5f,x-p.pos.x),0};
                    }
                }
                if (owner<0 && !shot && glm::distance(ball,p.pos)<5.f) target=ball;
            } else if (owner>=0 && owner%side==0 && !attacking) {
                // Retreat out of the goalmouth as the keeper lines up a clearance.
                target.y=d*std::min(d*target.y,length*.71f);
            } else if (owner<0 && (i==closest || i==receiver)) {
                float eta=std::clamp(glm::distance(p.pos,ball)/std::max(5.f,glm::length(velocity)),.04f,.54f);
                target=ball+velocity*eta;
            } else if (!attacking && i==closest) {
                target=ball+(owner>=0?players[owner].vel*.17f:vec2(0));
            } else if (!attacking) {
                // Pick the most dangerous run through this player's zone.
                float cost=length*.40f;
                vec2 mark=target;
                for (int j=(1-team)*side+1;j<(2-team)*side;++j) {
                    if (!players[j].active || j==owner) continue;
                    vec2 q=players[j].pos;
                    float dist=glm::distance(q,target);
                    if (dist<cost) { cost=dist; mark=q-vec2(0,d*1.7f); }
                }
                target=glm::mix(target,mark,.67f);
            }
            p.target=glm::clamp(target,vec2(-width+.26f,-length+.3f),vec2(width-.26f,length-.3f));
        }
    }
}

void Match::move(float dt) {
    for (int i=0;i<side*2;++i) {
        auto& p=players[i];
        if (!p.active) continue;
        vec2 delta=p.target-p.pos;
        float speed=i==owner?4.7f:i%side==0?4.1f:6.4f;
        if (p.move==Move::Trap || p.recovery>.45f) speed=2.1f;
        if (p.move==Move::Pass || p.move==Move::Shoot || p.move==Move::Cheer) speed=0;
        vec2 desired=limit(delta*2.35f,speed);
        for (int j=0;j<side*2;++j) {
            if (j==i || !players[j].active) continue;
            auto away=p.pos-players[j].pos;
            if (sq(away)<1.55f) desired+=unit(away,{i>j?1.f:-1.f,0})*(1.25f-glm::length(away))*4.f;
        }
        const bool dive=p.move==Move::DiveLeft || p.move==Move::DiveRight;
        if (dive) p.vel*=std::max(0.f,1.f-3.1f*dt);
        else p.vel+=limit(limit(desired,speed)-p.vel,dt*11.f);
        p.pos=glm::clamp(p.pos+p.vel*dt,vec2(.17f-width,.2f-length),vec2(width-.17f,length-.2f));
        float pace=glm::length(p.vel);
        p.stride=glm::fract(p.stride+dt*pace/(1.32f+.27f*pace));
        auto look=pace>1.15f?p.vel:ball-p.pos;
        if (i%side==0 && owner!=i) look={std::clamp(ball.x-p.pos.x,-4.f,4.f),i<side?7.f:-7.f};
        if (i==owner) look=wind>0 ? aim-p.pos : delta;
        if (p.move==Move::Shoot || p.move==Move::Pass) look=aim-p.pos;
        vec2 face=unit(look,p.face);
        float angle=std::atan2(glm::dot(face,right(p.face)),glm::dot(face,p.face));
        float turn=std::clamp(angle,-dt*7.8f,dt*7.8f);
        p.face=unit(p.face*std::cos(turn)+right(p.face)*std::sin(turn));
    }
}

// Scan the pass corridor as well as the intended receiver. A marked
// runner is a poor choice even when the pass itself could get through.
void Match::decide(float dt) {
    auto& p=players[owner];
    int team=owner/side;
    float d=team?-1.f:1.f;
    control+=dt;
    float feet=wind>0?.54f:.53f+.11f*std::sin(p.stride*6.2831853f);
    vec2 boot=p.pos+p.face*feet+right(p.face)*.14f;
    ball+=limit(boot-ball,dt*9.f);
    ball=glm::clamp(ball,vec2(radius-width,radius-length),vec2(width-radius,length-radius));
    height=std::max(radius,height-dt*3.f);
    if (wind>0) {
        wind-=dt;
        if (wind>0) return;
        receiver=pass_to;
        shot=receiver<0;
        float range=glm::distance(aim,ball);
        velocity=unit(aim-ball,p.face)*(shot?22.f:std::clamp(8.7f+.31f*range,10.f,18.f));
        // Lift longer distributions over the press, dropping short of the receiver.
        vz=shot ? std::clamp(.19f*range+random()*1.5f,1.3f,5.3f) :
            owner%side==0 && range>12.f ? std::min(7.f,3.8f*range/glm::length(velocity)) :
            range>20.f ? 3.5f : 1.05f;
        last=owner; owner=-1; free_time=0;
        if (shot) ++shots; else ++passes;
        return;
    }
    if (p.lock>0) return;
    float pressure=100.f;
    int rival=-1;
    for (int j=(1-team)*side;j<(2-team)*side;++j) if (players[j].active && players[j].recovery<=0) {
        float gap=glm::distance(players[j].pos,ball);
        if (gap<pressure) { pressure=gap; rival=j; }
    }
    // Let the player who won a duel get a touch. The beaten player has
    // to brake and turn before chasing again. Keepers can distribute safely.
    bool keeper=owner%side==0;
    if (!keeper && pressure<.73f && control>.56f) {
        p.recovery=1.1f;
        p.vel*=.4f;
        last=owner;
        possess(rival);
        return;
    }
    float range=length-d*ball.y;
    bool shoot=!keeper && range<(side==11?20.f:11.f) && std::abs(ball.x)<range*.74f+goal;
    if (control<(keeper?1.05f:.42f) || (!shoot && !keeper && pressure>4.5f && control<1.32f)) return;
    int best=-1;
    vec2 target{};
    float score=-1.e6f;
    for (int i=team*side+1;i<(team+1)*side;++i) {
        if (i==owner || !players[i].active) continue;
        auto& mate=players[i];
        float dist=glm::distance(mate.pos,ball);
        if (dist<2.5f || dist>length*.86f) continue;
        vec2 lead=mate.pos+mate.vel*std::min(.68f,dist*.046f);
        lead.y+=d*std::min(2.4f,dist*.11f);
        lead=glm::clamp(lead,vec2(1-width,1-length),vec2(width-1,length-1));
        float lane=4.f,space=7.f;
        for (int j=(1-team)*side;j<(2-team)*side;++j) if (players[j].active) {
            vec2 q=players[j].pos+players[j].vel*.17f;
            lane=std::min(lane,distance_to_lane(q,ball,lead));
            space=std::min(space,glm::distance(lead,q));
        }
        float value=d*(lead.y-ball.y)*.71f+space+lane*1.7f-.23f*dist+random()*2.f;
        if (lane<1.05f) value-=8.f;
        if (value>score) { best=i; target=lead; score=value; }
    }
    if (shoot || (best<0 && (keeper || control>2.7f))) {
        const auto& g=players[(1-team)*side];
        float corner=(g.pos.x>0?-1.f:1.f)*goal;
        target={corner*(.41f+.74f*random()),d*(length+.45f)};
        best=-1;
    } else if (best<0 || (!keeper && pressure>2.9f && score<6.f && control<2.6f)) return;
    aim=target; pass_to=best; wind=.24f;
    start(p,best<0?Move::Shoot:Move::Pass,.58f);
}

void Match::fly(float dt) {
    free_time+=dt;
    auto prev=ball;
    ball+=velocity*dt;
    float old_height=height;
    height+=vz*dt-4.905f*dt*dt;
    vz-=9.81f*dt;
    if (height<radius) {
        height=radius;
        vz=vz<-.95f?-vz*.46f:0.f;
        velocity-=limit(velocity,dt*3.4f);
    }
    velocity*=1.f-.085f*dt;
    if (std::abs(ball.y)>length) {
        const int defender=ball.y<0?0:1;
        float u=(std::copysign(length,ball.y)-prev.y)/(ball.y-prev.y);
        float crossing=std::abs(glm::mix(prev.x,ball.x,u));
        bool inside=crossing<goal-radius && glm::mix(old_height,height,u)<bar-radius;
        if (inside) ball.y=std::copysign(length+.65f,ball.y);
        stop(defender,inside);
        return;
    }
    if (std::abs(ball.x)>width) { stop(last<side?1:0,false); return; }
    float best=10.f;
    int winner=-1;
    for (int i=0;i<2*side;++i) {
        auto& p=players[i];
        if (!p.active || p.recovery>0 || (i==last && free_time<.37f)) continue;
        if (last<0 && receiver>=0 && i!=receiver) continue; // restart belongs to the awarded side
        bool keeper=i%side==0 && std::abs(p.pos.y)>length*.71f;
        bool dive=p.move==Move::DiveLeft || p.move==Move::DiveRight;
        if (height>(keeper?1.90f:.84f)) continue;
        float dist=distance_to_lane(p.pos,prev,ball);
        float reach=keeper?(dive?1.27f:.83f):i==receiver?.94f:.71f;
        if (dist<reach && dist<best) { winner=i; best=dist; }
    }
    if (winner>=0) possess(winner);
}

void Match::step(float dt) {
    if (receiver>=0 && !players[receiver].active) receiver=-1;
    if (owner>=0 && !players[owner].active) {
        owner=last=receiver=-1; wind=0; velocity={}; vz=0;
    }
    if (restart>0) {
        restart=std::max(0.f,restart-dt);
        if (!restart) {
            if (scored) ball={};
            else if (std::abs(ball.y)>length) ball={0,std::copysign(length*.88f,ball.y)};
            ball=glm::clamp(ball,vec2(.5f-width,.5f-length),vec2(width-.5f,length-.5f));
            float best=1.e6f;
            for (int i=restart_team*side;i<(restart_team+1)*side;++i) {
                float dist=glm::distance(players[i].pos,ball);
                if (players[i].active && dist<best) { best=dist; receiver=i; }
            }
            scored=false; shot=false; last=-1; free_time=0;
        }
    }
    tactics(dt);
    move(dt);
    if (restart>0) return;
    if (owner<0) fly(dt);
    else decide(dt);
}
} // namespace vibe::npc::football

namespace vibe::npc {
void World::Impl::step_football() {
    for (auto& m:matches) {
        int n=m.side*2;
        if (m.first+n>int(agents.size())) continue;
        bool any=false;
        for (int j=0;j<n;++j) {
            auto& a=agents[m.first+j];
            auto& p=m.players[j];
            bool play=a.role==Athlete && a.home_spot>=0 && football::station(spots[a.home_spot].kind)==m.style &&
                      !a.asleep && !a.hidden && !a.fallen && !a.fight && !a.talk_hold && !a.act &&
                      a.gone<=0 && a.car<0 && a.mood==Mood::Calm && a.aside<=0 && !a.traffic_step.active();
            if (play) {
                if (!p.active) p.vel={};
                auto at=m.local(a.pos);
                if (std::abs(at.x)>m.width || std::abs(at.y)>m.length) {
                    p.active=false;
                    continue;
                }
                p.pos=at;
                any=true;
            } else if (a.role==Athlete && a.car<0 && !a.act && !a.asleep) {
                // Leave the match pose without changing the athlete's kit.
                a.style=m.style;
                a.act_t=float(football::Move::Rest);
            }
            p.active=play;
        }
        if (!any) continue;
        // Two ball steps per NPC tick. Sleeping pitches consume no AI steps.
        for (int k=0;k<2;++k) m.step(kStep*.5f);
        for (int j=0;j<n;++j) {
            auto& p=m.players[j];
            if (!p.active) continue;
            auto& a=agents[m.first+j];
            a.style=m.style;
            a.pos=m.world(p.pos); a.yaw=m.yaw(j);
            a.aim=m.world(m.ball,m.height);
            a.speed=glm::length(p.vel); a.walk_v=0;
            a.pose=Pose::Stand;
            a.act_t=p.cue();
            a.car_seat=j/m.side+(j%m.side==0?2:0);
            people_grid.move(m.first+j,a.pos);
        }
    }
}
} // namespace vibe::npc
