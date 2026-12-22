#pragma once
#include "npc/npc.h"
#include "npc/sports.h"
#include <array>
#include <span>

namespace vibe::tennis_audio {
namespace sp=npc::sports;
using glm::vec3;
enum Cue { Drive, Spin, Slice, Volley, Overhead, HardBounce, ClayBounce,
           Squeak, Slide, Catch, Male, Female, Count };
struct Set { int first,count; float gain,range; };
constexpr Set clips[Count]={
    {0,4,.83f,60.f},{4,3,.84f,60.f},{7,3,.63f,49.f},{10,3,.65f,48.f},{13,3,1.f,72.f},
    {16,4,.55f,34.f},{20,3,.48f,30.f},{23,3,.34f,23.f},{26,3,.36f,20.f},
    {29,1,.29f,13.f},{30,3,.44f,33.f},{33,3,.44f,33.f}
};
constexpr int files=clips[Female].first+clips[Female].count;
struct Event { Cue cue; int file; vec3 at; float gain,rate; };

struct Courts {
    // Both ends report the same clock, including over the network. Keep one
    // cursor per court and a shared gap between the players' effort sounds.
    float last[3]={-1,-1,-1},quiet=0;
    std::array<int,Count> previous{};
    uint32_t rng=28571;
    float random() {
        rng=rng*1664525u+1013904223u;
        return float(rng>>8)*(1.f/16777216.f);
    }

    template<class FemaleLook,class Play>
    void tick(float dt,vec3 ear,vec3 club,std::span<const npc::View> views,FemaleLook female,Play play) {
        const npc::View* ends[3][2]{};
        if (glm::distance(ear,club+vec3(29,0,-27))<100.f) {
            for (const auto& v:views) {
                if (v.kind!=npc::Kind::Person || !sp::tennis(v.style) || v.hidden || v.act!=npc::Act::None) continue;
                ends[v.style-sp::court][sp::side(v.yaw)<0]=&v;
            }
        }
        quiet-=dt;
        auto emit=[&](Cue cue,vec3 at) {
            const auto group=clips[cue];
            const float d=glm::distance(ear,at);
            if (d>=group.range) return;
            const float gain=group.gain*(1.f-glm::smoothstep(.65f*group.range,group.range,d))
                /std::sqrt(1.f+d*d/30.f);
            int n=int(random()*group.count);
            if (n==previous[cue] && group.count>1) n=(n+1+int(random()*(group.count-1)))%group.count;
            previous[cue]=n;
            play(Event{cue,group.first+n,at,gain,1.f+(random()-.5f)*(cue>=Male?.04f:.09f)});
        };
        for (int c=0;c<3;++c) {
            auto& prev=last[c];
            if (!ends[c][0] || !ends[c][1]) { prev=-1; continue; }
            const int style=sp::court+c;
            const bool clay=style==sp::net_court;
            const auto centre=ends[c][0]->aim-vec3(0,0,sp::depth);
            const float now=sp::time(style,ends[c][0]->act_t);
            const float span=std::remainder(now-prev,sp::loop);
            // Rebase on join, a large clock correction or a pause. A small
            // backwards correction must not play the same stroke twice.
            if (prev<0 || dt>.45f || std::abs(span)>.45f) { prev=now; continue; }
            if (span<=0) continue;
            auto crossed=[&](float t) {
                return prev<now ? prev<t && t<=now : prev<t || t<=now;
            };
            const float step=sp::interval(style);
            for (int i=0;i<sp::count(style);++i) {
                const float t=i*step;
                const auto shot=sp::strike(style,i);
                const auto& player=*ends[c][i&1];
                if (crossed(t)) {
                    if (shot.kind==sp::Shot::Catch) emit(Catch,centre+sp::hit(style,i));
                    if (sp::swings(shot.kind)) {
                        const Cue cue=sp::overhead(shot.kind) ? Overhead : shot.kind==sp::Shot::Volley ? Volley :
                            shot.kind==sp::Shot::Slice ? Slice : shot.kind==sp::Shot::Topspin ? Spin : Drive;
                        emit(cue,centre+sp::hit(style,i));
                        if (quiet<=0 && glm::distance(ear,player.pos)<24.f &&
                            (cue==Overhead || ((cue==Drive || cue==Spin) && random()<.32f))) {
                            emit(female(player)?Female:Male,player.pos+vec3(0,1.52f,0));
                            quiet=2.2f+1.4f*random();
                        }
                    }
                }
                if (!sp::swings(shot.kind)) continue;
                const float bounce=t+sp::bounce_time(style,i);
                if (sp::bounced(style,i) && crossed(bounce))
                    emit(clay?ClayBounce:HardBounce,centre+sp::ball(style,bounce));
                // The foot brakes just before contact on wide reaches.
                const float plant=sp::phase(t-.23f*step);
                if (crossed(plant) && shot.kind!=sp::Shot::Serve) {
                    const float end=(i&1)?-1.f:1.f;
                    const auto p=sp::root(style,plant,end);
                    if (std::abs(p.x)>1.2f && random()<.68f)
                        emit(clay?Slide:Squeak,centre+vec3(p.x,.03f,end*p.y));
                }
            }
            prev=now;
        }
    }
};
} // namespace vibe::tennis_audio
