// REPLICATION: what the server module tells each client, and how a client takes it in.
// (2026-12-03, the owner: "game state including positions of all cars, people, traffic lights should be
// send. also think of optimzing. we should not send info that super far away?" - and 2026-12-13, protocol 57:
// "we need to compress that information as best as possible. so other players don't get all information of
// everything sent. certain distance only. server lan must process per player".
// docs/ARCHITECTURE.md "LAN: what each player is told" has the wire format and the numbers.)
//
//   AN ENTITY (Ent)    everything the world shows that changes: somebody or a car of the NPC world, a traffic
//                      light, a gate's boom, a shark, a flare on the road. A class, a number within it, and two
//                      parts: the MOTION (place, heading, speed, how fast it turns, how steep its way is, two
//                      bytes of the class's own) and the SLOW part (up to kSlowMax bytes of the class's own:
//                      what it looks like, what it does).
//   RELEVANCE          per client (Viewer: where he is, how he moves, where he looks, what he aims at, how far
//                      he sees), by how far the entity counts as being from him (seen_dist: nearer when he or
//                      it closes in, further behind his back, always near when he aims at it or it has a siren
//                      on), by the class's own radii (rule()): NEAR, MID, FAR - how often it MAY be told - and
//                      beyond: not told at all, and the client is told to forget it. A band is left only kHyst
//                      (12 %) beyond its radius, so nothing flickers at an edge.
//   WHAT IS SENT       only what the client cannot work out. The client carries every entity on by its motion
//                      (predict: along its heading, round its turn, up its slope); the server does the same sum
//                      with what the client was last told and tells it again only when that has gone wrong by
//                      more than a tolerance that grows with distance (tol_of: 6 cm beside him, 2.5 mm a metre).
//                      A car on a steady road, somebody walking a straight line, everything that stands: nothing.
//                      Of a record only the fields that changed against what the client has ACKNOWLEDGED go out
//                      (the client names the packets it took in; the server knows what was in each), and a place
//                      is a place - in the client's own cell, never a difference to an earlier packet - so a lost
//                      packet delays, never breaks.
//   THE WIRE           bits, not bytes (bits.h). An entity is named in full once (class and number, 16 bits)
//                      and is a SLOT of that client from then on (as many bits as his highest slot needs).
//                      Places: relative to the client's cell, 2 / 8 / 32 cm by how far it is.
//   THE BUDGET         a client has a rate (set_budget: bits a second; kBudgetBps). What is due is sorted by
//                      how overdue and how wrong it is (times its class's weight; something new, or with a
//                      change of its slow part, first) and the packet is filled from the top: in a crowd the
//                      far and the less urgent wait a little longer - nothing is lost, nothing starves (the
//                      wait is the priority), and the bytes a second have a ceiling.
//   THE CLIENT         (Replica) shows every entity kDelayMs in the past, carried on from its newest state by
//                      its motion; what a new state corrects of that fades in over kBlendMs - no jump, and no
//                      standing still between two tellings however far apart they are. A change that is no
//                      movement (somebody sits down, a car is put somewhere) is flagged by the server and is
//                      never blended across.
// No sockets and no engine types: tests/test_server.cpp and tests/test_netint.cpp drive all of it ([net], [netint]).
#pragma once

#include "server/wire.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace vibe::server {

enum class Cls : uint8_t { View = 0,      // somebody or a car of the NPC world (npc::View; id = its number)
                           Light = 1,     // a junction's traffic lights (id = the junction)
                           Gate = 2,      // a gate's boom (id = the barrier)
                           Shark = 3,
                           Flare = 4,     // a flare on the road at a scene the police hold
                           Door = 5,      // a door (npc/door.h; id = its number in server::World::doors)
                           Count = 6 };
constexpr int kSlowMax = 16;
constexpr int kIdMax = 4096;              // ids within a class (an entity's full name: class in 4 bits, id in 12)
inline uint16_t key_of(Cls c, uint32_t id) { return uint16_t((uint32_t(c) << 12) | (id & 0xFFFu)); }
inline Cls cls_of(uint16_t key) { return Cls(key >> 12); }
inline uint16_t id_of(uint16_t key) { return uint16_t(key & 0xFFFu); }

