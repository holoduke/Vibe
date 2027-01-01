#pragma once
// THE ARMED PEOPLE FIGHT TOGETHER (2026-12-25, the owner: "they should run from one place to another to hide, behind cars or trees
// ... take cover and cooperate"). One board, the host's: everybody who fights writes down each frame what he does (post), and
// reads what the others round him did a frame ago (look). combat_ai.h decides with it:
//
//   FIRE AND MOVE   nobody leaves his cover while nobody shoots: one runs, the others near him stay up and fire. At most half
//                   of them run at once.
//   ROLES           (tactics.h part_of) from three on one goes round on the side he is on already, from four one on each, and one with a
//                   clear view stays and watches; the others keep the target busy and come closer from cover to cover.
//   ROOM            they stand 3 m apart as the target sees them (who has no cover steps aside), and nobody fires past one of his
//                   own who stands in his line.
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
constexpr float kTooNear = 2.0f, kRoomM = 3.0f;      // m beside each other, as the target sees them: nearer than this they part, until this far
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
    bool in_line = false;       // one of them stands between him and the target: he does not fire
    bool near_one = false;      // one of them is so near that one burst would have both ...
    glm::vec3 room{0.0f};       // ... and that way is room, across the line to the target (0: room enough)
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
    // Is `mate` (his feet) in the line from `me` (feet; the gun at the shoulder) to `target`?
    static bool between(glm::vec3 me, glm::vec3 target, glm::vec3 mate) {
        const glm::vec2 d(target.x - me.x, target.z - me.z), m(mate.x - me.x, mate.z - me.z);
        const float l = glm::length(d);
        if (l < 1.0f) return false;
        const float along = glm::dot(m, d) / l, aside = std::abs(m.x * d.y - m.y * d.x) / l;
        if (along < 0.3f || along > l - 0.5f || aside > 0.55f + 0.01f * along) return false;
        const float y = me.y + 1.4f + (target.y - 0.2f - me.y) * along / l;
        return y > mate.y - 0.2f && y < mate.y + 1.95f;
    }
    Team look(int id, uint32_t target, glm::vec3 pos, const glm::vec3* at = nullptr) const {      // (`at`: where he knows the target)
        Team t;
        float best = 1e9f;
        glm::vec3 mid(0.0f), foe(0.0f);
        float push = 0.0f;
        for (const Member& m : was) {
            if (m.id == id || m.target != target) continue;
            const float d = glm::distance(m.pos, pos);
            if (d > kTalkM) continue;
            ++t.mates;
            mid += m.pos; foe = m.seen_at;
            if (at) {
                t.in_line |= between(pos, *at, m.pos);
                const glm::vec2 f(at->x - pos.x, at->z - pos.z), o(pos.x - m.pos.x, pos.z - m.pos.z);
                const float l = glm::length(f);
                if (l > 4.0f && d < 2.0f * kRoomM) {
                    const float across = (o.y * f.x - o.x * f.y) / l, a = std::abs(across);      // (+: he is to the right of him)
                    t.near_one |= a < kTooNear;
                    if (a < kRoomM) push += (a < 0.15f ? (id > m.id ? 1.0f : -1.0f) : across > 0.0f ? 1.0f : -1.0f) * (kRoomM - a);
                }
            }
            t.covering += m.firing && !m.running ? 1 : 0;
            t.running += m.running ? 1 : 0;
            if (m.sees && d < best) { best = d; t.told = true; t.told_at = m.seen_at; }
        }
        if (std::abs(push) > 0.2f) {
            const glm::vec2 f = glm::normalize(glm::vec2(at->x - pos.x, at->z - pos.z)) * (push > 0.0f ? 1.0f : -1.0f);
            t.room = glm::vec3(-f.y, 0.0f, f.x);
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
