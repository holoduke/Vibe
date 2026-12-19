// REPLICATION - see replication.h for the model, docs/ARCHITECTURE.md "LAN: what each player is told" for the wire.
#include "server/replication.h"

#include "server/bits.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vibe::server {

namespace {
constexpr size_t kKeys = size_t(Cls::Count) * size_t(kIdMax);
constexpr int kMaxRemovesPerPacket = 60;
constexpr uint16_t kNone = 0xFFFFu;
constexpr float kPi = 3.14159265f, kTwoPi = 6.28318530718f;
// the motion's fields that go only when they changed (the place always goes)
enum : uint8_t { kFYaw = 1, kFSpeed = 2, kFTurn = 4, kFGrade = 8, kFD0 = 16, kFD1 = 32, kFAccel = 64, kFAll = 127 };
constexpr int kFBits = 7;
// the packet's head: seq 16, time 32, forgets 6, records 10 - a beat ends here - then cell 16 + 16 + 12, shift 2, slot bits 4
constexpr int kBeatBits = 16 + 32 + 6 + 10;
constexpr int kHeadBits = kBeatBits + 16 + 16 + 12 + 2 + 4;
constexpr int kMaxRecords = 1023;

float wrap_pi(float a) { while (a > kPi) a -= kTwoPi; while (a < -kPi) a += kTwoPi; return a; }
int bits_for(int n) { int b = 1; while ((1 << b) < n && b < 12) ++b; return b; }      // bits that name 0 .. n-1

// One record as it goes on the wire.
struct RecOut {
    bool     named = false;               // in full: the entity's class and number with the slot
    uint16_t key = 0;
    bool     sub = false, rolls = false;
    bool     dyn = false, cut = false;
    QDyn     q{};
    uint8_t  dmask = 0;
    bool     slow = false, slow_full = false;
    uint8_t  n = 0, tick = 0;
    uint16_t smask = 0;
    uint8_t  b[kSlowMax] = {};
};
void write_rec(BitWriter& w, int slot, int slot_bits, const RecOut& r) {
    w.put(uint32_t(slot), slot_bits);
    w.flag(r.named);
    if (r.named) { w.put(r.key, 16); w.flag(r.sub); w.flag(r.rolls); }
    w.flag(r.dyn); w.flag(r.slow);
    if (r.dyn) {
        w.flag(r.cut); w.flag(r.q.abs); w.put(r.q.prec, 2);
        if (r.q.abs) { for (int k = 0; k < 3; ++k) w.put_s(r.q.p[k], 24); }
        else { w.put_s(r.q.p[0], xz_bits(r.q.prec)); w.put_s(r.q.p[1], y_bits(r.q.prec)); w.put_s(r.q.p[2], xz_bits(r.q.prec)); }
        w.put(r.dmask, kFBits);
        if (r.dmask & kFYaw) w.put(r.q.yaw, yaw_bits(r.q.prec));
        if (r.dmask & kFSpeed) w.put_s(r.q.speed, 13);
        if (r.dmask & kFTurn) w.put_s(r.q.turn, 8);
        if (r.dmask & kFGrade) w.put_s(r.q.grade, 7);
        if (r.dmask & kFD0) w.put(r.q.d[0], 8);
        if (r.dmask & kFD1) w.put(r.q.d[1], 8);
        if (r.dmask & kFAccel) w.put_s(r.q.accel, 8);
    }
    if (r.slow) {
        w.flag(r.slow_full); w.put(r.n, 5); w.put(r.tick, 8);
        if (!r.slow_full) w.put(r.smask, r.n);
        for (int k = 0; k < int(r.n); ++k) if (r.slow_full || (r.smask & (1u << k))) w.put(r.b[k], 8);
    }
}
bool read_rec(BitReader& rd, int slot_bits, int& slot, RecOut& r) {
    r = RecOut();
    slot = int(rd.get(slot_bits));
    r.named = rd.flag();
    if (r.named) { r.key = uint16_t(rd.get(16)); r.sub = rd.flag(); r.rolls = rd.flag(); }
    r.dyn = rd.flag(); r.slow = rd.flag();
    if (r.dyn) {
        r.cut = rd.flag(); r.q.abs = rd.flag(); r.q.prec = uint8_t(rd.get(2));
        if (r.q.prec > 2) return false;
        if (r.q.abs) { for (int k = 0; k < 3; ++k) r.q.p[k] = rd.get_s(24); }
        else { r.q.p[0] = rd.get_s(xz_bits(r.q.prec)); r.q.p[1] = rd.get_s(y_bits(r.q.prec)); r.q.p[2] = rd.get_s(xz_bits(r.q.prec)); }
        r.dmask = uint8_t(rd.get(kFBits));
        if (r.dmask & kFYaw) r.q.yaw = uint16_t(rd.get(yaw_bits(r.q.prec)));
        if (r.dmask & kFSpeed) r.q.speed = int16_t(rd.get_s(13));
        if (r.dmask & kFTurn) r.q.turn = int8_t(rd.get_s(8));
        if (r.dmask & kFGrade) r.q.grade = int8_t(rd.get_s(7));
        if (r.dmask & kFD0) r.q.d[0] = uint8_t(rd.get(8));
        if (r.dmask & kFD1) r.q.d[1] = uint8_t(rd.get(8));
        if (r.dmask & kFAccel) r.q.accel = int8_t(rd.get_s(8));
    }
    if (r.slow) {
        r.slow_full = rd.flag(); r.n = uint8_t(rd.get(5)); r.tick = uint8_t(rd.get(8));
        if (r.n > kSlowMax) return false;
        if (!r.slow_full) r.smask = uint16_t(rd.get(r.n));
        for (int k = 0; k < int(r.n); ++k) if (r.slow_full || (r.smask & (1u << k))) r.b[k] = uint8_t(rd.get(8));
    }
    return rd.ok() && (r.dyn || r.slow || r.named);
}
void append_bits(BitWriter& w, const std::vector<uint8_t>& from, size_t bits) {
    BitReader rd(from.data(), from.size());
    while (bits > 0) { const int n = bits > 32 ? 32 : int(bits); w.put(rd.get(n), n); bits -= size_t(n); }
}
}  // namespace

