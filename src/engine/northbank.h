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

constexpr Strip traps[]={
    {445,610,1}, {1050,1170,-1}, {1640,1800,1}, {2160,2320,1},
    {2390,2550,-1}, {2900,3020,1}, {3590,3810,-1}, {4220,4380,1}
};
constexpr float gravel_grip=.54f, gravel_drag=.18f;

// Match the two-metre rows of make_northbank.gravel_rows, including
// the short last row. Ease a wheel in over the partly buried edges.
inline float gravel(float lap,float lateral) {
    if (std::abs(lateral)<7.f || std::abs(lateral)>15.7f) return 0.f;
    for (const auto& k:traps) if (lap>k.first && lap<k.last && lateral*k.side>0) {
        const float a=k.first+2*int((lap-k.first)*.5f);
        const float b=std::min(a+2.f,float(k.last));
        auto edge=[&](float s) {
            return std::abs(lateral)<10.f ?
                std::abs(lateral)-(7.24f+.085f*std::sin(s*1.17f)+.065f*std::sin(s*.43f)) :
                (15.38f+.18f*std::sin(s*.87f)+.09f*std::sin(s*.37f))-std::abs(lateral);
        };
        const float inset=std::lerp(edge(a),edge(b),(lap-a)/(b-a));
        return std::clamp(std::min({inset/.55f,(lap-k.first)*.5f,(k.last-lap)*.5f}),0.f,1.f);
    }
    return 0.f;
}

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
