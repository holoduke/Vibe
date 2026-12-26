#include "npc/community.h"
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace vibe::npc::town {
bool Community::configure(std::istream& in) {
    std::map<int,Profile> next;
    std::string line;
    while (std::getline(in,line)) {
        std::istringstream s(line);
        s>>std::ws;
        if (s.eof() || s.peek()=='#') continue;
        int id;
        Profile p;
        auto valid=[](const std::string& v) {
            return !v.empty() && v.size()<=32 && v.find_first_not_of(" ")!=std::string::npos &&
                std::none_of(v.begin(),v.end(),[](unsigned char c){return c<32;});
        };
        if (!(s>>id>>p.age>>p.outgoing>>std::quoted(p.name)>>std::quoted(p.job)>>std::quoted(p.hobby)) ||
            !(s>>std::ws).eof() || id<1 || id>100000 || p.age<18 || p.age>110 ||
            !valid(p.name) || !valid(p.job) || !valid(p.hobby) || !next.emplace(id,p).second) return false;
    }
    if (!in.eof() || in.bad()) return false;
    custom.swap(next);
    return true;
}

namespace {
constexpr const char* interests[]={"cycling","photography","dancing","jazz","gardening","hiking","painting","football"};
}
Hobby Community::hobby(int id,uint32_t key) const {
    // Public resident numbers are one-based. Authored interests may be
    // more specific than the generated ones (e.g. street photography).
    const auto it=custom.find(id);
    if (it==custom.end()) return Hobby((key>>8)%8);
    for (int i=0;i<int(Hobby::Other);++i)
        if (it->second.hobby.find(interests[i])!=std::string::npos) return Hobby(i);
    return Hobby::Other;
}

int Community::age(int id,uint32_t key) const {
    const auto it=custom.find(id);
    return it==custom.end() ? 19+int((key>>12)%55) : it->second.age;
}

Contact Community::describe(int id,uint32_t key,int district,int job) const {
    static const char* names[]={"Robin","Sam","Sasha","Jules","Alex","Bo","Quinn","Noa","Casey","Lou","Remy","Kit","Drew","Jo","Charlie","Max"};
    static const char* family[]={"Marsh","Silva","Park","Chen","De Wit","Rahman","Bakker","Lane","Singh","Wood","Martin","Kim","Rossi","Vega","Jansen","Costa"};
    static const char* jobs[]={"Baker","Teacher","Barista","Nurse","Carpenter","Designer","Driver","Cook"};
    Contact c;
    if (auto it=custom.find(id);it!=custom.end()) c.person=it->second;
    else c.person={std::string(names[key%16])+" "+family[(key>>4)%16],jobs[job%8],interests[(key>>8)%8],
                   19+int((key>>12)%55),bool(key&2048)};
    if (auto it=bonds.find(id);it!=bonds.end()) c.bond=it->second;
    if (auto it=reputation.find(district);it!=reputation.end()) c.reputation=it->second;
    c.issuer=issuer==id;
    c.busy=issuer!=0;
    c.counts=issuer && id!=issuer && id!=first;
    c.remaining=issuer ? goal-int(first!=0) : 1+int(key%2);
    return c;
}

bool Community::interact(int id,int district,int home,Interaction action,const Contact& before) {
    if (id<=0 || (action==Interaction::Invite && !before.willing()) ||
        (action==Interaction::Help && (issuer || before.bond.helped)) ||
        (action==Interaction::Cancel && issuer!=id)) return false;
    auto& b=bonds[id];
    auto trust=[](Bond& who,int delta){ who.trust=std::clamp(who.trust+delta,-6,6); };
    auto tell=[&](int zone,int delta){ auto& r=reputation[zone]; r=std::clamp(r+delta,-6,6); };
    if (action==Interaction::Hello || action==Interaction::Chat) {
        if (!b.meetings || (action==Interaction::Chat && b.trust<2)) trust(b,1);
        if (issuer && id!=issuer && id!=first) {
            if (goal==2 && !first) first=id;
            else {
                auto& source=bonds.at(issuer);
                trust(source,3); ++source.helped;
                tell(district,2);
                if (home!=district) tell(home,1);
                issuer=first=goal=0;
            }
        }
    } else if (action==Interaction::Help) {
        issuer=id; goal=before.remaining;
    } else if (action==Interaction::Cancel) {
        issuer=first=goal=0;
    } else if (action==Interaction::Reject) {
        trust(b,-2); tell(district,-1);
        if (home!=district) tell(home,-1);
    }
    b.last=action;
    b.meetings=std::min(b.meetings+1,65535);
    return true;
}
void Community::write(std::ostream& out) const {
    out<<issuer<<' '<<first<<' '<<goal<<' '<<bonds.size()<<' '<<reputation.size()<<'\n';
    for (auto& [id,b]:bonds) out<<id<<' '<<b.meetings<<' '<<b.trust<<' '<<b.helped<<' '<<int(b.last)<<'\n';
    for (auto [zone,value]:reputation) out<<zone<<' '<<value<<'\n';
}
bool Community::read(std::istream& in,int population) {
    int count,zones;
    if (!(in>>issuer>>first>>goal>>count>>zones) || count<0 || count>population || zones<0 || zones>256) return false;
    for (int i=0;i<count;++i) {
        int id,last;
        Bond b;
        if (!(in>>id>>b.meetings>>b.trust>>b.helped>>last) || id<1 || id>population || bonds.count(id) ||
            b.meetings<1 || b.meetings>65535 || b.trust< -6 || b.trust>6 || b.helped<0 || b.helped>1 ||
            last<0 || last>int(Interaction::Cancel)) return false;
        b.last=Interaction(last); bonds.emplace(id,b);
    }
    for (int i=0;i<zones;++i) {
        int zone,value;
        if (!(in>>zone>>value) || zone<0 || zone>255 || value< -6 || value>6 || !reputation.emplace(zone,value).second) return false;
    }
    if (!issuer) return !first && !goal;
    return bonds.count(issuer) && !bonds.at(issuer).helped && (goal==1 || goal==2) &&
        (!first || (goal==2 && first!=issuer && bonds.count(first)));
}
}
