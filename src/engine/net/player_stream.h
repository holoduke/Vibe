// THE PLAYERS' STATES, PER RECEIVER (2026-12-13, protocol 60; docs/ARCHITECTURE.md "LAN: what each player is told",
// "The players' states"). Until protocol 57 the host told every client every other player's whole state (48 bytes and
// 8 of name and time) thirty times a second wherever they stood, and a client its own to the host: 1.86 kB/s a
// client and player. Now, between the game's PackedState on one machine and the same struct on the other:
//   * A RATE PER RECEIVER (ps_band, PlayerFeed): every state while he is near (kPsNear), in the same car, aimed at
//     by the receiver or aiming at him; ten a second at most to kPsMid; two a second to as far as the receiver sees
//     (kPsFar x his `see`: the height he flies at widens it, haze shrinks it); beyond that one in two seconds, for
//     the map's dot. What happens to him that is no movement (a shot, his health, his weapon, a car, a seat) goes
//     at once whatever the band.
//   * ONLY WHAT CHANGED AGAINST WHAT THE RECEIVER ACKNOWLEDGED (state_write / state_read): a mask of 18 fields and
//     those that differ; the place as millimetres from the acknowledged one, the velocity in 1/256 m/s. Somebody who
//     stands costs nothing. A lost packet delays and never breaks: every packet is a difference to one the receiver
//     SAID it has, never to one that may be lost.
//   * CARRIED ON BETWEEN TELLINGS (PsCarry): a player told seldom (the `thin` bit) is carried on along his velocity
//     on the receiver, a state every kPsStepMs, for kPsCarryMs at most - the sender does the same sum and tells him
//     again only when that has gone wrong by more than ps_tol (or his keys, his aim, his stance changed).
// The game's code (body_drive.h, net_anim.h, SnapBuffer) sees the same PackedState / PlayerState stream as before:
// what is not told is as it was, the place is within half a millimetre, the velocity within 2 mm/s.
// No sockets: tests/test_netint.cpp ([netint]).
#pragma once

#include "engine/net/net_state.h"
#include "server/bits.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

