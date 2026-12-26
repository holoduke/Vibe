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
    return workday(id,date) && shift(id-kMaxAgents,hour) &&
        !on_leave(id,date*1440+int(hour*60));
}
bool Population::employed(int id,int date) const {
    if (commuter(id) || (id>=0 && id<kMaxAgents && staff[id])) return true;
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
    return 12+market+(u>=kFlats ? 6 : u/80);
}
void Population::renew(int id,int date) {
    auto& h=history[id];
    auto& l=h.life;
    const int owing=rent(id,date)+l.arrears;
    const int payment=std::min(std::max(0,h.cash-6),owing);
    h.cash-=payment; l.rentPaid+=payment;
    l.arrears=std::min(84,owing-payment);
    if (!l.arrears) return;
    l.stress=std::min(10,l.stress+2);
    // Keep multi-person households together and commuter destinations fixed.
    const int old=homes[id];
    if (old<80 || old>=kFlats || parties[id%kMaxAgents].kind!=Group::Solo ||
        (id>=kMaxAgents && id<kMaxAgents+kMaxCommuters)) return;
    const int limit=old/80*80;
    for (int i=0;i<limit;++i) {
        const int to=(int(key(id)%limit)+i)%limit;
        if (tenants[to]>=3) continue;
        --tenants[old]; ++tenants[to];
        if (routine[id]==Routine::Home) { --inside[old]; ++inside[to]; }
        l.lease=homes[id]=to; ++l.moves;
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
    for (int i=0;i<kMaxCommuters;++i) put(kMaxAgents+i,i);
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
            const auto group=parties[id%kMaxAgents];
            if (homes[id]>=0 || (id>=kMaxAgents && id<2*kMaxAgents) ||
                group.leader!=id%kMaxAgents || group.last-group.leader+1!=size ||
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
    for (int u=0;u<kFlats;++u) tenants[u]=3-free[u];
    // Moves only descend rent bands. Apply the lowest departures first so
    // a vacancy created by an earlier move can be reused after a reload.
    for (int band=0;band<=kFlats/80;++band) for (int i=0;i<n;++i) {
        if (homes[i]/80!=band) continue;
        auto& lease=history[i].life.lease;
        const int old=homes[i];
        if (lease<0 || lease==old) continue;
        if (old<0 || old>=kFlats || tenants[lease]>=3 ||
            (i>=kMaxAgents && i<kMaxAgents+kMaxCommuters)) { lease=-1; continue; }
        --tenants[old]; ++tenants[lease];
        --inside[old]; ++inside[lease]; homes[i]=lease;
    }
    stats.tenants=stats.residentsHome=0;
    for (int total:inside) stats.tenants+=total;
    stats.residentsHome=stats.tenants;
}
}
