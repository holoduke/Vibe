#pragma once

#include "engine/net/crash_volume.h"
#include <array>
#include <deque>
#include <type_traits>
#include <unordered_map>
#include <vector>
#include "engine/net/player_interest.h"

namespace vibe::net {

// Only the host originates these. A zero closing speed is an explicit
// clearance of a close pass. Positions and impulses use the ground plane.
struct CrashDecision {
    uint32_t sequence=0, stamp=0, driver[2]{};
    uint16_t key[2]{};
    float point[3]{}, normal[2]{}, closing=0, slide=0;
    float impulse[2]{}, yaw[2]{}, energy=0;
    bool valid() const {
        if (!sequence || !driver[0] || !driver[1] || driver[0]==driver[1] ||
            !key[0] || !key[1] || key[0]==key[1]) return false;
        for (float x:point) if (!std::isfinite(x) || std::abs(x)>2.e6f) return false;
        for (float x:impulse) if (!std::isfinite(x) || std::abs(x)>1.e7f) return false;
        for (float x:yaw) if (!std::isfinite(x) || std::abs(x)>100.f) return false;
        const float n2=normal[0]*normal[0]+normal[1]*normal[1];
        return closing>=0 && closing<=400 && std::abs(slide)<400 && energy>=0 && energy<2.e9f &&
               (closing==0 ? n2==0 && impulse[0]==0 && impulse[1]==0 : std::abs(n2-1)<.01f);
    }
};
static_assert(std::is_trivially_copyable_v<CrashDecision> && sizeof(CrashDecision)==68);

// Keep only active drivers. Walk a pair's overlapping time intervals once,
// regardless of delivery order, never comparing one sender's past to another's present.
class CrashAuthority {
    static constexpr int limit=kMaxPlayers;
    struct Sample { double t; CarState state; };
    struct Track {
        uint32_t owner=0;
        uint16_t key=0;
        CrashGeometry shape;
        std::deque<Sample> samples;
    };
    struct Pair {
        double through=-1, last=-1e6, clear=-1e6;
        bool touching=false, close_pass=false;
    };
    std::vector<Track> tracks;
    std::unordered_map<uint32_t,Pair> pairs;
    uint32_t sequence=0;
    bool changed=false;

