#include "npc/town.h"

namespace vibe::npc::town {
// Only the time of day is supplied by the engine. A large backwards jump
// crosses midnight. Small clock corrections never replay a paid shift.
void Population::observe(float hour) {
    if (!std::isfinite(hour)) return;
    const int local=std::clamp(int(hour*60.f),0,1439);
    int target=minute<0 ? local : minute-minute%1440+local;
    if (minute-target>360) target+=1440;
    if (target>minute) minute=target;
}

uint32_t Population::timetable(int id) const {
    // Shared mealtimes and outings, independent work and personality.
    // A tower move must not shift a deadline across today's watermark.
    const auto homeKey=homes.empty() || unit(id)>=0 ? key(household(id)) : hash(seed+address(id));
    return (key(id)&~255u)|(homeKey&255u);
}

Day Population::day(int id,float hour,float fair) const {
    auto d=plan(id,hour,fair,cold);
    const auto& l=history[id].life;
    if (l.lastMeal>=0 && minute-l.lastMeal<150)
        d.hunger*=std::clamp(float(minute-l.lastMeal)/150.f,0.f,1.f);
    else if (!l.pantry && minute-l.lastMeal>360) d.hunger=std::max(.85f,d.hunger);
    d.mood=std::clamp(d.mood-.055f*l.stress+.04f*history[id].feeling,-1.f,1.f);
    const bool recentlyMet=l.lastGathering>=0 && minute-l.lastGathering<90;
    if (recentlyMet) d.company*=.55f;
    d.hobby=hobby(id);
    d.goal=l.aim.what();
    const int today=std::max(0,minute)/1440;
    // Urgent needs displace leisure, never a shift or medical leave.
    if (on_leave(id,minute)) d.intent=Intent::Recover;
    else if (d.sleeping) d.intent=Intent::Sleep;
    else if (d.routine==Routine::Home) d.intent=Intent::Home;
    else if (d.routine==Routine::Work) d.intent=Intent::Work;
    else if (hour>=8 && hour<19 && l.pantry<=1 && history[id].cash>=4) d.intent=Intent::Shop;
    else if (d.routine==Routine::Lunch || d.hunger>.75f) d.intent=Intent::Meal;
    else if (l.stress>=6 || d.fatigue>.8f || limping(id)) d.intent=Intent::Rest;
    else if (!recentlyMet && (d.routine==Routine::Meet || (hour>=18 && history[id].contact)))
        d.intent=Intent::Social;
    else {
        // His free hours, toward what he is after (npc/lives.h).
        d.intent=Intent::Hobby;
        switch (d.goal) {
        case Goal::MakeUp: case Goal::Company: case Goal::Love: if (hour>=10 && !recentlyMet) d.intent=Intent::Social; break;
        case Goal::Unwind: d.intent=Intent::Rest; break;
        case Goal::Fit: if (hour<11 || hour>=16) d.hobby=Hobby::Hiking; break;
        default: break;
        }
    }
    if (d.intent==Intent::Social || d.intent==Intent::Hobby || d.intent==Intent::Meal) {
        d.with=d.goal==Goal::MakeUp && history[id].contact ? int(history[id].contact)-1 : partner(id,today);
        if (d.with<0 && l.companion) d.with=l.companion-1;
    }
    return d;
}

float Population::driver_strain(int id) const {
    if (id<0 || id>=stats.population) return 0.f;
    const auto& l=history[id].life;
    const float hungry=!l.pantry && minute-l.lastMeal>360 ? .25f : 0.f;
    float strain=.06f*l.stress+hungry;
    if (const auto* record=continuity.find(id)) {
        if (record->care.limping(minute)) strain+=.5f;
        for (const auto& m:record->memories) strain=std::max(strain,m.strength(minute));
    }
    return std::min(strain,1.f);
}

// Pair people with the same interest once at population creation or
// profile reload. A leftover member can join a pair. This is a standing
// acquaintance, separate from the friend earned by repeated encounters.
void Population::pair_interests() {
    club.assign(stats.population,-1);
    std::array<int,int(Hobby::Other)> last{}, first{};
    last.fill(-1); first.fill(-1);
    for (int id=0;id<stats.population;++id) {
        const auto interest=hobby(id);
        if (interest==Hobby::Other) continue;
        const int i=int(interest);
        if (first[i]<0) first[i]=id;
        if (last[i]<0) last[i]=id;
        else {
            club[id]=last[i]; club[last[i]]=id;
            last[i]=-1;
        }
    }
    for (int i=0;i<int(last.size());++i)
        if (last[i]>=0 && first[i]!=last[i]) club[last[i]]=first[i];
}

int Population::guest(int id,int time) const {
    const auto& h=history[id];
    const auto& group=parties[id%kTownSlots];
    const int head=household(id);
    const bool reserved=!homes.empty() && id>=kTownSlots && id<2*kTownSlots;
    const int family=group.last>group.leader && group.leader>=0 && !reserved ?
        (id==head ? head+1 : head) : -1;
    const int friendId=int(h.friend_id)-1;
    // Some evenings are for the club. Keep the choice independent of
    // settlement order, including when a friend is still catching up.
    const bool outing=(time/1440)%3==1;
    // (whom he goes out with, two evenings in three: npc/lives.h)
    const int heart=(time/1440)%3!=2 ? partner(id,time/1440) : -1;
    for (int peer:{outing ? club[id] : -1, heart, family, friendId, club[id], colleagues[id]}) {
        if (peer<0 || peer>=stats.population || peer==id || on_leave(peer,time)) continue;
        if (h.pending==Story::Dispute && h.contact==uint32_t(peer+1)) continue;
        return peer;
    }
    return -1;
}

bool Population::can_visit(int id,int host,int time) const {
    if (id==host || host<0 || host>=stats.population || on_leave(id,time)) return false;
    const auto* record=continuity.find(host);
    if (record && record->care.off(time) && (time<record->care.discharge ||
        (record->care.visitor!=id && record->helper!=id))) return false;
    // A real visit occupies both calendars. Do not ring the bell again
    // immediately after leaving, or wake a sleeping household.
    const auto free=[&](int person) {
        const int last=history[person].life.lastGathering;
        return last<0 || time-last>=90;
    };
    return free(id) && free(host) && !plan(host,(time%1440)/60.f,1.f,0.f).sleeping;
}

float Population::visit_score(int id,int host,float metres) const {
    const auto& h=history[id];
    const auto* record=continuity.find(host);
    const uint32_t who=uint32_t(host+1);
    float score=metres;
    if (record && record->care.off(minute) && (record->care.visitor==id || record->helper==id)) score-=300;
    if (h.contact==who && h.pending!=Story::None) score-=120;
    if (h.friend_id==who) score-=60;
    score-=50.f*drawn(kin(id,host,std::max(0,minute)/1440));
    if (club[id]==host || (hobby(id)!=Hobby::Other && hobby(id)==hobby(host))) score-=15;
    if (colleagues[id]==host || h.life.companion==host+1) score-=20;
    return score;
}

void Population::doorstep_visit(int id,int host,float now) {
    // An indoor host may still be waiting for the background sweep.
    // Saved encounter times must not pass either person's watermark.
    settle(id,minute);
    settle(host,minute);
    for (int person:{id,host}) {
        auto& l=history[person].life;
        l.lastGathering=minute;
        l.companion=(person==id ? host : id)+1;
        l.stress=std::max(0,l.stress-2);
        l.lastPlace=district(host);
        if (!homes.empty()) l.visit=homes[host];
    }
    encounter(id,host,false,now);
    ++stats.gatherings;
}

namespace {
enum Deadline : int {
    Breakfast=450, StartWork=480, Lunch=775, FinishWork=1005,
    Groceries=1035, Dinner=1125, Gather=1215, Night=1350
};
constexpr auto nextDeadline=[] {
    std::array<int16_t,1441> table{};
    int start=0;
    for (int t:{Breakfast,StartWork,Lunch,FinishWork,Groceries,Dinner,Gather,Night})
        while (start<=t) table[start++]=int16_t(t);
    while (start<=1440) table[start++]=1440+Breakfast;
    return table;
}();
}

void Population::settle(int id,int until) {
    auto& h=history[id];
    auto& l=h.life;
    if (until<=l.through) return;
    if (l.aim.since<0) begin(id,(l.through+1)/1440);

    const int offset=int((timetable(id)&255)%91)-45;
    const int first=(l.through+1)/1440;
    // The usual ten-minute update crosses no deadline. Look up the next
    // one in household time before computing workplaces or destinations.
    // Longer absences still replay every crossed day in chronological order.
    const bool driver=commuter(id);
    const int startWork=driver ? shift_start(id-kTownSlots)-offset : StartWork;
    const int finishWork=driver ? startWork+510 : FinishWork;
    if (first==until/1440) {
        const int base=first*1440+offset;
        const int start=std::clamp(l.through+1-base,0,1440);
        const auto due=[&](int t) { return base+t>l.through && base+t<=until; };
        if (base+nextDeadline[start]>until && !(driver && (due(startWork) || due(finishWork)))) {
            l.through=until;
            dirty=true;
            return;
        }
    }
    const int home=district(id);
    for (int date=first;date<=until/1440;++date) {
        const int base=date*1440+offset;
        const bool employed=workday(id,date) && !on_leave(id,base+startWork);
        auto crossed=[&](int t) { return base+t>l.through && base+t<=until; };
        auto meal=[&](int t,int place) {
            if (!crossed(t)) return;
            l.lastPlace=place;
            const auto* record=continuity.find(id);
            if (record && record->care.off(base+t) && base+t<record->care.discharge) {
                // Inpatient meals don't empty the pantry at home.
                ++l.meals; ++stats.meals;
                l.lastMeal=base+t; l.stress=std::max(0,l.stress-1);
            } else if (l.pantry) {
                --l.pantry; ++l.meals; ++stats.meals;
                l.lastMeal=base+t; l.stress=std::max(0,l.stress-1);
            } else {
                ++l.missed; ++stats.missedMeals;
                l.stress=std::min(10,l.stress+2);
            }
        };
        if (startWork>=Breakfast) meal(Breakfast,home);
        if (employed && crossed(startWork) && l.paidDay<date) {
            if (!h.worked) {
                h.cash=std::min(150,h.cash+wage(id));
                ++l.shifts; ++stats.shifts;
            }
            h.worked=true; l.paidDay=date;
            l.stress=std::min(10,l.stress+2);
        }
        if (startWork<Breakfast) meal(Breakfast,employed ? destination(id,Routine::Work) : home);
        const bool atLunch=employed && !on_leave(id,base+Lunch);
        meal(Lunch,atLunch ? destination(id,Routine::Work) : home);
        if (crossed(Lunch) && atLunch && colleagues[id]>=0 && workday(colleagues[id],date) &&
            !on_leave(colleagues[id],base+Lunch)) l.companion=colleagues[id]+1;
        if (crossed(finishWork)) h.worked=false;
        // Household groceries come from the background economy. Visible
        // checkout purchases refill the same pantry and can skip this order.
        if (crossed(Groceries) && l.pantry<=1 && h.cash>=4) {
            h.cash-=4; l.pantry+=6; ++l.groceries; ++stats.groceries;
        }
        meal(Dinner,home);
        if (crossed(Gather) && on_leave(id,base+Gather)) {
            visit(id,base+Gather);
        } else if (crossed(Gather) && (l.lastGathering<0 || base+Gather-l.lastGathering>=90)) {
            const int peer=guest(id,base+Gather);
            if (peer>=0 && (hash(key(std::min(id,peer))+uint32_t(date))%3)!=0) {
                if (l.companion==peer+1 && h.pending==Story::None) h.affinity=std::min(4,h.affinity+1);
                l.companion=peer+1; l.lastGathering=base+Gather;
                l.stress=std::max(0,l.stress-2);
                if (!homes.empty()) { l.visit=homes[peer]; l.lastPlace=district(peer); }
                ++stats.gatherings;
            }
        }
        if (crossed(Night)) {
            l.stress=std::max(0,l.stress-3);
            h.feeling+=(h.feeling<0)-(h.feeling>0);
            h.news+=(h.news<0)-(h.news>0);
            // Income support keeps residents without shifts able to eat.
            if (!this->employed(id,date) && h.cash<8) h.cash+=4;
            ++l.nights; l.lastPlace=home;
            live(id,date);
            if (!homes.empty() && date%7==6) renew(id,date);
        }
    }
    l.through=until;
    dirty=true;
}
}
