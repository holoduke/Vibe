#pragma once
// WHICH POSTURE SOMEBODY STANDS IN (2027-01-01; the postures: assets/character/stances.txt, anim/stance.h). People hold an attitude for about
// half a minute - some a quarter of one, some nearly a whole - and then take another (docs/animation/standing.md: 250 people who did not
// know they were watched). Everybody has a few he comes back to, and mostly changes legs when he changes at all. As everything in
// npc/stand_life.h: a function of the person's number and a clock, nothing is remembered. Tests: tests/test_stand_life.cpp.
#include "anim/stance.h"
#include "npc/stand_life.h"

#include <algorithm>

namespace vibe::npc::standlife {

struct Ask {
    uint32_t who = 0; double clock = 0.0;
    bool tidy = false;             // in uniform: only the postures that fit one
    bool woman = false, old = false, cold = false;
    bool pockets = true;           // has trouser pockets
    bool listens = false;          // ... to somebody who speaks: turned to him
    bool phone = false;            // reads his phone
    bool kit = false;              // a soldier's vest, pouches before the belly
    uint8_t busy = 0;              // hands that hold something already (1 left, 2 right)
};
struct Pick { int row = -1; bool left = false; uint32_t spell = 0; };

// How long he holds one, seconds; and the number of the one he is in (the ends are not evenly spaced).
inline float spell_for(uint32_t who) { const float a = chance(who, 521u); return 15.0f + 34.0f * a; }
inline uint32_t spell_at(uint32_t who, double clock) {
    const double x = clock / double(spell_for(who)) + double(chance(who, 522u)) + 2.0; const double f = std::floor(x);
    const uint32_t n = uint32_t(int64_t(f));
    return x - f < 0.55 * double(chance(who, n ^ 0x51A7u)) ? n - 1u : n;
}
inline anim::stance::Arm arm_of(const anim::stance::Stance& s, bool left, int side) { return (side == 0) == left ? s.arm_on : s.arm_off; }

inline float liking(const anim::stance::Stance& s, const Ask& a, bool left, uint32_t row) {
    using namespace anim::stance;
    if (!(s.who & (a.tidy ? kTidy : kCasual))) return 0.0f;
    if (a.phone != ((s.who & kPhone) != 0) || (!a.pockets && (s.who & kPockets)) || (a.listens && !(s.who & anim::stance::kListen))) return 0.0f;
    if ((s.who & kKit) && !a.kit) return 0.0f;
    if (a.kit) for (const Arm arm : { s.arm_on, s.arm_off })            // (no room there for folded arms, nor for a hand on the hip)
        if (arm != Arm::Hang && arm != Arm::Behind && arm != Arm::Low && arm != Arm::LowHold && arm != Arm::Belly && arm != Arm::Vest && arm != Arm::Strap) return 0.0f;
    if (!a.old && (s.who & kOld) && !(s.who & (kMan | anim::stance::kListen))) return 0.0f;
    if (a.phone && !left) return 0.0f;                                   // (in the right hand: the left leg carries)
    for (int k = 0; k < 2; ++k) if ((a.busy >> k & 1) && arm_of(s, left, k) != Arm::Hang) return 0.0f;
    float w = s.often;
    if (a.kit && s.arm_on == Arm::Behind) w *= 0.35f;                    // (on parade; on guard hardly ever)
    if (a.woman && (s.who & kMan) && !(s.who & kWoman)) w *= 0.2f;
    if (!a.woman && (s.who & kWoman) && !(s.who & kMan)) w *= 0.12f;
    if (s.who & kOld) w *= a.old ? 3.0f : 0.5f;
    if (s.who & kCold) w *= a.cold ? 4.0f : 0.3f;
    const float c = chance(a.who, row * 37u + 5u);                       // (his own few)
    return w * (0.10f + 2.6f * c * c * c);
}
inline int draw(const anim::stance::Table& t, size_t rows, const Ask& a, bool left, float u) {
    float all = 0.0f; for (size_t i = 0; i < rows; ++i) all += liking(t.rows[i], a, left, uint32_t(i));
    if (all <= 0.0f) return -1;
    float x = u * all; for (size_t i = 0; i < rows; ++i) { const float w = liking(t.rows[i], a, left, uint32_t(i)); if (w > 0.0f && (x -= w) <= 0.0f) return int(i); }
    for (size_t i = rows; i-- > 0;) if (liking(t.rows[i], a, left, uint32_t(i)) > 0.0f) return int(i);
    return -1;
}
// `rows`: how many of the table's are postures (the rest are theirs with a hand free to speak: with_talk).
inline Pick pick(const anim::stance::Table& t, size_t rows, const Ask& a) {
    Pick p; p.spell = spell_at(a.who, a.clock);
    const auto leg = [&](uint32_t n) { return ((n ^ a.who) & 1u) != (chance(a.who, n ^ 0x1E6u) < 0.22f ? 1u : 0u); };      // (mostly the other leg than before)
    const auto one = [&](uint32_t n, uint32_t again) { bool l = a.phone || leg(n); int r = draw(t, rows, a, l, chance(a.who, n * 5u + again + 31u)); if (r < 0) { l = !l; r = draw(t, rows, a, l, chance(a.who, n * 5u + again + 31u)); } return Pick{ r, l, n }; };
    const Pick before = one(p.spell - 1u, 0u); p = one(p.spell, 0u);
    for (uint32_t k = 1; k < 4 && p.row == before.row; ++k) p = one(p.spell, k);
    return p;
}
// Every posture once more with a hand free to speak: somebody who listens with his arms folded and then speaks stays on his legs, lets the arms down, and
// the free hands come up now and then with what is said (anim::Gesture::Talk). A hand in a pocket or on a hip stays there, the other one speaks.
// (Until 2027-01-01 the arms were the talking clips': those held both hands up in front, still and limp, for half the time and more.)
inline size_t with_talk(anim::stance::Table& t) {
    const size_t n = t.rows.size();
    for (size_t i = 0; i < n; ++i) { anim::stance::Stance s = t.rows[i]; s.name = "talk:" + s.name; const auto keeps = [](anim::stance::Arm a) { using A = anim::stance::Arm; return a == A::Pocket || a == A::PocketThumb || a == A::Hook || a == A::Hip || a == A::BackPocket; };
        const bool one = keeps(s.arm_on); s.arm_on = one ? s.arm_on : anim::stance::Arm::Hang; s.arm_off = !one && keeps(s.arm_off) ? s.arm_off : anim::stance::Arm::Hang; s.out_on = s.out_off = 0.0f; s.look_yaw = 0.0f; s.look_pitch = 0.0f; s.tilt = 0.0f; s.round *= 0.5f; s.shrug = 0.0f; t.rows.push_back(std::move(s)); }
    return n;
}
// WHAT HIS HANDS DO MEANWHILE (2027-01-01). Who stands with his arms by his side takes his own wrist now and then and draws the cuff straight, holds
// an elbow and rubs it, lays his hands together - six to nine seconds, on the same legs, and lets them hang again. Each is a row of the table
// like any other, so the hands lie where this body has them; anim::stance::Stir is what they do there.
enum Visit : uint8_t { kNoVisit, kCuff, kElbow, kTogether, kVisits };
struct Visits { size_t from = 0; std::vector<int> row; };      // (row[posture]: its first one in the table, kVisits - 1 in a row; -1: none)
inline Visits with_visits(anim::stance::Table& t, size_t postures) {
    using namespace anim::stance;
    Visits v; v.from = t.rows.size(); v.row.assign(postures, -1);
    for (size_t i = 0; i < postures; ++i) {
        const Stance b = t.rows[i]; if (b.arm_on != Arm::Hang || b.arm_off != Arm::Hang || (b.who & kPhone)) continue;
        v.row[i] = int(t.rows.size());
        for (int k = 1; k < kVisits; ++k) {
            Stance s = b; s.out_on = s.out_off = 0.0f;
            if (k == kCuff) { s.name = "cuff:" + b.name; s.arm_on = Arm::LowHold; s.arm_off = Arm::Low; s.stir = Stir::Tug; s.look_pitch = std::min(b.look_pitch, 0.0f) - 0.22f; s.look_yaw = 0.0f; }
            else if (k == kElbow) { s.name = "elbow:" + b.name; s.arm_on = Arm::HoldElbow; s.stir = Stir::Rub; }
            else { s.name = "together:" + b.name; s.arm_on = s.arm_off = (i & 1) ? Arm::Low : Arm::Belly; s.stir = Stir::Thumb; }
            t.rows.push_back(std::move(s));
        }
    }
    return v;
}
inline Visit visit_at(uint32_t who, double clock, bool tidy, bool listens) {
    const double period = 17.0 + 11.0 * double(chance(who, 541u)), x = clock / period + double(chance(who, 542u)) + 2.0, n = std::floor(x);
    const uint32_t slot = uint32_t(int64_t(n)); const float in = float((x - n) * period), at = 1.0f + 5.0f * chance(who, slot * 3u + 543u), takes = 6.0f + 3.0f * chance(who, slot * 3u + 544u);
    if (chance(who, slot * 3u + 545u) >= (listens ? 0.28f : 0.38f) || in < at || in >= at + takes) return kNoVisit;
    const float u = chance(who, slot * 3u + 546u); const bool elbow = !tidy;
    return u < 0.30f ? kCuff : u < 0.62f && elbow ? kElbow : kTogether;
}
// Does somebody who waits read his phone now? (at a stop, before a shop: about a third of the time, the old hardly)
inline bool reads_phone(uint32_t who, double clock, bool old) { const uint32_t n = spell_at(who, clock); return chance(who, n ^ 0xF0E1u) < (old ? 0.06f : 0.16f + 0.34f * chance(who, 523u)); }

}  // namespace vibe::npc::standlife
