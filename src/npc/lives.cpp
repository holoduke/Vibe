// The residents' goals and the people they are something to: the rules are npc/lives.h, here they meet the town's books.
#include "npc/town.h"

namespace vibe::npc::town {
namespace {
uint32_t pair_key(uint32_t a,uint32_t b) { return hash(std::min(a,b)*31u+std::max(a,b)); }
float suits(const Character& a,const Character& b,bool shared) {
    return .22f*(a.loyalty+b.loyalty)+.10f*(a.patience+b.patience)-.18f*(a.aggression+b.aggression)+(shared ? .12f : 0.f)-.14f;
}
}

const char* goal_words(const Aim& a, uint32_t key, int n) {
    const bool well = a.progress >= 60;
    const int k = n & 1;
    switch (a.what()) {
    case Goal::Save: {
        static const char* const start[] = { "I'm putting money aside for a bicycle.", "I'm saving for a proper camera.", "There's a guitar I want. I'm saving up for it.", "I'm saving for a trip off the island.", "I'm saving up for my own car. It takes forever." };
        static const char* const soon[] = { "One more week and I can buy that bicycle.", "I've almost got the money for the camera.", "That guitar is nearly mine.", "I've nearly saved enough for my trip.", "Almost there. Soon I'll drive my own car!" };
        const Thing t = wish(key, a);
        return t == Thing::Count ? nullptr : well ? soon[int(t)] : start[int(t)]; }
    case Goal::Career: return well ? (k ? "My boss says the promotion is close." : "I think I'm getting that better job.") : (k ? "I'm working hard. I want a better position." : "I don't want to do this job forever. I'm moving up.");
    case Goal::MakeUp: return "I had a row with somebody. I want to put it right.";
    case Goal::Company: return well ? "I'm getting to know people here. It feels like home now." : (k ? "I'd like to know more people around here." : "I'm trying to get out more. Meet people.");
    case Goal::Love: return well ? "I'm seeing somebody. Don't tell the others yet!" : (k ? "Honestly? I'd like to meet somebody." : "It's a bit quiet at home, all by myself.");
    case Goal::Master: return well ? "I practise every day. I'm getting really good at it." : (k ? "I'm learning something new. Badly, for now." : "I want to get good at one thing this year.");
    case Goal::Fit: return well ? "I can walk up to the castle without stopping now!" : (k ? "I'm getting back in shape. My legs hate me." : "Every day a long walk. Doctor's orders.");
    case Goal::Unwind: return "It's all been a bit much. I'm taking it slowly.";
    default: return nullptr;
    }
}

// Who it could become something with: once, from everybody who is not in a couple or a family already and is looking, people
// of about the same age, one with the next. Like the friends of a hobby (pair_interests) nothing that is saved or changes.
void Population::pair_hearts() {
    hearts.assign(size_t(stats.population),-1);
    std::array<int,8> waiting; waiting.fill(-1);
    for (int id=0;id<stats.population;++id) {
        const auto kind=parties[id%kTownSlots].kind;
        if (kind==Group::Family || kind==Group::Couple || chance(key(id),21)>.72f) continue;
        const int band=std::clamp((community.age(id+1,key(id))-18)/8,0,7);
        int& other=waiting[band];
        if (other<0) other=id;
        else { hearts[id]=other; hearts[other]=id; other=-1; }
    }
}

Kin Population::bond(int a,int day) const {
    const int b=size_t(a)<hearts.size() ? hearts[a] : -1;
    return b<0 ? Kin::Stranger : chapter(pair_key(key(a),key(b)),suits(character(a),character(b),club[a]==b),day);
}

Kin Population::kin(int a,int b,int day) const {
    if (a==b || a<0 || b<0 || a>=stats.population || b>=stats.population) return Kin::Stranger;
    const auto& h=history[a];
    // What happened between them comes first.
    if (h.pending==Story::Dispute && h.contact==uint32_t(b+1)) return Kin::Rival;
    if (household(a)==household(b)) {
        switch (parties[a%kTownSlots].kind) {
        case Group::Couple: return Kin::Partner;
        case Group::Family: return Kin::Family;
        case Group::Friends: return Kin::Friend;
        default: break;
        }
    }
    const auto pair=pair_key(key(a),key(b));
    if (size_t(a)<hearts.size() && hearts[a]==b) {
        const auto k=bond(a,day);
        if (k!=Kin::Stranger) return k;
    }
    if (h.friend_id==uint32_t(b+1) && h.meetings>=2) return Kin::Friend;
    if (colleagues[a]==b || club[a]==b) return company_of(pair,suits(character(a),character(b),club[a]==b),day);
    return h.friend_id==uint32_t(b+1) || h.life.companion==b+1 ? Kin::Known : Kin::Stranger;
}

std::vector<Tie> Population::ties(int id,int day) const {
    std::vector<Tie> all;
    if (id<0 || id>=stats.population) return all;
    auto add=[&](int who) {
        if (who<0 || who>=stats.population || who==id) return;
        for (const auto& t:all) if (t.who==who) return;
        const auto k=kin(id,who,day);
        if (k!=Kin::Stranger) all.push_back({who,k});
    };
    const auto& h=history[id];
    if (h.contact) add(int(h.contact)-1);
    if (size_t(id)<hearts.size()) add(hearts[id]);
    const auto& group=parties[id%kTownSlots];
    if (group.kind!=Group::Solo && household(id)!=id) add(household(id));
    if (group.kind!=Group::Solo) for (int slot=group.leader;slot<=group.last;++slot) {
        const int who=id-id%kTownSlots+slot;
        if (who<stats.population && household(who)==household(id)) add(who);
    }
    if (h.friend_id) add(int(h.friend_id)-1);
    add(club[id]); add(colleagues[id]);
    return all;
}

int Population::partner(int id,int day) const {
    const auto kind=parties[id%kTownSlots].kind;
    if (kind==Group::Couple) {
        const auto& g=parties[id%kTownSlots];
        const int who=id-id%kTownSlots+(id%kTownSlots==g.leader ? g.last : g.leader);
        if (who!=id && who<stats.population && household(who)==household(id)) return who;
    }
    const int who=size_t(id)<hearts.size() ? hearts[id] : -1;
    return who>=0 && together(kin(id,who,day)) ? who : -1;
}

// In the evening (settle: once a day, in his own order of days). Reads his own books only: a resident who was away for a
// month has had the same month as one whose every minute was watched.
void Population::live(int id,int date) {
    auto& h=history[id];
    auto& l=h.life;
    auto& a=l.aim;
    const auto c=character(id);
    Evening e;
    e.worked=l.paidDay==date;
    e.employed=employed(id,date);
    e.met=l.lastGathering>(date-1)*1440+1350;             // (since the evening before)
    e.row=h.pending==Story::Dispute;
    e.cash=h.cash; e.stress=l.stress; e.age=community.age(id+1,key(id));
    e.friends=int(h.meetings>=2)+int(h.affinity>1);
    e.confidence=c.confidence; e.sociability=c.sociability; e.discipline=c.discipline;
    e.curiosity=c.curiosity; e.empathy=c.empathy;
    e.luck=hash(key(id)^uint32_t(date)*0x51d7u);
    const int heart=size_t(id)<hearts.size() ? hearts[id] : -1;
    if (heart>=0) { e.heart=kin(id,heart,date); e.alone=!together(e.heart); }
    if (a.what()!=Goal::None) {
        switch (further(a,e,date,key(id),h.cash)) {
        case Turn::Reached:
            ++a.reached; ++stats.goals; h.feeling=std::min(8,h.feeling+4); l.stress=std::max(0,l.stress-2);
            a.goal=0; a.since=date; a.progress=0;
            return;                                  // (an evening to enjoy it)
        case Turn::Dropped:
            ++a.dropped; h.feeling=std::max(-8,h.feeling-1);
            a.goal=0; a.since=date; a.progress=0;
            return;
        case Turn::On: return;
        }
    }
    a.goal=int(choose(e,a)); a.since=date; a.progress=0;
}

// Nobody begins on the day the world does: he had a goal already, and was some way with it.
void Population::begin(int id,int date) {
    auto& a=history[id].life.aim;
    if (a.since>=0) return;
    const auto k=key(id);
    const auto c=character(id);
    a.skill=int(60.f*chance(k,31)*c.curiosity); a.fitness=int(70.f*chance(k,32));
    a.rank=employed(id,date) ? int(2.6f*chance(k,33)*(.4f+.6f*c.discipline)) : 0;
    a.owns=int(k>>9)&int(k>>17)&7;                    // (a bicycle, a camera, a guitar: one in four has each)
    Evening e;
    e.employed=employed(id,date); e.age=community.age(id+1,k); e.luck=hash(k^0x77u);
    e.confidence=c.confidence; e.sociability=c.sociability; e.discipline=c.discipline; e.curiosity=c.curiosity; e.empathy=c.empathy;
    const int heart=size_t(id)<hearts.size() ? hearts[id] : -1;
    if (heart>=0) { e.heart=kin(id,heart,date); e.alone=!together(e.heart); }
    a.goal=int(choose(e,a)); a.since=date;
    const float way=chance(k,34);
    if (a.what()==Goal::Save) {
        if (const Thing t=wish(k,a); t!=Thing::Count) { a.savings=int(way*.8f*float(kCost[int(t)])); a.progress=a.savings*100/kCost[int(t)]; }
    } else if (a.what()==Goal::Master) a.progress=a.skill;
    else if (a.what()==Goal::Fit) { a.fitness=std::min(a.fitness,60); a.progress=a.fitness*100/80; }
    else a.progress=int(way*70.f);
}

// What he says when somebody asks how his day is: of his goal or of the one he goes with, by turns.
int Population::small_talk(int a,int b) const {
    const int day=std::max(0,minute)/1440;
    const auto luck=hash(key(a)^key(b)^uint32_t(minute/20));
    switch (kin(a,b,day)) {
    case Kin::Partner: return luck&1 ? 37 : 39;
    case Kin::Date: return luck&1 ? 41 : 43;
    case Kin::Strain: return 45;
    case Kin::Ex: return 47;
    case Kin::Rival: return history[a].contact==uint32_t(b+1) ? 0 : 49;
    case Kin::Friend: case Kin::Family: case Kin::Known: break;
    default: return 0;
    }
    if (luck%5>2) return 0;
    switch (history[a].life.aim.what()) {
    case Goal::Save: return 51;
    case Goal::Career: return 53;
    case Goal::Love: return 55;
    case Goal::Fit: return 57;
    case Goal::Master: return 59;
    case Goal::Unwind: return 61;
    default: return 0;
    }
}

std::string Population::aim_words(int id) const {
    if (id<0 || id>=stats.population) return {};
    const auto& a=history[id].life.aim;
    const char* words=goal_words(a,key(id),int(hash(key(id)^uint32_t(a.since))>>4));
    return words ? words : a.reached ? "Nothing big, for once. I just got where I wanted to be." : "Oh, taking it one day at a time.";
}

// Who he is close to and who he keeps away from.
std::string Population::people_words(int id) const {
    if (id<0 || id>=stats.population) return {};
    const auto all=ties(id,std::max(0,minute)/1440);
    auto name=[&](int who) { return community.describe(who+1,key(who),0,0).person.name; };
    std::string dear, sour;
    int family=0;
    for (const auto& t:all) switch (t.kin) {
        case Kin::Partner: dear=shares(id) ? "I live with "+name(t.who)+"." : "I'm with "+name(t.who)+"."; break;
        case Kin::Date: dear="I'm seeing "+name(t.who)+". It's early days."; break;
        case Kin::Strain: dear=name(t.who)+" and I are going through a rough patch."; break;
        case Kin::Family: ++family; break;
        case Kin::Ex: sour=" It didn't work out with "+name(t.who)+"."; break;
        case Kin::Rival: sour=" I stay out of "+name(t.who)+"'s way."; break;
        default: break;
    }
    if (dear.empty() && family) dear="My family, mostly. We live together.";
    for (const auto& t:all) if (t.kin==Kin::Friend) { dear+=(dear.empty() ? "" : " ")+name(t.who)+" is a good friend."; break; }
    if (dear.empty()) for (const auto& t:all) if (t.kin==Kin::Known) { dear="I know "+name(t.who)+" a little. That's about it."; break; }
    if (dear.empty()) dear="Nobody much, to be honest.";
    return dear+sour;
}

std::string Population::home_words(int id) const {
    if (id<0 || id>=stats.population || homes.empty()) return {};
    const auto& l=history[id].life;
    if (l.arrears) return "Rent is due again. I'm trying to keep enough aside for food.";
    auto name=[&](int who) { const auto n=community.describe(who+1,key(who),0,0).person.name; return n.substr(0,n.find(' ')); };
    if (shares(id)) return l.lease>=0 ? "I moved in with "+name(hearts[id])+". Two toothbrushes, one kettle." : name(hearts[id])+" moved in with me. The place finally feels like home.";
    if (!l.moves) return {};
    if (bond(id,std::max(0,minute)/1440)==Kin::Ex) return "I've got a place of my own again. It's quiet.";
    return "I found a more affordable apartment in the tower.";
}

std::string Population::own_words(int id) const {
    if (id<0 || id>=stats.population || minute<0) return {};
    const int day=minute/1440;
    const auto& a=history[id].life.aim;
    const auto pick=hash(key(id)^uint32_t(minute/240));
    auto name=[&](int who) { const auto n=community.describe(who+1,key(who),0,0).person.name; return n.substr(0,n.find(' ')); };
    const int heart=size_t(id)<hearts.size() ? hearts[id] : -1;
    if (pick%5<2) {
        if (heart>=0) switch (kin(id,heart,day)) {
            case Kin::Date: return pick&8 ? "I'm seeing "+name(heart)+" tonight. How do I look?" : name(heart)+" and I went out again. I like where this is going.";
            case Kin::Partner:
                if (shares(id)) return pick&8 ? name(heart)+" is cooking tonight. I'm bringing dessert." : "Living with "+name(heart)+" is lovely. The bathroom is the only battlefield.";
                return pick&8 ? name(heart)+" and I are doing really well." : "I should get something nice for "+name(heart)+".";
            case Kin::Strain: return name(heart)+" and I aren't talking much right now. It'll pass. I hope.";
            case Kin::Ex: return "It's over between "+name(heart)+" and me. I'd rather not run into each other.";
            default: break;
        }
        else if (const int with=partner(id,day);with>=0) return pick&8 ? name(with)+" is cooking tonight. I'm bringing dessert." : "Have you seen "+name(with)+"? We were going to walk home together.";
    } else if (pick%5==2 && colleagues[id]>=0) switch (kin(id,colleagues[id],day)) {
        case Kin::Friend: return "Work's fine as long as "+name(colleagues[id])+" is there too.";
        case Kin::Rival: return name(colleagues[id])+" at work drives me up the wall.";
        default: break;
    } else if (pick%5==3 && a.master()) return "People ask me for lessons these days. Imagine that.";
    const char* words=goal_words(a,key(id),int(pick>>4));
    return words ? words : "";
}
}