namespace vibe::net {

// ---- one state against another -------------------------------------------------------------------------------
enum : uint32_t { kPfPos = 1u, kPfVel = 2u, kPfYaw = 4u, kPfPitch = 8u, kPfCrouch = 16u, kPfFlags = 32u, kPfHealth = 64u, kPfWeapon = 128u,
                  kPfMove = 256u, kPfShot = 512u, kPfLean = 1024u, kPfRide = 2048u, kPfBody = 4096u, kPfSeat = 8192u, kPfAim = 16384u,
                  kPfWishYaw = 32768u, kPfWishPush = 65536u, kPfFine = 131072u };
constexpr int kPfBits = 18;
// (what is no movement: it goes at once, whatever the receiver's band)
constexpr uint32_t kPfEvent = kPfFlags | kPfHealth | kPfWeapon | kPfShot | kPfRide | kPfBody | kPfSeat;
constexpr float kPsPosUnit = 0.001f;            // a place's step against the acknowledged one (m)
constexpr float kPsVelUnit = 1.0f / 256.0f;     // a velocity's step (m/s)

// What the receiver will read of `cur` given `base` (as IT has it), and which fields differ. The place and the
// velocity are the only ones that are not `cur`'s to the bit.
struct StateDelta {
    uint32_t    mask = 0;
    PackedState as_read{};
    int         pos_kind = 0;                   // 0: 10 bits a component, 1: 14, 2: the three floats
    int32_t     dq[3] = { 0, 0, 0 };
    bool        vel_raw = false;
    uint8_t     vel_ch = 0;                     // which components differ
    int32_t     vq[3] = { 0, 0, 0 };
};
inline StateDelta state_delta(const PackedState& base, const PackedState& cur) {
    StateDelta d;
    d.as_read = cur;
    // the place: millimetres from the base's
    if (std::memcmp(base.p, cur.p, sizeof(cur.p)) != 0) {
        bool fits = true, any = false;
        for (int k = 0; k < 3; ++k) {
            const double q = std::round((double(cur.p[k]) - double(base.p[k])) / double(kPsPosUnit));
            if (!(std::abs(q) < 8191.0)) { fits = false; break; }
            d.dq[k] = int32_t(q);
            any = any || d.dq[k] != 0;
        }
        if (!fits) { d.pos_kind = 2; d.mask |= kPfPos; }
        else if (any) {
            d.pos_kind = (std::abs(d.dq[0]) < 511 && std::abs(d.dq[1]) < 511 && std::abs(d.dq[2]) < 511) ? 0 : 1;
            for (int k = 0; k < 3; ++k) d.as_read.p[k] = base.p[k] + float(d.dq[k]) * kPsPosUnit;
            d.mask |= kPfPos;
        } else std::memcpy(d.as_read.p, base.p, sizeof(cur.p));      // (under half a millimetre: as it was)
    }
    // the velocity: 1/256 m/s, the components that differ
    if (std::memcmp(base.v, cur.v, sizeof(cur.v)) != 0) {
        for (int k = 0; k < 3; ++k) {
            if (std::memcmp(&base.v[k], &cur.v[k], sizeof(float)) == 0) continue;
            const double q = std::round(double(cur.v[k]) / double(kPsVelUnit));
            if (!(std::abs(q) < 32767.0)) { d.vel_raw = true; break; }
            d.vq[k] = int32_t(q);
            const float r = float(d.vq[k]) * kPsVelUnit;
            if (std::memcmp(&r, &base.v[k], sizeof(float)) == 0) continue;      // (the same step as the base's)
            d.as_read.v[k] = r;
            d.vel_ch |= uint8_t(1u << k);
        }
        if (d.vel_raw) { std::memcpy(d.as_read.v, cur.v, sizeof(cur.v)); d.vel_ch = 7; d.mask |= kPfVel; }
        else {
            for (int k = 0; k < 3; ++k) if (!(d.vel_ch & (1u << k))) d.as_read.v[k] = base.v[k];
            if (d.vel_ch) d.mask |= kPfVel;
        }
    }
    if (base.fine_x != cur.fine_x || base.fine_z != cur.fine_z) d.mask |= kPfFine;
    if (base.yaw != cur.yaw) d.mask |= kPfYaw;
    if (base.pitch != cur.pitch) d.mask |= kPfPitch;
    if (base.crouch != cur.crouch) d.mask |= kPfCrouch;
    if (base.flags != cur.flags) d.mask |= kPfFlags;
    if (base.health != cur.health) d.mask |= kPfHealth;
    if (base.weapon != cur.weapon) d.mask |= kPfWeapon;
    if (base.move != cur.move) d.mask |= kPfMove;
    if (base.shot_seq != cur.shot_seq) d.mask |= kPfShot;
    if (base.lean != cur.lean) d.mask |= kPfLean;
    if (base.ride_key != cur.ride_key) d.mask |= kPfRide;
    if (base.body != cur.body) d.mask |= kPfBody;
    if (base.seat != cur.seat || base.seat_t != cur.seat_t || std::memcmp(base.seat_off, cur.seat_off, 3) != 0 || base.seat_yaw != cur.seat_yaw) d.mask |= kPfSeat;
    if (base.aim_dist != cur.aim_dist) d.mask |= kPfAim;
    if (base.wish_yaw != cur.wish_yaw) d.mask |= kPfWishYaw;
    if (base.wish_push != cur.wish_push) d.mask |= kPfWishPush;
    return d;
}
inline void put_f32(server::BitWriter& w, float f) { uint32_t u; std::memcpy(&u, &f, 4); w.put(u, 32); }
inline float get_f32(server::BitReader& r) { const uint32_t u = r.get(32); float f; std::memcpy(&f, &u, 4); return f; }
// `base` null: the whole state, 50 bytes as they are.
inline void state_write(server::BitWriter& w, const PackedState* base, const PackedState& cur, const StateDelta* d) {
    if (!base || !d) {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(&cur);
        for (size_t i = 0; i < sizeof(PackedState); ++i) w.put(b[i], 8);
        return;
    }
    w.put(d->mask, kPfBits);
    if (d->mask & kPfPos) {
        w.put(uint32_t(d->pos_kind), 2);
        if (d->pos_kind == 2) { for (int k = 0; k < 3; ++k) put_f32(w, cur.p[k]); }
        else { for (int k = 0; k < 3; ++k) w.put_s(d->dq[k], d->pos_kind == 0 ? 10 : 14); }
    }
    if (d->mask & kPfVel) {
        w.flag(d->vel_raw);
        if (d->vel_raw) { for (int k = 0; k < 3; ++k) put_f32(w, cur.v[k]); }
        else { w.put(d->vel_ch, 3); for (int k = 0; k < 3; ++k) if (d->vel_ch & (1u << k)) w.put_s(d->vq[k], 16); }
    }
    if (d->mask & kPfFine) { w.put_s(cur.fine_x,8); w.put_s(cur.fine_z,8); }
    if (d->mask & kPfYaw) w.put(cur.yaw, 16);
    if (d->mask & kPfPitch) w.put(uint16_t(cur.pitch), 16);
    if (d->mask & kPfCrouch) w.put(cur.crouch, 8);
    if (d->mask & kPfFlags) w.put(cur.flags, 8);
    if (d->mask & kPfHealth) w.put(cur.health, 8);
    if (d->mask & kPfWeapon) w.put(cur.weapon, 8);
    if (d->mask & kPfMove) w.put(cur.move, 8);
    if (d->mask & kPfShot) w.put(cur.shot_seq, 16);
    if (d->mask & kPfLean) w.put(cur.lean, 8);
    if (d->mask & kPfRide) w.put(cur.ride_key, 16);
    if (d->mask & kPfBody) w.put(cur.body, 8);
    if (d->mask & kPfSeat) { w.put(cur.seat, 8); w.put(cur.seat_t, 8); for (int k = 0; k < 3; ++k) w.put(uint8_t(cur.seat_off[k]), 8); w.put(cur.seat_yaw, 8); }
    if (d->mask & kPfAim) w.put(cur.aim_dist, 8);
    if (d->mask & kPfWishYaw) w.put(cur.wish_yaw, 8);
    if (d->mask & kPfWishPush) w.put(cur.wish_push, 8);
}
inline bool state_read(server::BitReader& r, const PackedState* base, PackedState& out) {
    if (!base) {
        uint8_t* b = reinterpret_cast<uint8_t*>(&out);
        for (size_t i = 0; i < sizeof(PackedState); ++i) b[i] = uint8_t(r.get(8));
        return r.ok();
    }
    out = *base;
    const uint32_t mask = r.get(kPfBits);
    if (mask & kPfPos) {
        const int kind = int(r.get(2));
        if (kind > 2) return false;
        if (kind == 2) { for (int k = 0; k < 3; ++k) out.p[k] = get_f32(r); }
        else { for (int k = 0; k < 3; ++k) out.p[k] = base->p[k] + float(r.get_s(kind == 0 ? 10 : 14)) * kPsPosUnit; }
    }
    if (mask & kPfVel) {
        if (r.flag()) { for (int k = 0; k < 3; ++k) out.v[k] = get_f32(r); }
        else { const uint32_t ch = r.get(3); for (int k = 0; k < 3; ++k) if (ch & (1u << k)) out.v[k] = float(r.get_s(16)) * kPsVelUnit; }
    }
    if (mask & kPfFine) { out.fine_x=int8_t(r.get_s(8)); out.fine_z=int8_t(r.get_s(8)); }
    if (mask & kPfYaw) out.yaw = uint16_t(r.get(16));
    if (mask & kPfPitch) out.pitch = int16_t(uint16_t(r.get(16)));
    if (mask & kPfCrouch) out.crouch = uint8_t(r.get(8));
    if (mask & kPfFlags) out.flags = uint8_t(r.get(8));
    if (mask & kPfHealth) out.health = uint8_t(r.get(8));
    if (mask & kPfWeapon) out.weapon = uint8_t(r.get(8));
    if (mask & kPfMove) out.move = uint8_t(r.get(8));
    if (mask & kPfShot) out.shot_seq = uint16_t(r.get(16));
    if (mask & kPfLean) out.lean = uint8_t(r.get(8));
    if (mask & kPfRide) out.ride_key = uint16_t(r.get(16));
    if (mask & kPfBody) out.body = uint8_t(r.get(8));
    if (mask & kPfSeat) { out.seat = uint8_t(r.get(8)); out.seat_t = uint8_t(r.get(8)); for (int k = 0; k < 3; ++k) out.seat_off[k] = int8_t(uint8_t(r.get(8))); out.seat_yaw = uint8_t(r.get(8)); }
    if (mask & kPfAim) out.aim_dist = uint8_t(r.get(8));
    if (mask & kPfWishYaw) out.wish_yaw = uint8_t(r.get(8));
    if (mask & kPfWishPush) out.wish_push = uint8_t(r.get(8));
    return r.ok();
}

// ---- who is near whom -----------------------------------------------------------------------------------------
constexpr float  kPsNear = 80.0f, kPsMid = 300.0f, kPsFar = 1500.0f;      // metres (the last: x the receiver's `see`)
constexpr float  kPsHyst = 1.12f;                                         // a band is left only this far beyond its radius
constexpr double kPsMidMs = 95.0, kPsFarMs = 480.0, kPsBeyondMs = 1950.0; // a state at most this often, by band (near: every one)
constexpr double kPsBeatMs = 95.0;        // a packet at least this often (it carries the clock and the acknowledgement)
constexpr uint32_t kPsStepMs = 100;       // a thinned player is carried on a state every this
constexpr uint32_t kPsCarryMs = 1000;     // ... for this long past his last told state
constexpr double kPsRefreshMs = 700.0;    // somebody thinned who moves is told again after this, right or not (the carry never runs out)
inline double ps_interval_ms(int band) { return band <= 0 ? 0.0 : band == 1 ? kPsMidMs : band == 2 ? kPsFarMs : kPsBeyondMs; }
// How wrong a carried-on place may be before he is told again (metres), and his aim (radians).
inline float ps_tol(float dist) { return std::clamp(0.0025f * dist, 0.10f, 3.0f); }
inline float ps_ang_tol(int band) { return band <= 1 ? 0.05f : 0.12f; }

// The receiver, as the sender knows him (a client's own state at the host). `known` false: everything is near.
struct PsView {
    bool     known = false;
    float    p[3] = { 0, 0, 0 }, v[3] = { 0, 0, 0 };
    float    yaw = 0.0f, pitch = 0.0f;
    uint16_t ride_key = 0;
    float    see = 1.0f;                  // how far he sees, of kPsFar (server::Viewer::see: height widens, haze shrinks)
};
inline float ps_ray_miss(const float o[3], float yaw, float pitch, const float at[3]) {
    const float cp = std::cos(pitch);
    const float d[3] = { std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp };
    const float r[3] = { at[0] - o[0], at[1] - o[1], at[2] - o[2] };
    const float along = r[0] * d[0] + r[1] * d[1] + r[2] * d[2];
    if (along <= 0.0f) return 1e9f;
    const float m[3] = { r[0] - d[0] * along, r[1] - d[1] * along, r[2] - d[2] * along };
    return std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
}
// 0 near (every state), 1 mid, 2 far, 3 beyond what he sees. `prev`: the band it was in (-1: none).
inline int ps_band(const PsView& him, const PackedState& s, int prev) {
    if (!him.known) return 0;
    constexpr float kTwoPi = 6.28318530718f, kHalfPi = 1.57079632679f;
    const float dx = s.p[0] - him.p[0], dy = s.p[1] - him.p[1], dz = s.p[2] - him.p[2];
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
    // (where the two are a second and a half on: who closes in counts as nearer)
    const float ex = dx + (s.v[0] - him.v[0]) * 1.5f, ey = dy + (s.v[1] - him.v[1]) * 1.5f, ez = dz + (s.v[2] - him.v[2]) * 1.5f;
    const float d1 = std::min(d, std::sqrt(ex * ex + ey * ey + ez * ez));
    const float far_r = kPsFar * std::clamp(him.see, 0.5f, 3.0f);
    int b = d1 <= kPsNear ? 0 : d1 <= kPsMid ? 1 : d1 <= far_r ? 2 : 3;
    const float rr[3] = { kPsNear, kPsMid, far_r };
    if (prev >= 0 && prev < 3 && b > prev && d1 <= rr[prev] * kPsHyst) b = prev;
    if (b == 0 || b == 3) return b;
    // in the same car; in the receiver's sights; the receiver in his
    if (him.ride_key != 0 && him.ride_key == s.ride_key) return 0;
    if (ps_ray_miss(him.p, him.yaw, him.pitch, s.p) < 3.5f) return 0;
    if (ps_ray_miss(s.p, float(s.yaw) / 65536.0f * kTwoPi, float(s.pitch) / 32767.0f * kHalfPi, him.p) < 3.5f) return 0;
    return b;
}
// Is the receiver, carrying a thinned player on from `sent` (told `age_ms` ago), still right about `cur`?
inline bool ps_carry_right(const PackedState& sent, const PackedState& cur, double age_ms, float dist, int band) {
    constexpr float kTwoPi = 6.28318530718f, kHalfPi = 1.57079632679f;
    // Do not extrapolate a free fall across deployment, a snag or touchdown.
    if (sent.seat != cur.seat) return false;
    if ((cur.seat & 0xe0u) == kWingTag &&
        (std::abs(int(sent.seat_t)-int(cur.seat_t)) > 8 ||
         std::abs(int(sent.seat_yaw)-int(cur.seat_yaw)) > 12)) return false;
    if (sent.move != cur.move || sent.wish_yaw != cur.wish_yaw || sent.lean != cur.lean) return false;
    if (std::abs(int(sent.wish_push) - int(cur.wish_push)) > 12 || std::abs(int(sent.crouch) - int(cur.crouch)) > 20) return false;
    const float t = float(std::min(age_ms, double(kPsCarryMs + kMaxExtrapolateMs))) * 0.001f;
    float e2 = 0.0f, dv2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const int cm = k==0 ? sent.fine_x-cur.fine_x : k==2 ? sent.fine_z-cur.fine_z : 0;
        const float e = (sent.p[k]-cur.p[k]) + .01f*cm + sent.v[k]*t, dv = sent.v[k] - cur.v[k];
        e2 += e * e; dv2 += dv * dv;
    }
    const float tol = ps_tol(dist);
    if (e2 > tol * tol || dv2 > 1.0f) return false;
    const float at = ps_ang_tol(band);
    const float dyaw = float(int16_t(uint16_t(sent.yaw - cur.yaw))) / 65536.0f * kTwoPi;
    const float dpitch = float(int(sent.pitch) - int(cur.pitch)) / 32767.0f * kHalfPi;
    if (std::abs(dyaw) > at || std::abs(dpitch) > at) return false;
    if (sent.aim_dist != cur.aim_dist && std::abs(int(sent.aim_dist) - int(cur.aim_dist)) > 24) return false;      // (the aim point moved to half or twice as far)
    return true;
}

