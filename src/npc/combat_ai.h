#pragma once
// THE ARMED NPCs' FIGHT (2026-12-10, the owner: "they should run after you and take cover with proper AI"). What one armed
// person (a guard, a soldier on patrol, a police officer on foot) does while a player he is hostile to is about: a small
// state machine, decided by the host only (vk_engine/people/wanted_world.cpp), no engine types (tests/test_wanted.cpp
// "[fight]"). npc/armed.h stays the trigger (when a shot goes, how well it aims); this is where he goes and whether he may
// fire. Paths and cover come through npc/nav_query.h.
//
//   IDLE        at his post / on his way: the world's own day. Sees a hostile target: TAKE COVER. Knows where he was (seen
//               before, gunfire heard) but does not see him: CHASE.
//   TAKE COVER  asks the engine for cover and runs there. Mobile officers retain their action while moving.
//               Without a destination, officer_motion.h supplies short validated runs during FIRE.
//   FIRE        in cover: down (crouched behind a low cover, back behind a high one) for a while, then up - peeking - and
//               firing in bursts, by turns. Under fire (suppress: the target's shots passing near him) he stays down
//               longer and aims worse. Flanked (his cover no longer between them), or kCoverStay seconds in one place:
//               REPOSITION. The target out of sight for kLostS, or out of his range: CHASE.
//   REPOSITION  another cover - not the one he leaves; sometimes (kFlankChance) one off to the side of the target: a flank.
//   CHASE       runs to where he last saw (or heard) the target. Sees him in range: TAKE COVER. There and nobody: SEARCH.
//   SEARCH      walks to places round where he lost him, kSearchS seconds; then gives up (IDLE, forgets him).
//   TOGETHER    (npc/squad.h) he leaves a cover while others fire, stays up while one of them runs, goes round a side when that is
//               his part, and comes closer from cover to cover when it is not.
//   No longer hostile (the stars gone, arrested, dead): IDLE at once - the engine lets him go back to his day.
#include <glm/glm.hpp>

#include "npc/cover_stance.h"
#include "npc/nav_query.h"
#include "npc/squad.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::npc::combat {

enum class State : uint8_t { Idle = 0, TakeCover, Fire, Reposition, Chase, Search };
inline const char* state_name(State s) {
    switch (s) { case State::Idle: return "idle"; case State::TakeCover: return "take cover"; case State::Fire: return "fire";
                 case State::Reposition: return "reposition"; case State::Chase: return "chase"; case State::Search: return "search"; }
    return "?";
}

constexpr float kRunV = 3.6f, kWalkV = 1.4f;       // m/s
constexpr float kSprintV = 4.8f;                   // m/s: from cover to cover without firing
constexpr float kRunAim = 0.6f;                    // times the hit chance, firing on the run
constexpr float kWaitMates = 6.0f;                 // s past his time in a cover he waits for the others to fire
constexpr float kAtGoal = 0.8f;                    // m: there
constexpr float kHideMin = 1.2f, kHideMax = 2.4f;  // s down in cover between peeks (x (1 + 2 suppress))
constexpr float kPeekMin = 1.8f, kPeekMax = 3.0f;  // s up, firing
constexpr float kCoverStay = 9.0f;                 // s in one cover before he moves to another (+ up to 4 s)
constexpr float kLostS = 3.0f;                     // s unseen while he fights before he goes after him
constexpr float kFlankedS = 2.0f;                  // s in a cover before "flanked" moves him on
constexpr float kFlankAgainS = 10.0f;              // s after a move for being flanked before "flanked" moves him again (2026-12-13: an officer behind his car, the
                                                   // player 12 m off, ran between two places 2 m apart every 1.3 s - neither hid him, each sent him to the other)