struct Ent {
    uint16_t  id = 0;
    Cls       cls = Cls::View;
    uint8_t   sub = 0;                    // the class's own kind, for the rules (View: 0 somebody, 1 a car; Door: 1 a hangar's leaf)
    glm::vec3 at{0.0f};                   // where it counts as being (relevance); not sent
    bool      has_dyn = true;             // false: no place of its own on the wire (somebody in a car: the car's)
    bool      rolls = false;              // moves along its heading (a car, a shark)
    bool      urgent = false;             // counts as near at twice the distance (a car with its siren on)
    glm::vec3 pos{0.0f};
    float     yaw = 0.0f, speed = 0.0f;
    float     turn = 0.0f;                // rad/s: how fast its heading turns (what rolls)
    float     grade = 0.0f;               // metres up per metre driven forward: its way's slope
    float     accel = 0.0f;               // m/s2 along its way: it brakes or pulls away (what rolls; 0: an even pace)
    uint8_t   dyn[2] = { 0, 0 };
    uint8_t   slow[kSlowMax] = {};
    uint8_t   slow_n = 0;
    uint8_t   slow_tick = 0;              // goes with the slow part but is no change of it (an act's time so far)
    uint32_t  cut_ms = 0;                 // the server's time of its last change that is no movement
};

// ---- THE MOTION: how an entity is carried on between two tellings (the server and the client do this same sum) ----
struct Motion { glm::vec3 pos{0.0f}; float yaw = 0.0f, speed = 0.0f, turn = 0.0f, grade = 0.0f, accel = 0.0f; };
// Where it is `dt` seconds on (dt may be a little negative): along its heading at its speed, round the arc of
// its turn, up its slope. Heading 0 looks toward -z.
// (2026-12-13, protocol 60 - THE ACCELERATION: its pace changes by `accel` for kAccelS at most and never through
//  standing still - a car that brakes to a stop stops, on the client as on the server, and is not told again on
//  the way; one that pulls away is carried up to the pace it will have in kAccelS and told again when it is not.)
constexpr float kAccelS = 2.0f;
void predict(const Motion& m, float dt, glm::vec3& pos, float& yaw);
// Its pace `dt` seconds on, and how far along its way it has come by then (metres; `way` may be null).
float pace_at(const Motion& m, float dt, float* way = nullptr);
// How wrong a place may be before it is told again, by how far it is from the client (metres).
inline float tol_of(float dist) { return std::clamp(0.0025f * dist, 0.06f, 6.0f); }
// ... and its heading (radians): what rolls is seen against its road - 3 degrees beside him; somebody on foot may be 6
// off before anybody sees it (a walker's heading that is off shows as a place that is off soon enough).
inline float yaw_tol_of(float tol, bool rolls = true) { return rolls ? std::clamp(tol * 0.5f, 0.05f, 0.3f) : std::clamp(tol * 1.2f, 0.1f, 0.35f); }