// ---- the motion ----
float pace_at(const Motion& m, float dt, float* way) {
    if (m.accel == 0.0f) { if (way) *way = m.speed * dt; return m.speed; }
    // (the pace changes for kAccelS at most, and not through standing still: what brakes stops)
    float ta = std::clamp(dt, -kAccelS, kAccelS);
    if (ta > 0.0f && m.speed != 0.0f && (m.speed > 0.0f) != (m.accel > 0.0f)) ta = std::min(ta, -m.speed / m.accel);
    const float v1 = m.speed + m.accel * ta;
    if (way) *way = m.speed * ta + 0.5f * m.accel * ta * ta + v1 * (dt - ta);
    return v1;
}

void predict(const Motion& m, float dt, glm::vec3& pos, float& yaw) {
    pos = m.pos; yaw = m.yaw;
    if (dt == 0.0f) return;
    float ds = 0.0f;
    pace_at(m, dt, &ds);
    if (std::abs(m.turn) < 1e-3f) {
        pos.x += std::sin(m.yaw) * ds; pos.z -= std::cos(m.yaw) * ds;
    } else {
        // (the arc: dx/dt = v sin(yaw + w t), dz/dt = -v cos(yaw + w t); with a pace that changes: its mean over dt)
        const float y1 = m.yaw + m.turn * dt, r = (ds / dt) / m.turn;
        pos.x += r * (std::cos(m.yaw) - std::cos(y1));
        pos.z -= r * (std::sin(y1) - std::sin(m.yaw));
        yaw = wrap_pi(y1);
    }
    pos.y += m.grade * ds;
}

float seen_dist(const Viewer& v, const Ent& e, float* front) {
    const float d = glm::distance(v.eye, e.at);
    const bool moves = e.cls == Cls::View || e.cls == Cls::Shark;
    const float see = moves ? std::clamp(v.see, kSeeMin, kSeeMax) : 1.0f;
    if (v.has_aim && glm::distance(e.at, v.aim) < 4.0f) { const float a = std::min(d, 5.0f); if (front) *front = a; return a; }
    float d1 = d;
    // what he closes in on, and what closes in on him: where each is a second and a half on
    if (glm::dot(v.vel, v.vel) > 1.0f) d1 = std::min(d1, glm::distance(v.eye + v.vel * 1.5f, e.at));
    if (e.rolls && std::abs(e.speed) > 1.0f) d1 = std::min(d1, glm::distance(v.eye, e.at + glm::vec3(std::sin(e.yaw), 0.0f, -std::cos(e.yaw)) * (e.speed * 1.5f)));
    if (e.urgent) d1 *= 0.5f;
    d1 /= see;
    if (front) *front = d1;
    if (d > 40.0f && (v.look.x != 0.0f || v.look.y != 0.0f)) {
        const glm::vec2 to(e.at.x - v.eye.x, e.at.z - v.eye.z);
        const float l = glm::length(to);
        if (l > 1e-3f && glm::dot(to / l, v.look) < -0.2f) d1 *= 1.3f;
    }
    return d1;
}