constexpr float kSearchS = 20.0f, kSearchR = 10.0f;
constexpr float kSearchLong = 50.0f;               // s: ... while there are hiding places to look into (tactics.h SearchBoard)
constexpr float kRadioS = 2.0f;                    // s before he knows what one further off has seen
constexpr float kCalledM = 12.0f;                  // m from there: he stops looking here and runs there
constexpr float kCareful = 2.0f;                   // m/s: the gun up, where he could be
constexpr float kWatchS = 20.0f;                   // s who watches keeps his gun on the place where he was last
constexpr int   kRounds = 4;                       // from cover to cover round its side, at the most, before he gives it up for a while
constexpr float kLullFrom = 1.5f, kLullTo = 5.0f;  // s without a shot of his: he reloads - now
constexpr float kBackAgainS = 20.0f;               // s between two times he falls back
constexpr float kNearPolice = 20.0f, kNearSoldier = 13.0f;      // m: the police do not go nearer from cover to cover, the soldiers not
constexpr float kFlankChance = 0.35f;
// PINNED behind something low: instead of coming up, some of the times, the pistol over it and two or three rounds without looking.
constexpr float kBlindAt = 0.30f, kBlindShare = 0.65f, kBlindMin = 0.9f, kBlindMax = 1.5f, kBlindAim = 0.25f, kBlindKnows = 5.0f;
constexpr float kSuppressHit = 0.35f, kSuppressDecay = 0.25f, kSuppressDown = 0.7f;
constexpr float kCoverRadius = 22.0f;              // m: how far round him cover is looked for
constexpr float kMoveGiveUp = 12.0f;               // s running to a cover he does not reach: he fights where he is

// What he knows this frame (the engine's).
struct Sense {
    bool      hostile = false;      // he is hostile to the target (game/wanted.h: the level his kind fires from)
    bool      sees = false;         // the target in his view with a clear line (armed::in_view + the nav query's line)
    glm::vec3 me{0.0f}, target{0.0f};       // feet
    float     range = 55.0f;        // his weapon's (armed::Spec)
    bool      covered = true;       // his cover still stands between him (crouched) and the target
    bool      heard = false;        // gunfire of the target's heard this frame ...
    glm::vec3 heard_at{0.0f};       // ... from there
    bool mobile_officer=false;
    bool run_fire = false;          // he may fire on the run (anybody with a gun; an officer always)
    bool soldier = false;           // (he fires at where the target was while his own run, and goes nearer; the police do neither)
    float quiet = 1e9f;             // s since the target's last shot
    bool look = false;              // a hiding place to look into (tactics.h SearchBoard): from there, at that
    glm::vec3 look_at{0.0f}, look_face{0.0f};
    Team team;                      // the others (npc/squad.h; none: he fights alone)
};

// What he does this frame.
struct Order {
    State     st = State::Idle;
    bool      fight = false;        // false: the world's own day (let go)
    bool      move = false;         // go to `go` at `speed` (the engine finds the way: nav_query)
    glm::vec3 go{0.0f};
    float     speed = 0.0f;
    bool      crouch = false;
    Stance    stance = Stance::None;      // how he holds himself when he is not down (cover_stance.h)
    bool      sidestep = false;
    glm::vec3 face{0.0f};           // standing: turned to this
    bool      may_fire = false;     // the trigger (armed::Gun) may fire now
    bool      blind = false;        // ... over his cover, without looking: Sense::sees is not asked for
    float     aim_k = 1.0f;         // times armed::hit_chance (suppressed: worse)
    bool      ready = false;        // the gun up, pointed at `face`: he expects him there
    bool      suppress = false;     // ... and fires at `face`, seeing nobody, so that nobody puts his head up there
    bool      looked = false;       // he has looked into his hiding place: nobody
    bool      want_cover = false;   // the engine: pick_cover from the nav query's candidates and hand it to Brain::cover
};