// ---- A CLIENT, as the replication needs to know him ----
struct Viewer {
    glm::vec3 eye{0.0f};
    glm::vec3 vel{0.0f};                  // m/s: what he is closing in on counts as nearer
    glm::vec2 look{0.0f};                 // (x, z), unit; zero: not known (nothing counts as behind him)
    bool      has_aim = false;            // ... and `aim`: the point his crosshair is on - what is there is always near
    glm::vec3 aim{0.0f};
    float     see = 1.0f;                 // how far he sees, of the plain radii (high in the air: up to kSeeMax; in fog: less)
};
constexpr float kSeeMax = 3.0f, kSeeMin = 0.5f;
// How far he sees from how high he is over the ground (metres): the radii grow with height, to three times at 400 m.
inline float see_of_height(float over_ground) { return std::clamp(1.0f + over_ground / 200.0f, 1.0f, kSeeMax); }
// HAZE AND FOG SHRINK IT (2026-12-13, protocol 60). What the renderer hides in the air is not told: the distance at
// which the air between leaves 5 % of a thing's contrast (exp(-3)), from the two things the renderer thickens the
// air with - the haze of distance near the ground (shaders/ground_haze.glsl: kGroundHazeClear's green, 0.000213 a
// metre on a clear day, times the weather's factor 1 .. 8: environment.cpp haze_k) and the fog volume (its density
// a metre at its reference height, thinning by exp(-falloff x height over it): RtSettings fog_density - which
// already carries the weather - and fog_height_falloff). KEEP IN STEP with those two.
constexpr float kHazeClear = 0.000213f;
inline float visibility_m(float haze_k, float fog_density, float fog_falloff, float over_fog_m) {
    const float sigma = kHazeClear * std::clamp(haze_k, 1.0f, 8.0f) + std::max(fog_density, 0.0f) * std::exp(-std::max(fog_falloff, 0.0f) * std::max(over_fog_m, 0.0f));
    return 3.0f / std::max(sigma, 1e-6f);
}
// ... and what that makes of the radii: nothing while he sees past the furthest of them (kSeeFull: a car's 900 m and
// its 12 %), in proportion under that, never under kSeeMin (a car's lamps carry further than its shape).
constexpr float kSeeFull = 1000.0f;
inline float see_of_visibility(float vis_m) { return std::clamp(vis_m / kSeeFull, kSeeMin, 1.0f); }
// Both: the height widens what the air has left (high over a fog he sees far again - the fog thins with height).
inline float see_of(float over_ground, float vis_m) { return std::clamp(see_of_height(over_ground) * see_of_visibility(vis_m), kSeeMin, kSeeMax); }
// The distance an entity counts as being at for this client's bands (seen_dist <= the real one when he or it closes
// in, when he aims at it or it is urgent; 1.3 x when it is behind his back and further than 40 m; all of it / see
// for what moves - a light or a door is seen as far as it is drawn whatever his height).
float seen_dist(const Viewer& v, const Ent& e, float* front = nullptr);      // (front: the same without "behind his back")

// How far a class is told, and how often AT MOST. Distances in metres, intervals in milliseconds.
struct Rule { float near_r, mid_r, far_r; uint16_t near_ms, mid_ms, far_ms; float weight; };
const Rule& rule(Cls c, uint8_t sub);
constexpr float kHyst = 1.12f;
// 0 near, 1 mid, 2 far, 3 not told. `prev`: the band it was in (3: none).
int band_of(const Rule& r, float dist, int prev);
inline uint16_t interval_ms(const Rule& r, int band) { return band <= 0 ? r.near_ms : band == 1 ? r.mid_ms : r.far_ms; }

constexpr size_t   kBudget = 1200;        // bytes a packet at most (under one datagram; ten packets a second at most)
constexpr uint32_t kBudgetBps = 64000;    // a client's rate unless set_budget says otherwise: 8 kB/s
constexpr uint32_t kResendMs = 300;       // something sent and not acknowledged is sent again after this
constexpr uint32_t kDelayMs = 150;        // a client shows the world this far in the past
constexpr uint32_t kBlendMs = 200;        // what a new state corrects fades in over this
constexpr uint32_t kBlendMaxMs = 1200;    // ... or up to this, when it is so much that 200 ms would be a dash (Replica::receive)
constexpr uint32_t kStopGoMs = 250;       // what stood and goes (or went and stands) is told within this, whatever its band
constexpr uint32_t kBeatMs = 400;         // a packet at least this often (an empty one says: the server is alive, carry on)
constexpr uint32_t kHoldMs = 1200;        // with no packet for this long a client carries nothing on any further
constexpr size_t   kAckBytes = 6;
constexpr int      kSlotMax = 4096;       // slots a client (as many entities he can be told of at once)

// ---- QUANTISING (the wire's numbers; tests check the bounds) ----
// The client's cell: places go out relative to it. 64 m cells in x and z, 16 m in y; `shift` doubles every unit
// (0: places reach 1310 m round the cell, 3: 10 km - for a client who sees far).
struct Origin { int32_t cx = 0, cz = 0, cy = 0; uint8_t shift = 0; };
Origin origin_of(glm::vec3 eye, float reach_m);
// A place's unit in metres at a precision (0 fine, 1, 2 coarse) and a shift.
inline float unit_m(int prec, int shift) { return 0.02f * float(1 << (2 * prec)) * float(1 << shift); }
inline int xz_bits(int prec) { return 17 - 2 * prec; }
inline int y_bits(int prec) { return 15 - 2 * prec; }
inline int yaw_bits(int prec) { return 12 - 2 * prec; }
// The precision a tolerance allows: the coarsest whose worst error stays under a quarter of it.
int prec_of(float tol, int shift);
struct QDyn {
    bool     abs = false;                 // the place did not fit round the cell: whole centimetres of the world, 24 bits each
    uint8_t  prec = 0;
    int32_t  p[3] = { 0, 0, 0 };          // x, y, z
    uint16_t yaw = 0;                     // yaw_bits(prec) round the circle
    int16_t  speed = 0;                   // 0.02 m/s, 13 bits
    int8_t   turn = 0;                    // 0.01 rad/s
    int8_t   grade = 0;                   // 0.005, 7 bits
    int8_t   accel = 0;                   // 0.1 m/s2, 8 bits
    uint8_t  d[2] = { 0, 0 };
};
QDyn   quant(const Ent& e, const Origin& o, int prec);
Motion dequant(const QDyn& q, const Origin& o);

