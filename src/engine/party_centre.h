#pragma once
// AFTERGLOW, THE PARTY CENTRE ON THE COAST ROAD (2026-12-22; levels/city/places/afterglow, tools/party/make_party.py): the part that
// is plain logic - the rig file, the opening hours, who is there, a bowling lane's game and its pins. No engine types; tests:
// tests/test_party_centre.cpp [party]. The engine side (people, lamps, music, what moves) is levels/city/code/party_centre.cpp.
//
//   THE RIG     afterglow.rig, a line a thing, metres from the plot's middle: `cast <role> x y z yaw aimx aimy aimz [a b]`,
//               `lane x y z` (the foul line's middle; the lane runs to -z), `head`, `par` (with its way), `ball`, `speaker x y z
//               kind` (0 the club, 1 the lanes, 2 the roof, 3 the club's street door), `fire`, `fountain`, `jet`, `haze`; the club's
//               `strobe`, `tube` (black light), `laser` and `fog` (with their way).
//   THE HOURS   the hall, the arcade and the restaurant 11:00 - 02:00; the club 20:00 - 04:00, its door staff from 19:30.
//               attendance(): how many of a room's people are there at an hour; each person has a number of his own, so
//               the same ones come early and stay late.
//   A LANE      everything about a lane follows one clock (Roll): 2 balls a frame, kBall seconds each, the lanes apart from
//               each other. The pins are simulated from the moment the ball arrives, in fixed steps from the same
//               numbers - so every machine sees the same pins fall and nothing is sent.
#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <vector>