// How good a cover is against a threat at `threat` for somebody at `me` (higher better; < -1e8 unusable): it must stand
// between the point and the threat, the threat neither too near nor beyond his range, not far to run; a flank prefers a
// place off to the side of the threat; `avoid` (the cover he leaves) is not taken again.
constexpr float kNoCover = -1e9f;
inline float cover_score(const CoverPoint& c, glm::vec3 me, glm::vec3 threat, float range, bool flank,
                         const glm::vec3* avoid = nullptr, int side = 0, bool closer = false, bool back = false) {
    const glm::vec2 p(c.pos.x, c.pos.z), m(me.x, me.z), t(threat.x, threat.z);
    const glm::vec2 to_t = t - p;
    const float dt = glm::length(to_t);
    if (dt < 5.0f || dt > range * 0.95f) return kNoCover;
    const glm::vec2 n(c.normal.x, c.normal.z);
    const float nl = glm::length(n);
    if (nl < 1e-3f) return kNoCover;
    const float protect = glm::dot(n / nl, to_t / dt);
    if (!covers(c, to_t / dt)) return kNoCover;      // (a trunk is narrow: right behind it, one or two of its places)
                       // (what covers him is not toward the threat)
    const float run = glm::length(p - m);
    if (run > kCoverRadius + 3.0f) return kNoCover;
    if (avoid && glm::length(p - glm::vec2(avoid->x, avoid->z)) < 2.5f) return kNoCover;
    const float ideal = std::clamp(range * 0.45f, 12.0f, 40.0f);
    float s = 10.0f * protect - (flank ? 0.3f : 0.6f) * run - 0.15f * std::abs(dt - ideal);      // (a flank runs further)
    const float now_t = glm::length(m - t);
    if (back) s += 0.7f * std::clamp(dt - now_t, -10.0f, 16.0f) + 0.15f * std::abs(dt - ideal);      // (away from him)
    else if (closer) s += 0.5f * std::clamp(now_t - dt, -6.0f, 12.0f);      // (the others keep him busy: forward)
    else if (!flank && dt < now_t - 6.0f) s -= 6.0f;          // (no running at him)
    if (flank && now_t > 1e-3f) {
        const float a = std::acos(std::clamp(glm::dot((m - t) / now_t, to_t / -dt), -1.0f, 1.0f));      // (round the threat)
        const glm::vec2 u = (m - t) / now_t, w = to_t / -dt;
        const float turn = u.x * w.y - u.y * w.x;             // (which way round)
        s += 14.0f * std::clamp((a - 0.35f) / 0.8f, 0.0f, 1.0f) * (side == 0 || turn * float(side) > 0.0f ? 1.0f : 0.2f);
    }
    if (!c.low) s += 0.5f;                                    // (a wall covers more than a car's body)
    return s;
}
inline int pick_cover(const std::vector<CoverPoint>& cs, glm::vec3 me, glm::vec3 threat, float range, bool flank,
                      const glm::vec3* avoid = nullptr) {
    int best = -1; float bs = kNoCover * 0.5f;
    for (size_t i = 0; i < cs.size(); ++i) {
        const float s = cover_score(cs[i], me, threat, range, flank, avoid);
        if (s > bs) { bs = s; best = int(i); }
    }
    return best;
}

