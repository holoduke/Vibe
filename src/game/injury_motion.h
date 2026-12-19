#pragma once

#include "game/fall.h"
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>
#include <cmath>

namespace vibe::game {

enum class WoundSite : unsigned char { Leg, Middle, Upper };

// Captured at the hand-off from Jolt. Hips in the new character frame,
// other joints relative to their parent so the blend preserves bone lengths.
struct LandingPose {
    std::vector<glm::quat> rotation;
    glm::vec3 hip{0};
};

// One cycle covers both sides. The same stride drives the locomotion limit
// and the distance between successive hand contacts.
struct InjuryMotion {
    GetUp rise{};
    WoundSite site = WoundSite::Middle;
    unsigned char style = 0;
    unsigned char crawl_style = 255;  // unassigned poses use the limp's index
    float side = 1.f, build = 1.f;
    float weight = 0.f, low = 0.f, phase = 0.f, breath = 0.f;

    struct Limp {
        float speed, dip, lean, pitch, drag, lift, reach, stumble;
    };
    struct Crawl {
        float speed, stride, hips, chest, width, drag, reach, pause;
        // Fractions of the stride for the trailing hand, the palm plant
        // and the knee. The last three values control the transfer of weight.
        float lag, plant, knee, sway, bank, push;
        bool single_pull() const { return lag<.33f || lag>.67f; }
    };
    const Limp& limp() const {
        static constexpr Limp table[] = {
            // m/s   dip   roll  pitch trail lift   guard hitch
            {1.03f, .08f, .16f, .21f, .13f, .01f, .75f, .21f}, // dragging toe
            {1.21f, .11f, .11f, .16f, .03f, .10f, .32f, .37f}, // quick hop
            { .94f, .05f, .10f, .45f, .05f, .02f, .98f, .12f}, // folded over
            {1.34f, .06f, .23f, .18f, .07f, .05f, .46f, .17f}, // lateral lurch
            { .86f, .13f, .21f, .34f, .10f, .03f, .85f, .41f}, // knee buckles
            {1.48f, .03f, .08f, .14f, .03f, .02f, .93f, .08f}, // cradled arm
            {1.16f, .09f, .15f, .29f, .02f, .07f, .65f, .29f}, // uneven shuffle
            {1.39f, .04f, .18f, .25f, .08f, .01f, .16f, .23f}, // wide balancing swing
        };
        return table[style];
    }
    const Crawl& crawl() const {
        static constexpr Crawl table[] = {
            // speed stride hips chest width drag reach pause   lag  plant knee sway  bank  push
            { .63f,.58f,.44f,.49f,.22f,.04f,.98f,.13f, .50f,.58f,.50f,.033f,.02f,.017f}, // diagonal hands and knees
            { .34f,.42f,.20f,.23f,.32f,.70f,.76f,.34f, .44f,.66f,.30f,.051f,.08f,.013f}, // low elbow pull
            { .45f,.47f,.33f,.39f,.27f,.97f,.94f,.26f, .57f,.60f,.62f,.039f,.12f,.023f}, // trailing leg
            { .53f,.51f,.38f,.43f,.31f,.36f,.63f,.38f, .29f,.61f,.41f,.045f,.17f,.029f}, // one short reach
            { .29f,.36f,.18f,.26f,.35f,.92f,.53f,.50f, .12f,.69f,.25f,.022f,.04f,.020f}, // belly drag
            { .70f,.55f,.40f,.46f,.21f,.16f,.85f,.07f, .48f,.54f,.56f,.021f,.02f,.034f}, // quick scramble
            { .37f,.46f,.26f,.30f,.29f,.54f,.95f,.43f, .05f,.64f,.72f,.016f,.03f,.032f}, // double pull and pause
            { .48f,.44f,.36f,.36f,.34f,.81f,.66f,.28f, .72f,.62f,.18f,.060f,.22f,.024f}, // lateral hitch
        };
        return table[crawl_style<8 ? crawl_style : style];
    }
    float stride() const { return (1.f-low)*1.12f + low*crawl().stride*build; }

    float pace() const {
        if (weight <= 0.f) return 6.f;
        const float angle = 6.2831853f*phase;
        const auto& l = limp();
        const auto& c = crawl();
        const float walk = l.speed*(site == WoundSite::Leg ? .82f : 1.f)*(1.f-l.stumble*std::sin(angle));
        const float pull = c.speed*(1.f-c.pause*std::cos(c.single_pull() ? angle : 2.f*angle));
        const float limit = build*((1.f-low)*walk + low*pull);
        return limit + (6.f-limit)*(1.f-weight)*(1.f-weight);
    }
};
}