namespace vibe::party {

inline float hash01(uint32_t k, uint32_t salt) {
    uint32_t h = (k + 1u) * 2654435761u ^ (salt * 0x9E3779B9u + 0x7F4A7C15u);
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return float(h >> 8) * (1.0f / 16777216.0f);
}

// ------------------------------------------------------------------ the rig
enum class Role : uint8_t { Clerk, Watch, Bowl, Arcade, Pool, Cue, Dine, Sit, Dj, Shake, Tap, Dance, Sway, Bouncer, Queue, Chef, Waiter, View, Fresh, Come, Count };
constexpr const char* kRole[] = { "clerk", "watch", "bowl", "arcade", "pool", "cue", "dine", "sit", "dj", "shake", "tap", "dance", "sway", "bouncer", "queue", "chef", "waiter", "view", "fresh", "come" };
static_assert(sizeof(kRole) / sizeof(kRole[0]) == size_t(Role::Count));
enum class Zone : uint8_t { Street, Hall, Club, Top };      // (the plaza and the doors; lanes, arcade, pool; the cellar; the restaurant and its terrace)
struct Cast { Role role{}; Zone zone{}; glm::vec3 at{ 0.0f }; float yaw = 0.0f; glm::vec3 aim{ 0.0f }; int a = 0, b = 0; };
struct Par { glm::vec3 at{ 0.0f }, dir{ 0.0f, -1.0f, 0.0f }; };
struct Stop { int party = 0, slot = 0, which = 0; glm::vec3 at{ 0.0f }; float yaw = 0.0f, stay = 0.0f; };      // where who comes and goes (role Come: a the party, b his place in it) stands a while: engine/party_comers.h
struct Rig {
    std::vector<Par> lasers, fogs;                       // (the club's laser boxes and fog machines, with their way)
    std::vector<glm::vec3> strobes, tubes;               // (strobe lamps; the black light tubes' middles)
    std::vector<Cast> cast;
    std::vector<Stop> stops;
    std::vector<glm::vec3> lanes, heads, fires, jets;
    std::vector<Par> pars;
    std::vector<std::pair<glm::vec3, int>> speakers;
    glm::vec4 ball{ 0.0f };
    glm::vec3 haze{ 0.0f }, fountain{ 0.0f };
};
constexpr float kCellar = -1.0f, kUpstairs = 5.0f, kGround = 0.24f;      // (a person's height over the plot tells his floor)
inline Zone zone_of(float y) { return y < kCellar ? Zone::Club : y > kUpstairs ? Zone::Top : y < kGround ? Zone::Street : Zone::Hall; }

inline Rig parse(std::string_view text) {
    Rig r;
    for (size_t p = 0; p < text.size();) {
        size_t e = text.find('\n', p);
        if (e == std::string_view::npos) e = text.size();
        char line[256] = {}, word[24] = {};
        std::memcpy(line, text.data() + p, std::min(e - p, sizeof(line) - 1));
        p = e + 1;
        glm::vec3 a, b; float yaw = 0.0f; int k = 0, k2 = 0;
        if (std::sscanf(line, "cast %23s %f %f %f %f %f %f %f %d %d", word, &a.x, &a.y, &a.z, &yaw, &b.x, &b.y, &b.z, &k, &k2) >= 8) {
            for (int i = 0; i < int(Role::Count); ++i)
                if (!std::strcmp(word, kRole[i])) r.cast.push_back({ Role(i), zone_of(a.y), a, yaw, b, k, k2 });
        } else if (std::sscanf(line, "lane %f %f %f", &a.x, &a.y, &a.z) == 3) r.lanes.push_back(a);
        else if (std::sscanf(line, "head %f %f %f", &a.x, &a.y, &a.z) == 3) r.heads.push_back(a);
        else if (std::sscanf(line, "par %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) == 6) r.pars.push_back({ a, glm::normalize(b) });
        else if (std::sscanf(line, "laser %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) == 6) r.lasers.push_back({ a, glm::normalize(b) });
        else if (std::sscanf(line, "fog %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) == 6) r.fogs.push_back({ a, glm::normalize(b) });
        else if (std::sscanf(line, "strobe %f %f %f", &a.x, &a.y, &a.z) == 3) r.strobes.push_back(a);
        else if (std::sscanf(line, "tube %f %f %f", &a.x, &a.y, &a.z) == 3) r.tubes.push_back(a);
        else if (Stop s; std::sscanf(line, "stop %d %d %d %f %f %f %f %f", &s.party, &s.slot, &s.which, &s.at.x, &s.at.y, &s.at.z, &s.yaw, &s.stay) == 8) r.stops.push_back(s);
        else if (std::sscanf(line, "speaker %f %f %f %d", &a.x, &a.y, &a.z, &k) == 4) r.speakers.push_back({ a, k });
        else if (std::sscanf(line, "ball %f %f %f %f", &a.x, &a.y, &a.z, &yaw) == 4) r.ball = glm::vec4(a, yaw);
        else if (std::sscanf(line, "haze %f %f %f", &a.x, &a.y, &a.z) == 3) r.haze = a;
        else if (std::sscanf(line, "fire %f %f %f", &a.x, &a.y, &a.z) == 3) r.fires.push_back(a);
        else if (std::sscanf(line, "fountain %f %f %f", &a.x, &a.y, &a.z) == 3) r.fountain = a;
        else if (std::sscanf(line, "jet %f %f %f", &a.x, &a.y, &a.z) == 3) r.jets.push_back(a);
    }
    return r;
}

// ------------------------------------------------------------------ the hours
constexpr float kHallOpen = 11.0f, kHallShut = 2.0f, kClubOpen = 20.0f, kClubShut = 4.0f, kDoorFrom = 19.5f;
inline float since(float h, float from) { return h >= from ? h - from : h + 24.0f - from; }                 // hours since `from`
inline bool between(float h, float from, float to) { return since(h, from) < since(to, from); }
inline bool hall_open(float h) { return between(h, kHallOpen, kHallShut); }
inline bool club_open(float h) { return between(h, kClubOpen, kClubShut); }
inline float ramp(float t, float up, float len, float down) { return std::clamp(std::min(t / up, (len - t) / down), 0.0f, 1.0f); }
inline float attendance(Zone z, float h) {
    if (z == Zone::Club) return club_open(h) ? 0.35f + 0.65f * ramp(since(h, kClubOpen), 1.6f, 8.0f, 1.2f) : 0.0f;
    if (!hall_open(h)) return 0.0f;
    const float busy = ramp(since(h, 17.0f), 2.0f, 8.6f, 1.6f);                                             // (the evening; by day half the seats)
    return std::max(h >= kHallOpen && h < 18.0f ? 0.45f : 0.0f, (h >= 17.0f || h < 2.0f) ? 0.45f + 0.55f * busy : 0.0f);
}
inline bool staff(Role r) { return r == Role::Clerk || r == Role::Dj || r == Role::Shake || r == Role::Tap || r == Role::Chef || r == Role::Waiter; }
// Who freshens up: the ladies' room lies west of the club's stair, the gents' east of it (tools/party/party_rooms.py toilets; the stair's middle).
inline bool ladies(const Cast& c) { return c.at.x < 24.2f; }
constexpr int kHouseGuest = 40;      // a cast line's group from here on: the guests of the house behind the DJ (tools/party/party_dj.py vip_deck)
// Is person `i` of the rig there at that hour?
inline bool there(const Cast& c, int i, float h) {
    if (c.role == Role::Bouncer) return between(h, kDoorFrom, kClubShut);
    if (c.role == Role::Queue) return between(h, kDoorFrom, 1.5f) && hash01(uint32_t(i), 3u) < 0.4f + 0.6f * ramp(since(h, kDoorFrom), 1.0f, 6.0f, 1.5f);
    if (c.zone == Zone::Club && c.a >= kHouseGuest) return between(h, 21.0f, kClubShut);
    if (c.role == Role::Come) return between(h, kClubOpen, kClubShut);
    if (staff(c.role)) return c.zone == Zone::Club ? club_open(h) : hall_open(h);
    if (c.role == Role::Bowl) return attendance(c.zone, h) > 0.0f && (attendance(c.zone, h) > 0.9f || (c.a % 2) == 0);      // (by day every second lane)
    return hash01(uint32_t(i), 5u) < attendance(c.zone, h);
}

// ------------------------------------------------------------------ behind the bar
// WHO WORKS A BAR (role Shake) keeps a stretch of it kBarHalf to each side of his place in the rig: he shakes at one end, walks to the
// tap at the other, draws a beer, turns to the shelves, brings the glass to the middle and sets it down before a guest - and again.
enum class Bar : uint8_t { Shake, Walk, Turn, Draw, Shelf, Serve };
constexpr float kBarHalf = 0.8f;
struct Barman { float along = 0.0f, turn = 0.0f, t = 0.0f, speed = 0.0f; Bar doing = Bar::Shake; bool glass = false; };      // metres to his right of the place, radians to his right of facing the guests, seconds into this
inline Barman barman_at(double clock) {
    struct Leg { float s, x0, x1, a0, a1; Bar doing; bool glass; };
    constexpr float q = 1.5707963f, L = kBarHalf;
    // (a quarter turn in 0.8 s, a half one in 1.3 - 0.45 and 0.7 until 2027-01-02: he spun round at 300 degrees a second)
    static constexpr Leg leg[] = {
        { 7.5f, -L, -L, 0, 0, Bar::Shake, false },  { 0.8f, -L, -L, 0, q, Bar::Turn, false },          { 2.1f, -L, L, q, q, Bar::Walk, false },  { 0.8f, L, L, q, 0, Bar::Turn, false },
        { 7.0f, L, L, 0, 0, Bar::Draw, true },      { 1.3f, L, L, 0, 2 * q, Bar::Turn, true },          { 4.5f, L, L, 2 * q, 2 * q, Bar::Shelf, false },
        { 0.8f, L, L, 2 * q, 3 * q, Bar::Turn, true }, { 1.25f, L, 0, 3 * q, 3 * q, Bar::Walk, true }, { 0.8f, 0, 0, 3 * q, 4 * q, Bar::Turn, true }, { 3.2f, 0, 0, 4 * q, 4 * q, Bar::Serve, true },
        { 0.8f, 0, 0, 4 * q, 3 * q, Bar::Turn, false }, { 1.25f, 0, -L, 3 * q, 3 * q, Bar::Walk, false }, { 0.8f, -L, -L, 3 * q, 4 * q, Bar::Turn, false } };
    float all = 0.0f; for (const Leg& l : leg) all += l.s;
    float t = float(clock - std::floor(clock / double(all)) * double(all));
    for (const Leg& l : leg) {
        if (t >= l.s) { t -= l.s; continue; }
        const float u = t / l.s, e = u * u * (3.0f - 2.0f * u);
        if (l.doing == Bar::Walk) {      // (he sets off and comes to a stand in kOff each; until 2027-01-02 at full pace from one picture to the next, and his feet slid)
            constexpr float kOff = 0.4f;
            const float pace = std::abs(l.x1 - l.x0) / (l.s - kOff), left = l.s - t;
            const float gone = t < kOff ? 0.5f * pace * t * t / kOff : left < kOff ? std::abs(l.x1 - l.x0) - 0.5f * pace * left * left / kOff : pace * (t - 0.5f * kOff);
            return { l.x0 + (l.x1 > l.x0 ? gone : -gone), l.a0, t, pace * std::min({ 1.0f, t / kOff, left / kOff }), l.doing, l.glass };
        }
        return { l.x0 + (l.x1 - l.x0) * e, l.a0 + (l.a1 - l.a0) * e, t, 0.0f, l.doing, l.glass };
    }
    return { -L };
}
inline double bar_clock(int i, double t) { return t + 31.0 * double(hash01(uint32_t(i), 47u)) + 11.0 * double(i % 3); }

// ------------------------------------------------------------------ the pins
constexpr float kPinR = 0.0605f, kBallR = 0.1085f, kPinGap = 0.3048f, kPinH = 0.381f, kHeadAt = 18.288f, kHalfLane = 0.527f;      // (metres; the head pin from the foul line)
constexpr float kDeckEnd = 0.90f;                       // (past the head pin: the pit)
constexpr float kStep = 0.002f, kFallS = 2.2f;          // the simulation's step, how long it runs
struct Pin { glm::vec2 at{ 0.0f }, v{ 0.0f }; float tilt = 0.0f, spin = 0.0f; glm::vec2 way{ 0.0f, 1.0f }; bool up = true, hit = false; };      // (x across the lane, y down it from the head pin; tilt 0 upright .. pi/2 down)
inline glm::vec2 spot(int i) {
    static constexpr int row[10] = { 0, 1, 1, 2, 2, 2, 3, 3, 3, 3 }, col[10] = { 0, -1, 1, -2, 0, 2, -3, -1, 1, 3 };
    return { 0.5f * kPinGap * float(col[i]), 0.8660254f * kPinGap * float(row[i]) };
}
struct Shot { float x = 0.0f, angle = 0.0f, speed = 7.6f; };      // the ball as it reaches the head pin: across (m), its way (radians, + right), m/s
struct Rack {
    std::array<Pin, 10> pin{};
    glm::vec2 ball{ 0.0f }, ball_v{ 0.0f };
    float t = 0.0f;
    bool gutter = false;
    void set(uint32_t standing = 0x3FFu) {
        for (int i = 0; i < 10; ++i) { pin[size_t(i)] = Pin{}; pin[size_t(i)].at = spot(i); pin[size_t(i)].up = (standing >> i) & 1u; }
        t = 0.0f;
    }
    void roll(const Shot& s) {
        gutter = std::abs(s.x) > kHalfLane;
        ball_v = glm::vec2(std::sin(s.angle), std::cos(s.angle)) * s.speed;
        ball = glm::vec2(s.x, 0.0f) - ball_v * (0.45f / s.speed);
        t = 0.0f;
    }
    uint32_t standing() const { uint32_t m = 0; for (int i = 0; i < 10; ++i) if (pin[size_t(i)].up && !pin[size_t(i)].hit) m |= 1u << i; return m; }
    // One step. The ball is four pins heavy; a pin that is touched goes with the push and falls over it, and while it goes down it
    // sweeps a wider ring than its waist - that is how one pin takes others along.
    void step() {
        const float h = kStep;
        ball += ball_v * h;
        for (Pin& p : pin) {
            if (!p.up || !p.hit) continue;
            p.at += p.v * h;
            p.v *= 1.0f - 1.3f * h;
            p.spin += (9.0f * std::sin(p.tilt) + 1.0f) * h * 2.2f;
            p.tilt = std::min(p.tilt + p.spin * h, 1.5707963f);
            if (std::abs(p.at.x) > 0.74f) { p.at.x = std::copysign(0.74f, p.at.x); p.v.x *= -0.35f; }            // (the kickbacks each side)
        }
        auto reach = [](const Pin& p) { return kPinR + 0.060f * std::sin(p.tilt); };
        if (!gutter)
            for (Pin& p : pin) {
                if (!p.up) continue;
                const glm::vec2 d = p.at - ball; const float len = glm::length(d), min = kBallR + reach(p);
                if (len >= min || len < 1e-5f || p.tilt > 1.3f) continue;
                const glm::vec2 n = d / len; const float vn = glm::dot(ball_v - p.v, n);
                p.at = ball + n * min;
                if (vn <= 0.0f) continue;
                push(p, n * (vn * 1.36f)); ball_v -= n * (vn * 0.34f);
            }
        for (int i = 0; i < 10; ++i)
            for (int j = i + 1; j < 10; ++j) {
                Pin &a = pin[size_t(i)], &b = pin[size_t(j)];
                if (!a.up || !b.up || (!a.hit && !b.hit) || (a.tilt > 1.45f && b.tilt > 1.45f)) continue;
                const glm::vec2 d = b.at - a.at; const float len = glm::length(d), min = reach(a) + reach(b);
                if (len >= min || len < 1e-5f) continue;
                const glm::vec2 n = d / len; const float vn = glm::dot(a.v - b.v, n);
                const float over = min - len;
                if (a.hit) a.at -= n * (over * (b.hit ? 0.5f : 1.0f));
                if (b.hit) b.at += n * (over * (a.hit ? 0.5f : 1.0f));
                if (vn <= 0.05f) continue;
                const glm::vec2 k = n * (vn * 0.82f);
                push(b, k); push(a, -k);
            }
        t += h;
    }
    void to(float time) { for (time = std::min(time, kFallS); t + 0.5f * kStep < time;) step(); }
private:
    static void push(Pin& p, glm::vec2 dv) {
        p.v += dv;
        if (glm::length(p.v) > 0.12f) { if (!p.hit) p.spin = 1.2f + 1.5f * std::min(glm::length(p.v), 5.0f); p.hit = true; }
        if (glm::length(p.v) > 0.02f) p.way = glm::normalize(p.v);
    }
};
inline uint32_t fall(uint32_t standing, const Shot& s) { Rack r; r.set(standing); r.roll(s); r.to(kFallS); return r.standing(); }
inline int count(uint32_t m) { int n = 0; for (; m; m &= m - 1u) ++n; return n; }

// ------------------------------------------------------------------ the score
struct Score {
    std::vector<int> balls;                    // pins a ball
    void add(int pins) { if (!over()) balls.push_back(pins); }
    // frames done, the ball within the running one, the pins still standing in it
    struct Now { int frame = 0, ball = 0, left = 10; };
    Now now() const {
        Now n; size_t i = 0;
        for (; n.frame < 9 && i < balls.size();) {
            if (balls[i] == 10) { ++i; ++n.frame; continue; }
            if (i + 1 >= balls.size()) { n.ball = 1; n.left = 10 - balls[i]; return n; }
            i += 2; ++n.frame;
        }
        if (n.frame < 9) return n;
        const size_t k = balls.size() - i;      // (the tenth: up to three)
        n.ball = int(k);
        if (k == 1) n.left = balls[i] == 10 ? 10 : 10 - balls[i];
        if (k == 2) { const int s = balls[i] + balls[i + 1]; if (balls[i] == 10) n.left = balls[i + 1] == 10 ? 10 : 10 - balls[i + 1]; else if (s == 10) n.left = 10; else n.frame = 10; }
        if (k >= 3) n.frame = 10;
        return n;
    }
    bool over() const { return now().frame >= 10; }
    int total(int frames = 10) const {
        int s = 0; size_t i = 0;
        auto at = [&](size_t k) { return k < balls.size() ? balls[k] : 0; };
        for (int f = 0; f < frames && i < balls.size(); ++f) {
            if (at(i) == 10) { s += 10 + at(i + 1) + at(i + 2); ++i; }
            else { const int two = at(i) + at(i + 1); s += two + (two == 10 ? at(i + 2) : 0); i += 2; }
        }
        return s;
    }
};

// ------------------------------------------------------------------ a lane's clock
constexpr float kBall = 19.0f;                          // seconds a ball: the throw, the roll, the fall, the machine
constexpr float kRelease = 3.4f;                        // the ball leaves the hand this long after its turn began
constexpr float kRollS = 2.75f;                         // ... and is at the head pin this much later
constexpr float kSweepAt = kRelease + kRollS + 2.4f;    // the machine comes down
constexpr float kSetAt = kSweepAt + 2.6f, kReady = kSetAt + 2.6f;
struct Roll { long turn = 0; int ball = 0; float t = 0.0f; uint32_t key = 0; };      // which frame of the lane, its first or second ball, how far in
inline Roll roll_at(int lane, double clock) {
    const double c = clock + 1000.0 * kBall + double(hash01(uint32_t(lane), 11u)) * 2.0 * kBall;
    const long n = long(std::floor(c / double(kBall)));
    return { n / 2, int(n % 2), float(c - double(n) * double(kBall)), uint32_t(lane) * 7919u + uint32_t(n / 2) * 31u };
}
// The guest's ball: near the pocket, or not.
inline Shot shot_of(uint32_t key, int ball, uint32_t standing) {
    const float r = hash01(key, 21u + uint32_t(ball)), q = hash01(key, 31u + uint32_t(ball)), z = 0.5f * (r + q) - 0.5f;
    float aim = 0.055f;
    if (ball) {                                          // (the second at what stands)
        float s = 0.0f; int n = 0;
        for (int i = 0; i < 10; ++i) if ((standing >> i) & 1u) { s += spot(i).x; ++n; }
        aim = n ? s / float(n) : 0.0f;
    }
    Shot s; s.x = std::clamp(aim + 0.95f * z, -0.62f, 0.62f); s.angle = -0.035f - 0.03f * hash01(key, 41u); s.speed = 6.9f + 1.5f * hash01(key, 51u + uint32_t(ball));
    return s;
}
struct Lane {                                            // what a lane shows now; the fall is kept, not made again each frame
    uint32_t key = ~0u; int ball = -1; uint32_t before = 0x3FFu, after = 0x3FFu; Shot shot{}; Rack rack{};
    void follow(const Roll& r) {
        if (key == r.key && ball == r.ball) return;
        key = r.key; ball = r.ball; before = 0x3FFu;
        shot = shot_of(key, 0, before); after = fall(before, shot);
        if (ball) { before = after; if (before) { shot = shot_of(key, 1, before); after = fall(before, shot); } }
        rack.set(before); rack.roll(shot);
    }
    bool idle() const { return ball == 1 && before == 0; }      // (a strike: no second ball)
};
// The ball on its way: k 0 at the foul line .. 1 at the head pin; from `x0` at the line with a hook into the shot's place.
inline float ball_x(const Shot& s, float x0, float k) {
    const float a = std::tan(s.angle) * kHeadAt;                                  // (its way at the end)
    const float u = std::clamp(k, 0.0f, 1.0f), h1 = u * u * (3.0f - 2.0f * u), h11 = u * u * (u - 1.0f);
    return std::clamp(x0 + (s.x - x0) * h1 + a * h11, -0.64f, 0.64f);
}
// The machine: how far the bar is down (0..1), how far back it has swept (0..1), how high the standing pins hang (m)
struct Machine { float down = 0.0f, back = 0.0f, lift = 0.0f; bool cleared = false; };
inline float ease(float a, float b, float t) { const float k = std::clamp((t - a) / (b - a), 0.0f, 1.0f); return k * k * (3.0f - 2.0f * k); }
inline Machine machine_at(float t) {
    Machine m;
    m.down = ease(kSweepAt - 0.5f, kSweepAt, t) * (1.0f - ease(kReady - 0.5f, kReady, t));
    m.back = ease(kSweepAt + 0.7f, kSweepAt + 1.4f, t) * (1.0f - ease(kSweepAt + 1.6f, kSweepAt + 2.4f, t));
    m.lift = 0.62f * ease(kSweepAt, kSweepAt + 0.6f, t) * (1.0f - ease(kSetAt + 0.4f, kSetAt + 1.6f, t));
    m.cleared = t > kSweepAt + 1.4f;
    return m;
}

// ------------------------------------------------------------------ the throw as the player's own eyes see his right hand (model space: x right, y up, -z ahead;
// from outside it is the clip's: party_bowler.h, people/bowler_pose.h)
// t: seconds before (-) and after (+) the ball leaves. Held at the chest with both hands, the swing back past the hip, down and
// through; the hand goes on up to the shoulder's height and sinks.
struct Swing { glm::vec3 hand{ 0.0f }; float weight = 0.0f; bool both = false; };
inline Swing swing(float t) {
    struct Key { float t; glm::vec3 p; };
    static const Key k[] = {
        { -3.40f, { 0.14f, 1.02f, -0.30f } }, { -1.55f, { 0.13f, 1.10f, -0.32f } }, { -1.15f, { 0.20f, 0.98f, -0.42f } }, { -0.80f, { 0.27f, 0.62f, -0.02f } },
        { -0.46f, { 0.26f, 0.84f, 0.50f } }, { -0.20f, { 0.24f, 0.50f, 0.10f } }, { 0.0f, { 0.18f, 0.36f, -0.46f } }, { 0.22f, { 0.14f, 0.92f, -0.62f } },
        { 0.48f, { 0.12f, 1.30f, -0.40f } }, { 1.30f, { 0.22f, 1.02f, -0.24f } } };
    constexpr int n = int(sizeof(k) / sizeof(k[0]));
    Swing s;
    if (t < k[0].t || t > k[n - 1].t) return s;
    int i = 0; while (i < n - 2 && t > k[i + 1].t) ++i;
    const float u = (t - k[i].t) / (k[i + 1].t - k[i].t);
    const glm::vec3 a = k[std::max(i - 1, 0)].p, b = k[i].p, c = k[i + 1].p, d = k[std::min(i + 2, n - 1)].p;
    s.hand = 0.5f * (2.0f * b + (c - a) * u + (2.0f * a - 5.0f * b + 4.0f * c - d) * (u * u) + (3.0f * b - a - 3.0f * c + d) * (u * u * u));
    s.weight = 1.0f - ease(0.9f, 1.3f, t);
    s.both = t < -1.15f;
    return s;
}

// ------------------------------------------------------------------ the dances
// Each a loop of `beats` beats; a floor's dancer keeps one for eight bars and starts them at a bar of his own.
struct Dance { const char* clip; int beats; bool hard; };
constexpr Dance kDances[] = {
    { "kimodo_party_club_sway", 8, false }, { "dancer_house_easy", 8, false }, { "dancer_cross", 8, false }, { "dancer_bounce", 8, false },
    { "dancer_house_side", 8, false }, { "dancer_side", 8, false }, { "dancer_sway", 8, false }, { "dancer_swing", 8, true }, { "dancer_knee", 8, true }, { "dancer_lunge", 8, true } };
constexpr int kDanceN = int(sizeof(kDances) / sizeof(kDances[0]));
struct DanceNow { int clip = 0; float share = 0.0f; };                          // which, and how far through its loop (0..1)
inline DanceNow dance(uint32_t who, double beats) {
    const double off = 4.0 * std::floor(double(hash01(who, 61u)) * 8.0), b = beats + off;
    const long phrase = long(std::floor(b / 32.0));
    DanceNow d;
    d.clip = int(hash01(who * 131u + uint32_t(phrase & 0xFFFF), 62u) * float(kDanceN)) % kDanceN;
    // (the shared clips were cooked two beats to the second: at a club's pace they go at half time)
    const double span = double(kDances[d.clip].beats) * (kDances[d.clip].beats <= 4 ? 2.0 : 1.0);
    const double at = (beats - 0.05 * double(hash01(who, 63u)) + 4.0 * std::floor(double(hash01(who, 64u)) * 4.0)) / span;
    d.share = float(at - std::floor(at));
    return d;
}

// ------------------------------------------------------------------ the colours
inline glm::vec3 colour(int i) {
    static const glm::vec3 c[] = { { 1.0f, 0.10f, 0.42f }, { 0.10f, 0.45f, 1.0f }, { 0.62f, 0.12f, 1.0f }, { 0.05f, 0.95f, 0.80f }, { 1.0f, 0.42f, 0.06f }, { 0.95f, 0.08f, 0.12f } };
    return c[((i % 6) + 6) % 6];
}
// The LED wall: column i of n, 0..1, on the beat: a bouncing spectrum.
inline float column(int i, int n, double beats) {
    const float f = float(i) / float(std::max(n - 1, 1)), ph = float(beats - std::floor(beats));
    const float kick = std::exp(-5.0f * ph) * std::exp(-6.0f * f), hat = std::exp(-7.0f * std::fmod(ph * 2.0f + 0.5f, 1.0f)) * std::exp(-9.0f * (f - 0.85f) * (f - 0.85f));
    const float mid = 0.35f + 0.25f * float(std::sin(beats * 1.5707963 + 0.9 * i)) + 0.20f * float(std::sin(beats * 3.1415927 + 2.3 * i));
    return std::clamp(0.12f + 0.75f * kick + 0.55f * hat + mid * (0.75f - 0.5f * std::abs(f - 0.45f)), 0.06f, 1.0f);
}
}  // namespace vibe::party