// A COVER HE CAN FIGHT FROM (2026-12-10, the game run at the power station's gate: two guards ran from cover to cover
// for 40 s and fired nothing - every cover they took hid the player from them too: a wall he cannot see past when he
// is "up", so from there he lost him, chased, saw him, took cover again). The best-scored candidates, at most
// kCoverLooks of them, are asked in order whether he can see the threat from there standing up (`sees_from`: the
// engine's line of sight); the first that can is his. None: -1 - he fights where he stands.
constexpr int kCoverLooks = 12;
template <class SeesFrom>
int pick_cover_seen(const std::vector<CoverPoint>& cs, glm::vec3 me, glm::vec3 threat, float range, bool flank,
                    const glm::vec3* avoid, SeesFrom&& sees_from, int side = 0, bool closer = false, bool back = false) {
    std::vector<std::pair<float, int>> order;
    for (size_t i = 0; i < cs.size(); ++i) {
        const float s = cover_score(cs[i], me, threat, range, flank, avoid, side, closer, back);
        if (s > kNoCover * 0.5f) order.push_back({ s, int(i) });
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (size_t k = 0; k < order.size() && k < size_t(kCoverLooks); ++k)
        if (sees_from(cs[size_t(order[k].second)])) return order[k].second;
    return -1;
}

struct Brain {
    State     st = State::Idle;
    float     t = 0.0f;             // seconds in this state
    float     phase = 0.0f;         // FIRE: seconds left of being down / up
    bool      up = true;            // FIRE: up (peeking, firing) or down
    bool      blind = false;        // ... and up: only the gun (Stance::Blind)
    bool      aside = false;        // ... and up: round its side (CoverPoint::step), not over it
    float     near_s = 0.0f;        // seconds he has been about there: close enough
    bool      kneels = false;       // in the open: this one makes himself small to fire
    bool      parts = false;        // ... and he steps aside from one of his own (squad.h Team::room)
    bool      known = false;        // he knows where the target was ...
    glm::vec3 last{0.0f};           // ... there
    float     unseen = 0.0f;        // seconds since he last saw the target
    bool      has_cover = false, asked = false, flank = false;
    bool      closer = false;       // REPOSITION: forward, the others fire
    bool      back = false;         // REPOSITION: away from him (hurt, and alone)
    bool      calls_help = false;   // ... and he calls for help: the engine reads and clears it (people/wanted_world.cpp)
    float     since_back = 1e3f;
    int       rounds = 0;           // times he set out round its side (Team::side), and how long ago the last time
    float     since_round = 1e3f;
    float     at_place = 0.0f;      // SEARCH: seconds he has been at the hiding place
    int       burnt = 0;            // the way he was up when a shot passed him: 1 over it, 2 round its side - next time the other
    CoverPoint cover_at;
    bool      left_cover = false;   // REPOSITION: the cover he leaves (not taken again)
    glm::vec3 left_at{0.0f};
    glm::vec3 been[3]{glm::vec3(1e9f), glm::vec3(1e9f), glm::vec3(1e9f)};      // the covers he left last: he does not run to and fro
    int       been_n = 0;
    bool      driven = false;       // REPOSITION: his cover no longer covers him
    glm::vec3 search_to{0.0f};
    float     suppress = 0.0f;      // 0..1: the target's fire round him
    float     since_flank = 1e3f;   // seconds since "flanked" last moved him
    float     open_s = 5.0f;        // FIRE in the open: seconds before he looks for cover again (longer after a way that was barred)
    uint32_t  rng = 0x9E3779B9u;

    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng >> 8) * (1.0f / 16777216.0f); }
    float rnd(float a, float b) { return a + (b - a) * rnd(); }
    void enter(State s) { st = s; t = 0.0f; asked = false; near_s = 0.0f; if (s == State::Fire) kneels = rnd() < 0.55f; }
    // Up again: over what he hides behind or round its side - where both can be done not the same way every time, so nobody
    // can wait for him with the sights on one place.
    // Pinned, and what he hides behind is low enough to hold the gun over.
    bool pinned_low() const { return suppress > kBlindAt && cover_at.low && cover_at.over && unseen < kBlindKnows; }
    // Down again, for how long: under fire longer - but with a cover he can fire over blindly, soon the gun over it.
    void sink() {
        const bool soon = !blind && pinned_low();
        phase = rnd(kHideMin, kHideMax) * (soon ? 0.6f : 1.0f + 2.0f * suppress);
        up = blind = false;
    }
    void rise(float s) {
        up = true; blind = false; phase = s;
        const bool can_aside = glm::dot(cover_at.step, cover_at.step) > 0.0f, can_over = cover_at.low && cover_at.over;
        aside = can_aside && (!can_over || (burnt == 1 ? true : burnt == 2 ? false : rnd() < 0.45f));
        burnt = 0;
    }
    Stance stance_here() const {
        const bool right = glm::dot(cover_at.step, glm::vec3(-cover_at.normal.z, 0.0f, cover_at.normal.x)) > 0.0f;
        if (!cover_at.low) return glm::dot(cover_at.step, cover_at.step) > 0.0f ? (right ? Stance::Right : Stance::Left) : Stance::None;
        return aside ? (right ? Stance::LowRight : Stance::LowLeft) : over(cover_at.top);
    }
    // A shot of the target's passed near him.
    void shot_near() { suppress = std::min(1.0f, suppress + kSuppressHit); if (st == State::Fire && up && !blind) burnt = aside ? 2 : 1; }
    // Round its side: that is his part, he is not there yet, and it has not failed time after time.
    bool goes_round(const Team& t) const { return t.side != 0 && !t.won && rounds < kRounds; }
    // BARRED ON HIS WAY (2026-12-13, the engine: he has not moved for a second while told to - seen in the game: an officer
    // ran on the spot against his own car for 12 s, the cover on its other side, fired for 3 s, and ran at it again):
    // to a cover - he fights where he stands and does not try for cover again for a while; after the target - he searches from here.
    void blocked(bool retry_cover = false) {
        // One alternate for a blocked first approach. Reposition remembers
        // the failed goal and cannot enter this retry a second time.
        if (retry_cover && st == State::TakeCover && has_cover) { reposition(true); return; }
        if (has_cover) been[been_n++ % 3] = cover_at.pos;      // (nor picks the place he could not reach again)
        if (st == State::TakeCover || st == State::Reposition || (st == State::Fire && has_cover)) { enter(State::Fire); has_cover = false; up = true; open_s = 15.0f; }
        else if (st == State::Chase) { enter(State::Search); search_to = last; }
    }
    // The engine's answer to want_cover: the cover picked (null: none).
    void cover(const CoverPoint* c) {
        if (!c && st == State::Reposition && left_cover && !driven) {      // (no better place: he stays where he is)
            enter(State::Fire); has_cover = true; rise(rnd(kPeekMin, kPeekMax));
            return;
        }
        has_cover = c != nullptr;
        if (c) cover_at = *c;
    }
    bool was_at(glm::vec3 p) const {
        for (const glm::vec3& b : been) if (glm::dot(b - p, b - p) < 6.25f) return true;
        return false;
    }
    const glm::vec3* avoid() const { return left_cover ? &left_at : nullptr; }      // (for pick_cover: the cover he leaves)
    bool in_cover(glm::vec3 me) const { return has_cover && glm::length(glm::vec2(me.x - cover_at.pos.x, me.z - cover_at.pos.z)) < kAtGoal * 1.5f; }

    Order tick(const Sense& s, float dt) {
        Order o;
        suppress = std::max(0.0f, suppress - kSuppressDecay * dt);
        since_flank += dt; since_back += dt; since_round += dt;
        if (since_round > 40.0f) rounds = 0;
        if (!s.hostile) {
            if (st != State::Idle) { enter(State::Idle); known = false; has_cover = false; rounds = 0; }
            o.st = st;
            return o;
        }
        if (s.sees) { known = true; last = s.target; unseen = 0.0f; }
        else {
            unseen += dt;
            if (s.team.told) { known = true; last = s.team.told_at; }              // (told where he is: still unseen by himself)
            if (s.heard) { known = true; last = s.heard_at; unseen = 0.0f; }      // (fresh news of him: he fights or goes there, not straight to a chase)
        }
        t += dt;
        const auto flat = [](glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); };
        const float dist = flat(s.me, s.sees ? s.target : last);
        o.fight = true; o.face = s.sees ? s.target : last;
        o.aim_k = 1.0f - 0.6f * suppress;
        // ON THE RUN: he fires when it is not behind him (his body faces the target, his legs go where he runs) - else he sprints.
        const auto run_to = [&](glm::vec3 go) {
            o.move = true; o.go = go;
            const glm::vec2 a(go.x - s.me.x, go.z - s.me.z), b(s.target.x - s.me.x, s.target.z - s.me.z);
            const bool ahead = glm::dot(a, b) > -0.25f * glm::length(a) * glm::length(b);
            o.may_fire = (s.mobile_officer || s.run_fire) && s.sees && ahead;
            o.speed = o.may_fire ? kRunV : kSprintV;
            if (s.sees || suppress > 0.1f) o.stance = Stance::Over;      // (seen: bent over, not upright as at a run for the bus)
            if (o.may_fire) o.aim_k *= kRunAim;
        };
        switch (st) {
        case State::Idle:
            if (s.sees) { take_cover(); }
            else if (known) enter(State::Chase);
            else { o.fight = false; break; }
            return tick_again(s, o);
        case State::TakeCover:
        case State::Reposition:
            if (!has_cover) {
                if (!asked) { asked = true; o.want_cover = true; o.may_fire = s.sees; break; }
                enter(State::Fire);                                // (nothing to hide behind: he fights where he stands)
                return tick_again(s, o);
            }
            if (flat(s.me, cover_at.pos) < kAtGoal) near_s += dt;
            if (flat(s.me, cover_at.pos) < 0.32f || near_s > 0.5f || t > kMoveGiveUp) { enter(State::Fire); up = false; phase = rnd(0.3f, 0.8f); return tick_again(s, o); }
            run_to(cover_at.pos);
            break;
        case State::Fire: {
            const bool covered_here = in_cover(s.me);
            const bool watches = s.team.part == Part::Watch && s.team.mates > 0;
            // HURT, AND ALONE: away from him, behind something, and help is called for.
            if (s.team.part == Part::Back && since_back > kBackAgainS && t > 0.6f) {
                since_back = 0.0f; reposition(true); back = true; flank = false; calls_help = true;
                return tick_again(s, o);
            }
            if (covered_here && cover_at.round > 0.0f) keep_behind(s.sees ? s.target : last);
            // (just there: he looks before he gives up on him - 2026-12-10, the gate's guards came to cover with the player unseen
            //  for 3 s on the run and chased on at once, cover to cover, never firing)
            // (who watches stays: if he comes out again there is a gun on him)
            if (!s.sees && unseen > kLostS && t > kLostS && !(watches && unseen < kWatchS)) {
                if (s.team.told && rounds < kRounds && (rounds == 0 || goes_round(s.team))) { ++rounds; since_round = 0.0f; reposition(); flank = true; }      // (another has him in sight: round him, not straight at him)
                else if (s.look && s.team.mates > 0 && s.team.side != 0) enter(State::Search);      // (one goes where he was, the others look round it)
                else enter(State::Chase);
                return tick_again(s, o);
            }
            if (s.sees && dist > s.range * 0.95f) { enter(State::Chase); return tick_again(s, o); }
            if (covered_here && !s.covered && t > kFlankedS && since_flank > kFlankAgainS) { since_flank = 0.0f; reposition(true); return tick_again(s, o); }      // (flanked - and not the moment he gets there: an officer moved every 0.4 s, 2026-12-10)
            const float stay=s.mobile_officer ? 3.4f+float(rng&255u)/128.f :
                               kCoverStay+4.f*(float(rng&255u)/255.f);
            const float part = goes_round(s.team) ? 0.4f : watches ? 3.0f : 1.0f;            // (who goes round does not wait long, who watches long)
            // HE HAS STOPPED FIRING: he reloads, or sits down - now is the time to run.
            const bool lull = s.quiet > kLullFrom && s.quiet < kLullTo && suppress < 0.35f && !watches && t > 2.0f && s.team.running == 0 && rnd() < 1.5f * dt;
            if (covered_here && ((t > stay * part && (s.team.may_run() || t > stay + kWaitMates)) || lull)) {
                reposition();
                if (goes_round(s.team)) { flank = true; ++rounds; since_round = 0.0f; }
                else if (s.team.mates > 0) { closer = dist > (s.soldier ? kNearSoldier : kNearPolice); if (closer) flank = false; }
                return tick_again(s, o);
            }
            if (!covered_here && t > open_s) { open_s = 5.0f; take_cover(); return tick_again(s, o); }      // (in the open: look for cover again)
            if (covered_here) {
                phase -= dt;
                if (phase <= 0.0f) {
                    if (!up && pinned_low() && rnd() < kBlindShare) {
                        up = blind = true; aside = false; phase = rnd(kBlindMin, kBlindMax);
                    }
                    else if (!up) rise(rnd(kPeekMin, kPeekMax));
                    else sink();
                }
                // (one of them runs and nobody else fires for him: up. Until 2027-01-01 everybody rose while anybody ran: one who was
                //  long on his way kept all the others standing beside their cars.)
                if (!up && s.team.running > 0 && s.team.covering == 0 && suppress < 0.5f) rise(rnd(kPeekMin, kPeekMax));
                if (up && !blind && suppress > kSuppressDown) sink();      // (pinned down)
            } else {
                up = true; blind = false;
                // (nothing to hide behind: then not all on one spot. The gun stays up while he steps aside)
                const bool room = glm::dot(s.team.room, s.team.room) > 0.0f;
                parts = room && (parts || s.team.near_one || s.team.in_line) && t > 0.25f;
                if (parts) {
                    o.sidestep = o.move = true; o.speed = 1.5f; o.go = s.me + s.team.room * 1.2f;
                    o.may_fire = s.sees; o.ready = true;
                    break;
                }
            }
            const bool gun_only = up && blind;
            o.stance = gun_only ? Stance::Blind : covered_here ? stance_here() : kneels || suppress > 0.25f ? Stance::Over : Stance::None;
            if (covered_here && glm::dot(cover_at.step, cover_at.step) > 0.0f) {
                o.go = up && aside ? cover_at.pos + cover_at.step : cover_at.pos;
                if (flat(s.me, o.go) > 0.30f) {
                    o.sidestep = o.move = true;
                    o.speed = 1.8f;
                    o.crouch = cover_at.low;      // (a car's corner: he stays down on the way)
                    break;
                }
            }
            o.crouch = covered_here && cover_at.low && (!up || gun_only);
            o.may_fire = up && (s.sees || gun_only);
            o.blind = gun_only;
            if (gun_only) o.aim_k *= kBlindAim;
            // Nobody to be seen: the gun stays on the place where he was. A soldier fires at it - briefly, and longer while one of his own runs.
            if (up && !gun_only && !s.sees && known && unseen < kWatchS) {
                o.ready = true;
                if (s.soldier && unseen > 0.3f && unseen < (s.team.running > 0 ? 9.0f : 2.5f)) o.may_fire = o.suppress = true;
            }
            break;
        }
        case State::Chase:
            if (s.sees && dist < s.range * 0.8f) { take_cover(); return tick_again(s, o); }
            if ((!s.sees && flat(s.me, last) < 2.0f) || t > 30.0f) { enter(State::Search); search_to = s.me; return tick_again(s, o); }
            run_to(last);
            if (!s.sees && flat(s.me, last) < 14.0f) { o.speed = kCareful; o.ready = true; }      // (the last metres with care, the gun up)
            break;
        case State::Search:
            if (s.sees) { take_cover(); return tick_again(s, o); }
            if (s.team.told && flat(s.me, last) > kCalledM) { enter(State::Chase); return tick_again(s, o); }      // (seen elsewhere: there)
            if (t > (s.look ? kSearchLong : kSearchS)) { enter(State::Idle); known = false; has_cover = false; o.fight = false; break; }
            if (s.team.part == Part::Watch && s.team.mates > 0 && unseen < kWatchS) { o.ready = true; o.stance = Stance::Over; o.face = last; break; }
            if (s.look) {      // (a hiding place: there, round its corner with the gun up, and the next)
                if (flat(s.look_at, search_to) > 0.5f) { search_to = s.look_at; at_place = 0.0f; }
                o.ready = true; o.face = s.look_face;
                if (flat(s.me, search_to) < 0.9f) { at_place += dt; o.looked = at_place > 0.9f; }
                else { o.move = true; o.go = search_to; o.speed = kCareful; }
                break;
            }
            if (flat(s.me, search_to) < 1.2f || std::fmod(t, 6.0f) < dt) {
                const float a = rnd(0.0f, 6.2831853f), r = rnd(3.0f, kSearchR);
                search_to = last + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
            }
            o.move = true; o.go = search_to; o.speed = kWalkV; o.face = search_to;
            break;
        }
        if (s.team.in_line && !o.blind) o.may_fire = o.suppress = false;      // (not past one of his own)
        o.st = st;
        return o;
    }