// ---- quantising ----
Origin origin_of(glm::vec3 eye, float reach_m) {
    Origin o;
    o.cx = int32_t(std::clamp(std::lround(double(eye.x) / 64.0), -32767L, 32767L));
    o.cz = int32_t(std::clamp(std::lround(double(eye.z) / 64.0), -32767L, 32767L));
    o.cy = int32_t(std::clamp(std::lround(double(eye.y) / 16.0), -2047L, 2047L));
    o.shift = 0;
    while (o.shift < 3 && 1310.0f * float(1 << o.shift) < reach_m + 64.0f) ++o.shift;
    return o;
}
int prec_of(float tol, int shift) {
    for (int p = 2; p >= 1; --p) if (unit_m(p, shift) * 0.87f <= tol * 0.25f) return p;
    return 0;
}
QDyn quant(const Ent& e, const Origin& o, int prec) {
    QDyn q;
    q.prec = uint8_t(std::clamp(prec, 0, 2));
    const double u = double(unit_m(q.prec, o.shift));
    const double rel[3] = { double(e.pos.x) - double(o.cx) * 64.0, double(e.pos.y) - double(o.cy) * 16.0, double(e.pos.z) - double(o.cz) * 64.0 };
    bool fits = true;
    for (int k = 0; k < 3; ++k) {
        const double v = std::round(rel[k] / u);
        if (!(std::abs(v) < 1e9)) { fits = false; break; }
        q.p[k] = int32_t(v);
        if (!fits_s(q.p[k], k == 1 ? y_bits(q.prec) : xz_bits(q.prec))) fits = false;
    }
    if (!fits) { q.abs = true; for (int k = 0; k < 3; ++k) q.p[k] = q_cm(e.pos[k]); }
    const int yb = yaw_bits(q.prec);
    float y = std::fmod(e.yaw, kTwoPi);
    if (y < 0.0f) y += kTwoPi;
    q.yaw = uint16_t(uint32_t(std::lround(y / kTwoPi * float(1 << yb))) & ((1u << yb) - 1u));
    q.speed = int16_t(std::clamp(std::lround(double(e.speed) / 0.02), -4095L, 4095L));
    q.turn = int8_t(std::clamp(std::lround(double(e.turn) / 0.01), -127L, 127L));
    q.grade = int8_t(std::clamp(std::lround(double(e.grade) / 0.005), -63L, 63L));
    q.accel = int8_t(std::clamp(std::lround(double(e.accel) / 0.1), -127L, 127L));
    q.d[0] = e.dyn[0]; q.d[1] = e.dyn[1];
    return q;
}
Motion dequant(const QDyn& q, const Origin& o) {
    Motion m;
    if (q.abs) { for (int k = 0; k < 3; ++k) m.pos[k] = cm_m(q.p[k]); }
    else {
        const double u = double(unit_m(q.prec, o.shift));
        m.pos.x = float(double(o.cx) * 64.0 + double(q.p[0]) * u);
        m.pos.y = float(double(o.cy) * 16.0 + double(q.p[1]) * u);
        m.pos.z = float(double(o.cz) * 64.0 + double(q.p[2]) * u);
    }
    const float y = float(q.yaw) / float(1 << yaw_bits(q.prec)) * kTwoPi;
    m.yaw = y > kPi ? y - kTwoPi : y;
    m.speed = float(q.speed) * 0.02f;
    m.turn = float(q.turn) * 0.01f;
    m.grade = float(q.grade) * 0.005f;
    m.accel = float(q.accel) * 0.1f;
    return m;
}

const Rule& rule(Cls c, uint8_t sub) {
    //                           near   mid    far    at most every (ms)  weight
    static const Rule person{   50.0f, 120.0f, 260.0f, 100, 300, 1000, 1.0f };
    static const Rule car{     120.0f, 350.0f, 900.0f, 100, 250, 1000, 1.5f };
    // (a light and a boom are told as long as they are drawn - 900 m, 700 m: what they say changes seldom)
    static const Rule light{  1000.0f, 1000.0f, 1000.0f, 100, 100, 100, 4.0f };
    static const Rule gate{    800.0f, 800.0f, 800.0f, 100, 100, 100, 4.0f };
    static const Rule shark{   100.0f, 250.0f, 350.0f, 100, 250, 500, 1.0f };
    static const Rule flare{   500.0f, 500.0f, 500.0f, 100, 100, 100, 2.0f };
    // (a door is told as far as its leaf is drawn and heard - vk_engine/doors.cpp kDoorDraw)
    static const Rule door{     90.0f,  90.0f,  90.0f, 100, 100, 100, 2.0f };
    // (a hangar's leaf is seen from far: door::kSeenBig; sub 1)
    static const Rule big_door{ 450.0f, 450.0f, 450.0f, 100, 100, 100, 2.0f };
    switch (c) {
    case Cls::View:  return sub ? car : person;
    case Cls::Light: return light;
    case Cls::Gate:  return gate;
    case Cls::Shark: return shark;
    case Cls::Door:  return sub ? big_door : door;
    default:         return flare;
    }
}

int band_of(const Rule& r, float dist, int prev) {
    const float rr[3] = { r.near_r, r.mid_r, r.far_r };
    int b = 3;
    for (int i = 0; i < 3; ++i) if (dist <= rr[i]) { b = i; break; }
    // (outward only once it is kHyst beyond the band it was in)
    if (prev >= 0 && prev < 3 && b > prev && dist <= rr[prev] * kHyst) b = prev;
    return b;
}

// ---------------------------------------------------------------------------------------------
ClientRep::ClientRep() : slot_of_(kKeys, kNone) {}

int ClientRep::take_slot() {
    for (int s = low_free_; s < kSlotMax; ++s) {
        if (size_t(s) >= rec_.size()) rec_.resize(size_t(s) + 1);
        if (!rec_[size_t(s)].live) { low_free_ = s + 1; return s; }
    }
    return -1;
}

