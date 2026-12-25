#include "npc/town.h"
#include <iomanip>
#include <istream>
#include <ostream>

namespace vibe::npc::town {
namespace {
constexpr int dayMinutes=1440;
constexpr size_t journalLimit=48, memoryLimit=4;
void remember(Record& r,Incident e,Response response,int duration) {
    if (r.memories.size()==memoryLimit) r.memories.erase(r.memories.begin());
    r.memories.push_back({e,response,e.when+duration});
}
}
Character Population::character(int id) const {
    // Separate streams so a new trait never changes an existing personality.
    const auto k=key(id);
    auto trait=[&](uint32_t n) { return float(hash(k^n*0x9e3779b9u)>>16)/65535.f; };
    return {trait(1),trait(2),trait(3),trait(4),trait(5),trait(6),trait(7),trait(8),trait(9),trait(10)};
}
bool Population::on_leave(int id,int time) const {
    const auto* r=continuity.find(id);
    return r && r->care.off(time);
}
bool Population::limping(int id) const {
    const auto* r=continuity.find(id);
    return r && r->care.limping(minute);
}
const Memory* Continuity::recall(int id,int now,uint32_t driver,uint32_t car) const {
    const auto* r=find(id);
    if (!r) return nullptr;
    for (auto i=r->memories.rbegin();i!=r->memories.rend();++i)
        if (i->strength(now)>0 && ((!driver && !car) ||
            (driver && driver==i->event.driver) || (car && car==i->event.car))) return &*i;
    return nullptr;
}
void Continuity::expire(int time) {
    std::erase_if(disruption,[&](auto& it){return it.second<=time;});
    std::erase_if(journal,[&](const Incident& e){return time-e.when>=14*dayMinutes;});
    for (auto i=people.begin();i!=people.end();) {
        auto& r=i->second;
        std::erase_if(r.memories,[&](const Memory& m){return time>=m.until;});
        if (!r.bond && r.memories.empty() && time>=r.care.fit) i=people.erase(i);
        else ++i;
    }
}

void Population::incident(Incident e,const std::vector<int>& nearby,float now) {
    const int id=e.patient;
    if (id<0 || id>=stats.population || e.zone<0 || e.zone>=districts ||
        e.severity<1 || e.severity>4 || !std::isfinite(e.x+e.z)) return;
    if (minute<0) minute=0;
    e.when=minute;
    auto& events=continuity.journal;
    if (events.size()==journalLimit) events.erase(events.begin());
    events.push_back(e);
    settle(id,minute);
    auto& patient=continuity.people[id];
    auto& h=history[id];
    auto& care=patient.care;
    remember(patient,e,Response::Victim,(1+e.severity*2)*dayMinutes);
    h.life.stress=std::min(10,h.life.stress+e.severity*2);
    h.feeling=std::max(-8,h.feeling-e.severity);
    if (e.driver==1) reputation(id,-1,now);
    bus.send({Change::Collision,uint32_t(id),uint32_t(e.zone),now});
    dirty=true;
    const bool serious=e.severity>=3;
    if (serious) {
        auto& blocked=continuity.disruption[e.zone];
        blocked=std::max(blocked,minute+90);
    }
    // A fatal strike has no rehab arc. The existing death/respawn rules own it.
    if (e.severity==2 || e.severity==3) {
        if (!care.limping(minute)) care={};
        if (care.since<0) care.since=minute;
        care.discharge=std::max(care.discharge,minute+(serious ? 480 : 0));
        care.leave=std::max(care.leave,minute+(serious ? 1800 : 240));
        care.fit=std::max(care.fit,minute+(serious ? 4320 : 960));
        h.worked=false;
    }
    int helper=-1, caller=-1;
    float best=.86f;
    for (int w:nearby) {
        if (w<0 || w>=stats.population || w==id) continue;
        const auto c=character(w);
        const float score=c.empathy+.45f*c.confidence+.6f*(history[w].friend_id==id+1u);
        if (e.severity>1 && score>best) { best=score; helper=w; }
    }
    for (int w:nearby) {
        if (w<0 || w>=stats.population || w==id) continue;
        const auto c=character(w);
        const bool alarmed=c.caution>c.confidence+.2f;
        Response role=alarmed ? Response::Alarm : Response::Watch;
        if (w==helper) role=Response::Help;
        else if (caller<0 && serious && c.discipline+c.empathy>.65f) {
            caller=w; role=Response::Call;
        }
        auto& bystander=history[w];
        bystander.life.stress=std::min(10,bystander.life.stress+(alarmed?2:1));
        if (serious && e.driver==1) reputation(w,-1,now);
        remember(continuity.people[w],e,role,int((.5f+c.curiosity+.6f*e.severity)*dayMinutes));
        bus.send({Change::Witness,uint32_t(w),uint32_t(id),now});
    }
    if (helper>=0 && e.severity!=4) {
        patient.bond=patient.helper==helper ? std::min(8,patient.bond+2) : 2;
        patient.helper=helper;
        meet(id,helper,now);
    }
    if (e.severity==3) {
        // Prefer a member of the household, then an established friend or the first responder.
        int visitor=household(id);
        if (visitor==id) visitor=(id+1<stats.population && household(id+1)==id) ? id+1 : -1;
        if (visitor<0) visitor=h.friend_id ? int(h.friend_id)-1 : helper;
        if (visitor>=0 && visitor<stats.population && visitor!=id) {
            care.visitor=visitor;
            remember(continuity.people[visitor],e,Response::Visit,3*dayMinutes);
        }
    }
}
void Population::visit(int id,int time) {
    auto i=continuity.people.find(id);
    if (i==continuity.people.end()) return;
    auto& r=i->second;
    auto& c=r.care;
    if (c.visitor<0 || c.visitor>=stats.population || !c.off(time) || on_leave(c.visitor,time)) return;
    if (c.visits && character(c.visitor).loyalty<.45f) return;
    auto& h=history[id];
    h.life.companion=c.visitor+1;
    h.life.lastGathering=time;
    h.life.stress=std::max(0,h.life.stress-3);
    h.life.pantry=std::min(12,h.life.pantry+2);
    h.affinity=std::min(4,h.affinity+1);
    ++c.visits;
    bus.send({Change::Care,uint32_t(id),uint32_t(c.visitor),referenceClock});
}

void Continuity::write(std::ostream& out,const Director& d,float now) const {
    out<<std::setprecision(9)<<"events "<<int(d.event)<<' '<<int(d.phase)<<' '<<d.zone<<' '
       <<d.sequence<<' '<<int(d.previous)<<' '<<d.lastZone<<' '<<d.market<<' '<<d.nextSite<<' '
       <<d.festival<<' '<<std::max(0.f,d.until-now)<<' '<<std::max(0.f,d.expires-now)<<'\n';
    auto event=[&](const Incident& e) {
        out<<e.when<<' '<<e.zone<<' '<<e.patient<<' '<<e.severity<<' '<<(e.driver==1 ? 1 : 0)
           <<' '<<e.car<<' '<<e.x<<' '<<e.z<<'\n';
    };
    out<<"stays "<<stays.size()<<'\n';
    for (const auto& [slot,a]:stays)
        out<<slot<<' '<<a.id<<' '<<a.zone<<' '<<a.role<<' '<<a.place<<' '<<a.look<<' '
           <<a.item<<' '<<a.placed<<' '<<a.seated<<' '<<a.x<<' '<<a.y<<' '<<a.z<<' '<<a.remaining<<'\n';
    out<<parking.size()<<'\n';
    for (const auto& a:parking)
        out<<a.driver<<' '<<a.look<<' '<<a.bay<<' '<<a.x<<' '<<a.z<<' '<<a.remaining<<'\n';
    out<<journal.size()<<' '<<disruption.size()<<' '<<people.size()<<'\n';
    for (const auto& e:journal) event(e);
    for (auto [zone,until]:disruption) out<<zone<<' '<<until<<'\n';
    for (const auto& [id,r]:people) {
        const auto& c=r.care;
        out<<id<<' '<<r.helper<<' '<<r.bond<<' '<<c.since<<' '<<c.discharge<<' '
           <<c.leave<<' '<<c.fit<<' '<<c.visitor<<' '<<c.visits<<' '<<r.memories.size()<<'\n';
        for (const auto& m:r.memories) {
            out<<int(m.response)<<' '<<m.until<<' ';
            event(m.event);
        }
    }
}
bool Continuity::read(std::istream& s,Director& d,int n,int time) {
    std::string tag;
    int event,phase,prev;
    size_t entries,blocks,count,parked;
    auto zone=[](int z) { return z>=-1 && z<256; };
    if (!(s>>tag>>event>>phase>>d.zone>>d.sequence>>prev>>d.lastZone>>d.market>>d.nextSite
           >>d.festival>>d.until>>d.expires) || tag!="events" ||
        event<0 || event>int(Event::Reunion) || phase<0 || phase>int(Phase::Disperse) ||
        prev<0 || prev>int(Event::Reunion) || !zone(d.zone) || !zone(d.lastZone) ||
        !zone(d.market) || !zone(d.nextSite) || !(d.until>=0 && d.until<=3600) ||
        !(d.expires>=0 && d.expires<=3600)) return false;
    s>>std::ws;
    if (s.peek()=='s') {
        size_t active;
        if (!(s>>tag>>active) || tag!="stays" || active>kMaxAgents) return false;
        for (size_t j=0;j<active;++j) {
            int slot;
            Stay a;
            if (!(s>>slot>>a.id>>a.zone>>a.role>>a.place>>a.look>>a.item>>a.placed>>a.seated
                  >>a.x>>a.y>>a.z>>a.remaining) || slot<0 || slot>=kMaxAgents || a.id<0 || a.id>=n ||
                (a.id%kMaxAgents!=slot && a.id%kPreRussetSlots!=slot && a.id%kPreFootballSlots!=slot) ||
                a.zone<1 || !zone(a.zone) || a.role<0 || a.role>255 ||
                a.place<0 || a.look<0 || a.look>255 || a.item<0 || a.item>15 || a.placed<0 || a.placed>15 ||
                !std::isfinite(a.x+a.y+a.z) || !(a.remaining>0 && a.remaining<=3600) ||
                !stays.emplace(slot,a).second) return false;
        }
        // A short-lived seat reservation cannot follow a resident into a
        // different slot. Keep their history and all unaffected reservations.
        std::erase_if(stays,[](const auto& entry) { return entry.second.id%kMaxAgents!=entry.first; });
    }
    if (!(s>>parked) || parked>kMaxCommuters) return false;
    parking.resize(parked);
    int lastDriver=-1;
    for (auto& a:parking) {
        if (!(s>>a.driver>>a.look>>a.bay>>a.x>>a.z>>a.remaining) || a.driver<=lastDriver ||
            a.driver>=kMaxCommuters || a.look<0 || a.look>255 || a.bay<0 ||
            !std::isfinite(a.x+a.z) || !(a.remaining>=0 && a.remaining<=86400)) return false;
        lastDriver=a.driver;
    }
    if (!(s>>entries>>blocks>>count) || entries>journalLimit || blocks>256 || count>size_t(n)) return false;
    d.event=Event(event); d.phase=Phase(phase); d.previous=Event(prev);
    auto readEvent=[&](Incident& e) {
        return (s>>e.when>>e.zone>>e.patient>>e.severity>>e.driver>>e.car>>e.x>>e.z) &&
            e.when>=0 && e.when<=time && e.zone>=0 && zone(e.zone) && e.patient>=0 &&
            e.patient<n && e.severity>=1 && e.severity<=4 && e.driver<=1 && std::isfinite(e.x+e.z);
    };
    journal.resize(entries);
    for (auto& e:journal) if (!readEvent(e)) return false;
    for (size_t j=0;j<blocks;++j) {
        int z,t;
        if (!(s>>z>>t) || z<0 || !zone(z) || t<0 || t>time+90 || !disruption.emplace(z,t).second) return false;
    }
    for (size_t j=0;j<count;++j) {
        Record r;
        auto& c=r.care;
        size_t memories;
        int id;
        if (!(s>>id>>r.helper>>r.bond>>c.since>>c.discharge>>c.leave>>c.fit>>c.visitor>>c.visits>>memories) ||
            id<0 || id>=n || r.helper< -1 || r.helper>=n || r.helper==id || r.bond<0 || r.bond>8 ||
            (r.helper<0)!=(r.bond==0) || c.since< -1 || c.since>time || c.discharge<c.since ||
            c.leave<c.discharge || c.fit<c.leave || c.fit>time+4320 || (c.since==-1 && c.fit!=-1) ||
            c.visitor< -1 || c.visitor>=n || c.visitor==id || c.visits<0 || memories>memoryLimit) return false;
        r.memories.resize(memories);
        for (auto& m:r.memories) {
            int role;
            if (!(s>>role>>m.until) || role<0 || role>int(Response::Visit) || !readEvent(m.event) ||
                m.until<=m.event.when || m.until>m.event.when+14*dayMinutes) return false;
            m.response=Response(role);
        }
        if (!people.emplace(id,std::move(r)).second) return false;
    }
    return true;
}
}
