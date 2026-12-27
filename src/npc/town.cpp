#include "npc/town.h"
#include <cmath>
#include <sstream>
#include <charconv>
#include <string_view>
#include <limits>
namespace vibe::npc::town {
void FrameBudget::sample(float dt,int active) {
    if (!(dt>0 && dt<.25f)) return;
    average+=(dt-average)*std::min(dt*3.f,1.f);
    const float limit=active>160?.020f:.023f;
    if (average>limit) stress+=dt;
    else if (average<.018f) stress-=dt*.5f;
    else stress*=1.f-dt;
    stress=std::clamp(stress,-1.f,1.f);
    if (stress>=1.f && tier<2) { ++tier; stress=0; }
    if (stress<=-1.f && tier>0) { --tier; stress=0; }
}
void Windows::update(float hour,const std::array<bool,kFlats>& occupied,uint32_t seed) {
    const float clock=hour<4.f ? hour+24.f : hour;
    const bool reuse=enabled && seed==lastSeed && clock>=validFrom &&
                     clock<validUntil && occupied==previous;
    if (reuse && !pendingCount) return;
    const int n=reuse ? pendingCount : kFlats;
    pendingCount=0;
    if (!reuse) {
        lastSeed=seed;
        validFrom=clock;
        validUntil=28.f;
        count=brightness=0;
    }
    for (int j=0;j<n;++j) {
        // At most one index is written per iteration, always at or behind j.
        const int i=reuse ? int(pending[j]) : j;
        const auto key=hash(seed+uint32_t(i)*2654435761u);
        if (!occupied[i]) travel[i]=0;
        else if (enabled && !previous[i]) travel[i]=uint8_t(60+key%30);
        else if (travel[i]) --travel[i];
        previous[i]=occupied[i];
        const float bed=21.5f+float(key%290)/60.f;
        const float wake=5.1f+float((key>>12)%160)/60.f;
        if (occupied[i]) {
            if (clock<wake) validUntil=std::min(validUntil,wake);
            else if (clock<bed) validUntil=std::min(validUntil,bed);
        }
        const bool awake=clock>=wake && clock<bed;
        const int target=occupied[i] && !travel[i] && awake ? 10+int((key>>20)%6) : 0;
        const int old=level(i);
        const int v=enabled ? std::clamp(target,old-1,old+1) : target;
        if (travel[i] || v!=target) pending[pendingCount++]=uint16_t(i);
        if (reuse) {
            if (v==old) continue;
            count-=old>0;
            brightness-=old;
        }
        const unsigned shift=4*(i%8);
        light[i/8]=(light[i/8]&~(15u<<shift))|(unsigned(v)<<shift);
        count+=v>0; brightness+=v;
    }
    mean=float(brightness)/(15.f*kFlats);
    enabled=true;
}

// Background sweeps only consume the routine. Keep all activity thresholds
// shared with the detailed simulation, including household overrides.
template<bool full>
static Day schedule_for(uint32_t key,float hour,float fair,float cold,int employed) {
    Day d;
    const float shifted=hour+24.f+float(45-int((key&255)%91))/60.f;
    const float h=shifted>=24.f && shifted<48.f ? shifted-24.f : std::fmod(shifted,24.f);
    const auto peak=[&](float at,float width){return std::max(0.f,1.f-std::abs(h-at)/width);};
    if constexpr (full) {
        d.hunger=std::max({peak(7.5f,1.2f),peak(12.7f,1.8f),peak(18.5f,1.7f)});
        d.fatigue=h<6 ? .85f : std::clamp((h-14.f)/9.f,0.f,1.f);
    }
    d.company=std::clamp(.65f*peak(19,5)+float((key>>8)&255)/510.f,0.f,1.f);
    d.comfort=std::clamp(fair-.45f*cold,0.f,1.f);
    if constexpr (full)
        d.mood=std::clamp(.5f*d.comfort+.25f*d.company-.45f*d.hunger-.35f*d.fatigue,-1.f,1.f);
    if (h<6.8f || h>22.4f) {
        d.sleeping=true;
        return d;
    }
    if ((h>=7.f && h<7.5f) || (h>=12.25f && h<12.9166667f) || (h>=18.f && h<18.75f))
        d.routine=Routine::Lunch;
    else if (h>=8 && h<16.7f && (employed<0 ? (key>>16)%5<3 : employed!=0)) d.routine=Routine::Work;
    else if (d.company>.74f) d.routine=Routine::Meet;
    else d.routine=d.comfort>float((key>>24)&255)/300.f ? Routine::Outdoors : Routine::Indoors;
    return d;
}

Day schedule(uint32_t key,float hour,float fair,float cold,int employed) {
    return schedule_for<true>(key,hour,fair,cold,employed);
}

template<bool full>
static Day plan_for(const Population& pop,int id,float hour,float fair,float weatherCold) {
    const int date=pop.minute/1440;
    const bool driver=pop.commuter(id);
    auto d=schedule_for<full>(pop.timetable(id),hour,fair,weatherCold,!driver && pop.workday(id,date));
    // The commuters' work clock also drives the two garage doors. An
    // early shift takes precedence over the household's late breakfast.
    if (driver && pop.on_duty(id,date,hour)) {
        d.sleeping=false;
        if (d.routine!=Routine::Lunch || hour<11 || hour>15) d.routine=Routine::Work;
    }
    // Early returners host their neighbours. A shared front door has a
    // stable evening schedule, including when a district wakes late.
    if (!pop.homes.empty() && pop.unit(id)<0 && hour>=19.f+float(hash(pop.address(id))%200)/60.f)
        d.routine=Routine::Home;
    if (pop.tower && pop.unit(id)>=0 && hour*60.f>=17*60+int(pop.key(id)%300) &&
        d.routine!=Routine::Work) d.routine=Routine::Home;
    if (pop.on_leave(id,pop.minute)) d.routine=Routine::Home;
    return d;
}

Day Population::plan(int id,float hour,float fair,float weatherCold) const {
    return plan_for<true>(*this,id,hour,fair,weatherCold);
}

void Population::init(uint32_t world,int count,int zones) {
    continuity={}; referenceClock=0;
    community={}; housing={}; homes.clear(); inside={};
    commuters=0; staff={};
    seed=world;
    tenants.clear();
    districts=std::max(zones,1);
    cursor=0; sampleMinute=-1; bus={}; director={}; stats={}; dirty=false;
    minute=sweep=-1;
    stats.population=std::clamp(count,kMaxAgents,100000);
    colleagues.assign(stats.population,-1);
    std::vector<int> office(districts*16,-1);
    for (int id=0;id<stats.population;++id) {
        if ((key(id)>>16)%5>=3) continue;
        int& peer=office[job(id)-1];
        if (peer<0) peer=id;
        else { colleagues[id]=peer; colleagues[peer]=id; peer=-1; }
    }
    pair_interests();
    parties={}; pair_hearts();
    windows={}; budget={}; tower=false; parties={}; shops.assign(districts,{}); lastHour=-1;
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
        for (int z=0;z<int(shops.size());++z) {
            auto& s=shops[z];
            for (int i=0;i<elapsed;++i) {
                const int time=minute-(minute%60)-i*60;
                if (!continuity.delayed(z,time)) s.stock=std::min(40,s.stock+4);
            }
        }
        continuity.expire(minute);
        dirty=true;
    }
    lastHour=h;
}
void Population::supply(int zone,float now) {
    auto& store=shops[zone];
    if (continuity.disruption.erase(zone)) {
        dirty=true;
        bus.send({Change::Reopen,uint32_t(zone),0,now});
    }
    const int units=std::min(40-store.stock,16);
    if (!units) return;
    store.stock+=units; dirty=true;
    ++stats.deliveries;
    bus.send({Change::Supply,uint32_t(zone),uint32_t(units),now});
}
bool Population::buy(int id,int zone,float now) {
    auto& store=shops[zone];
    auto& h=history[id];
    const int price=store.price();
    const bool success=store.stock>0 && h.cash>=price;
    if (success) {
        --store.stock; store.sales=std::min(1000000000,store.sales+1); h.cash-=price;
        h.feeling=std::min(8,h.feeling+2);
        h.life.pantry=std::min(12,h.life.pantry+3);
        h.life.lastPlace=zone;
        h.life.stress=std::max(0,h.life.stress-1);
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
    stats.background=0;
    if (!std::isfinite(hour) || !std::isfinite(fair)) return;
    if (!cursor) observe(hour);
    hourChange(float((minute/60)%24));
    // Stratified ids avoid downtown/outer district bias. Workers only
    // write separate scratch entries. Commit in identity order on the host.
    const int n=std::min(1024-256*budget.tier,stats.population-cursor);
    if (!n) return;
    // Use one stable time and weather sample per sweep, even across frames.
    if (!cursor) {
        const int minuteOfDay=std::clamp(int(hour*60),0,1439), sky=int(fair*10), temperature=int(cold*10);
        if (minuteOfDay/10==sampleMinute/10 && sweep>=0 && minute-sweep<1440 &&
            sky==sampleFair && temperature==sampleCold) return;
        sweep=minute; sampleMinute=minuteOfDay; sampleFair=sky; sampleCold=temperature;
    }
    stats.background=n;
    std::array<Routine,1024> scratch;
    auto work=[&](int lo,int hi){
        for (int i=lo;i<hi;++i) scratch[i]=plan_for<false>(*this,cursor+i,sampleMinute/60.f,sampleFair/10.f,sampleCold/10.f).routine;
    };
    if (parallel && n>=512) parallel(n,256,work); else work(0,n);
    for(int i=0;i<n;++i) {
        const int id=cursor+i;
        settle(id,sweep);
        auto& old=routine[id];
        if (old==scratch[i]) continue;
        if (tower && !homes.empty() && unit(id)>=0)
            inside[unit(id)]+=int(scratch[i]==Routine::Home)-int(old==Routine::Home);
        else if (tower && homes.empty() && id>=1024 && id<1024+kFlats)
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
void Director::hear(const Signal& s) {
    if (s.what==Change::Supply || s.what==Change::Reopen) { market=int(s.who); expires=s.time+180.f; }
    if (s.what==Change::Finish && event==Event::Market) {
        nextSite=zone;
        expires=s.time+120.f;
    }
}
void Director::route(int alternative,float now) {
    if (now>expires) { market=nextSite=-1; }
    if (phase==Phase::Quiet && now>=until && nextSite>=0 && alternative>=0 &&
        alternative!=nextSite) nextSite=alternative;
}
void Director::tick(float now,float hour,float fair,float cold,int site,bool shopping,bool reunion,Bus& bus) {
    if (now<until) return;
    if (phase==Phase::Quiet) {
        if (site<0) { until=now+3.f; return; }
        zone=site; ++sequence;
        event=fair<.4f ? Event::Shelter : cold>.6f ? Event::Winter :
              reunion ? Event::Reunion : hour>=17 && hour<21 ? Event::Sunset :
              shopping ? Event::Market : sequence%2 ? Event::Coffee : Event::Walk;
        festival=false;
        const bool supplied=market==site && now<=expires;
        if (fair>=.4f && cold<=.6f && now<=expires) {
            if (market==site) { event=Event::Market; market=-1; }
            else if (nextSite==site && site!=lastZone) {
                festival=true; event=Event::Sunset; nextSite=-1;
                bus.send({Change::Performance,uint32_t(zone),sequence,now});
            }
        }
        if (!supplied && !festival && event==previous && event!=Event::Shelter && event!=Event::Winter)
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
    } else { phase=Phase::Quiet; festival=false; event=Event::None; zone=-1; until=now+18.f+32.f*std::clamp(pressure,0.f,1.f); }
}
// Sparse records, world seed and count checked before replacing live state.
namespace {
// Detect silent damage to otherwise valid numbers as well as truncation.
uint32_t checksum(std::string_view text) {
    uint32_t value=2166136261u;
    for (unsigned char byte:text) value=(value^byte)*16777619u;
    return value;
}
}
std::string Population::encode() const {
    std::ostringstream s;
    s<<"town8 "<<seed<<' '<<history.size()<<'\n';
    s<<shops.size()<<' '<<lastHour<<'\n';
    for (const auto& shop:shops) s<<shop.stock<<' '<<shop.sales<<' '<<shop.missed<<'\n';
    community.write(s);
    s<<minute<<'\n';
    continuity.write(s,director,referenceClock);
    std::string result=std::move(s).str();
    // Only reserve for populated records. Imported profiles can be sparse.
    result.reserve(result.size()+std::min<size_t>(history.size(),4096)*96);
    for (size_t i=0;i<history.size();++i) {
        const auto& h=history[i];
        if (h.meetings || h.standing || h.favourite || h.contact || h.resolved || h.cash!=35 || h.feeling || h.news || h.affinity || h.worked || h.life.through>=0 || h.life.pantry!=6 || h.life.stress || h.life.lastPlace>=0) {
            // The on-disk fields are decimal integers. Format a whole row
            // without a locale lookup or a stream sentry per field.
            const auto& l=h.life;
            const int fields[]={int(i),int(h.friend_id),h.meetings,h.standing,h.favourite,
                int(h.pending),int(h.contact),h.resolved,h.cash,h.feeling,h.news,h.affinity,
                int(h.worked),l.through,l.lastMeal,l.meals,l.missed,l.shifts,l.groceries,
                l.pantry,l.stress,l.lastPlace,l.lastGathering,l.companion,l.paidDay,l.table,
                l.rentPaid,l.arrears,l.lease,l.moves,l.nights,l.visit,
                l.aim.goal,l.aim.since,l.aim.progress,l.aim.reached,l.aim.dropped,
                l.aim.savings,l.aim.rank,l.aim.skill,l.aim.fitness,l.aim.owns};
            char row[std::size(fields)*(std::numeric_limits<int>::digits10+3)];
            char* next=row;
            for (int value:fields) {
                next=std::to_chars(next,row+sizeof(row),value).ptr;
                *next++=' ';
            }
            next[-1]='\n';
            result.append(row,size_t(next-row));
        }
    }
    result+="end\n";
    result+=std::to_string(checksum(result))+"\n";
    return result;
}
bool Population::restore(const std::string& data) {
    if ((data.starts_with("town7 ") || data.starts_with("town8 ")) && data.find("\r\n")!=std::string::npos) {
        std::string lf;
        lf.reserve(data.size());
        for (size_t j=0;j<data.size();++j)
            if (data[j]!='\r' || j+1==data.size() || data[j+1]!='\n') lf+=data[j];
        if (lf.find('\r')!=std::string::npos) return false;
        return restore(lf);
    }
    std::istringstream s(data);
    std::string tag;
    uint32_t world; int n;
    if (!(s>>tag>>world>>n) || (tag!="town1" && tag!="town2" && tag!="town3" && tag!="town4" && tag!="town5" && tag!="town6" && tag!="town7" && tag!="town8") || world!=seed || n<0 || size_t(n)!=history.size()) return false;
    const bool aims=tag=="town8", persistent=aims || tag=="town7", leases=persistent || tag=="town6", daily=leases || tag=="town5", social=daily || tag=="town4", economy=social || tag=="town3", extended=economy || tag=="town2";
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
    Community saved;
    if (social && !saved.read(s,n)) return false;
    int savedMinute=-1;
    if (daily && (!(s>>savedMinute) || savedMinute< -1 || savedMinute>1000000000)) return false;
    // The remaining records are whitespace-separated decimal integers in every
    // save version. Keep parsing into temporary state until the end marker and
    // reciprocal contacts have both been validated.
    Continuity memories;
    Director activity;
    if (persistent && !memories.read(s,activity,n,savedMinute)) return false;
    const auto offset=s.tellg();
    if (offset<0) return false;
    std::string_view rows(data);
    rows.remove_prefix(size_t(offset));
    auto skip=[&] {
        while (!rows.empty() && (rows.front()==' ' || (rows.front()>='\t' && rows.front()<='\r')))
            rows.remove_prefix(1);
    };
    auto integer=[&](int& value) {
        skip();
        if (rows.empty()) return false;
        const char* end=rows.data()+rows.size();
        const auto r=std::from_chars(rows.data(),end,value);
        if (r.ec!=std::errc{} || (r.ptr!=end && *r.ptr!=' ' && (*r.ptr<'\t' || *r.ptr>'\r'))) return false;
        rows.remove_prefix(size_t(r.ptr-rows.data()));
        return true;
    };
    auto read=[&](auto&... values) { return (integer(values) && ...); };
    std::vector<History> next(n);
    int last=-1;
    for (;;) {
        skip();
        if (rows.starts_with("end")) break;
        int id,f,m,r,v;
        if (!read(id,f,m,r,v) || id<=last || id>=n || f<0 || f>n || f==id+1 ||
            m<0 || m>65535 || (f==0)!=(m==0) || r< -5 || r>5 || v<0 || v>6) return false;
        next[id]={uint32_t(f),uint16_t(m),int8_t(r),uint8_t(v)};
        if (extended) {
            int story,contact,resolved;
            if (!read(story,contact,resolved) || (story!=0 && story!=1 && story!=3) ||
                contact<0 || contact>n || contact==id+1 || (story==0)!=(contact==0) ||
                resolved<0 || resolved>65535) return false;
            next[id].pending=Story(story); next[id].contact=contact; next[id].resolved=uint16_t(resolved);
        }
        if (economy) {
            auto& h=next[id];
            int worked;
            if (!read(h.cash,h.feeling,h.news,h.affinity,worked) || (worked!=0 && worked!=1) ||
                h.cash<0 || h.cash>150 || h.feeling< -8 || h.feeling>8 ||
                h.news< -3 || h.news>3 || h.affinity< -4 || h.affinity>4) return false;
            h.worked=worked!=0;
        }
        if (daily) {
            auto& l=next[id].life;
            if (!read(l.through,l.lastMeal,l.meals,l.missed,l.shifts,l.groceries,l.pantry,l.stress
                  ,l.lastPlace,l.lastGathering,l.companion,l.paidDay,l.table) || l.table< -1 || l.table>l.through ||
                l.through< -1 || l.through>savedMinute || l.lastMeal< -1 || l.lastMeal>l.through ||
                l.meals<0 || l.meals>3*(l.through/1440+1) || l.missed<0 || l.missed>3*(l.through/1440+1) ||
                l.shifts<0 || l.shifts>l.through/1440+1 || l.groceries<0 || l.groceries>l.through/1440+1 ||
                l.pantry<0 || l.pantry>12 || l.stress<0 || l.stress>10 || l.lastPlace< -1 || l.lastPlace>255 ||
                l.lastGathering< -1 || l.lastGathering>l.through || l.companion<0 || l.companion>n ||
                l.companion==id+1 || l.paidDay< -1 || l.paidDay>l.through/1440) return false;
            if (leases && (!read(l.rentPaid,l.arrears,l.lease,l.moves,l.nights,l.visit) ||
                l.rentPaid<0 || l.rentPaid>150*(l.through/1440+1) || l.arrears<0 || l.arrears>84 ||
                l.lease< -1 || l.lease>=kFlats+20000 || l.moves<0 || l.moves>l.through/1440+1 ||
                l.nights<0 || l.nights>l.through/1440+1 || l.visit< -1 || l.visit>100000)) return false;
            auto& a=l.aim;
            if (aims && (!read(a.goal,a.since,a.progress,a.reached,a.dropped,a.savings,a.rank,a.skill,a.fitness,a.owns) ||
                a.goal<0 || a.goal>=int(Goal::Count) || a.since< -1 || a.since>std::max(0,l.through/1440+1) || a.progress<0 || a.progress>100 ||
                a.reached<0 || a.dropped<0 || a.reached+a.dropped>l.through/1440+2 || a.savings<0 || a.savings>200 ||
                a.rank<0 || a.rank>3 || a.skill<0 || a.skill>100 || a.fitness<0 || a.fitness>100 ||
                a.owns<0 || a.owns>=1<<int(Thing::Count))) return false;
        }
        last=id;
    }
    rows.remove_prefix(3);
    if (persistent) {
        if (!rows.starts_with("\n")) return false;
        rows.remove_prefix(1);
        const auto expected=checksum(std::string_view(data).substr(0,data.size()-rows.size()));
        if (rows!=std::to_string(expected)+"\n") return false;
        rows={};
    }
    skip();
    if (!rows.empty()) return false;
    for (int i=0;i<n;++i) if (const auto other=next[i].contact)
        if (next[other-1].contact!=uint32_t(i+1) || next[other-1].pending!=next[i].pending) return false;
    saved.custom.swap(community.custom);
    community=std::move(saved);
    continuity=std::move(memories);
    referenceClock=0;
    if (persistent) director=activity.zone<districts ? activity : Director{};
    shops.swap(stores); lastHour=hour;
    minute=savedMinute; cursor=0; sampleMinute=sweep=-1;
    history.swap(next); dirty=false; return true;
}
}
