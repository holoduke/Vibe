#pragma once
#include "npc/sports.h"

namespace vibe::npc::fishing {
// Seconds on the faster retrieve. The float angler dwells longer and
// starts on a different beat. Both use the same normalized network clock.
inline float time(int style,float clock) {
    return 2.5f*sports::phase(clock+(style==sports::spinning ? 5.3f : 0.f));
}
struct Beat {
    float start;
    const char* name;
};
inline constexpr Beat actions[]{
    {0,"Checking the line"}, {1.8f,"Setting the grip"}, {2.65f,"Backswing"},
    {3.28f,"Casting"}, {3.76f,"Feeding line"}, {4.96f,"Watching the float"},
    {9.7f,"Twitching the lure"}, {12.8f,"Taking up slack"}, {15.9f,"Feeling a bite"},
    {18.2f,"Setting the hook"}, {19.1f,"Playing the fish"}, {22.6f,"Reeling in"},
    {26.1f,"Lifting the catch"}, {27.6f,"Releasing the fish"}, {29.2f,"Resetting"}
};
inline const char* activity(int style,float clock) {
    const float t=time(style,clock);
    const char* label=actions[0].name;
    for (auto beat:actions) {
        if (t<beat.start) break;
        label=beat.name;
    }
    return label;
}
} // namespace vibe::npc::fishing