bool ClientRep::build(const std::vector<Ent>& ents, const Viewer& who, uint32_t t_ms, double now_ms, std::vector<uint8_t>& out, size_t budget) {
    out.clear();
    ++epoch_;
    // (the rate: what it has saved up since the last packet, a packet's worth at most)
    if (last_ms_ >= 0.0 && now_ms > last_ms_) tokens_ = std::min(double(kBudget), tokens_ + (now_ms - last_ms_) * double(bps_) / 8000.0);
    last_ms_ = now_ms;
    const float see = std::clamp(who.see, kSeeMin, kSeeMax);
    const Origin O = origin_of(who.eye, rule(Cls::View, 1).far_r * kHyst * std::max(1.0f, see));
    auto& cand = candidates_;
    auto& now_active = next_active_;
    cand.clear();
    now_active.clear();
    now_active.reserve(active_.size() + 16);
    stats_.relevant = stats_.known = 0;
    stats_.band[0] = stats_.band[1] = stats_.band[2] = 0;
    for (size_t i = 0; i < ents.size(); ++i) {
        const Ent& e = ents[i];
        if (uint8_t(e.cls) >= uint8_t(Cls::Count) || e.id >= kIdMax) continue;
        const uint16_t key = key_of(e.cls, e.id);
        uint16_t slot = slot_of_[key];
        if (slot != kNone && rec_[slot].epoch == epoch_) continue;        // (the same entity twice in the list: the first one counts)
        const Rule& R = rule(e.cls, e.sub);
        const int prev = slot != kNone ? int(rec_[slot].band) : 3;
        float front = 0.0f;
        const float ds = seen_dist(who, e, &front);
        int b = band_of(R, ds, prev);
        // (behind his back it is told less often, never forgotten for that: he turns round in a moment)
        if (b == 3 && band_of(R, front, prev) != 3) b = 2;
        if (b == 3) continue;                                             // (not told; forgotten below if it was)
        if (slot == kNone) {
            const int s = take_slot();
            if (s < 0) continue;
            slot = uint16_t(s);
            Rec& n = rec_[slot];
            const uint8_t gen = uint8_t(n.gen + 1);
            n = Rec(); n.gen = gen; n.live = true; n.key = key;
            slot_of_[key] = slot;
        }
        Rec& r = rec_[slot];
        r.band = uint8_t(b); r.epoch = epoch_;
        now_active.push_back(slot);
        ++stats_.relevant; ++stats_.band[b];
        if (r.known) ++stats_.known;
        const double iv = double(interval_ms(R, b));
        const float tol = tol_of(std::min(glm::distance(who.eye, e.at), ds < 6.0f ? ds : 1e9f));
        // THE MOTION: is the client, carrying it on from what it was last told, still right?
        bool due_dyn = false;
        float wrong = 1.0f;
        uint8_t why = 0;
        if (e.has_dyn) {
            const double age = now_ms - r.dyn_ms;
            bool off = true, cut = false, stands_now = false, stood_then = false;
            if (r.have_dyn) {
                glm::vec3 pp; float py;
                predict(r.sent, float(int32_t(t_ms - r.stamp)) * 0.001f, pp, py);
                const float err = glm::distance(pp, e.pos), yerr = std::abs(wrap_pi(py - e.yaw));
                const float ytol = yaw_tol_of(tol, e.rolls);
                wrong = std::max(err / tol, yerr / ytol);
                why = err > tol ? 1 : yerr > ytol ? 2 : 3;
                cut = e.cut_ms > r.stamp;
                // (does it stand where the client has it going, or go where he has it standing? - by the pace he carries it on
                //  at NOW: a car he was told brakes has come to a stop on his screen too)
                const bool stands = std::lround(double(e.speed) / 0.02) == 0;
                const bool stood = std::lround(double(pace_at(r.sent, float(int32_t(t_ms - r.stamp)) * 0.001f)) / 0.02) == 0;
                if (cut) why = 4;
                stands_now = stands; stood_then = stood;
                off = wrong > 1.0f || cut || stands != stood || e.dyn[0] != r.q_sent.d[0] || e.dyn[1] != r.q_sent.d[1];
            } else wrong = 4.0f;
            // (2026-12-13, second round - seen in the game: a car 500 - 800 m off that pulled away was told up to a second
            //  late - its band's rate - and then crossed 17 m in a fifth of a second on the client. What stood and goes, or
            //  went and stands, does not wait for its band: a quarter of a second at most.)
            if (off) due_dyn = !r.have_dyn || cut || age >= iv - 30.0 || (r.have_dyn && stands_now != stood_then && age >= std::min(iv, double(kStopGoMs)) - 30.0);
            else if (!r.dyn_acked && age >= std::max(iv, double(kResendMs))) { due_dyn = true; why = 5; }
        }
        // THE SLOW PART: as it was last sent?
        const uint8_t n = uint8_t(std::min<int>(e.slow_n, kSlowMax));
        const bool differs = !r.have_slow || n != r.s_sent_n || std::memcmp(e.slow, r.s_sent, n) != 0;
        bool due_slow = differs || (!r.slow_acked && now_ms - r.slow_ms >= double(kResendMs));
        if (!due_dyn && !due_slow) continue;
        // (not yet known to the client: named in full, with everything it has)
        if (!r.known) { due_slow = true; due_dyn = e.has_dyn; }
        const float over = float(std::min((now_ms - std::max(r.dyn_ms, r.slow_ms)) / iv, 50.0));
        cand.push_back({ R.weight * over * std::clamp(wrong, 1.0f, 8.0f) + (due_slow ? 8.0f : 0.0f) + (r.known ? 0.0f : 4.0f), uint32_t(i), slot, due_dyn, due_slow, tol, why });
    }
    // what is no longer told (it left the world, or the client went away from it): the client forgets it
    for (uint16_t slot : active_) {
        Rec& r = rec_[slot];
        if (r.epoch == epoch_ || !r.live || r.releasing) continue;
        slot_of_[r.key] = kNone;
        if (r.known || r.have_dyn || r.have_slow) { r.releasing = true; removes_.push_back(slot); }      // (the slot is his until he says he forgot it)
        else { r.live = false; low_free_ = std::min(low_free_, int(slot)); }
    }
    active_.swap(now_active);
    stats_.sent = stats_.waiting = 0;
    stats_.removed = uint32_t(std::min<size_t>(removes_.size(), kMaxRemovesPerPacket));
    const size_t cap = budget ? budget : std::min(kBudget, size_t(std::max(0.0, tokens_)));
    if (cand.empty() && removes_.empty()) {
        // nothing to say: a beat now and then, so the client knows it may carry on
        if (active_.empty() || now_ms - beat_ms_ < double(beat_interval_) || cap < size_t(kBeatBits + 7) / 8) return false;
        const uint16_t seq = ++seq_;
        ring_[seq & 63].live = false;
        BitWriter w(out);
        w.put(seq, 16); w.put(t_ms, 32); w.put(0, 6); w.put(0, 10);
        w.flush();
        beat_ms_ = now_ms; tokens_ -= double(out.size());
        stats_.bytes += out.size(); ++stats_.packets;
        return true;
    }
    std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.pri > b.pri; });

    int top = 0;
    for (uint16_t s : active_) top = std::max(top, int(s));
    for (uint16_t s : removes_) top = std::max(top, int(s));
    const int slot_bits = bits_for(top + 1);
    const size_t head_bits = size_t(kHeadBits) + size_t(stats_.removed) * size_t(slot_bits);
    if ((head_bits + 7) / 8 > cap) return false;                           // (the rate has nothing saved up: next time)

    const uint16_t seq = ++seq_;
    Sent& S = ring_[seq & 63];
    S.seq = seq; S.live = true; S.items.clear(); S.removed.clear();
    auto& body = body_;
    auto& one = record_;
    body.clear();
    one.clear();
    size_t body_bits = 0;
    uint32_t n_rec = 0;
    {
        BitWriter bw(body);
        for (const Cand& c : cand) {
            const Ent& e = ents[c.i];
            Rec& r = rec_[c.slot];
            RecOut o;
            o.named = !r.known; o.key = r.key; o.sub = e.sub != 0; o.rolls = e.rolls;
            o.dyn = c.dyn; o.slow = c.slow;
            if (o.dyn) {
                o.cut = r.have_dyn && r.stamp != 0 && e.cut_ms > r.ack_stamp;      // (since what he ACKNOWLEDGED - the review, 2026-12-13: against the last one sent, a lost packet lost the flag and the client slid there)
                o.q = quant(e, O, prec_of(c.tol, O.shift));
                if (o.named || !r.have_dyn || r.d_dirty == kFAll) o.dmask = kFAll;
                else {
                    const QDyn& a = r.q_ack;
                    o.dmask = uint8_t(r.d_dirty | ((o.q.yaw != a.yaw || o.q.prec != a.prec) ? kFYaw : 0) | (o.q.speed != a.speed ? kFSpeed : 0) | (o.q.turn != a.turn ? kFTurn : 0) |
                                      (o.q.grade != a.grade ? kFGrade : 0) | (o.q.d[0] != a.d[0] ? kFD0 : 0) | (o.q.d[1] != a.d[1] ? kFD1 : 0) | (o.q.accel != a.accel ? kFAccel : 0));
                }
            }
            if (o.slow) {
                o.n = uint8_t(std::min<int>(e.slow_n, kSlowMax)); o.tick = e.slow_tick;
                std::memcpy(o.b, e.slow, o.n);
                o.slow_full = o.named || r.s_ack_n != o.n;
                if (!o.slow_full) {
                    o.smask = r.s_dirty;
                    for (int k = 0; k < int(o.n); ++k) if (e.slow[k] != r.s_ack[k]) o.smask |= uint16_t(1u << k);
                    o.smask &= uint16_t((1u << o.n) - 1u);
                }
            }
            one.clear();
            size_t bits = 0;
            { BitWriter ow(one); write_rec(ow, c.slot, slot_bits, o); bits = ow.bits(); }
            if ((head_bits + body_bits + bits + 7) / 8 > cap || n_rec >= uint32_t(kMaxRecords)) { ++stats_.waiting; continue; }
            append_bits(bw, one, bits);
            body_bits += bits; ++n_rec;
            if (o.dyn) {
                r.sent = dequant(o.q, O); r.q_sent = o.q;
                r.d_dirty |= o.dmask; r.d_seq = seq; r.stamp = t_ms ? t_ms : 1u; r.dyn_ms = now_ms;
                r.have_dyn = true; r.dyn_acked = false;
                ++stats_.motions; ++stats_.why[c.why < 6 ? c.why : 0][e.rolls ? 1 : 0];
            }
            if (o.slow) {
                std::memcpy(r.s_sent, o.b, kSlowMax); r.s_sent_n = o.n;
                r.s_dirty |= o.slow_full ? uint16_t(0xFFFF) : o.smask; r.s_seq = seq; r.slow_ms = now_ms;
                r.have_slow = true; r.slow_acked = false;
                ++stats_.slows;
            }
            if (o.named) ++stats_.names;
            S.items.push_back({ c.slot, r.gen, uint8_t((o.dyn ? 1 : 0) | (o.slow ? 2 : 0)) });
            ++stats_.sent;
        }
    }
    if (n_rec == 0 && stats_.removed == 0) {
        // (2026-12-13, the review: nothing fitted - the rate - and nothing is to be forgotten: a head with no records and no
        //  forgets IS a beat to the reader, and the cell behind it read as damage. A beat it is.)
        S.live = false;
        BitWriter w(out);
        w.put(seq, 16); w.put(t_ms, 32); w.put(0, 6); w.put(0, 10);
        w.flush();
        beat_ms_ = now_ms; tokens_ -= double(out.size());
        stats_.bytes += out.size(); ++stats_.packets;
        return true;
    }
    {
        BitWriter w(out);
        w.put(seq, 16); w.put(t_ms, 32); w.put(stats_.removed, 6); w.put(n_rec, 10);
        w.put_s(O.cx, 16); w.put_s(O.cz, 16); w.put_s(O.cy, 12); w.put(O.shift, 2);
        w.put(uint32_t(slot_bits), 4);
        for (uint32_t k = 0; k < stats_.removed; ++k) { w.put(removes_[k], slot_bits); S.removed.push_back({ removes_[k], rec_[removes_[k]].gen, 0 }); }
        append_bits(w, body, body_bits);
    }
    beat_ms_ = now_ms;
    tokens_ -= double(out.size());
    stats_.bytes += out.size(); ++stats_.packets; stats_.ents += stats_.sent;
    return true;
}

