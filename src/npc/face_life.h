#pragma once
// WHAT A FACE DOES WHEN NOTHING MUCH HAPPENS (2026-12-24, the owner: "people on the beach have strange face expressions. let them show different
// expressions, maybe talk to each other, be realistic, part of a system"). Before: everybody wore one of 22 full-strength expressions all the
// time, another every 5 - 11 s - a stranger on a towel laughed at the sky, then grieved. Now
//   - everybody has a RESTING FACE of his own, near neutral: a little friendly, a little tired, a brow that sits high or low;
//   - an expression is a MOMENT: it comes in half a second, stays one to three and goes back to the resting face, at part strength; between
//     two of them there is nothing for a while;
//   - two who are near each other CHAT, in spells: one has the word (his mouth moves in syllables, his brows go up on the stressed ones), the
//     other looks at him, and answers with his face: a smile that follows the speaker's, both laughing at the end of some turns;
//   - in the sun the eyes narrow, and who lies in it has them shut for spells.
// All of it follows from the people's numbers and a clock (stand_life.h). Values: the expression's eight channels, npc_world.cpp kEmotions.
// Used by vk_engine/npc_world.cpp. Tests: tests/test_stand_life.cpp [faces].
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "npc/stand_life.h"

namespace vibe::npc::facelife {

using standlife::chance;

struct Face { float smile = 0, wide = 0, furrow = 0, cheek = 0, nose = 0, jaw = 0, brow = 0, lid = 0; };
inline Face mix(const Face& a, const Face& b, float k) {
    const auto m = [k](float x, float y) { return x + (y - x) * k; };
    return { m(a.smile, b.smile), m(a.wide, b.wide), m(a.furrow, b.furrow), m(a.cheek, b.cheek), m(a.nose, b.nose), m(a.jaw, b.jaw), m(a.brow, b.brow), m(a.lid, b.lid) };
}
inline float ease(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// The face somebody has when he thinks of nothing.
inline Face resting(uint32_t who) {
    const auto u = [who](uint32_t n) { return 2.0f * chance(who, 700u + n) - 1.0f; };
    return { 0.07f + 0.11f * u(1), 0.06f * u(2), 0.08f * u(3), 0.0f, 0.0f, 0.0f, 0.12f * u(4), 0.09f + 0.09f * u(5) };
}

// Moments: which one it is (the number the caller picks an expression by) and how much of it shows now (0 .. ~0.75).
struct Moment { uint32_t n = 0; float k = 0.0f; };
inline Moment moment(uint32_t who, double clock, float often = 1.0f) {
    const double period = 6.0 + 5.0 * double(chance(who, 720u)), x = clock / period + double(chance(who, 721u));
    const uint32_t n = uint32_t(int64_t(std::floor(x)));
    const float t = float((x - std::floor(x)) * period);
    if (chance(who, n ^ 0x7E1u) > 0.62f * often) return { n, 0.0f };
    const float from = 0.4f + 1.2f * chance(who, n ^ 0x7E2u), hold = 1.0f + 1.9f * chance(who, n ^ 0x7E3u);
    const float most = 0.38f + 0.37f * chance(who, n ^ 0x7E4u);
    return { n, most * ease(from, from + 0.45f, t) * (1.0f - ease(from + 0.45f + hold, from + 1.35f + hold, t)) };
}

// Two near each other: do they chat now, and who has the word. The same answer whichever of the two asks.
struct Chat { bool on = false, mine = false, laugh = false; float t = 0.0f; uint32_t n = 0; bool joke = false; };      // (joke: a turn that began with a laugh)
inline Chat chat(uint32_t me, uint32_t other, double clock, float share) {
    const uint32_t lo = std::min(me, other), hi = std::max(me, other), pair = standlife::mix(lo, hi);
    const auto spell = [&](double t) { return chance(pair, uint32_t(int64_t(std::floor(t / 31.0 + double(chance(pair, 740u))))) ^ 0x741u) < share; };
    Chat c;
    c.on = spell(clock);
    if (!c.on) return c;
    const standlife::Turn now = standlife::turn_of(pair, clock);
    c.t = now.t; c.n = now.n;
    c.mine = (chance(lo, now.n ^ pair) > chance(hi, now.n ^ pair)) == (me == lo);
    c.joke = standlife::laughs(pair, now.n) && spell(clock - double(now.t));      // (not when they began to talk in the middle of the turn)
    c.laugh = c.joke && now.t < 3.2f;      // (at what was just said)
    return c;
}

// The mouth of who speaks: syllables, four to five a second, in phrases with a breath between them. x: how far it is open (0..1), y: wide / round.
struct Mouth { float open = 0.0f, wide = 0.0f, stress = 0.0f; };
inline Mouth speaking(uint32_t who, const Chat& c) {
    if (c.t < 0.35f) return {};
    const float rate = 4.1f + 1.1f * chance(who, 760u), s = (c.t - 0.35f) * rate;
    const uint32_t syl = uint32_t(s), word = c.n * 131u;
    // (a phrase is 5 - 11 syllables, then two of silence)
    uint32_t left = syl, phrase = 0;
    for (; phrase < 24; ++phrase) { const uint32_t len = 7u + uint32_t(7.0f * chance(who, word ^ (phrase + 800u))); if (left < len) { if (left + 2u >= len) return {}; break; } left -= len; }
    const float f = s - float(syl), up = std::sin(3.14159265f * f);
    const float big = 0.35f + 0.65f * chance(who, word + syl), stress = left % 3u == 1u ? 1.0f : 0.0f;
    return { up * big * (0.8f + 0.3f * stress), (2.0f * chance(who, word + syl + 7777u) - 1.0f) * up, stress * up };
}
// ... put on a face. The one who listens: `Chat::mine` false.
// (`lips`: whether the words are in the face's own jaw and mouth; a face near by has lips for them - engine/face_person.h speech)
inline Face chatting(uint32_t who, uint32_t other, const Chat& c, Face f, bool lips = true) {
    if (c.laugh) {
        const float late = 0.15f + 0.5f * chance(who, c.n), k = ease(late, late + 0.35f, c.t) * (1.0f - ease(2.0f, 3.1f, c.t)) * (0.55f + 0.35f * chance(who, c.n ^ 0x55u));
        return mix(f, Face{ 0.90f, 0.35f, 0.0f, 0.85f, 0.08f, 0.17f, 0.15f, 0.34f }, k);
    }
    // (the turn's tone, the same for both: mostly friendly, now and then serious; the listener's face follows by half)
    const float tone = chance(std::min(who, other), c.n ^ 0x99u), follow = c.mine ? 1.0f : 0.55f * ease(0.6f, 1.8f, c.t);
    if (tone < 0.68f) { f.smile += 0.32f * follow * (0.5f + tone); f.cheek += 0.22f * follow; }
    else { f.furrow += 0.24f * follow; f.brow += 0.10f * follow; f.smile *= 1.0f - 0.7f * follow; }
    if (c.mine) {
        const Mouth m = speaking(who, c);
        if (lips) { f.jaw += 0.115f * m.open; f.wide += 0.30f * m.wide; }
        f.brow += 0.38f * m.stress * chance(who, c.n ^ 0x31u);
    } else {
        // (now and then the brows: oh? really?)
        const float at = 1.5f + 3.0f * chance(who, c.n ^ 0x61u);
        if (chance(who, c.n ^ 0x62u) < 0.5f) f.brow += 0.45f * ease(at, at + 0.2f, c.t) * (1.0f - ease(at + 0.6f, at + 1.1f, c.t));
    }
    return f;
}

// Who lies in the sun: the eyes shut (0..1), in spells of half a minute; never while he chats.
inline float dozing(uint32_t who, double clock) {
    const double period = 26.0 + 18.0 * double(chance(who, 780u)), x = clock / period + double(chance(who, 781u));
    const float t = float((x - std::floor(x)) * period), len = float(period) * (0.45f + 0.35f * chance(who, uint32_t(int64_t(std::floor(x))) ^ 0x782u));
    return ease(0.0f, 1.2f, t) * (1.0f - ease(len, len + 0.7f, t));
}
}  // namespace vibe::npc::facelife
