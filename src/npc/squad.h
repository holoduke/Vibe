#pragma once
// THE ARMED PEOPLE FIGHT TOGETHER (2026-12-25, the owner: "they should run from one place to another to hide, behind cars or trees
// ... take cover and cooperate"). One board, the host's: everybody who fights writes down each frame what he does (post), and
// reads what the others round him did a frame ago (look). combat_ai.h decides with it:
//
//   FIRE AND MOVE   nobody leaves his cover while nobody shoots: one runs, the others near him stay up and fire. At most half
//                   of them run at once.
//   ROLES           from three on one goes round to the left, from four one to the right; the others keep the target busy and
//                   come closer from cover to cover.
//   WORD PASSES     who sees the target tells the others within kTalkM: they know where he is without seeing him.
//
// No engine types (tests/test_squad.cpp).
#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace vibe::npc::combat {

constexpr float kTalkM = 70.0f;        // m: a shout, a radio
constexpr float kFiringS = 1.5f;       // s after a shot he still counts as firing

struct Team {
    int  mates = 0;             // the others who fight the same target near him
    int  covering = 0;          // ... of them who fire at it now
    int  running = 0;           // ... of them on their way between two covers
    int  side = 0;              // his part: 0 keeps the target busy, -1 / +1 goes round its left / right
    bool told = false;          // one of them sees the target ...
    glm::vec3 told_at{0.0f};    // ... there
    // May he leave his cover now? Alone: yes. Else somebody must be firing and half of them at most be on the run.
    bool may_run() const { return mates == 0 || (covering > 0 && (running + 1) * 2 <= mates + 1); }
};

struct Squad {
    struct Member { int id; uint32_t target; glm::vec3 pos; bool sees, firing, running; glm::vec3 seen_at; };
    std::vector<Member> was, now;
    void begin() { was.swap(now); now.clear(); }
    void post(const Member& m) { now.push_back(m); }
    Team look(int id, uint32_t target, glm::vec3 pos) const {
        Team t;
        int before = 0;
        float best = 1e9f;
        for (const Member& m : was) {
            if (m.id == id || m.target != target) continue;
            const float d = glm::distance(m.pos, pos);
            if (d > kTalkM) continue;
            ++t.mates;
            if (m.id < id) ++before;
            t.covering += m.firing && !m.running ? 1 : 0;
            t.running += m.running ? 1 : 0;
            if (m.sees && d < best) { best = d; t.told = true; t.told_at = m.seen_at; }
        }
        if (t.mates >= 2 && before % 4 == 1) t.side = -1;
        if (t.mates >= 3 && before % 4 == 3) t.side = 1;
        return t;
    }
};

}  // namespace vibe::npc::combat