void ClientRep::acked(uint16_t seq) {
    Sent& S = ring_[seq & 63];
    if (!S.live || S.seq != seq) return;
    S.live = false;
    for (const Item& it : S.items) {
        if (it.slot >= rec_.size()) continue;
        Rec& r = rec_[it.slot];
        if (!r.live || r.releasing || r.gen != it.gen) continue;       // (forgotten since, or the slot is another's: that packet says nothing of it now)
        r.known = true;
        // (only the newest telling of a part settles what the client has of it: an older one that arrives leaves
        //  the fields the newer one carried open - they go again)
        if ((it.what & 1) && r.d_seq == seq) { r.q_ack = r.q_sent; r.d_dirty = 0; r.dyn_acked = true; r.ack_stamp = r.stamp; }
        if ((it.what & 2) && r.s_seq == seq) { std::memcpy(r.s_ack, r.s_sent, kSlowMax); r.s_ack_n = r.s_sent_n; r.s_dirty = 0; r.slow_acked = true; }
    }
    for (const Item& it : S.removed) {
        if (it.slot >= rec_.size()) continue;
        Rec& r = rec_[it.slot];
        if (!r.live || !r.releasing || r.gen != it.gen) continue;
        r.live = false; r.releasing = false;
        low_free_ = std::min(low_free_, int(it.slot));
        removes_.erase(std::remove(removes_.begin(), removes_.end(), it.slot), removes_.end());
    }
}

