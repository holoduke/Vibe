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
    if (l.lastGathering>=0 && minute-l.lastGathering<90) d.company*=.55f;
    return d;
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

    const int offset=int((timetable(id)&255)%91)-45;
    const int first=(l.through+1)/1440;
    // The usual ten-minute update crosses no deadline. Look up the next
    // one in household time before computing workplaces or destinations.
    // Longer absences still replay every crossed day in chronological order.
    if (first==until/1440) {
        const int base=first*1440+offset;
        const int start=std::clamp(l.through+1-base,0,1440);
        if (base+nextDeadline[start]>until) {
            l.through=until;
            dirty=true;
            return;
        }
    }
    const int home=district(id);
    for (int date=first;date<=until/1440;++date) {
        const int base=date*1440+offset;
        const bool weekend=!homes.empty() && date%7>=5 && key(id)%4!=0;
        const bool employed=this->employed(id,date) && !weekend && !on_leave(id,base+StartWork);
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
        meal(Breakfast,home);
        if (employed && crossed(StartWork) && l.paidDay<date) {
            if (!h.worked) {
                h.cash=std::min(150,h.cash+wage(id));
                ++l.shifts; ++stats.shifts;
            }
            h.worked=true; l.paidDay=date;
            l.stress=std::min(10,l.stress+2);
        }
        meal(Lunch,employed ? destination(id,Routine::Work) : home);
        if (crossed(Lunch) && employed && colleagues[id]>=0)
            l.companion=colleagues[id]+1;
        if (crossed(FinishWork)) h.worked=false;
        // Household groceries come from the background economy. Visible
        // checkout purchases refill the same pantry and can skip this order.
        if (crossed(Groceries) && l.pantry<=1 && h.cash>=4) {
            h.cash-=4; l.pantry+=6; ++l.groceries; ++stats.groceries;
        }
        meal(Dinner,home);
        if (crossed(Gather) && on_leave(id,base+Gather)) {
            visit(id,base+Gather);
        } else if (crossed(Gather)) {
            const auto group=parties[id%kMaxAgents];
            int guest=h.friend_id ? int(h.friend_id)-1 : colleagues[id];
            if (group.leader>=0 && group.last>group.leader) {
                const int head=household(id);
                guest=id==head ? head+1 : head;
            }
            if (guest>=0 && guest<stats.population && guest!=id && !on_leave(guest,base+Gather) &&
                (hash(key(std::min(id,guest))+uint32_t(date))%3)!=0) {
                if (l.companion==guest+1) h.affinity=std::min(4,h.affinity+1);
                l.companion=guest+1; l.lastGathering=base+Gather;
                l.stress=std::max(0,l.stress-2);
                if (!homes.empty()) { l.visit=homes[guest]; l.lastPlace=district(guest); }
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
            if (!homes.empty() && date%7==6) renew(id,date);
        }
    }
    l.through=until;
    dirty=true;
}
}
