#pragma once

#include "game/hit_site.h"
#include <glm/glm.hpp>

namespace vibe::anim::reaction {

// Each performance starts in the live pose. A first key catches the impact,
// a second key loses support. Values are additive angles in degrees about
// model axes, so the same motion works on every build without scaling bones.
struct Key {
    float fold, lean, twist, chin;
    float arm, other_arm;       // outward spread, struck side first
    float reach, other_reach;   // forward swing
};
enum class Base { Head, Front, Back, Side, Gut, Spin, Knees, Leg, Walk, Live };
enum class Group { Head, Chest, Back, Flank, Belly, Shoulder, Hand, Thigh, Shin, Run, Seat, Low };
struct Take {
    const char* name;
    Base base;
    float end;                 // safe last sample of the source capture
    float seconds, catch_at;   // time to release, fraction at first key
    float drop, slide;         // m of knee yield and struck foot travel
    Key catch_pose, release;
};
using enum Base;
inline constexpr Take takes[] = {
    // Head. Short loss of tone, chin drops after the initial recoil.
    {"chin tuck", Head,.50f,.42f,.22f,.13f,0, {-3,2,2,-9, 5,4,-3,1}, {9,1,1,15, -3,-2,6,4}},
    {"head rolls aside", Head,.54f,.49f,.31f,.08f,0, {-4,8,-6,-5, 9,2,1,-7}, {4,13,-8,8, 1,6,-5,7}},
    {"loose knees", Knees,.48f,.44f,.24f,.18f,0, {1,-4,4,-8, 0,7,5,-4}, {12,-6,6,12, 4,0,9,2}},
    // High frontal impacts.
    {"heel stagger", Front,1.08f,1.02f,.25f,.07f,0, {-9,1,-4,-4, 17,8,-8,-6}, {-3,6,3,11, 6,15,6,4}},
    {"chest sinks", Knees,1.34f,1.24f,.19f,.11f,0, {-5,-3,5,0, 3,10,12,4}, {13,-4,1,9, -4,2,17,14}},
    {"broken stride", Walk,.89f,.81f,.32f,.11f,.05f, {-7,5,-7,-3, 10,2,-9,11}, {5,9,-9,6, 16,4,-6,15}},
    // From behind.
    {"pitch onto hands", Back,.68f,.65f,.34f,.06f,0, {8,0,3,-4, 4,6,-9,-8}, {12,-2,3,-5, 10,12,29,25}},
    {"shoulder leads", Back,.62f,.60f,.22f,.10f,.04f, {5,6,10,-3, 3,14,9,-4}, {11,12,14,4, -4,18,24,7}},
    {"late brace", Walk,.84f,.78f,.42f,.14f,0, {6,-4,-5,5, 12,0,-6,4}, {19,-7,-7,-3, 5,6,9,26}},
    // Ribs and lateral chest.
    {"side step", Side,.95f,.88f,.28f,.06f,.09f, {0,-5,3,-5, 6,17,-4,12}, {6,10,6,3, 17,4,8,-7}},
    {"fold over ribs", Gut,.81f,.76f,.30f,.11f,0, {3,5,-4,4, -4,10,8,2}, {12,14,-10,5, -6,8,12,20}},
    {"quarter turn", Spin,.85f,.82f,.33f,.08f,.04f, {-3,-2,-10,2, 14,2,-16,10}, {5,7,-16,8, 6,15,-9,21}},
    // Abdomen.
    {"guard stomach", Gut,1.01f,.99f,.26f,.08f,0, {11,0,2,7, -5,-3,14,12}, {8,4,5,4, -7,0,8,16}},
    {"sink to knees", Knees,1.62f,1.45f,.34f,.09f,0, {6,4,-3,4, 0,8,4,13}, {12,0,0,9, 8,6,17,19}},
    {"double over", Gut,.78f,.72f,.41f,.14f,.03f, {8,-6,5,-2, 9,0,-6,6}, {17,-8,8,6, 13,-4,12,18}},
    // Upper arm and shoulder.
    {"shoulder recoils", Spin,.91f,.86f,.24f,.05f,0, {-3,3,-11,-4, 24,3,-14,5}, {4,6,-12,6, 5,14,-7,14}},
    {"arm goes slack", Side,.83f,.79f,.24f,.10f,.03f, {-2,-6,-6,2, 12,17,-5,4}, {6,12,-4,6, -7,19,-9,14}},
    {"turn and reach", Spin,.74f,.72f,.38f,.09f,0, {5,4,7,-3, 7,4,9,-2}, {8,6,14,2, 9,-6,13,26}},
    // Forearm, wrist or hand.
    {"withdraw wrist", Walk,.82f,.76f,.25f,.08f,0, {1,-6,-5,6, 13,0,-21,5}, {6,0,-9,8, -3,7,-8,13}},
    {"elbow flares", Front,.80f,.76f,.36f,.10f,.04f, {-4,3,-6,0, 27,7,7,-4}, {3,8,-3,4, 13,3,16,6}},
    {"cradle arm", Knees,1.16f,1.08f,.33f,.08f,0, {3,0,4,7, 2,-3,12,8}, {10,6,9,10, -5,-8,10,19}},
    // Thigh support gives way.
    {"hip drops", Leg,.70f,.68f,.36f,.16f,.06f, {1,5,0,0, 5,18,4,0}, {8,11,-4,6, 0,12,8,16}},
    {"catch on good leg", Knees,1.16f,1.05f,.32f,.13f,.10f, {4,-8,4,3, 17,6,6,12}, {10,6,9,5, 12,2,-4,23}},
    {"knee folds inward", Leg,.64f,.60f,.43f,.19f,-.05f, {-2,-3,-5,5, 7,10,-8,8}, {12,-6,-8,5, 15,0,7,20}},
    // Shin and foot. Foot travels while the other sole stays on its capture.
    {"ankle slips", Leg,.68f,.64f,.33f,.13f,-.13f, {-5,3,0,0, 18,12,7,6}, {-5,8,5,8, 19,8,18,14}},
    {"toe catches", Back,.62f,.55f,.39f,.12f,.15f, {6,4,3,-3, 4,8,-8,-5}, {14,7,3,-4, 9,16,27,19}},
    {"lower leg folds", Knees,.86f,.76f,.28f,.19f,.11f, {1,-5,-5,1, 5,21,5,6}, {8,10,-9,6, 12,8,21,9}},
    // Keep locomotion, seated and grounded poses underneath these reactions.
    {"running trip", Live,0,.34f,.31f,.12f,.12f, {6,2,1,-4, 8,4,-9,4}, {19,7,5,-6, 10,14,28,21}},
    {"running twist", Live,0,.41f,.39f,.10f,.04f, {-3,-4,-10,1, 17,4,-17,9}, {10,12,-16,4, 20,3,-8,24}},
    {"stride collapses", Live,0,.29f,.22f,.15f,0, {-3,1,4,-7, 6,11,1,4}, {10,-4,4,13, -2,5,8,10}},
    {"seat slouch", Live,0,.39f,.28f,0,0, {-6,1,0,-4, 4,5,0,0}, {18,3,3,13, -4,-3,-10,-6}},
    {"seat sideways", Live,0,.46f,.34f,0,0, {-2,-4,-7,0, 8,2,-6,7}, {11,16,-10,7, -5,12,-8,5}},
    {"seat folds", Live,0,.52f,.37f,0,0, {4,2,5,3, 4,0,5,8}, {22,-6,6,9, 7,3,14,13}},
    {"elbow slips", Live,0,.29f,.35f,0,0, {0,3,-4,0, 6,3,0,2}, {3,8,-6,3, 14,1,-6,2}},
    {"guard drops", Live,0,.34f,.25f,0,0, {-2,0,3,-4, 3,4,3,-4}, {4,3,2,8, 0,5,-8,-10}},
    {"low recoil", Live,0,.24f,.26f,0,0, {-3,-3,1,-5, 5,0,-4,0}, {2,-7,4,6, 2,10,-3,7}},
};
inline constexpr int count = int(sizeof(takes)/sizeof(takes[0]));
static_assert(count == 3*(int(Group::Low)+1));

// Stagger identical reactions in a crowd without changing the last safe
// frame of the capture. Adjacent character IDs have different timing.
inline float duration(const Take& take, uint32_t id) {
    const float u = float((id*0x9e3779b9u)>>16)/65535.f;
    return take.seconds*(.90f+.20f*u);
}

inline int choose(bodyhit::Site site, float lateral, float forward, float speed,
                  bool seated, bool low, uint32_t id) {
    using Z = bodyhit::Zone;
    const auto zone = site.zone;
    const Group group = seated ? Group::Seat : low ? Group::Low : speed>2.4f ? Group::Run :
        zone==Z::Head ? Group::Head : zone>=Z::LeftShin ? Group::Shin :
        site.leg() ? Group::Thigh : zone>=Z::LeftForearm ? Group::Hand :
        site.arm() ? Group::Shoulder : zone==Z::Abdomen ? Group::Belly :
        std::abs(forward)<.48f || std::abs(lateral)>.125f ? Group::Flank :
        forward>0.f ? Group::Back : Group::Chest;
    // The impact site is sent with the shot. Do not depend on frame time or
    // global randomness to pick the same performance on a second machine.
    uint32_t seed = id*0x9e3779b9u + uint32_t(zone)*0x85ebca6bu + (site.heavy ? 73u : 0u);
    seed = (seed ^ (seed>>16))*0x7feb352du;
    int variant = int((seed ^ (seed>>15))%3u);
    // Favour a matching reaction without making a whole row of seated
    // people perform the same motion in sync.
    if ((seed & 3u) != 0u) {
        if (group==Group::Run) variant = site.leg() ? 0 : zone==Z::Head ? 2 : site.arm() ? 1 : variant;
        if (group==Group::Seat) variant = site.arm() ? 1 : zone==Z::Abdomen ? 2 : zone==Z::Head ? 0 : variant;
        if (group==Group::Low && site.arm()) variant = 0;
    }
    if (group==Group::Chest && speed>.75f && variant==1) variant=2;
    if (group==Group::Shin && site.distal() && variant==2) variant=int((seed>>8)&1u);
    return 3*int(group)+variant;
}
} // namespace vibe::anim::reaction
