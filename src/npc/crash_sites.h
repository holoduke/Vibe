#pragma once
// WHERE A CRASH IS LOOKED AT (2026-12-26). A hard blow between cars is a sight: a few people near walk over and look
// (npc_crowd.cpp crowd_gather, crowd.h "A WRECK"). Pure bookkeeping, no world: which blows of the last minutes still
// have a car standing at them - somebody who hits a post and drives on leaves nothing to see. tests/test_horn.cpp.
#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace vibe::npc {

struct CrashSites {
    static constexpr float kHard  = 8.0f;        // m/s they met at: under it nobody turns round for it
    static constexpr float kSame  = 14.0f;       // another blow this near is the same crash
    static constexpr float kStand = 2.5f;        // a car has stood there this long: a sight
    static constexpr float kGone  = 3.0f;        // none has for this long: nothing to see any more
    static constexpr float kOld   = 180.0f;      // seconds: got used to
    static constexpr size_t kMost = 3;
    static constexpr uint32_t kIds = 0x60000000u;        // (their numbers among the bodies': World::Body::id)
    struct Site { uint32_t id; glm::vec3 pos; float age, stood, gone; };
    std::vector<Site> sites;
    uint32_t n = 0;

    void blow(glm::vec3 p, float closing) {
        if (closing < kHard) return;
        for (Site& s : sites) if (glm::distance(s.pos, p) < kSame) { s.pos = s.stood >= kStand ? s.pos : p; return; }
        if (sites.size() >= kMost) sites.erase(sites.begin());
        sites.push_back({ kIds + n++, p, 0.0f, 0.0f, 0.0f });
    }
    // `standing(p, at)`: does a car stand near p - and where its middle is.
    template <class F> void tick(float dt, F&& standing) {
        for (Site& s : sites) {
            s.age += dt;
            glm::vec3 at;
            if (standing(s.pos, at)) { if (s.stood < kStand) s.pos = at; s.stood += dt; s.gone = 0.0f; }
            else s.gone += dt;
        }
        // (a car slides on and rolls out after the blow: it has six seconds to come to rest)
        sites.erase(std::remove_if(sites.begin(), sites.end(), [](const Site& s) {
            return s.age > kOld || (s.stood >= kStand ? s.gone > kGone : s.age > 6.0f + kStand); }), sites.end());
    }
    static bool seen(const Site& s) { return s.stood >= kStand; }
};

}  // namespace vibe::npc
