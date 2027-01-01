#pragma once
// THE ARMED PEOPLE FIGHT TOGETHER (2026-12-25, the owner: "they should run from one place to another to hide, behind cars or trees
// ... take cover and cooperate"). One board, the host's: everybody who fights writes down each frame what he does (post), and
// reads what the others round him did a frame ago (look). combat_ai.h decides with it:
//
//   FIRE AND MOVE   nobody leaves his cover while nobody shoots: one runs, the others near him stay up and fire. At most half
//                   of them run at once.
//   ROLES           (tactics.h part_of) from three on one goes round on the side he is on already, from four one on each, and one with a
//                   clear view stays and watches; the others keep the target busy and come closer from cover to cover.
//   WORD PASSES     who sees the target tells the others within kTalkM: they know where he is without seeing him.
//
// No engine types (tests/test_squad.cpp).
#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "npc/tactics.h"

namespace vibe::npc::combat {

constexpr float kTalkM = 70.0f;        // m: a shout, a radio
constexpr float kKeepsWatch = 4.0f;    // s who watches may see nothing before that is somebody else's part
constexpr float kFiringS = 1.5f;       // s after a shot he still counts as firing

struct Team {
    int  mates = 0;             // the others who fight the same target near him
    int  covering = 0;          // ... of them who fire at it now
    int  running = 0;           // ... of them on their way between two covers
    Part part = Part::Press;    // his part ...
    int  side = 0;              // ... -1 / +1: he goes round its left / right
    bool won = false;           // ... and he is at its side: far enough round from the others
    bool told = false;          // one of them sees the target ...
    glm::vec3 told_at{0.0f};    // ... there
    // May he leave his cover now? Alone: yes. Else somebody must be firing and half of them at most be on the run.
    bool may_run() const { return mates == 0 || (covering > 0 && (running + 1) * 2 <= mates + 1); }
};

struct Squad {
    struct Member { int id; uint32_t target; glm::vec3 pos; bool sees, firing, running; glm::vec3 seen_at; float hurt = 0.0f; float unseen = 1e9f; };      // (`unseen`: s since he saw it)
    struct Role { int id; uint32_t target; Part part; };
    std::vector<Role> roles;            // (kept from one tick to the next: nobody turns on his heel)
    std::vector<Member> was, now;
    void begin() { was.swap(now); now.clear(); share(); }
    void post(const Member& m) { now.push_back(m); }
    Team look(int id, uint32_t target, glm::vec3 pos) const {
        Team t;
        float best = 1e9f;
        glm::vec3 mid(0.0f), foe(0.0f);
        for (const Member& m : was) {
            if (m.id == id || m.target != target) continue;
            const float d = glm::distance(m.pos, pos);
            if (d > kTalkM) continue;
            ++t.mates;
            mid += m.pos; foe = m.seen_at;
            t.covering += m.firing && !m.running ? 1 : 0;
            t.running += m.running ? 1 : 0;
            if (m.sees && d < best) { best = d; t.told = true; t.told_at = m.seen_at; }
        }
        for (const Role& r : roles) if (r.id == id && r.target == target) t.part = r.part;
        t.side = t.part == Part::Left ? -1 : t.part == Part::Right ? 1 : 0;
        if (t.side && t.mates) t.won = angle_round(pos, foe, mid / float(t.mates)) * float(t.side) > kAngleWon;
        return t;
    }

private:
    // Who does what (tactics.h part_of), for each target's people within a shout of the one nearest to it.
    void share() {
        std::vector<Role> next;
        std::vector<uint32_t> done;
        for (const Member& first : was) {
            if (std::find(done.begin(), done.end(), first.target) != done.end()) continue;
            done.push_back(first.target);
            const Member* head = &first;
            for (const Member& m : was) if (m.target == first.target && flat_dist(m.pos, m.seen_at) < flat_dist(head->pos, head->seen_at)) head = &m;
            std::vector<Fighter> f;
            for (const Member& m : was) {
                if (m.target != first.target || flat_dist(m.pos, head->pos) > kTalkM) continue;
                Fighter x{ m.id, m.pos, m.sees, m.hurt, Part::Press };
                for (const Role& r : roles) if (r.id == m.id && r.target == m.target) x.part = r.part;
                if (x.part == Part::Watch && m.unseen < kKeepsWatch) x.sees = true;      // (he ducks for a moment: still his part)
                f.push_back(x);
            }
            part_of(f, head->seen_at);
            for (const Fighter& x : f) next.push_back({ x.id, first.target, x.part });
        }
        roles.swap(next);
    }
};

}  // namespace vibe::npc::combat
