// A ROW OF PEOPLE TO LOOK AT (docs/systems/characters.md "A line-up"): how different are they, and what is wrong with somebody?
// A street shows three at a time, from behind. VIBE_TEST_LINEUP stands them in rows before the player, face to him, each
// the person the game makes of that number - the next numbers every so many frames, for a sheet of the whole crowd.
#include "engine/vk_engine/people/cast_lineup.h"


#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vibe {

namespace {
struct Kind { const char* name; npc::Dress dress; uint8_t set, clear; };      // (the look byte's bits a kind must have and must not)
constexpr Kind kKinds[] = {
    { "street", npc::Dress::Civilian, 0x00, 0x80 }, { "hiker", npc::Dress::Civilian, 0x88, 0x00 }, { "office", npc::Dress::Office, 0x00, 0x88 },
    { "shop", npc::Dress::Office, 0x88, 0x00 },     { "tech", npc::Dress::Technician, 0x00, 0x00 }, { "army", npc::Dress::Soldier, 0x00, 0x00 },
    { "offduty", npc::Dress::Garrison, 0x00, 0x88 }, { "police", npc::Dress::Garrison, 0x88, 0x00 }, { "pilot", npc::Dress::Garrison, 0x80, 0x08 },
    { "medic", npc::Dress::Medic, 0x00, 0x00 },     { "worker", npc::Dress::Worker, 0x00, 0x00 },   { "beach", npc::Dress::Beach, 0x00, 0x88 },
    { "bar", npc::Dress::Beach, 0x08, 0x80 },       { "lifeguard", npc::Dress::Beach, 0x80, 0x08 },
};
struct Setup { int frame = -1, columns = 6, rows = 1, every = 0, seed = 1; float away = 2.2f, turned = 0.0f; int style = 0; const Kind* kind = &kKinds[0]; };

Setup setup() {
    Setup s;
    // VIBE_TEST_LINEUP=<frame>,<kind>[,<columns>[,<rows>[,<m away>[,<first number>[,<frames each>[,<degrees turned>]]]]]]: people side by side before the
    // player, facing him; kind: street hiker office shop tech army offduty police pilot medic worker beach bar lifeguard;
    // (a ninth number: how they stand - npc::View::style; 6: together, one speaks and the others listen)
    // with <frames each> the next ones take their place every so many frames (for VIBE_SHOT_SEQ); turned 180: from behind
    const char* e = std::getenv("VIBE_TEST_LINEUP");      // VIBE_TEST_LINEUP=<frame>,<kind>[,<columns>[,<rows>[,<m away>..]]]: people side by side before the player, to look at (docs/systems/characters.md)
    if (!e) return s;
    char kind[24] = "street";
    std::sscanf(e, "%d,%23[a-z],%d,%d,%f,%d,%d,%f,%d", &s.frame, kind, &s.columns, &s.rows, &s.away, &s.seed, &s.every, &s.turned, &s.style);
    for (const Kind& k : kKinds) if (std::strcmp(k.name, kind) == 0) s.kind = &k;
    return s;
}
}  // namespace

void cast_lineup(int frame, glm::vec3 foot_now, float yaw_now, std::vector<npc::View>& views) {
    static const Setup s = setup();
    if (s.frame < 0 || frame < s.frame) return;
    static const glm::vec3 foot = foot_now;      // (where he stood when it began: a look round does not take them along)
    static const float yaw = yaw_now;
    const glm::vec3 ahead(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
    const int n = s.columns * s.rows, turn = s.every > 0 ? (frame - s.frame) / s.every : 0;
    for (int i = 0; i < n; ++i) {
        const int row = i / s.columns, col = i % s.columns;
        npc::View v{};
        v.id = uint16_t(views.size());
        v.kind = npc::Kind::Person;
        v.car = npc::kNoCar;
        v.pose = npc::Pose::Stand;
        v.style = uint8_t(s.style);
        // (the back rows stand in the gaps of the one before)
        v.pos = v.aim = foot + ahead * (s.away + 0.8f * float(row)) + right * (0.62f * (float(col) - 0.5f * float(s.columns - 1) + 0.5f * float(row % 2)));
        v.yaw = yaw + 3.14159265f + 0.01745329f * s.turned;
        uint32_t h = uint32_t(s.seed + turn * n + i) * 0x9E3779B1u;
        h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13;
        v.look = uint8_t((((h >> 8) & 0x8Fu) | uint32_t(s.kind->set)) & ~uint32_t(s.kind->clear)) | uint8_t(uint8_t(s.kind->dress) << 4);
        v.cast = (((h >> 16) % uint32_t(npc::kMaxAgents)) << 8 | uint32_t(v.look)) + 1u;      // (people_look's number, as of an agent with that look)
        views.push_back(v);
    }
}

}  // namespace vibe