bool ClientRep::ack(const uint8_t* data, size_t n) {
    if (!data || n != kAckBytes) return false;
    Reader rd(data, n);
    const uint16_t seq = uint16_t(rd.u16());
    const uint32_t mask = rd.u32();
    for (int i = 31; i >= 0; --i) if (mask & (1u << i)) acked(uint16_t(seq - 1 - i));      // (oldest first: the newest word counts)
    acked(seq);
    return true;
}

// ---------------------------------------------------------------------------------------------
Replica::Replica() : key_slot_(kKeys, kNone), slot_key_(size_t(kSlotMax), kNone) {}

void Replica::clear() {
    e_.clear();
    std::fill(key_slot_.begin(), key_slot_.end(), kNone);
    live_.clear();
    std::fill(slot_key_.begin(), slot_key_.end(), kNone);
    any_ = false; mask_ = 0; last_seq_ = 0; packets_ = 0; newest_ = 0.0; last_now_ = -1.0;
}

void Replica::drop(uint16_t key) {
    if (key_slot_[key] == kNone) return;
    slot_key_[key_slot_[key]] = kNone;
    key_slot_[key] = kNone;
    live_.erase(std::remove(live_.begin(), live_.end(), key), live_.end());
}

bool Replica::receive(const uint8_t* data, size_t n, std::vector<uint8_t>& ack_out) {
    ack_out.clear();
    if (!data || n < size_t(kBeatBits + 7) / 8) return false;
    BitReader rd(data, n);
    const uint16_t seq = uint16_t(rd.get(16));
    const uint32_t t_ms = rd.get(32);
    const uint32_t n_rm = rd.get(6), n_rec = rd.get(10);
    const bool beat = n_rm == 0 && n_rec == 0;
    Origin O;
    int slot_bits = 1;
    if (!beat) {
        O.cx = rd.get_s(16); O.cz = rd.get_s(16); O.cy = rd.get_s(12); O.shift = uint8_t(rd.get(2));
        slot_bits = int(rd.get(4));
    }
    if (slot_bits < 1 || slot_bits > 12) return false;
    struct Up { int slot; RecOut r; };
    std::vector<uint16_t> rm;
    std::vector<Up> ups;
    for (uint32_t k = 0; k < n_rm; ++k) rm.push_back(uint16_t(rd.get(slot_bits)));
    ups.resize(n_rec);
    for (uint32_t k = 0; k < n_rec; ++k) {
        if (!read_rec(rd, slot_bits, ups[k].slot, ups[k].r)) return false;
        if (ups[k].r.named && ups[k].r.key >= kKeys) return false;
    }
    if (!rd.ok() || rd.left() >= 8) return false;                         // (only the last byte's filling may be left)
    // (a packet that comes after a newer one says nothing new: not taken in, and NOT acknowledged - the server
    //  tells what was in it again)
    const int diff = any_ ? int(int16_t(uint16_t(seq - last_seq_))) : 1;
    if (diff <= 0 && double(t_ms) > newest_ + 1000.0) {
        // (an older number on a newer time: the server began its count again for this client - everything it tells is told anew)
        clear();
        return receive(data, n, ack_out);
    }
    if (diff <= 0) return true;
    const double t = double(t_ms);
    const double from_floor = last_now_ >= 0.0 ? last_now_ - double(kDelayMs) : -1e18;
    for (uint16_t slot : rm) {
        const uint16_t key = slot_key_[slot];
        if (key == kNone) continue;
        drop(key);
    }
    for (const Up& u : ups) {
        const RecOut& r = u.r;
        uint16_t key = kNone;
        if (r.named) {
            key = r.key;
            const uint16_t previous = key_slot_[key];
            if (previous != u.slot) {
                if (previous != kNone) slot_key_[previous] = kNone;
                const uint16_t old = slot_key_[size_t(u.slot)];
                if (old != kNone) drop(old);
                if (previous == kNone) live_.push_back(key);
                if (size_t(u.slot) >= e_.size()) e_.resize(size_t(u.slot) + 1);
                else e_[u.slot] = E();
                key_slot_[key] = uint16_t(u.slot);
                slot_key_[size_t(u.slot)] = key;
            }
            e_[u.slot].sub = r.sub ? 1 : 0;
            e_[u.slot].rolls = r.rolls;
        } else {
            key = slot_key_[size_t(u.slot)];
            if (key == kNone) continue;
        }
        E& e = e_[u.slot];
        if (r.dyn) {
            Snap s;
            s.t = t; s.cut = r.cut;
            s.m = dequant(r.q, O);
            s.dyn[0] = r.q.d[0]; s.dyn[1] = r.q.d[1];
            if (e.n > 0) {
                // (a field that did not come is as it was)
                const Snap& p = e.s[e.n - 1];
                if (!(r.dmask & kFYaw)) s.m.yaw = p.m.yaw;
                if (!(r.dmask & kFSpeed)) s.m.speed = p.m.speed;
                if (!(r.dmask & kFTurn)) s.m.turn = p.m.turn;
                if (!(r.dmask & kFGrade)) s.m.grade = p.m.grade;
                if (!(r.dmask & kFAccel)) s.m.accel = p.m.accel;
                if (!(r.dmask & kFD0)) s.dyn[0] = p.dyn[0];
                if (!(r.dmask & kFD1)) s.dyn[1] = p.dyn[1];
            }
            // (what it corrects fades in over kBlendMs before its own time - or from now on, when it came late)
            s.from = std::max(t - double(kBlendMs), from_floor);
            // (2026-12-13, second round: what it corrects fades in over kBlendMs - or longer, so that catching up adds no
            //  more than its own pace and 5 m/s: 17 m in a fifth of a second was a dash across the picture)
            if (e.n > 0 && !s.cut) {
                glm::vec3 was; float wy;
                predict(e.s[e.n - 1].m, float(std::clamp(t - e.s[e.n - 1].t, -500.0, 3000.0) * 0.001), was, wy);
                const float corr = glm::distance(was, s.m.pos);
                if (corr < std::max(8.0f, std::abs(s.m.speed) * 1.5f + 2.0f)) s.blend = float(std::clamp(double(corr) / double(std::abs(s.m.speed) + 5.0f) * 1000.0, double(kBlendMs), double(kBlendMaxMs)));
            }
            if (e.n > 0 && e.s[e.n - 1].t >= t) e.s[e.n - 1] = s;         // (the same step again, or the clock began again: a new host)
            else {
                if (e.n == kSnaps) { for (int k = 1; k < kSnaps; ++k) e.s[k - 1] = e.s[k]; e.n = kSnaps - 1; }
                e.s[e.n++] = s;
            }
        }
        if (r.slow) {
            Slow sl;
            sl.n = r.n; sl.tick = r.tick; sl.t = t; sl.have = true;
            if (r.slow_full) std::memcpy(sl.b, r.b, kSlowMax);
            else {
                if (!e.cur.have) continue;                                // (a change of something it never had: cannot be)
                std::memcpy(sl.b, e.cur.b, kSlowMax);
                for (int k = 0; k < int(r.n); ++k) if (r.smask & (1u << k)) sl.b[k] = r.b[k];
            }
            if (e.cur.have) e.prev = e.cur;
            e.cur = sl;
        }
    }
    if (any_) mask_ = (diff >= 32 ? 0u : mask_ << diff) | (diff <= 32 ? 1u << (diff - 1) : 0u);
    last_seq_ = seq; any_ = true;
    newest_ = std::max(newest_, t);
    if (t + 5000.0 < newest_) newest_ = t;                                // (the clock began again: a new host)
    ++packets_;
    // (a beat - nothing in it - needs no answer)
    if (n_rm == 0 && n_rec == 0) return true;
    Writer w(ack_out);
    w.u16(last_seq_); w.u32(mask_);
    return true;
}