// ---- the stream: packets of differences to an acknowledged one -----------------------------------------------
constexpr int kPsSlots = 16;              // players one receiver is told of (a slot is 4 bits)
constexpr int kPsRing = 32;               // packets back a difference may reach
struct PsEntry { uint32_t id = 0; uint32_t t = 0; PackedState s{}; };      // (id 0: nobody)
struct PsSnap { bool have = false; uint8_t seq = 0; uint16_t alive = 0, rotating = 0; PsEntry e[kPsSlots]; };

// THE SENDER'S SIDE, one per receiver (the host: one per client, every other player in it; a client: one, itself).
class PlayerFeed {
   public:
    struct Subject { uint32_t id = 0; uint32_t t = 0; PackedState s{}; bool alive = true; bool rotating = false; };
    struct Stats { uint64_t packets = 0, bytes = 0, records = 0, full = 0, by_band[4] = { 0, 0, 0, 0 }; };
    // One packet's bits for the receiver (no type byte, no time: the caller's), or false: nothing to say and no beat
    // due. `now_ms`: this machine's clock; `head_t`: the session's time the packet is stamped with (a state's own
    // time goes as milliseconds before it); `him`: the receiver; `peer_ack`: the newest packet of HIS stream this
    // machine has taken in (PlayerRx::ack), which rides along.
    bool build(double now_ms, uint32_t head_t, const PsView& him, const Subject* subj, int n, bool peer_ack_ok, uint8_t peer_ack, std::vector<uint8_t>& out, bool compact_names = false) {
        out.clear();
        const PsSnap* base = nullptr;
        // Use the full send count locally. After a long gap the same wire
        // byte can name a different, unacknowledged packet in the ring.
        if (ack_packet_ && stats_.packets + 1 - ack_packet_ <= kPsRing - 2)
            base = &ring_[ack_packet_ % kPsRing];
        PsSnap next = base ? *base : PsSnap();
        next.rotating = 0;
        struct Rec { int slot; bool named; uint32_t back; bool thin; const PackedState* b; StateDelta d; const Subject* s; int band; };
        Rec recs[kPsSlots];
        int n_rec = 0;
        uint16_t alive = 0, used = 0;
        for (int i = 0; i < n && i < kPsSlots; ++i) {
            const Subject& S = subj[i];
            if (!S.id) continue;
            const int slot = slot_for(S.id, subj, n);
            if (slot < 0 || (used & (1u << slot))) continue;
            used |= uint16_t(1u << slot);
            if (S.alive) alive |= uint16_t(1u << slot);
            if (S.rotating) next.rotating |= uint16_t(1u << slot);
            Slot& L = slot_[slot];
            const bool named = !base || base->e[slot].id != S.id;
            const PackedState* b = named ? nullptr : &base->e[slot].s;
            const int band = ps_band(him, S.s, L.band);
            L.band = int8_t(band);
            Rec r{ slot, named, 0u, S.rotating || band > 0, b, StateDelta(), &S, band };
            bool go = named;
            if (!go) {
                r.d = state_delta(*b, S.s);
                // A -> B -> A before the ACK for B. An omitted record leaves
                // the viewer showing B, even when this packet uses A as its
                // baseline. An explicit empty delta restores A. Repeat until
                // an ACK includes this run of identical poses.
                if (!r.d.mask && L.have && int32_t(base->e[slot].t - L.changed_t) >= 0 &&
                    std::memcmp(&L.last.s, b, sizeof(*b)) == 0) continue;
                const double age = now_ms - L.sent_ms;
                // (does he certainly have what was last sent? only when the packet he acknowledged holds that very state)
                const bool certain = L.have && L.last.id == S.id && base->e[slot].t == L.last.t;
                if (!r.d.mask || band == 0) go = true;
                else if (!certain) go = age >= std::max(ps_interval_ms(band), kPsBeatMs);
                else {
                    const uint32_t ch = state_delta(L.last.s, S.s).mask;
                    if (ch == 0) continue;
                    if ((ch & kPfEvent) && band < 3) go = true;
                    else if (age < ps_interval_ms(band)) go = false;
                    else {
                        const float dx = S.s.p[0] - him.p[0], dy = S.s.p[1] - him.p[1], dz = S.s.p[2] - him.p[2];
                        const bool moving = L.last.s.v[0] != 0.0f || L.last.s.v[1] != 0.0f || L.last.s.v[2] != 0.0f;
                        go = (ch & kPfEvent) != 0 || (moving && age >= kPsRefreshMs) || !ps_carry_right(L.last.s, S.s, age, std::sqrt(dx * dx + dy * dy + dz * dz), band);
                    }
                }
            }
            if (!go) continue;
            const uint32_t back = head_t > S.t ? head_t - S.t : 0u;
            r.back = std::min(back, 2047u);
            recs[n_rec++] = r;
        }
        const bool alive_ch = !base || base->alive != alive;
        if (n_rec == 0 && !alive_ch && now_ms - packet_ms_ < kPsBeatMs && packet_ms_ > -1e11) return false;
        const uint8_t seq = ++seq_;
        server::BitWriter w(out);
        w.flag(peer_ack_ok); w.put(peer_ack, 8);
        w.put(seq, 8);
        w.flag(base != nullptr);
        if (base) w.put(base->seq, 8);
        w.flag(alive_ch);
        if (alive_ch) w.put(alive, kPsSlots);
        w.put(uint32_t(n_rec), 5);
        const PackedState empty{};
        for (int k = 0; k < n_rec; ++k) {
            Rec& r = recs[k];
            w.put(uint32_t(r.slot), 4);
            w.flag(r.named);
            if (r.named) w.put(r.s->id, 32);
            w.flag(r.thin);
            w.flag(r.back != 0);
            if (r.back) w.put(r.back, 11);
            // Rotating slots rarely have a usable baseline. Encode a new name
            // against a known zero state, independent of any previous occupant.
            if (r.named && compact_names) {
                r.b = &empty;
                r.d = state_delta(empty, r.s->s);
            }
            state_write(w, r.b, r.s->s, r.b ? &r.d : nullptr);
            PsEntry& e = next.e[r.slot];
            e.id = r.s->id; e.t = r.s->t; e.s = r.b ? r.d.as_read : r.s->s;
            Slot& L = slot_[r.slot];
            if (!L.have || std::memcmp(&L.last.s, &e.s, sizeof(e.s)) != 0) L.changed_t = e.t;
            L.last = e; L.have = true; L.sent_ms = now_ms;
            ++stats_.records; ++stats_.by_band[r.band & 3];
            if (r.named) ++stats_.full;
        }
        w.flush();
        next.have = true; next.seq = seq; next.alive = alive;
        ring_[seq % kPsRing] = next;
        packet_ms_ = now_ms;
        ++stats_.packets; stats_.bytes += out.size();
        return true;
    }
    // The receiver's word: the newest packet of this stream it has taken in.
    void acked(uint8_t seq) {
        // Only a packet still in our send window can be a usable baseline.
        // Ignore a repeated ACK even if the send counter has lapped it.
        const uint8_t behind = uint8_t(seq_ - seq);
        if (behind >= kPsRing || behind >= stats_.packets) return;
        if (ack_packet_ && uint8_t(ack_packet_) == seq) return;
        ack_packet_ = std::max(ack_packet_, stats_.packets - behind);
    }
    // The highest ACK alone cannot distinguish a lost snapshot from a lost
    // reply. The receiver also reports the preceding fifteen arrivals. Only
    // request fresh states for gaps crossed by this ACK, never replay old poses.
    template<class Retry>
    void acked(uint8_t seq, uint16_t received, Retry retry) {
        acked(seq,received,retry,[](uint32_t){});
    }
    template<class Retry,class Confirm>
    void acked(uint8_t seq, uint16_t received, Retry retry, Confirm confirm) {
        if (!(received & 1u)) return;
        const auto previous = ack_packet_;
        acked(seq);
        const int limit = int(std::min<uint64_t>(16, ack_packet_ - previous));
        for (int i = limit - 1; i >= 0; --i) {
            const uint8_t packet = uint8_t(seq - i);
            const auto& s = ring_[packet % kPsRing];
            if (!s.have || s.seq != packet) continue;
            const bool arrived=(received & (1u << i))!=0;
            for (int j=0; j<kPsSlots; ++j) {
                if (!(s.alive & (1u << j)) || !s.e[j].id) continue;
                if (arrived) confirm(s.e[j].id);
                else if (s.rotating & (1u << j)) retry(s.e[j].id);
            }
        }
    }
    // Even an ACK still in flight can refer to the old occupant. Name the
    // returning player in full until a packet carrying the new state is ACKed.
    void forget(uint32_t id) {
        for (auto& s : slot_) if (s.id == id) s = {};
        for (auto& frame : ring_) if (frame.have)
            for (auto& entry : frame.e) if (entry.id == id) entry = {};
    }
    const Stats& stats() const { return stats_; }
    int band_of(uint32_t id) const { for (const Slot& s : slot_) if (s.id == id) return s.band; return -1; }