private:
    int again = 0;
    // (a state just entered decides this same frame - at most twice, never a loop)
    Order tick_again(const Sense& s, const Order& was) {
        if (++again > 2) { again = 0; Order o = was; o.st = st; return o; }
        Order o = tick(s, 0.0f);
        again = 0;
        return o;
    }
    // Behind a trunk: round it as the threat goes round, so it stays between them.
    void keep_behind(glm::vec3 threat) {
        const glm::vec3 mid = cover_at.pos + cover_at.normal * cover_at.round;
        const glm::vec2 d(threat.x - mid.x, threat.z - mid.z);
        const float l = glm::length(d);
        if (l < 1.0f) return;
        const glm::vec3 n(d.x / l, 0.0f, d.y / l);
        if (glm::dot(n, cover_at.normal) > 0.94f) return;                    // (20 degrees)
        const float side = glm::dot(cover_at.step, glm::vec3(-cover_at.normal.z, 0.0f, cover_at.normal.x));
        cover_at.normal = n;
        cover_at.pos = glm::vec3(mid.x, cover_at.pos.y, mid.z) - n * cover_at.round;
        cover_at.step = side * glm::vec3(-n.z, 0.0f, n.x);
    }
    void take_cover() { enter(State::TakeCover); has_cover = false; flank = false; closer = false; back = false; left_cover = false; }
    void reposition(bool must = false) {
        driven = must;
        left_cover = has_cover; left_at = cover_at.pos;
        if (has_cover) been[been_n++ % 3] = left_at;
        enter(State::Reposition);
        has_cover = false;
        flank = rnd() < kFlankChance;
        closer = false; back = false;
    }
};

}  // namespace vibe::npc::combat