void Replica::advance(double now_ms) { last_now_ = now_ms; }

void Replica::sample(double now_ms, Cls cls, std::vector<Shown>& out) const {
    out.clear();
    // (the moment shown; with no word from the server for kHoldMs nothing is carried on any further)
    const double t = std::min(now_ms - double(kDelayMs), newest_ + double(kHoldMs));
    for (uint16_t key : live_) {
        if (cls_of(key) != cls) continue;
        const E& e = e_[key_slot_[key]];
        if (!e.cur.have) continue;                            // (what it is has not arrived yet)
        Shown o;
        o.id = id_of(key); o.cls = cls;
        const Slow& sl = (t >= e.cur.t || !e.prev.have) ? e.cur : e.prev;
        o.slow_n = sl.n; o.slow_tick = sl.tick;
        std::memcpy(o.slow, sl.b, kSlowMax);
        o.slow_age = float(std::max(0.0, t - sl.t) * 0.001);
        if (e.n > 0) {
            o.has_dyn = true;
            // the newest state whose fading-in is over (a cut: whose time has come) is what it is carried on from ...
            int i0 = 0;
            for (int i = e.n - 1; i >= 1; --i) {
                const Snap& s = e.s[i];
                if (s.cut ? t >= s.t : t >= s.from + double(s.blend)) { i0 = i; break; }
            }
            auto at = [&](const Snap& s, glm::vec3& p, float& y) { predict(s.m, float(std::max(t - s.t, -500.0) * 0.001), p, y); };
            auto pace = [&](const Snap& s) { return pace_at(s.m, float(std::max(t - s.t, -500.0) * 0.001)); };
            const Snap& a = e.s[i0];
            at(a, o.pos, o.yaw);
            o.speed = pace(a); o.dyn[0] = a.dyn[0]; o.dyn[1] = a.dyn[1];
            // ... and every newer one fades in over it
            for (int j = i0 + 1; j < e.n; ++j) {
                const Snap& b = e.s[j];
                if (b.cut || t < b.from) break;
                glm::vec3 pb; float yb;
                at(b, pb, yb);
                float u = float(std::clamp((t - b.from) / double(b.blend), 0.0, 1.0));
                // (put somewhere else without a word: no sliding there)
                if (glm::distance(o.pos, pb) > std::max(8.0f, std::abs(b.m.speed) * 1.5f + 2.0f)) { if (t < b.t) break; u = 1.0f; }
                u = u * u * (3.0f - 2.0f * u);
                o.pos = glm::mix(o.pos, pb, u);
                o.yaw = wrap_pi(o.yaw + wrap_pi(yb - o.yaw) * u);
                o.speed += (pace(b) - o.speed) * u;
                if (u > 0.5f) { o.dyn[0] = b.dyn[0]; o.dyn[1] = b.dyn[1]; }
            }
        }
        out.push_back(o);
    }
}

}  // namespace vibe::server