    void clear(int i) {
        if (!tracks[i].owner) return;
        tracks[i]={};
        std::erase_if(pairs,[&](const auto& entry) {
            return int(entry.first)/limit==i || int(entry.first)%limit==i;
        });
    }
    static CarState sample(const Track& tr,double t) {
        const auto& v=tr.samples;
        for (size_t j=1;j<v.size();++j) if (t<=v[j].t) {
            const auto& a=v[j-1]; const auto& b=v[j];
            return mix_car(a.state,b.state,float((t-a.t)/(b.t-a.t)),0);
        }
        return v.back().state;
    }
    static car_crash::Body body(const CarState& s,const CrashGeometry& g,const car_crash::Box& b) {
        car_crash::Body out;
        out.mass=g.mass; out.half_w=g.width; out.half_l=g.length;
        out.pos=b.c; out.vel={s.v[0],s.v[2]}; out.fwd=-b.az; out.w=s.w[1];
        return out;
    }
    static bool check(const Track& ta,const Track& tb,Pair& pair,double from,double to,CrashDecision& d) {
        const auto& a=ta.shape; const auto& b=tb.shape;
        const auto a0=sample(ta,from), b0=sample(tb,from);
        const auto a1=sample(ta,to), b1=sample(tb,to);
        const auto A=CrashVolume(a0,a).outline(), B=CrashVolume(b0,b).outline();
        const auto A1=CrashVolume(a1,a).outline(), B1=CrashVolume(b1,b).outline();
        glm::vec2 n(0);
        const float radius=a.radius()+b.radius()+1.f;
        const auto start=B.c-A.c;
        const auto finish=B1.c-A1.c;
        if (!pair.close_pass && !pair.touching &&
            (std::min(start.x,finish.x)>radius || std::max(start.x,finish.x)<-radius ||
             std::min(start.y,finish.y)>radius || std::max(start.y,finish.y)<-radius)) return false;
        const float gap=car_crash::gap(A1,B1,n);
        if (gap>.32f) pair.touching=false;
        const auto moveA=A1.c-A.c, moveB=B1.c-B.c;
        const float t=CrashVolume::sweep(a0,a1,a,b0,b1,b);
        d.driver[0]=ta.owner; d.driver[1]=tb.owner;
        d.key[0]=ta.key; d.key[1]=tb.key;
        d.stamp=uint32_t(to);
        const bool nearby=gap<.65f;
        const bool wasNear=pair.close_pass;
        pair.close_pass=nearby;
        if (t<0) {
            // A gap that is still closing is not a clearance. Wait for
            // closest approach or stable parallel travel before rejecting.
            const float separation=glm::dot(moveB-moveA,n);
            if (!pair.touching && separation>=-.001f && (nearby || wasNear) && to-pair.clear>180 && to-pair.last>500) {
                pair.clear=to;
                return true;
            }
            return false;
        }
        if (pair.touching || to-pair.last<320) return false;
        const CrashVolume left(mix_car(a0,a1,t,0),a), right(mix_car(b0,b1,t,0),b);
        const auto at=left.outline(), bt=right.outline();
        const float ha=left.reach({0,1,0}), hb=right.reach({0,1,0});
        const float floor=std::max(left.centre.y-ha,right.centre.y-hb);
        const float roof=std::min(left.centre.y+ha,right.centre.y+hb);
        if (floor>roof+.001f) return false;
        if (car_crash::gap(at,bt,n)>.06f) return false;
        const auto p=car_crash::contact(at,bt);
        auto x=body(a0,a,at), y=body(b0,b,bt);
        auto result=car_crash::solve(x,y,p,n);
        if (result.closing<.65f || result.jn<=0) return false;
        d.stamp=uint32_t(from+(to-from)*t);
        d.point[0]=p.x; d.point[1]=.5f*(floor+roof); d.point[2]=p.y;
        d.normal[0]=n.x; d.normal[1]=n.y;
        d.closing=result.closing; d.slide=result.slide;
        d.impulse[0]=result.dv_b.x*b.mass; d.impulse[1]=result.dv_b.y*b.mass;
        d.yaw[0]=result.dw_a; d.yaw[1]=result.dw_b; d.energy=result.energy;
        pair.last=to; pair.touching=true;
        return true;
    }
public:
    void forget(uint32_t owner) {
        for (int i=0;i<int(tracks.size());++i) if (tracks[i].owner==owner) clear(i);
    }
    void geometry(uint16_t key,CrashGeometry g) {
        for (auto& tr:tracks) if (tr.key==key && key) {
            if (tr.shape.mass<=1 && g.mass>1) changed=true;
            tr.shape=g;
            break;
        }
    }
    void record(uint32_t owner,double t,const CarState& state,double now) {
        if (!owner || !state.key || !car_is_sane(state) || !(t>=0 && t>=now-600 && t<=now+120)) return;
        int slot=-1;
        for (int i=0;i<int(tracks.size());++i) {
            auto& tr=tracks[i];
            if (tr.owner==owner && tr.key==state.key) { slot=i; break; }
            if (!tr.owner || tr.samples.back().t<now-750) slot=i;
        }
        if (!(state.flags&kCarDriven)) {
            if (slot>=0 && tracks[slot].owner==owner && tracks[slot].key==state.key && t>=tracks[slot].samples.back().t) clear(slot);
            return;
        }
        for (int i=0;i<int(tracks.size());++i) if ((tracks[i].owner==owner || tracks[i].key==state.key) && i!=slot) {
            if (tracks[i].samples.back().t>=t) return;
            clear(i); slot=i;
        }
        if (slot<0) {
            if (tracks.size()>=size_t(limit)) return;
            slot=int(tracks.size());
            tracks.emplace_back();
        }
        auto& tr=tracks[slot];
        if (tr.owner!=owner || tr.key!=state.key) clear(slot);
        if (!tr.samples.empty()) {
            const auto& prev=tr.samples.back();
            const auto& p=prev.state;
            if (t<=prev.t) return;
            const float dt=float(t-prev.t)*.001f;
            float drift=0;
            for (int k=0;k<3;++k) {
                float e=state.p[k]-p.p[k]-.5f*dt*(p.v[k]+state.v[k]);
                drift+=e*e;
            }
            // The host can look back over a stall once both endpoints
            // are known. This never extends the live prediction horizon.
            const float allowance=.55f+dt*24.f;
            if ((state.flags&kCarTeleport) || dt>.50f || drift>allowance*allowance) {
                const auto shape=tr.shape;
                clear(slot); tr.shape=shape;
            }
        }
        changed=true;
        tr.owner=owner; tr.key=state.key;
        tr.samples.push_back({t,state});
        if (tr.samples.size()>24) tr.samples.pop_front();
    }
    size_t nearby_pairs() const { return pairs.size(); }
    template<class Emit> void update(double now,Emit emit) {
        if (!changed) return;
        changed=false;
        std::erase_if(pairs,[&](const auto& entry){return entry.second.through<now-1100.;});
        // Sweep historical bounds along X, then reject separate Z ranges.
        // Old samples matter when one stream trails the other by several
        // packets. Only nearby pairs need a persistent contact history.
        struct Range { float lo,hi,back,front; int slot; };
        std::array<Range,limit> bounds;
        int n=0;
        for (int i=0;i<int(tracks.size());++i) {
            const auto& tr=tracks[i];
            if (tr.shape.mass<=1 || tr.samples.size()<2 || tr.samples.back().t<now-550) continue;
            const float r=tr.shape.radius()+.65f;
            Range b{1.e9f,-1.e9f,1.e9f,-1.e9f,i};
            for (const auto& sample:tr.samples) {
                const auto& p=sample.state.p;
                b.lo=std::min(b.lo,p[0]-r); b.hi=std::max(b.hi,p[0]+r);
                b.back=std::min(b.back,p[2]-r); b.front=std::max(b.front,p[2]+r);
            }
            bounds[n++]=b;
        }
        std::sort(bounds.begin(),bounds.begin()+n,[](const Range& a,const Range& b) {
            return a.lo==b.lo ? a.slot<b.slot:a.lo<b.lo;
        });
        for (int l=0;l<n;++l) for (int r=l+1;r<n && bounds[r].lo<=bounds[l].hi;++r) {
            if (bounds[l].front<bounds[r].back || bounds[r].front<bounds[l].back) continue;
            const auto [i,j]=std::minmax(bounds[l].slot,bounds[r].slot);
            auto& a=tracks[i]; auto& b=tracks[j];
            const double end=std::min(a.samples.back().t,b.samples.back().t);
            auto& pair=pairs[uint32_t(i*limit+j)];
            if (end<=pair.through) continue;
            double t=std::max({pair.through,a.samples.front().t,b.samples.front().t,end-500.});
            while (t<end) {
                double next=end;
                for (auto* tr : {&a,&b}) for (const auto& s:tr->samples) if (s.t>t) { next=std::min(next,s.t); break; }
                CrashDecision decision;
                if (check(a,b,pair,t,next,decision)) {
                    decision.sequence=++sequence;
                    if (decision.valid()) emit(decision);
                }
                t=next;
            }
            pair.through=end;
        }
    }
};

} // namespace vibe::net
