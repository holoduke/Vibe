#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe {
// A handover starts with a quiet suspension, without replaying the
// impulse that damaged it. Track shift also locates the remote hub.
struct WheelHistory {
    float tread=24, wear=0, pressure=1, fluid=1;
    float lower=0, upper=0, rod=0, strut=0;
    float track_shift=0;
    uint8_t failures=0;
    enum : uint8_t { hose=1, shaft=2, burst=4 };

    bool changed() const {
        return wear>0 || tread>24.01f || pressure!=1 || fluid<1 || lower || upper || rod || strut ||
            failures || std::abs(track_shift)>.001f;
    }
    bool valid() const {
        auto unit=[](float x){ return x>=0 && x<=1; };
        return unit(wear) && tread>=24 && tread<=235 && pressure>=0 && pressure<=1.2f &&
               unit(fluid) && unit(lower) && unit(upper) && unit(rod) && unit(strut) && failures<8 &&
               std::abs(track_shift)<=.256f;
    }
    void parked(float seconds) {
        const float decay=std::exp(-.009f*std::max(0.f,seconds));
        tread=24+(tread-24)*decay;
        if (failures & burst) pressure=std::max(0.f,pressure-5.72f*seconds);
        else if (pressure>1) pressure=1+(pressure-1)*decay;
        if (failures & hose) fluid=std::max(0.f,fluid-.08f*seconds);
    }
    // Standing water lifts part of the footprint. A worn tyre clears
    // less water and low pressure lowers the onset speed. Game tuning.
    float water_grip(float water,float speed,float load_ratio) const {
        if (water<=0) return 1;
        const float wet=std::clamp(water,0.f,1.f);
        const float limit=(29.f-8.f*wear)*std::sqrt(std::clamp(pressure,.45f,1.2f))
            *std::clamp(.85f+.15f*load_ratio,.75f,1.12f);
        const float t=std::clamp((std::abs(speed)/limit-.68f)/.66f,0.f,1.f);
        return 1.f-.09f*wet-.75f*wet*wet*t*t*(3-2*t);
    }
};
}
