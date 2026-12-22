#pragma once
#include "npc/football.h"
#include "npc/npc.h"
#include <algorithm>
#include <array>
#include <span>

namespace vibe::football_audio {
using npc::football::Move;
using glm::vec3;
// Each pitch sees the same replicated poses as the renderer. Every athlete on
// it carries the same ball sample. Reduce them to one set of contacts per tick.
enum Cue { Shot, Pass, Touch, Trap, Bounce, Gloves, Net, Studs, Goal, Reaction, Bed,
           Offer, Warn, Praise, Effort, Count };
struct Set { int first, count; };
constexpr Set clips[Count]={{0,6},{6,6},{12,3},{15,3},{18,4},{22,3},{25,3},{28,4},
                           {32,3},{35,3},{38,4},{42,4},{46,4},{50,4},{54,4}};
constexpr int files=clips[Effort].first+clips[Effort].count;
struct Event { Cue cue; int file; vec3 at; float gain,range; };
// The touchlines are close enough to hear both games. Reserve room for
// one intelligible call at a time and a longer gap before the same take.
struct Calls {
    float quiet=0;
    std::array<float,files-clips[Offer].first> repeat{};
    void advance(float dt) {
        quiet=std::max(0.f,quiet-dt);
        for (auto& t:repeat) t=std::max(0.f,t-dt);
    }
    bool accept(int file) {
        auto& remaining=repeat[file-clips[Offer].first];
        if (quiet>0 || remaining>0) return false;
        quiet=1.85f;
        remaining=14.f;
        return true;
    }
};
struct Pitch {
    bool awake=false,cheering=false,falling=false;
    int kick=-1,trap=-1;
    float height=0,flight=0,voice=0,feet=0,dribble=0,bed=0,reaction=0,bounce=0;
    vec3 lastBall{};
    uint32_t rng=0;
    std::array<int,Count> previous{};
    float random() {
        rng=rng*1664525u+1013904223u;
        return float(rng>>8)*(1.f/16777216.f);
    }
    int pick(Cue cue,bool female=false) {
        auto [first,count]=clips[cue];
        // Voice groups contain three male takes and one female take.
        if (cue>=Offer && female) return first+2;
        if (cue>=Offer) --count;
        int n=int(random()*count);
        if (n==previous[cue]) n=(n+1+int(random()*(count-1)))%count;
        previous[cue]=n;
        return first+n+(cue>=Offer && n==2 ? 1:0);
    }

