#include "npc/town.h"
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace vibe::npc::town {
Housing read_housing(const std::string& directory) {
    Housing result;
    std::ifstream manifest(directory+"/place.pkg");
    std::map<std::string,std::map<int,int>> designs;
    std::set<int> numbers;
    std::string line;
    while (std::getline(manifest,line)) {
        std::istringstream row(line);
        std::string tag,name;
        if (!(row>>tag>>name)) continue;
        if (tag=="design") {
            std::string field,path;
            while (row>>field>>path) if (field=="col") {
                std::ifstream model(directory+"/"+path);
                int unit=0;
                for (std::string text;std::getline(model,text);) {
                    std::istringstream record(text);
                    std::string kind;
                    record>>kind;
                    if (kind=="#unit") {
                        if (!(record>>unit) || unit<1 || unit>99) return {};
                    } else if (kind=="bed") {
                        float x,y,z,hx,hy,hz,width;
                        if (!(record>>x>>y>>z>>hx>>hy>>hz>>width) || width<.65f || width>3.f) return {};
                        designs[name][unit]+=width>=1.4f ? 2 : 1;
                    }
                }
            }
        } else if (tag=="plot") {
            int mirror,colour,turn,number;
            float x,y,z;
            if (!(row>>mirror>>colour>>turn>>x>>y>>z>>number) || number<1 || number>9999 ||
                !numbers.insert(number).second) return {};
            for (auto [unit,beds]:designs[name])
                result.houses.push_back({number*100+unit,beds});
        }
    }
    return result;
}

bool Population::workday(int id,int date) const {
    return employed(id,date) && (homes.empty() || date%7<5 || key(id)%4==0);
}
bool Population::on_duty(int id,int date,float hour) const {
    return workday(id,date) && shift(id-kTownSlots,hour) &&
        !on_leave(id,date*1440+int(hour*60));
}
bool Population::employed(int id,int date) const {
    if (commuter(id) || (id>=0 && id<kTownSlots && staff[id])) return true;
    // Every fortnight a subset of contracts is reviewed. Sampling the
    // period directly also works when several weeks have gone by unseen.
    const auto k=key(id);
    if (homes.empty() || date<14 || (k&3)!=0) return (k>>16)%5<3;
    return hash(k+uint32_t(date/14))%10<7;
}
int Population::wage(int id) const {
    return (homes.empty() ? 12 : 10+int(job(id)%7))+2*history[id].life.aim.rank;      // (a better job: npc/lives.h)
}
int Population::rent(int id,int date) const {
    if (homes.empty()) return 0;
    const int u=homes[id];
    const int market=int(hash(seed+uint32_t(date/28))%3);
    const int whole=12+market+(u>=kFlats ? 6 : u/80);
    return shares(id) ? (3*whole+4)/5 : whole;             // (two who share a home pay three fifths each)
}
bool Population::shares(int id) const {
    const int with=size_t(id)<hearts.size() && !homes.empty() ? hearts[id] : -1;
    return with>=0 && homes[id]==homes[with] && (history[id].life.lease>=0 || history[with].life.lease>=0);
}
void Population::move_home(int id,int to) {
    const int old=homes[id];
    --tenants[old]; ++tenants[to];
    if (routine[id]==Routine::Home) { if (old<kFlats) --inside[old]; if (to<kFlats) ++inside[to]; }
    auto& l=history[id].life;
    l.lease=homes[id]=to; ++l.moves;
}
// Who may leave his home for that one: nobody out of a family or a group of friends, no commuter (his car's way and his flat's
// number go by it), nobody whose own front door is in the street (he is one of the quarter's walkers), and to a house in the
// quarter only somebody whom no figure in the world stands for all the time.
bool Population::may_move(int id,int to) const {
    if (homes[id]<0 || parties[id%kTownSlots].kind!=Group::Solo || (id>=kTownSlots && id<kTownSlots+kMaxCommuters)) return false;
    return id>=2*kTownSlots || (homes[id]<kFlats && to<kFlats);
}
// On rent day (2026-12-27): together today and three weeks ago - then one of the two gives up his home and moves in with the other,
// the one with the dearer rent; and when it is over, whoever moved in finds a place of his own. True: that was his rent day's news.
bool Population::move_in(int id,int date) {
    const int with=size_t(id)<hearts.size() ? hearts[id] : -1;
    if (with<0) return false;
    if (shares(id)) {
        if (together(bond(id,date)) || history[id].life.lease<0 || !may_move(id,0)) return true;      // (all is well, or it is the other who goes)
        for (int i=0,to=int(key(id)%kFlats);i<kFlats;++i,to=(to+1)%kFlats)
            if (to!=homes[id] && tenants[to]<beds(to)) { move_home(id,to); return true; }
        return true;
    }
    if (homes[id]==homes[with] || bond(id,date)!=Kin::Partner || bond(id,date-21)!=Kin::Partner) return false;
    const auto can=[&](int who,int to) { return to>=0 && may_move(who,to) && tenants[to]<beds(to); };
    const bool me=can(id,homes[with]), other=can(with,homes[id]);
    const int mine=rent(id,date), theirs=rent(with,date);
    if (!me || (other && (theirs>mine || (theirs==mine && with>id)))) return false;
    move_home(id,homes[with]);
    return true;
}
void Population::renew(int id,int date) {
    auto& h=history[id];
    auto& l=h.life;
    const int owing=rent(id,date)+l.arrears;
    const int payment=std::min(std::max(0,h.cash-6),owing);
    h.cash-=payment; l.rentPaid+=payment;
    l.arrears=std::min(84,owing-payment);
    if (move_in(id,date) || !l.arrears) return;
    l.stress=std::min(10,l.stress+2);
    // Keep multi-person households together and commuter destinations fixed.
    const int old=homes[id];
    if (old<80 || old>=kFlats || parties[id%kTownSlots].kind!=Group::Solo ||
        (id>=kTownSlots && id<kTownSlots+kMaxCommuters)) return;
    const int limit=old/80*80;
    for (int i=0;i<limit;++i) {
        const int to=(int(key(id)%limit)+i)%limit;
        if (tenants[to]>=3) continue;
        move_home(id,to);
        break;
    }
}

void Population::assign_homes(const std::vector<int>& locals) {
    // Commuters already have a fixed unit keyed by their fleet index.
    // Allocate whole families before individuals, then spread single-person
    // households across vacancies before adding any more flatmates.
    const int n=stats.population;
    homes.assign(n,-1);
    inside.fill(0);
    std::vector<int> free(kFlats,3);
    for (auto house:housing.houses) free.push_back(house.beds);
    stats.capacity=3*kFlats+housing.beds();
    stats.dwellings=int(free.size());
    stats.archived=int(history.size())-n;
    auto put=[&](int id,int unit) {
        homes[id]=unit; --free[unit];
        if (unit<kFlats) ++inside[unit];
    };
    for (int i=0;i<kMaxCommuters;++i) put(kTownSlots+i,i);
    int shore=kFlats;
    for (int id:locals) {
        while (shore<int(free.size()) && !free[shore]) ++shore;
        if (shore==int(free.size())) break;
        put(id,shore);
        // Spread the limited number of physical walkers across entrances.
        const int door=housing.houses[shore-kFlats].number/100;
        while (shore<int(free.size()) && housing.houses[shore-kFlats].number/100==door) ++shore;
    }
    for (int size:{3,2}) {
        int unit=0;
        for (int id=0;id<n;++id) {
            const auto group=parties[id%kTownSlots];
            if (homes[id]>=0 || (id>=kTownSlots && id<2*kTownSlots) ||
                group.leader!=id%kTownSlots || group.last-group.leader+1!=size ||
                group.kind==Group::Friends || id+size>n) continue;
            while (unit<int(free.size()) && free[unit]<size) ++unit;
            if (unit==int(free.size())) break;
            for (int j=0;j<size;++j) put(id+j,unit);
        }
    }
    int id=0;
    for (int pass=0;pass<3;++pass) for (int i=kFlats;i<int(free.size())+kFlats;++i) {
        int unit=i%int(free.size());
        while (free[unit] && (unit>=kFlats || free[unit]>=3-pass)) {
            while (id<n && homes[id]>=0) ++id;
            if (id==n) break;
            put(id,unit);
        }
    }
    // Restore leases after assigning reserved homes. Only move into vacancies,
    // including after changes to the number of homes in a map update.
    // Everybody with a lease leaves first and moves in after: the homes they were given and their
    // leases together are what stood when it was saved, so there is room for each in any order.
    tenants.assign(free.size(),0);
    for (int unit:homes) if (unit>=0) ++tenants[unit];
    std::vector<int> movers;
    for (int i=0;i<n;++i) {
        auto& lease=history[i].life.lease;
        if (lease<0) continue;
        if (homes[i]<0 || size_t(lease)>=free.size() || !may_move(i,lease)) { lease=-1; continue; }
        if (lease==homes[i]) continue;
        movers.push_back(i);
        --tenants[homes[i]]; if (homes[i]<kFlats) --inside[homes[i]];
    }
    for (int i:movers) {
        int& lease=history[i].life.lease;
        if (tenants[lease]>=beds(lease)) {                 // (fewer homes than when it was saved: back, or wherever there is room)
            int to=homes[i];
            for (int u=0;tenants[to]>=beds(to) && u<int(free.size());++u) to=u;
            lease=to;
        }
        homes[i]=lease; ++tenants[lease]; if (lease<kFlats) ++inside[lease];
    }
    stats.tenants=stats.residentsHome=0;
    for (int total:inside) stats.tenants+=total;
    stats.residentsHome=stats.tenants;
}
}
