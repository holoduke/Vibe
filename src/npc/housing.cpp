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
    stats.tenants=stats.residentsHome=0;
    for (int total:inside) stats.tenants+=total;
    stats.residentsHome=stats.tenants;
}
}