   private:
    struct Slot { uint32_t id = 0; int8_t band = -1; bool have = false; uint32_t changed_t = 0; PsEntry last{}; double sent_ms = -1e12; };
    // (a player keeps his slot; one whose player is gone is given to the next newcomer)
    int slot_for(uint32_t id, const Subject* subj, int n) {
        for (int k = 0; k < kPsSlots; ++k) if (slot_[k].id == id) return k;
        for (int k = 0; k < kPsSlots; ++k) {
            bool live = false;
            for (int i = 0; i < n && slot_[k].id; ++i) if (subj[i].id == slot_[k].id) live = true;
            if (!live) { slot_[k] = Slot(); slot_[k].id = id; return k; }
        }
        return -1;
    }
    Slot    slot_[kPsSlots];
    PsSnap  ring_[kPsRing];
    uint8_t seq_ = 0;
    uint64_t ack_packet_ = 0;
    double  packet_ms_ = -1e12;
    Stats   stats_{};
};

// THE RECEIVER'S SIDE of one sender's stream.
class PlayerRx {
   public:
    struct Got { uint32_t id = 0; uint32_t t = 0; PackedState s{}; bool thin = false; };
    // A packet of PlayerFeed::build with the time it is stamped with. `out`: the states in it; `alive`: the players
    // the sender still hears from. False: damaged, or a difference to a packet this side does not hold - nothing is
    // taken (and nothing acknowledged: the sender falls back to whole states). A packet that comes after a newer
    // one is left alone (true, nothing out).
    bool read(const uint8_t* data, size_t n, uint32_t head_t, std::vector<Got>& out, std::vector<uint32_t>& alive, bool compact_names = false) {
        out.clear(); alive.clear();
        if (!data || n < 3) return false;
        server::BitReader r(data, n);
        const bool pa_ok = r.flag();
        const uint8_t pa = uint8_t(r.get(8));
        const uint8_t seq = uint8_t(r.get(8));
        const bool has_base = r.flag();
        const uint8_t base_seq = has_base ? uint8_t(r.get(8)) : uint8_t(0);
        const bool alive_ch = r.flag();
        const uint16_t alive_m = alive_ch ? uint16_t(r.get(kPsSlots)) : uint16_t(0);
        const int n_rec = int(r.get(5));
        if (!r.ok() || n_rec > kPsSlots) return false;
        // At 30 Hz a gap of 128 packets makes a new sequence look old.
        // After the two-second visibility lease, a newer self-contained
        // snapshot can restart the stream. Never resume from an old delta.
        const int32_t elapsed = int32_t(head_t - last_head_);
        const bool resume = any_ && elapsed >= 2000 && !has_base;
        peer_ack_ok_ = false;
        if (any_ && (elapsed <= -2000 || (!resume && int8_t(uint8_t(seq - last_)) <= 0))) return true;
        const PsSnap* base = nullptr;
        if (has_base) { const PsSnap& b = ring_[base_seq % kPsRing]; if (!b.have || b.seq != base_seq) return false; base = &b; }
        PsSnap next = base ? *base : PsSnap();
        const PackedState empty{};
        Got got[kPsSlots];
        for (int k = 0; k < n_rec; ++k) {
            const int slot = int(r.get(4));
            const bool named = r.flag();
            Got g;
            if (named) g.id = r.get(32);
            else { if (!base || !base->e[slot].id) return false; g.id = base->e[slot].id; }
            g.thin = r.flag();
            const uint32_t back = r.flag() ? r.get(11) : 0u;
            g.t = head_t > back ? head_t - back : 0u;
            const auto* prior = named ? (compact_names ? &empty : nullptr) : &base->e[slot].s;
            if (!state_read(r, prior, g.s) || !g.id) return false;
            next.e[slot].id = g.id; next.e[slot].t = g.t; next.e[slot].s = g.s;
            got[k] = g;
        }
        if (!r.ok() || r.left() >= 8) return false;
        next.have = true; next.seq = seq; next.alive = alive_ch ? alive_m : (base ? base->alive : uint16_t(0));
        if (resume) for (auto& frame : ring_) frame.have = false;
        ring_[seq % kPsRing] = next;
        peer_ack_ok_ = pa_ok; peer_ack_ = pa;
        last_head_ = head_t;
        const int shift = any_ && !resume ? int(uint8_t(seq - last_)) : 16;
        arrivals_ = uint16_t(1u | (shift < 16 ? uint32_t(arrivals_) << shift : 0u));
        last_ = seq; any_ = true;
        out.assign(got, got + n_rec);
        for (int k = 0; k < kPsSlots; ++k) if ((next.alive & (1u << k)) && next.e[k].id) alive.push_back(next.e[k].id);
        return true;
    }
    // A snapshot can arrive before its reliable hello on the other channel.
    // The following heartbeat may be the only update for a stationary player.
    const PsEntry* latest(uint32_t id) const {
        if (!any_) return nullptr;
        const auto& frame = ring_[last_ % kPsRing];
        for (int i = 0; i < kPsSlots; ++i)
            if ((frame.alive & (1u << i)) && frame.e[i].id == id) return &frame.e[i];
        return nullptr;
    }
    bool    ack_ok() const { return any_; }               // ... and what to tell the sender: the newest packet taken in
    uint8_t ack() const { return last_; }
    uint16_t arrivals() const { return arrivals_; }
    bool    peer_ack_ok() const { return peer_ack_ok_; }  // the sender's word about THIS side's stream to it
    uint8_t peer_ack() const { return peer_ack_; }

