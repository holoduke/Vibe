#pragma once
#include <algorithm>
#include <cmath>

namespace vibe::northbank {
constexpr float start=205000.f;
// Metres along the lap and side (+1 right). Also read by tools/track/make_northbank.py.
struct Strip { int first,last,side; };
// One inside edge at a time. Leave a gap for the car to change sides at
// each inflection. The bake checks the signed turn along the whole strip.
constexpr Strip kerbs[]={
    {386,570,-1}, {624,810,-1}, {850,1176,1}, {1200,1244,1},
    {1260,1388,-1}, {1406,1470,1}, {1598,1878,-1}, {2120,2306,-1},
    {2326,2590,1}, {2680,2820,-1}, {2960,3140,-1}, {3190,3400,-1},
    {3580,3840,1}, {3870,4028,-1}, {4050,4118,1}, {4144,4510,-1}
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
