#pragma once
#include <cstdint>
#include <iosfwd>
#include <map>
#include <string>

namespace vibe::npc::town {
enum class Hobby : uint8_t { Cycling, Photography, Dancing, Jazz, Gardening, Hiking, Painting, Football, Other };
struct Profile {
    std::string name, job, hobby;
    int age=0;
    bool outgoing=false;
};
enum class Interaction { Hello, Chat, Help, Invite, Leave, Reject, Cancel };
struct Bond {
    int meetings=0, trust=0, helped=0;
    Interaction last=Interaction::Hello;
};
struct Contact {
    Profile person;
    Bond bond;
    int reputation=0, remaining=0;
    bool following=false, busy=false, issuer=false, counts=false;
    std::string topic;
    std::string aim, people;            // what he works at these days; who he is close to (npc/lives.h)
    bool willing() const { return bond.trust>= (person.outgoing?1:2) && reputation>=-2; }
};
struct Community {
    std::map<int,Profile> custom;
    std::map<int,Bond> bonds;
    std::map<int,int> reputation;
    // Each errand introduces the player to one or two distinct neighbours.
    int issuer=0, first=0, goal=0;
    bool configure(std::istream& in);
    Hobby hobby(int id,uint32_t key) const;
    int age(int id,uint32_t key) const;
    Contact describe(int id,uint32_t key,int district,int job) const;
    bool interact(int id,int district,int home,Interaction action,const Contact& before);
    void write(std::ostream& out) const;
    bool read(std::istream& in,int population);
};
}