   private:
    PsSnap  ring_[kPsRing];
    uint32_t last_head_ = 0;
    uint8_t last_ = 0, peer_ack_ = 0;
    uint16_t arrivals_ = 0;
    bool    any_ = false, peer_ack_ok_ = false;
};

// ---- carried on between tellings (the receiver) ---------------------------------------------------------------
// A thinned player's states are up to kPsRefreshMs apart; the buffer the game reads (SnapBuffer) carries a state on
// for kMaxExtrapolateMs and then lets him stand. So between two tellings the transport hands the buffer a state
// every kPsStepMs: the last told one, moved on along its velocity - what the sender reckons with (ps_carry_right).
struct PsCarry {
    bool        on = false;
    uint32_t    t0 = 0, fed_t = 0;        // the told state's time; the newest state handed on
    PlayerState s0{};
    int         n_syn = 0;                // carried-on states at the buffer's end (a told one that is older replaces them)
};
// The next carried-on state that is due at the session's time `now_ms` (false: none). `guard_ms`: how far behind
// now a state's time stays, so one that is on its way is not older than what was made up meanwhile.
inline bool ps_carry_next(PsCarry& c, uint32_t now_ms, uint32_t guard_ms, uint32_t& t, PlayerState& s) {
    if (!c.on) return false;
    if (c.s0.vx == 0.0f && c.s0.vy == 0.0f && c.s0.vz == 0.0f) return false;      // (he stands: the buffer holds him there)
    const uint32_t next = c.fed_t + kPsStepMs;
    if (next + guard_ms > now_ms || next > c.t0 + kPsCarryMs) return false;
    const float dt = float(next - c.t0) * 0.001f;
    s = c.s0;
    advance_position(s,dt);
    s.flags = uint8_t(s.flags & ~kFlagTeleport);
    t = next; c.fed_t = next;
    return true;
}
// A told state of time `t` is about to go into `snaps`: what was made up for that time and after makes way.
inline void ps_carry_told(PsCarry& c, std::deque<Snap>& snaps, uint32_t t) {
    while (c.n_syn > 0 && !snaps.empty() && snaps.back().t >= t) { snaps.pop_back(); --c.n_syn; }
    if (snaps.empty()) c.n_syn = 0;
}
inline void ps_carry_begin(PsCarry& c, bool thin, uint32_t t, const PlayerState& s) {
    c.on = thin; c.t0 = t; c.fed_t = t; c.s0 = s; c.n_syn = 0;
}

}  // namespace vibe::net
