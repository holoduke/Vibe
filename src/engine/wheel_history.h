#pragma once
#include "engine/flat_spot.h"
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
    // Shoulder temperatures relative to the mean. The centre carries
    // the opposite sum so moving the load across the patch conserves heat.
    float inner=0, outer=0, carcass=24, disc=24;
    FlatSpot spot{};
    float band(int i) const {
        return std::clamp(tread+(i==0 ? inner:i==1 ? -inner-outer:outer),24.f,235.f);
    }
    bool detailed() const { return inner!=0 || outer!=0 || carcass!=24 || spot.peak!=0; }
    uint8_t failures=0;
    enum : uint8_t { hose=1, shaft=2, burst=4 };

    float deflation() const {
        const float u=std::clamp(pressure/.75f,0.f,1.f);
        return 1.f-u*u*(3.f-2.f*u);
    }
    static float collapse(float arm) {
        const float u=std::clamp((arm-.76f)/.24f,0.f,1.f);
        return u*u*(3.f-2.f*u);
    }
    float supported_scale() const {
        return std::min(1.f-.28f*deflation(),1.f-.36f*collapse(std::max(lower,upper)));
    }
    // A fallen wheel still spans its original diameter along the tread.
    // Only the loss of air reduces that radius for contact with another car.
    float contact_scale(float supported) const {
        return std::max(lower,upper)>.76f ? std::max(supported,1.f-.28f*deflation()):supported;
    }
    float remote_scale(bool flat) const {
        // Older damage messages have a flat bit but no pressure sample.
        return flat && !changed() ? .72f:supported_scale();
    }

    // Both the local suspension and the replicated wheel turn around the
    // steered hub before roll. The two broken joints fold in opposite directions.
    float fold_angle(float mount_x) const {
        // Once both joints give, the lower one carries no weight. Blend
        // out the opposite tilt as it fails instead of flipping the axle
        // when two almost equal damage values exchange order.
        const float low=collapse(lower),high=collapse(upper);
        return (mount_x<0 ? -1.f:1.f)*(.84f*std::max(0.f,high-low)-.98f*low);
    }

    bool changed() const {
        return wear>0 || tread>24.01f || pressure!=1 || fluid<1 || lower || upper || rod || strut ||
            failures || std::abs(track_shift)>.001f || disc>24.01f || detailed();
    }
    bool valid() const {
        auto unit=[](float x){ return x>=0 && x<=1; };
        return unit(wear) && tread>=24 && tread<=235 && pressure>=0 && pressure<=1.2f &&
               unit(fluid) && unit(lower) && unit(upper) && unit(rod) && unit(strut) && failures<8 &&
               std::abs(track_shift)<=.256f && std::abs(inner)<=60 && std::abs(outer)<=60 &&
               carcass>=24 && carcass<=235 && disc>=24 && disc<=970 && spot.valid();
    }
    void replace_tyre(float inflation) {
        wear=inner=outer=0;
        tread=carcass=24;
        pressure=inflation;
        failures&=uint8_t(~burst);
        spot={};
    }
    void parked(float seconds,bool punctured=false,float cold_pressure=1.f) {
        if (!(seconds>0)) return;
        const float decay=std::exp(-.009f*seconds);
        tread=24+(tread-24)*decay;
        inner*=decay; outer*=decay;
        carcass=24+(carcass-24)*std::exp(-.004f*seconds);
        disc=24+(disc-24)*std::exp(-.006f*seconds);
        if (punctured || (failures & burst)) pressure=std::max(0.f,pressure-5.72f*seconds);
        else if (pressure>cold_pressure) pressure=cold_pressure+(pressure-cold_pressure)*decay;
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
