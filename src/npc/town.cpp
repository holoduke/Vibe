#include "npc/town.h"
#include <cmath>
#include <sstream>
namespace vibe::npc::town {
Day schedule(uint32_t key,float hour,float fair,float cold) {
    Day d;
    const float h=std::fmod(hour+24.f+(float(key&255)/255.f-.5f)*2.8f,24.f);
    const auto peak=[&](float at,float width){return std::max(0.f,1.f-std::abs(h-at)/width);};
    d.hunger=std::max({peak(7.5f,1.2f),peak(12.7f,1.8f),peak(18.5f,1.7f)});
    d.fatigue=h<6 ? .85f : std::clamp((h-14.f)/9.f,0.f,1.f);
    d.company=std::clamp(.65f*peak(19,5)+float((key>>8)&255)/510.f,0.f,1.f);
    d.comfort=std::clamp(fair-.45f*cold,0.f,1.f);
    d.mood=std::clamp(.5f*d.comfort+.25f*d.company-.45f*d.hunger-.35f*d.fatigue,-1.f,1.f);
    if (h<6.8f || h>22.4f) return d;
    if (d.hunger>.62f) d.routine=Routine::Lunch;
    else if (h>8 && h<16.7f && (key>>16)%5<3) d.routine=Routine::Work;
    else if (d.company>.74f) d.routine=Routine::Meet;
    else d.routine=d.comfort>float((key>>24)&255)/300.f ? Routine::Outdoors : Routine::Indoors;
    return d;
}
void Population::init(uint32_t world,int count,int zones) {
    seed=world;
    districts=std::max(zones,1);
    cursor=0; sampleMinute=-1; bus={}; director={}; stats={}; dirty=false;
    stats.population=std::clamp(count,kMaxAgents,50000);
    tower=false; parties={}; shops.assign(districts,{}); lastHour=-1;
    history.assign(stats.population,{});
    routine.assign(stats.population,Routine::Home);
    demand.assign(districts,0);
    stats.routines[0]=stats.population;
}
void Population::hourChange(float hour) {
    const int h=std::clamp(int(hour),0,23);
    if (h==lastHour) return;
    if (lastHour>=0) {
        const int elapsed=(24+h-lastHour)%24;
        for (auto& s:shops) s.stock=std::min(40,s.stock+elapsed*4);
        dirty=true;
    }
    lastHour=h;
}
bool Population::buy(int id,int zone,float now) {
    auto& store=shops[zone];
    auto& h=history[id];
    const int price=store.price();
    const bool success=store.stock>0 && h.cash>=price;
    if (success) {
        --store.stock; store.sales=std::min(1000000000,store.sales+1); h.cash-=price;
        h.feeling=std::min(8,h.feeling+2);
    } else {
        store.missed=std::min(1000000000,store.missed+1); h.feeling=std::max(-8,h.feeling-2);
    }
    h.news=success ? 3 : -3;
    bus.send({success?Change::Sale:Change::SoldOut,uint32_t(id),uint32_t(zone),now});
    dirty=true;
    return success;
}
void Population::spread(int from,int to,float now) {
    auto& a=history[from]; auto& b=history[to];
    if (std::abs(a.news)<=std::abs(b.news)+1 || b.affinity< -1) return;
    b.news=a.news+(a.news>0?-1:1);
    b.feeling=std::clamp(b.feeling+(a.news>0?1:-1),-8,8);
    bus.send({Change::News,uint32_t(from),uint32_t(to),now});
    dirty=true;
}
void Population::advance(float hour,float fair) {
    hourChange(hour);
    // Stratified ids avoid downtown/outer district bias. Workers only
    // write separate scratch entries. Commit in identity order on the host.
    const int n=std::min(1024,stats.population-cursor);
    if (!n) return;
    // Use one stable time and weather sample per sweep, even across frames.
    if (!cursor) {
        const int minute=int(hour*60), sky=int(fair*50), temperature=int(cold*50);
        if (minute==sampleMinute && sky==sampleFair && temperature==sampleCold) return;
        sampleMinute=minute; sampleFair=sky; sampleCold=temperature;
    }
    std::array<Routine,1024> scratch;
    auto work=[&](int lo,int hi){
        for (int i=lo;i<hi;++i) scratch[i]=schedule(key(cursor+i),sampleMinute/60.f,sampleFair/50.f,sampleCold/50.f).routine;
    };
    if (parallel && n>=512) parallel(n,256,work); else work(0,n);
    for(int i=0;i<n;++i) {
        const int id=cursor+i;
        auto& old=routine[id];
        if (old==scratch[i]) continue;
        auto& h=history[id];
        if (scratch[i]==Routine::Work && !h.worked) {
            h.worked=true; h.cash=std::min(150,h.cash+12); dirty=true;
        }
        if (scratch[i]==Routine::Home && h.worked) { h.worked=false; dirty=true; }
        if (h.feeling || h.news) {
            h.feeling+=(h.feeling<0)-(h.feeling>0);
            h.news+=(h.news<0)-(h.news>0);
            dirty=true;
        }
        if (tower && id>=1024 && id<1024+kFlats)
            stats.residentsHome+=int(scratch[i]==Routine::Home)-int(old==Routine::Home);
        --stats.routines[int(old)];
        ++stats.routines[int(scratch[i])];
        if (old!=Routine::Home) --demand[destination(id,old)];
        if (scratch[i]!=Routine::Home) ++demand[destination(id,scratch[i])];
        old=scratch[i];
    }
    cursor=(cursor+n)%stats.population;
}
Story Population::encounter(int a,int b,bool crowded,float now) {
    auto& x=history[a];
    auto& y=history[b];
    spread(a,b,now); spread(b,a,now);
    // Both participants must still remember the same unfinished encounter.
    if (x.pending!=Story::None && x.contact==uint32_t(b+1) &&
        y.contact==uint32_t(a+1) && y.pending==x.pending) {
        const Story outcome=x.pending==Story::Dispute ? Story::Apology : Story::Thanks;
        for (auto* h:{&x,&y}) {
            h->affinity=std::min(4,h->affinity+2);
            h->feeling=std::min(8,h->feeling+3);
            h->pending=Story::None; h->contact=0;
            if (h->resolved<65535) ++h->resolved;
        }
        meet(a,b,now);
        return outcome;
    }
    const auto pick=hash(key(a)^key(b)^director.sequence);
    if (x.pending==Story::None && y.pending==Story::None && (crowded || pick%5==0)) {
        x.pending=y.pending=crowded ? Story::Dispute : Story::Directions;
        x.contact=b+1; y.contact=a+1;
        dirty=true;
        if (!crowded) meet(a,b,now);
        else for (auto* h:{&x,&y}) {
            h->affinity=std::max(-4,h->affinity-2);
            h->feeling=std::max(-8,h->feeling-4);
        }
        return x.pending;
    }
    meet(a,b,now);
    return Story::None;
}
void Population::meet(int a,int b,float now) {
    if (a==b) return;
    auto remember=[&](int i,int j) {
        auto& h=history[i];
        if (h.friend_id==uint32_t(j+1)) {
            if (h.meetings<65535) ++h.meetings;
        } else if (h.meetings<2) { h.friend_id=j+1; h.meetings=1; }
    };
    const bool known=history[a].friend_id==uint32_t(b+1);
    remember(a,b); remember(b,a); dirty=true;
    bus.send({known?Change::Reunion:Change::Encounter,uint32_t(a),uint32_t(b),now});
}
void Population::reputation(int id,int change,float now) {
    auto& h=history[id];
    h.standing=int8_t(std::clamp(int(h.standing)+change,-5,5));
    dirty=true;
    bus.send({change>0?Change::Welcome:Change::Crowded,uint32_t(id),0,now});
}
void Director::tick(float now,float hour,float fair,float cold,int site,bool shopping,bool reunion,Bus& bus) {
    if (now<until) return;
    if (phase==Phase::Quiet) {
        if (site<0) { until=now+3.f; return; }
        zone=site; ++sequence;
        event=fair<.4f ? Event::Shelter : cold>.6f ? Event::Winter :
              reunion ? Event::Reunion : hour>=17 && hour<21 ? Event::Sunset :
              shopping ? Event::Market : sequence%2 ? Event::Coffee : Event::Walk;
        if (event==previous && event!=Event::Shelter && event!=Event::Winter)
            event=event==Event::Walk ? Event::Coffee : Event::Walk;
        previous=event; lastZone=zone;
        phase=Phase::Invite; until=now+14.f;
        bus.send({Change::Invite,uint32_t(zone),sequence,now});
    } else if (phase==Phase::Invite) {
        phase=Phase::Active; until=now+48.f;
        bus.send({Change::Start,uint32_t(zone),sequence,now});
    } else if (phase==Phase::Active) {
        phase=Phase::Disperse; until=now+9.f;
        bus.send({Change::Finish,uint32_t(zone),sequence,now});
    } else { phase=Phase::Quiet; event=Event::None; zone=-1; until=now+18.f+32.f*std::clamp(pressure,0.f,1.f); }
}
// Sparse records, world seed and count checked before replacing live state.
std::string Population::encode() const {
    std::ostringstream s;
    s<<"town3 "<<seed<<' '<<history.size()<<'\n';
    s<<shops.size()<<' '<<lastHour<<'\n';
    for (const auto& shop:shops) s<<shop.stock<<' '<<shop.sales<<' '<<shop.missed<<'\n';
    for (size_t i=0;i<history.size();++i) {
        const auto& h=history[i];
        if (h.meetings || h.standing || h.favourite || h.contact || h.resolved || h.cash!=35 || h.feeling || h.news || h.affinity || h.worked)
            s<<i<<' '<<h.friend_id<<' '<<h.meetings<<' '<<int(h.standing)<<' '<<int(h.favourite)<<' '<<int(h.pending)<<' '<<h.contact<<' '<<h.resolved
             <<' '<<h.cash<<' '<<h.feeling<<' '<<h.news<<' '<<h.affinity<<' '<<h.worked<<'\n';
    }
    s<<"end\n";
    return s.str();
}
bool Population::restore(const std::string& data) {
    std::istringstream s(data);
    std::string tag;
    uint32_t world; int n;
    if (!(s>>tag>>world>>n) || (tag!="town1" && tag!="town2" && tag!="town3") || world!=seed || n!=stats.population) return false;
    const bool economy=tag=="town3", extended=economy || tag=="town2";
    int hour=-1;
    std::vector<Shop> stores(districts);
    if (economy) {
        int count;
        if (!(s>>count>>hour) || count<1 || count>256 || hour< -1 || hour>23) return false;
        for (int i=0;i<count;++i) {
            Shop store;
            if (!(s>>store.stock>>store.sales>>store.missed) || store.stock<0 || store.stock>40 ||
                store.sales<0 || store.sales>1000000000 || store.missed<0 || store.missed>1000000000) return false;
            if (i<districts) stores[i]=store;
        }
    }
    std::vector<History> next(n);
    int last=-1;
    for (;;) {
        s>>std::ws;
        if (s.peek()=='e') break;
        int id,f,m,r,v;
        if (!(s>>id>>f>>m>>r>>v) || id<=last || id>=n || f<0 || f>n || f==id+1 ||
            m<0 || m>65535 || (f==0)!=(m==0) || r< -5 || r>5 || v<0 || v>6) return false;
        next[id]={uint32_t(f),uint16_t(m),int8_t(r),uint8_t(v)};
        if (extended) {
            int story,contact,resolved;
            if (!(s>>story>>contact>>resolved) || (story!=0 && story!=1 && story!=3) ||
                contact<0 || contact>n || contact==id+1 || (story==0)!=(contact==0) ||
                resolved<0 || resolved>65535) return false;
            next[id].pending=Story(story); next[id].contact=contact; next[id].resolved=uint16_t(resolved);
        }
        if (economy) {
            auto& h=next[id];
            if (!(s>>h.cash>>h.feeling>>h.news>>h.affinity>>h.worked) ||
                h.cash<0 || h.cash>150 || h.feeling< -8 || h.feeling>8 ||
                h.news< -3 || h.news>3 || h.affinity< -4 || h.affinity>4) return false;
        }
        last=id;
    }
    if (!(s>>tag) || tag!="end" || !(s>>std::ws).eof()) return false;
    for (int i=0;i<n;++i) if (const auto other=next[i].contact)
        if (next[other-1].contact!=uint32_t(i+1) || next[other-1].pending!=next[i].pending) return false;
    shops.swap(stores); lastHour=hour;
    history.swap(next); dirty=false; return true;
}
}