// ---------------------------------------------------------------------------------------------
// THE SERVER'S SIDE, one per client.
class ClientRep {
   public:
    struct Stats {
        uint32_t relevant = 0, band[3] = { 0, 0, 0 };   // entities this client is told about, per band
        uint32_t known = 0;                             // ... that it has acknowledged
        uint32_t sent = 0, waiting = 0, removed = 0;    // in the last packet: entities in it, due but left out (the budget), told to forget
        uint64_t bytes = 0, packets = 0, ents = 0;      // since the start
        uint64_t motions = 0, slows = 0, names = 0;     // ... records with a motion, with a slow part, named in full
        // why a motion went: 0 new to him, 1 its place was wrong, 2 its heading, 3 it stopped or went or its class's bytes changed,
        // 4 a change that is no movement, 5 sent again (not acknowledged) - and of what: [0] somebody, [1] what rolls
        uint64_t why[6][2] = {};
    };
    ClientRep();
    // His rate in bits a second (the packets' bytes; kBudgetBps unless set). A packet is never over kBudget bytes.
    void set_budget(uint32_t bits_per_s) { bps_ = bits_per_s < 8000u ? 8000u : bits_per_s; }
    // At 10 Hz an idle region can skip two ticks. Keep the next heartbeat
    // clear of the 1.2 s prediction limit even if two beats are dropped.
    void set_large_session(bool large) { beat_interval_ = large ? 250u : kBeatMs; }
    // One packet for this client: `ents` is the whole world, `who` the client, `t_ms` the server's time the
    // entities are as of, `now_ms` the server's time now. False: nothing to tell (out is empty). `budget`: this
    // packet's size at most, whatever the rate has saved up (0: the rate decides).
    bool build(const std::vector<Ent>& ents, const Viewer& who, uint32_t t_ms, double now_ms, std::vector<uint8_t>& out, size_t budget = 0);
    bool build(const std::vector<Ent>& ents, glm::vec3 eye, uint32_t t_ms, double now_ms, std::vector<uint8_t>& out, size_t budget = 0) {
        Viewer v; v.eye = eye;
        return build(ents, v, t_ms, now_ms, out, budget);
    }
    // The client's acknowledgement (Replica::receive wrote it). False: damaged.
    bool ack(const uint8_t* data, size_t n);
    const Stats& stats() const { return stats_; }

