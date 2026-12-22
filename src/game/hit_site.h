#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::bodyhit {

// Left and right are the character's own. Values are also the compact
// location codes in the previously unused bullet range of NpcHit::v.
enum class Zone : uint8_t {
    None, Head, Chest, Abdomen, LeftArm, RightArm, LeftForearm, RightForearm,
    LeftHand, RightHand, LeftThigh, RightThigh, LeftShin, RightShin, LeftFoot, RightFoot
};
struct Site {
    Zone zone = Zone::None;
    bool heavy = false;
    bool close = false;                  // a shotgun's pellet from a few steps away: only a whole blast of these takes a limb (game/gore.h)
    bool arm() const { return zone >= Zone::LeftArm && zone <= Zone::RightHand; }
    bool leg() const { return zone >= Zone::LeftThigh; }
    bool limb() const { return arm() || leg(); }
    int side() const { return !limb() ? 0 : (int(zone)%2 ? 1 : -1); }
    bool distal() const { return zone >= Zone::LeftFoot || zone == Zone::LeftHand || zone == Zone::RightHand; }
    // Damage is in game points. Uniform protection applies to the torso.
    int damage(bool uniformed) const {
        if (zone == Zone::Head) return 100;
        if (distal()) return 12;
        if (arm()) return 19;
        if (leg()) return zone >= Zone::LeftShin ? 20 : 26;
        if (zone == Zone::Chest) return uniformed ? 36 : 52;
        return uniformed ? 26 : 35;
    }
    int player_damage() const {
        return zone == Zone::Head ? 100 : distal() ? 6 : limb() ? 12 : zone == Zone::Chest ? 32 : 20;
    }
    // Multipliers for the entry mark and the exit tear in people.glsl.
    float size(bool down) const {
        if (zone == Zone::Head) return heavy ? 3.8f : 1.65f;
        if (limb() && down) return heavy ? 3.0f : 1.65f;
        if (limb() && heavy) return distal() ? 1.9f : 2.2f;
        return heavy ? 1.65f : distal() ? .85f : 1.1f;
    }
    // Positive fractions are exact on the wire. Car impacts start at 1,
    // blasts at -1, and 0 remains the legacy shot without a location.
    float wire() const { return zone == Zone::None ? 0.f : (float(int(zone)+(heavy ? 16 : 0))+(close ? .5f : 0.f))/32.f; }
    static Site decode(float value) {
        if (!(value > 0.f && value < 1.f)) return {};
        const int half = int(value*64.f), n = half/2;
        if (float(half) != value*64.f || n%16 == 0) return {};
        return {Zone(n%16), n >= 16, (half&1) != 0};
    }
};

// Only subsequent impacts on a dead ragdoll count toward breakup.
struct HeadDamage {
    uint8_t hits=0;
    bool gone() const { return hits>=3; }
    bool strike(Site site) {
        if (gone() || site.zone!=Zone::Head) return false;
        ++hits;
        return gone();
    }
};

// Living hits use the original size range. Values above four encode
// a torn channel and its extent for people.glsl.
inline float tear_size(bool heavy,float previous=0.f) {
    const float first=heavy ? 6.4f : 5.f;
    return std::min(9.f,std::max(first,previous)+(previous>0.f ? (heavy ? 1.65f : 1.f) : 0.f));
}

inline Site estimate(float height, float lateral) {
    if (height >= 1.52f && std::abs(lateral) < .15f) return {Zone::Head};
    if (height < .17f) return {lateral > 0.f ? Zone::RightFoot : Zone::LeftFoot};
    if (height < .52f) return {lateral > 0.f ? Zone::RightShin : Zone::LeftShin};
    if (height < .89f) return {lateral > 0.f ? Zone::RightThigh : Zone::LeftThigh};
    if (std::abs(lateral) > .21f) return {lateral > 0.f ? Zone::RightArm : Zone::LeftArm};
    return {height < 1.22f ? Zone::Abdomen : Zone::Chest};
}

} // namespace vibe::bodyhit
