#pragma once
#include <algorithm>
#include <cmath>

namespace vibe::northbank {
constexpr float start=205000.f;
// Metres along the lap and side (+1 right). Also read by tools/track/make_northbank.py.
struct Strip { int first,last,side; };
constexpr Strip kerbs[]={
    {385,475,1}, {456,570,-1}, {624,760,-1}, {745,845,1},
    {900,975,1}, {998,1160,-1}, {1200,1350,1}, {1390,1470,-1},
    {1620,1800,-1}, {1790,1900,1}, {2120,2310,-1}, {2370,2550,1},
    {2540,2610,-1}, {2680,2820,-1}, {2960,3140,-1}, {3190,3320,-1},
    {3300,3400,1}, {3500,3590,-1}, {3590,3750,1}, {3740,3830,-1},
    {3870,3980,-1}, {4070,4150,1}, {4190,4390,-1}, {4380,4520,1}
};

// A bevelled concrete rumble strip, feathered over six metres at each end.
// The road shader supplies the pavement beneath the raised mesh.
inline float kerb(float lap,float lateral) {
    const float x=std::abs(lateral)-5.20f;
    if (x<=0 || x>=1.32f) return 0;
    for (const auto& k:kerbs) if (lap>=k.first && lap<=k.last && lateral*k.side>0) {
        const float ends=std::min({1.f,(lap-k.first)/6.f,(k.last-lap)/6.f});
        const float bevel=std::min({1.f,x/.46f,(1.32f-x)/.30f});
        return ends*bevel*(.064f-.016f*std::cos((lap-k.first)*3.14159265f));
    }
    return 0;
}
} // namespace vibe::northbank
