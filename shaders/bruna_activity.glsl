// Shared eruption clock. The animation clock repeats after 240 windows.
// Negative times represent either a parcel's birth or sound in flight.
#ifdef __cplusplus
#pragma once
#include <glm/common.hpp>
namespace vibe::volcano::activity {
using glm::floor;
using glm::smoothstep;
#endif
struct BrunaBurst {
    float age, pressure, pulse;
    int number;
};
#ifdef __cplusplus
inline
#endif
BrunaBurst brunaBurst(float seconds) {
    int window = int(floor(seconds/15.f));
    int n = (window%240+240)%240;
    float age = seconds-15.f*float(window)-.22f*float((n*7)%13);
    float pressure = 1.f-.055f*float((n*5+n/3)%11);
    float pulse = pressure*smoothstep(0.f,.44f,age)*(1.f-smoothstep(.65f,4.7f,age));
    return BrunaBurst(age,pressure,pulse,n);
}
#ifdef __cplusplus
} // namespace vibe::volcano::activity
#endif