    template<class Female,class Play>
    void tick(float dt,vec3 ear,vec3 centre,bool training,std::span<const npc::View> views,Female female,Play play) {
        const float reach=training ? 95.f:128.f;
        if (glm::distance(centre,ear)>reach) { awake=false; return; }
        const npc::View *kicker=nullptr,*receiver=nullptr,*carrier=nullptr,*runner=nullptr,*caller=nullptr,*diver=nullptr;
        vec3 ball{};
        int active=0,offers=0;
        bool cheer=false;
        for (const auto& v:views) {
            if (v.kind!=npc::Kind::Person || v.style!=(training?npc::football::training:npc::football::pitch)
                || v.hidden || v.act!=npc::Act::None) continue;
            const Move move=npc::football::action(v.act_t);
            if (move==Move::Rest || glm::distance(v.pos,centre)>(training ? 33.f:60.f)) continue;
            if (!active++) ball=v.aim;
            if (move==Move::Cheer) cheer=true;
            // Match::decide releases the ball 0.24 s into a 0.58 s action.
            if ((move==Move::Pass || move==Move::Shoot) && glm::fract(v.act_t)>=.40f) kicker=&v;
            if (move==Move::Trap) receiver=&v;
            if (move==Move::DiveLeft || move==Move::DiveRight) diver=&v;
            if (move==Move::Dribble) carrier=&v;
            if (move==Move::Run && v.speed>2.f) {
                if (!runner || glm::distance(ear,v.pos)<glm::distance(ear,runner->pos)) runner=&v;
                if (voice<=0 && glm::distance(ear,v.pos)<48.f && random()*float(++offers)<1.f) caller=&v;
            }
        }
        if (!active || !(glm::distance(ball,centre)<(training?36.f:64.f))) { awake=false; return; }
        // A diving keeper keeps the dive pose on catching a shot. The
        // captured ball drops to the keeper's feet instead of flying on.
        if (diver && flight>0 && !cheer && !receiver && glm::distance(diver->pos,ball)<1.f &&
            glm::distance(lastBall,ball)<.08f && ball.y-centre.y<.2f) receiver=diver;
        const float h=ball.y-centre.y;
        const int kickId=kicker ? kicker->id:-1,trapId=receiver ? receiver->id:-1;
        if (!awake || dt>.45f) {
            // Joining a running game or resuming must not replay old kicks.
            awake=true; rng=training ? 9931u:5387u;
            kick=kickId; trap=trapId; height=h; cheering=cheer; falling=false;
            voice=.7f+random(); feet=.2f; dribble=.2f;
            flight=bed=reaction=bounce=0;
        }
        if (!(dt>0.f)) return;
        voice-=dt; feet-=dt; dribble-=dt; flight-=dt; bed-=dt; bounce-=dt; reaction-=dt;
        auto emit=[&](Cue cue,vec3 at,float gain,float range,bool woman=false) {
            if (glm::distance(ear,at)<range) play(Event{cue,pick(cue,woman),at,gain,range});
        };
        auto call=[&](Cue cue,const npc::View& player) {
            emit(cue,player.pos+vec3(0,1.58f,0),cue==Effort?.55f:.88f,48.f,female(player));
            voice=2.3f+random()*2.9f;
        };
        if (bed<=0.f) {
            // A short, tapered field recording, placed by the touchline.
            const float side=random()<.5f ? -1.f:1.f;
            play(Event{Bed,pick(Bed),centre+vec3(0,1.3f,0)+(training?vec3(0,0,14.f*side):vec3(30.f*side,0,0)),.48f,reach});
            bed=9.65f;
        }
        if (cheer && !cheering) {
            emit(Net,ball,.78f,55.f);
            emit(Goal,ball+vec3(0,1,0),1.05f,92.f);
            reaction=3.2f; voice=3.2f; flight=0;
        }
        if (!cheer && kicker && kick!=kickId) {
            bool shot=npc::football::action(kicker->act_t)==Move::Shoot;
            emit(shot?Shot:Pass,kicker->pos+vec3(.54f*std::sin(kicker->yaw),.15f,-.54f*std::cos(kicker->yaw)),
                 shot?1.f:.74f,shot?76.f:52.f);
            flight=shot?2.3f:0.f;
            if (voice<=0 && shot) call(Effort,*kicker);
        }
        if (!cheer && receiver && trap!=trapId) {
            bool keeper=(receiver->seat&2)!=0;
            emit(keeper?Gloves:Trap,ball,keeper?.86f:.55f,keeper?52.f:27.f);
            if (keeper && flight>0 && reaction<=0) {
                emit(Reaction,receiver->pos+vec3(0,1,0),.67f,64.f);
                reaction=2.6f;
            }
            flight=0;
        }
        if (!cheer && !receiver && !kicker && !carrier && falling && h<.20f && bounce<=0) {
            emit(Bounce,ball,.56f,38.f);
            bounce=.16f; falling=false;
        }
        if (h>height+.008f || cheer || receiver || carrier) falling=false;
        if (h<height-.008f && height>.21f) falling=true;
        if (carrier && carrier->speed>1.f && dribble<=0 && glm::distance(ball,carrier->pos)<1.25f) {
            emit(Touch,ball,.38f,21.f);
            dribble=.25f+.8f/std::max(2.f,carrier->speed);
        }
        if (runner && feet<=0) {
            emit(Studs,runner->pos,.44f,14.f);
            feet=1.35f+.82f*random();
        }
        if (caller && !cheer && voice<=0) {
            auto cue=receiver ? Praise:carrier && (caller->seat&1)!=(carrier->seat&1) ? Warn:Offer;
            if (!carrier && !receiver && random()<.45f) cue=Praise;
            call(cue,*caller);
        }
        lastBall=ball; height=h; kick=kickId; trap=trapId; cheering=cheer;
    }
};
} // namespace vibe::football_audio
