#pragma once
#include "game/race.h"

namespace vibe::game::race {
constexpr int grid=6, fleet=grid+1;
using Order=std::array<int,grid>;
enum class Format { Sprint, Qualifying, Championship };

struct Weekend {
    Format format=Format::Sprint;
    bool qualifying=false;
    int round=0;
    Order points{}, wins{}, slot{};
    float wait=0;
    void begin() {
        qualifying=format!=Format::Sprint;
        if (format==Format::Championship && round==3) { round=0; points={}; wins={}; }
        for (int i=0;i<grid;++i) slot[i]=i;
        wait=0;
    }
    void qualify(const std::array<Progress,grid>& lap,Order order) {
        // Unclassified drivers retain their track order at the back.
        std::stable_sort(order.begin(),order.end(),[&](int a,int b) {
            float x=lap[a].best_lap, y=lap[b].best_lap;
            return x>0 && (y<=0 || x<y);
        });
        for (int k=0;k<grid;++k) slot[order[k]]=k;
        qualifying=false;
    }
    void score(const Order& drivers,int classified) {
        if (format!=Format::Championship || qualifying || round>=3) return;
        constexpr int award[]={10,6,4,3,2,1};
        for (int k=0;k<std::min(grid,classified);++k) {
            points[drivers[k]]+=award[k];
            if (k==0) ++wins[drivers[k]];
        }
        ++round;
    }
    Order standings() const {
        Order order{0,1,2,3,4,5};
        std::stable_sort(order.begin(),order.end(),[&](int a,int b) {
            return points[a]!=points[b] ? points[a]>points[b] : wins[a]>wins[b];
        });
        return order;
    }
};

inline float wake(float s,float d,float length,const Other& car) {
    const float gap=wrap(car.s-s,length);
    if (gap<3 || gap>52 || car.speed<10) return 0;
    const float lateral=std::max(0.f,1.f-std::abs(car.d-d)/(1.65f+.024f*gap));
    return lateral*std::min(1.f,(52-gap)/45)*std::min(1.f,car.speed/24);
}

struct RaceControl {
    float yellow=0, safety=0, sector=0;
    void incident(float at,bool severe) {
        sector=at;
        yellow=6;
        if (severe) safety=std::max(safety,19.f);
    }
    void step(float dt) {
        yellow=std::max(0.f,yellow-dt);
        safety=std::max(0.f,safety-dt);
    }
    float limit(float s,float length) const {
        if (safety>0) return 21.f;
        if (yellow<=0) return 0;
        float distance=wrap_signed(sector-s,length);
        return distance>=-45 && distance<=140 ? 27.f : 0.f;
    }
};
} // namespace vibe::game::race