   private:
    struct Rec {
        bool     live = false, releasing = false;
        uint8_t  band = 3;
        uint8_t  gen = 0;                            // counts each time the slot is given anew: an old packet's acknowledgement says nothing of it
        bool     known = false;                      // the client has taken in a packet that named it
        uint16_t key = 0;
        uint32_t epoch = 0;
        // the motion: what was last sent (as the client reads it), when, in which packet; what of it is acknowledged
        bool     have_dyn = false, dyn_acked = false;
        Motion   sent{};
        QDyn     q_sent{}, q_ack{};
        uint8_t  d_dirty = 0x7F;                     // fields an unacknowledged packet carried (all: nothing acknowledged yet)
        uint16_t d_seq = 0;
        uint32_t stamp = 0;                          // the world's time of the motion last sent
        uint32_t ack_stamp = 0;                      // ... and of the last one he acknowledged (a change that is no movement since THEN is flagged: a lost packet does not lose the flag)
        double   dyn_ms = -1e12;
        // the slow part
        bool     have_slow = false, slow_acked = false;
        uint8_t  s_sent[kSlowMax] = {}, s_ack[kSlowMax] = {};
        uint8_t  s_sent_n = 0, s_ack_n = 0xFF;
        uint16_t s_dirty = 0xFFFF;
        uint16_t s_seq = 0;
        double   slow_ms = -1e12;
    };
    struct Item { uint16_t slot; uint8_t gen, what; };
    struct Sent { uint16_t seq = 0; bool live = false; std::vector<Item> items; std::vector<Item> removed; };
    void acked(uint16_t seq);
    int  take_slot();
    std::vector<uint16_t> slot_of_;                  // by key: its slot (0xFFFF: none)
    std::vector<Rec> rec_;                           // by slot
    std::vector<uint16_t> active_, removes_;         // slots
    // Reused by this connection only. A host builds different connections
    // concurrently from one immutable snapshot.
    struct Cand { float pri; uint32_t i; uint16_t slot; bool dyn, slow; float tol; uint8_t why; };
    std::vector<Cand> candidates_;
    std::vector<uint16_t> next_active_;
    std::vector<uint8_t> body_, record_;
    int      low_free_ = 0, high_ = 0;               // (no free slot below low_free_; no slot in use at or above high_)
    Sent     ring_[64];
    uint16_t seq_ = 0;
    uint32_t epoch_ = 0;
    uint32_t bps_ = kBudgetBps;
    uint32_t beat_interval_ = kBeatMs;
    double   tokens_ = double(kBudget), last_ms_ = -1.0, beat_ms_ = -1e12;
    Stats    stats_{};
};

// ---------------------------------------------------------------------------------------------
// THE CLIENT'S SIDE.
struct Shown {
    uint16_t  id = 0;
    Cls       cls = Cls::View;
    bool      has_dyn = false;
    glm::vec3 pos{0.0f};
    float     yaw = 0.0f, speed = 0.0f;
    uint8_t   dyn[2] = { 0, 0 };
    uint8_t   slow[kSlowMax] = {};
    uint8_t   slow_n = 0, slow_tick = 0;
    float     slow_age = 0.0f;            // seconds since the slow part was told as it is (its tick: before that)
};

class Replica {
   public:
    Replica();
    void clear();
    // A packet of ClientRep::build. `ack_out`: what to send back to the server (empty: nothing - a packet that came
    // after a newer one is neither taken in nor acknowledged). False: damaged (nothing taken).
    bool receive(const uint8_t* data, size_t n, std::vector<uint8_t>& ack_out);
    // Once a frame, with the server's time now.
    void advance(double now_ms);
    // Every entity of a class as it is shown at the server's time `now_ms` (kDelayMs in the past).
    void sample(double now_ms, Cls cls, std::vector<Shown>& out) const;
    size_t known() const { return live_.size(); }
    uint32_t packets() const { return packets_; }
    // History storage actually allocated, for the headless capacity run.
    size_t history_bytes() const { return e_.capacity() * sizeof(E); }
    static constexpr size_t history_stride() { return sizeof(E); }
    double newest_ms() const { return newest_; }      // the stamp of the newest packet taken in

   private:
    static constexpr int kSnaps = 6;
    struct Snap { double t = 0.0, from = 0.0; Motion m{}; uint8_t dyn[2] = { 0, 0 }; bool cut = false; float blend = float(kBlendMs); };
    struct Slow { uint8_t b[kSlowMax] = {}; uint8_t n = 0, tick = 0; double t = 0.0; bool have = false; };
    struct E {
        Snap s[kSnaps]; int n = 0;        // oldest first
        Slow cur, prev;
        uint8_t sub = 0;
        bool rolls = false;
    };
    void drop(uint16_t key);
    // The full key space is sparse. Only allocate six poses and both slow
    // states for slots actually reached by this connection.
    std::vector<E> e_;                    // by slot
    std::vector<uint16_t> key_slot_;      // by key, kNone when absent
    std::vector<uint16_t> slot_key_;      // by slot: the entity it names (0xFFFF: none)
    std::vector<uint16_t> live_;
    uint16_t last_seq_ = 0;
    uint32_t mask_ = 0;
    bool     any_ = false;
    uint32_t packets_ = 0;
    double   newest_ = 0.0, last_now_ = -1.0;
};

}  // namespace vibe::server
