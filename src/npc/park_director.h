// THE CAR PARKS' DIRECTOR (2026-12-27; the owner: "make it clean and create a nice algorithmic director", "a director should give
// advice to npcs, they can decide to listen or not"). The traffic centre (npc/traffic_centre.h) runs the junctions; this runs the
// ground of every car park: whoever turns into a bay or backs out of one, of any system, and whoever drives or walks by.
//
// THE GROUND. A turn is all or nothing. Who wants to turn into a bay or back out of one ASKS for the ground he will drive over
// (the outlines of his car along his line, and when he will be at each). He is GIVEN it when no car is on it, nobody on foot will be
// where he is when he gets there, and it touches no ground that is given; from the moment he sets off (MOVING) it is his, less
// what he has already driven over, until he stands in his bay, or is out and drives away.
//
// THE ADVICE to everybody else, about the ground before him:
//     Stop      somebody is driving there now;
//     LetPass   somebody has waited for it (kClaim s), or is about to go: leave it free for him;
//     Go        nothing against it.
// WHO IS TOLD DECIDES (Mind). At Stop everybody stops: he sees the car coming. LetPass is a courtesy: some never bother, the others
// wait as long as their patience lasts and then go. Nobody goes onto a ground to stand there, though. Who went after all is no
// harm: a ground given but not driven on yet is taken back while somebody is on it, or comes too fast to stop before it.
//
// WHY NOBODY WAITS FOR GOOD. A car that moves waits for nobody: its ground was empty, it touches no other's, nobody comes onto it, and
// who is still on it on foot is asked to step aside and does (VehicleSpace::take_asides). LetPass ends with somebody's patience,
// and does not count for who was given ground himself. Nothing else is waited for, so there is no circle.
//
// ON A SITE'S OWN WAYS (pumps, a drive round a building: no lanes with rules of their own) a driver has a CLAIM as well: his way as far as he can
// stop, no further than what is before him, and nobody else's. Two ways that run together are his who claims them first, and the
// other waits clear of him.
//
// It knows outlines and keys only. The one instance is the vehicles' space's (VehicleSpace::director). Tests: [parkdirector].
#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "npc/jam_ladder.h"
#include "npc/vehicle_space.h"

namespace vibe::npc {

class ParkDirector {
   public:
    static constexpr float kClaim = 3.0f;       // s asked for, and the others are told to leave it free
    static constexpr float kClaimFoot = 15.0f;  // ... and who comes by on foot is told: he is no hindrance as long as he walks on, but is once he stands and waits
    static constexpr float kLetIn = 6.0f;       // ... and for who gives way at a place where two ways meet, and never finds a gap
    static constexpr float kBefore = 1.6f;      // m: who waits before somebody's ground stops so far before the metre that is on it
    static constexpr float kFlows = 1.0f;       // m/s: slower than this, whoever is before him stands where he would come to stand
    static constexpr float kSlow = 4.0f;        // m/s: who comes faster than this keeps his pace, and a driver judges the gap by it; slower, he may be setting off
    static constexpr float kHead = 4.0f;        // m: who follows somebody over the place where two ways meet leaves him so much of it
    static constexpr float kNext = 5.0f;        // s: ... and so long whoever comes behind him has the way as well
    static constexpr int   kLeaving = 14;       // cars on their way out of one car park: busy
    static constexpr float kIndoors = 300.0f;   // s somebody of ordinary patience stays in for that
    static constexpr float kOwed = 12.0f;       // s: who has let one in and does not go himself has lost his turn
    static constexpr float kStood = 2.0f;       // s: a turn that gets no further for so long has come to a stand
    static constexpr float kGap = 3.0f;         // s to the next car: a gap
    // Seconds of going on as he does that take him as far as he needs to stop in (gently in a car park, 3 m/s2 on a road).
    static float stops_in(float v) { return 0.5f + std::min(v / 4.0f, 0.5f + v / 6.5f); }
    static constexpr float kFastest = 28.0f;    // m/s the fastest on the island's roads: so far off a car can be that still counts
    static constexpr float kLook = 0.2f;        // s between two looks at a ground that is asked for
    static constexpr float kForget = 2.5f;      // s without a word from who asked, and it is nobody's
    static constexpr float kRoom = 0.25f;       // m the ground is wider and longer than the car
    static constexpr float kPace = 1.8f;        // m/s a car turns at
    static constexpr float kSpare = 1.3f;       // s between somebody on foot and the car, at the least
    static constexpr float kFootAhead = 4.0f;   // m of his way a driver wants free of people before he sets off; whoever is further on sees him come, and he stops for him
    static constexpr float kSet = 1.5f;         // s between the ground being given and the start of a turn across a road: the others have seen it
    static constexpr float kUse = 8.0f;         // s to set off after it was given: then the next one gets his turn
    static constexpr float kAsk = 9.0f;         // m before his turn a driver asks
    static constexpr float kCourtesy = 8.0f;    // s somebody of ordinary patience leaves a ground free for another
    static constexpr float kPiece = 0.6f;       // m between two outlines of a claim
    static constexpr float kFoot = 0.4f;        // m a driver on a site keeps from somebody on foot beside his way
    static constexpr float kHurried = 0.7f;     // who has less patience than this does not wait for a courtesy at all (one in ten)

    enum class Say : uint8_t { Go, LetPass, Stop };
    struct Step { VBox box; float s = 0.0f; };      // the car's outline when it has driven s metres of its turn
    struct Ground {
        uint32_t key = 0;
        std::vector<Step> sweep;                // the turn, step by step
        glm::vec2 c{0.0f}; float r = 0.0f, y = 0.0f;
        bool given = false, moving = false, yields = false, backs = false;
        float waited = 0.0f, quiet = 0.0f, look = 0.0f;
        float unused = 0.0f;                    // s given and not driven on
        float driven = 0.0f;                    // metres of the turn done (< 0: so far before it)
        float stood = 0.0f, was = 0.0f;         // s since it got any further, and where it was then
        mutable uint32_t lets = 0;              // who waits before it for him to go
        uint32_t by = 0;                        // who was on it, or has the ground it touches, at the last look
        // (somebody who has come to a stand in the middle of it: people on foot walk on past him. Two waited beside a car's nose for it to go on, and it for them)
        bool goes() const { return moving && stood < kStood; }
        // (somebody on foot lets him pass only when that helps: what keeps him is nobody, or people - not another car)
        bool foot_helps() const { return !by || vs_sys(by) == VSys::People || vs_sys(by) == VSys::Walker; }
        Say says(bool on_foot) const {
            if (moving || (backs && given)) return on_foot && moving && !goes() ? (stood > kClaimFoot && by ? Say::LetPass : Say::Go) : Say::Stop;
            if (given) return Say::LetPass;
            return on_foot ? (waited > kClaimFoot && foot_helps() ? Say::LetPass : Say::Go) : waited > (yields ? kLetIn : kClaim) ? Say::LetPass : Say::Go;
        }
    };
    // Somebody who is told: how long he has already done as he was told.
    // The next metres of the way of whoever drives on a site (npc/site_drive.cpp): his while he is on it.
    struct Claim {
        uint32_t key = 0;
        std::vector<VBox> way;                  // where he is now, and his outlines from there to where he can stop
        glm::vec2 c{0.0f}; float r = 0.0f, y = 0.0f, quiet = 0.0f;
        bool drives = true;                     // (his: other cars keep off it)
        bool please = false;                    // he has waited long enough for people who come by: they let him pass now
    };
    // IN TURN where two ways meet: who has let one in goes before the next one, and whoever follows close behind him (`key` 0: he is past).
    struct Owed { uint32_t key = 0; glm::vec2 place{0.0f}, from{0.0f}; float r = 0.0f, t = 0.0f; };
    struct Mind {
        float waited = 0.0f;
        bool heeds(Say s, uint32_t who) const {
            if (s != Say::LetPass) return s == Say::Stop;
            const float p = jam_patience(who);
            return p >= kHurried && waited < kCourtesy * p;
        }
    };

    // BUSY AT THE WAY OUT: `leaving` cars are already on their way out of the car park. Who would go to his car now is told to stay in a little
    // (one lane lets ten or fifteen a minute out: the rest would stand in the aisles). Most do, for `waited` s so far; the hurried go all the same.
    static bool stays_in(int leaving, float waited, uint32_t who) {
        const float p = jam_patience(who);
        return leaving >= kLeaving && p >= kHurried && waited < kIndoors * p;
    }

    // The outlines a car (hl, hw) covers along `line` (from the aisle to the bay's middle; `out`: driven the other way): with its
    // middle on the line, and with its rear axle on it (a steered car: its body half a wheelbase ahead).
    static std::vector<Step> sweep(const std::vector<glm::vec3>& line, bool out_of, float hl, float hw, float wheelbase = 2.7f) {
        std::vector<Step> out;
        float since = 1e9f, len = 0.0f, s = 0.0f;
        for (size_t i = 1; i < line.size(); ++i) len += glm::distance(line[i], line[i - 1]);
        for (size_t i = 1; i < line.size(); ++i) {
            const glm::vec2 d(line[i].x - line[i - 1].x, line[i].z - line[i - 1].z);
            const float l = glm::length(d);
            if (l < 1e-3f) continue;
            const bool last = i + 1 == line.size();
            const float s0 = s; s += l;
            if ((since += l) < 0.9f && !last) continue;
            since = 0.0f;
            const float at = last ? s : s0, m = out_of ? len - at : at;
            const glm::vec2 t = d / l; const float yaw = std::atan2(t.x, -t.y);
            const glm::vec3 p = last ? line[i] : line[i - 1], q = p + glm::vec3(t.x, 0.0f, t.y) * (0.5f * wheelbase), e = line.back();
            out.push_back({ vs_box(0, p, yaw, hl + kRoom, hw + kRoom), m });
            if ((q.x - e.x) * t.x + (q.z - e.z) * t.y < 0.0f) out.push_back({ vs_box(0, q, yaw, hl + kRoom, hw + kRoom), m });
        }
        return out;
    }

    // ---- who turns. `make`: the outlines of his turn (sweep), called once.
    // He would like to go, `before` metres before it: asked every step until it is given (true: go). What was given can be taken back
    // until he moves.
    // `yields`: the others have the way, and he waits for a gap - kLetIn s, then he is let in. `backs`: a turn across a whole road and back: who
    // stands right behind him is in the way like anybody else, and everybody stops as soon as it is given. He sets off when `set` says so.
    template <class Make> bool ask(uint32_t key, float before, Make&& make, bool yields = false, bool backs = false) {
        Ground& g = at(key, make); g.quiet = 0.0f; g.driven = -before; g.yields = yields; g.backs = backs; return g.given;
    }
    // He is on his way over it, `driven` metres so far: every step until he is off it. What is behind him is free again.
    template <class Make> void moving(uint32_t key, float driven, Make&& make) {
        Ground& g = at(key, make);
        if (!g.moving && g.yields && g.lets) owed_.push_back({ g.lets, g.c, glm::vec2(1e9f), g.r, 0.0f });
        if (!g.moving) g.stood = 0.0f;
        g.quiet = 0.0f; g.given = g.moving = true; g.driven = driven;
        std::erase_if(g.sweep, [&](const Step& p) { return p.s < driven - 0.5f; });
    }
    // HE HAS COME TO A STAND IN THE MIDDLE OF IT, and those on foot walk on past him (Ground::goes): before he goes on he looks again. False while
    // somebody walks where he is about to drive. (A car went on just as somebody squeezed past between it and the one parked beside it: its nose
    // swung out against him, neither could go on or back, and the car park filled up behind them. 2026-12-27)
    bool goes_on(uint32_t key, const VehicleSpace& space) {
        for (Ground& g : grounds_) if (g.key == key && g.moving && !g.goes()) { g.by = walked_on(g, space); return g.by == 0; }
        return true;
    }
    // He would go this moment, `driven` metres on - over a road, in a gap he has seen: it is his at once, unless some of it is another's, or somebody
    // STANDS on it or rolls on to it. (Who stands or crawls is no gap: a car drove up to the flank of one that waited in the queue behind a bus at its
    // stop, another across the nose of a lorry that had just set off; and that one could not go on for his ground. 2026-12-27)
    template <class Make> bool go(uint32_t key, float driven, Make&& make, const VehicleSpace& space) {
        Ground& g = at(key, make); g.yields = true; g.driven = driven;
        if (!g.moving && (touches_given(g) || stood_on(g, space))) { release(key); return false; }
        moving(key, driven, make);
        return true;
    }
    bool set(uint32_t key) const { const Ground* g = find(key); return g && g->given && (g->moving || g->unused > kSet); }
    void release(uint32_t key) { std::erase_if(grounds_, [&](const Ground& g) { return g.key == key; }); }

    // ---- who comes by. What is said to `key`, who stands at `now`, about being at `to` (`why`: whose ground it is).
    Say advice(uint32_t key, const VBox& now, const VBox& to, const Ground** why = nullptr) const {
        Say say = Say::Go;
        for (const Ground& g : grounds_) {
            const Say s = g.says((now.flags & kVsPerson) != 0);
            if (s <= say || g.key == key || !near(g, to) || (s == Say::LetPass && owes(key, g)) || !on(g, to) || on(g, now)) continue;      // (on it already: he goes on, off it)
            if (s == Say::LetPass) { const Ground* mine = find(key); if ((mine && mine->given) || stands_on(key, now)) continue; }
            say = s; if (why) *why = &g;
        }
        const bool on_foot = (now.flags & kVsPerson) != 0;
        if (say != Say::Stop)
            for (const Claim& o : claims_) if ((on_foot ? o.please : o.drives) && o.key != key && near(o, to) && on(o, to) && !on(o, now)) say = std::max(say, on_foot ? Say::LetPass : Say::Stop);
        return say;
    }
    // WHO DRIVES ON A SITE'S WAY: how many metres on he goes (1e9: as far as he looks), and `want` of them, or as many as there are, are his
    // claim. at(d): his outline d metres on. `turns`: he is on the ground of his own turn (it was chosen clear of what is parked, and is his:
    // no claim). `creeps`: he has waited for somebody on foot, and does not any more. `by`: what is before him.
    template <class At>
    float claim(Mind& mind, const VBox& now, float want, bool turns, bool creeps, float dt, const VehicleSpace& space, At&& at, uint32_t* by) {
        near_.clear();
        space.around(now.c, want + 9.0f, near_);
        std::vector<VBox> way{ now };
        float room = 1e9f; bool told = false;
        for (float d = kPiece; d < want + kPiece && room > 1e8f; d += kPiece) {
            const VBox b = at(std::min(d, want));
            for (const VBox* o : near_) {
                const bool person = (o->flags & kVsPerson) != 0;
                if (o->key == now.key || o->owner == now.key || vs_sys(o->key) == VSys::None || (person ? creeps : turns && (o->flags & kVsParked)) || std::abs(o->y - b.y) > 2.0f) continue;
                const float least = person ? kFoot : 0.06f;
                if (glm::distance(o->c, b.c) > b.hl + b.hw + o->hl + o->hw + least) continue;
                const float gap = vs_gap(b, *o);
                if (gap >= least || gap > vs_gap(now, *o) - 0.02f) continue;
                if (!person && glm::dot(o->c - now.c, now.fwd()) < -0.3f * now.hl) continue;      // (behind him: that one waits)
                room = std::max(d - (person ? 1.0f : 1.2f), 0.0f); *by = o->key;
                break;
            }
            if (room > 1e8f && !turns) {
                const Ground* g = nullptr;
                const Say s = advice(now.key, now, b, &g);
                if (s != Say::Go) { told = true; if (!g || mind.heeds(s, now.key)) { room = std::max(d - kPiece, 0.0f); *by = g ? g->key : now.key; } }
            }
            if (room > 1e8f) way.push_back(b);
        }
        if (told && glm::length(now.vel) < 0.3f) mind.waited += dt; else if (!told) mind.waited = 0.0f;
        if (turns) { unclaim(now.key); return room; }
        while (way.size() > 1 && float(way.size() - 1) * kPiece > room + 0.01f) way.pop_back();
        Claim& mine = claim_of(now, std::move(way));
        mine.drives = true; mine.please = creeps;
        return room;
    }
    // WHO DRIVES ANYWHERE and has stood long enough for people on foot who keep coming by: they let him pass now. `at`, `reach`: his way.
    template <class At> void please(const VBox& now, float reach, At&& at) {
        std::vector<VBox> way{ now };
        for (float d = 2.0f * kPiece; d < reach; d += 2.0f * kPiece) way.push_back(at(d));
        Claim& mine = claim_of(now, std::move(way));
        mine.drives = false; mine.please = true;
    }
    void unclaim(uint32_t key) { std::erase_if(claims_, [&](const Claim& o) { return o.key == key; }); }

    // A driver: how many metres on he goes before he waits (1e9: he drives on). at(d): his outline d metres on, looked at up to
    // `reach`; `stands`: where on his way he will stop of his own accord (his own turn).
    template <class At>
    float drive(Mind& mind, const VBox& now, float reach, float stands, float dt, const VehicleSpace& space, At&& at) const {
        if (!anything_near(now.c, reach + 8.0f)) { mind.waited = 0.0f; return 1e9f; }
        bool told = false;
        const Ground* mine = find(now.key);
        const bool turns_here = mine && mine->given && stands < 1e8f;      // (his own turn off this way is given: he needs no room beyond it)
        for (float d = std::min(1.0f, reach); d <= reach; d += 1.0f) {
            const Ground* g = nullptr;
            const Say s = advice(now.key, now, at(d), &g);
            if (s == Say::Go) g = waits_at(now, at(d)); else told = true;
            if (!mind.heeds(s, now.key) && !(s != Say::Go && g && stands < 1e8f && on(*g, at(stands)))) {
                // (KEEP CLEAR, whoever he is: he does not drive on to ground somebody waits for if there is no room for him beyond it. Not who turns
                //  off there himself: at the shopping centre one stood before his bay for minutes, for a car that wanted to back out on to the
                //  same place and waited for him. 2026-12-29)
                if (g && !turns_here && !room_beyond(*g, now, d, space, at)) { g->lets = now.key; return std::max(d - kBefore, 0.0f); }
                continue;
            }
            if (glm::length(now.vel) < 0.3f && (!g || room_beyond(*g, now, d, space, at))) mind.waited += dt;      // (while those before him stand as well it costs him nothing)
            if (g) g->lets = now.key;
            return std::max(d - kBefore, 0.0f);
        }
        if (!told) mind.waited = 0.0f;
        return 1e9f;
    }
    // Whose ground is it at `to`, who waits right before it (not further back in the same queue)?
    const Ground* waits_at(const VBox& now, const VBox& to) const {
        for (const Ground& g : grounds_) if (g.key != now.key && !g.moving && g.driven > -1.0f && near(g, to) && !owes(now.key, g) && on(g, to) && !on(g, now)) return &g;
        return nullptr;
    }
    // Has `key` let somebody in at this place, and is it his turn now?
    bool owes(uint32_t key, const Ground& g) const { for (const Owed& o : owed_) if ((o.key == key || !o.key) && g.yields && glm::distance(o.place, g.c) < 4.0f) return true; return false; }
    // Is there room for him on his way beyond ground g, which begins d metres on - nobody there who stands or crawls?
    template <class At> bool room_beyond(const Ground& g, const VBox& now, float d, const VehicleSpace& space, At&& at) const {
        const float most = d + 2.0f * g.r + 2.0f * now.hl;
        while (d < most && on(g, at(d))) d += 1.0f;
        const VBox b = at(d + 0.5f);
        near_.clear(); space.around(b.c, 2.0f * b.hl + 2.0f, near_);
        for (const VBox* o : near_)
            if (o->key != now.key && o->key != g.key && !(o->flags & kVsPerson) && vs_sys(o->key) != VSys::None && std::abs(o->y - b.y) < 2.0f && glm::length(o->vel) < kFlows && vs_gap(b, *o) < 0.05f) return false;
        return true;
    }
    // Somebody on foot, or about to step out of his car: does he wait?
    bool waits(Mind& mind, uint32_t key, const VBox& now, const VBox& to, float dt) const {
        const Say s = anything_near(to.c, 1.0f) ? advice(key, now, to) : Say::Go;
        if (s == Say::Go) { mind.waited = 0.0f; return false; }
        if (!mind.heeds(s, now.key)) return false;
        mind.waited += dt;
        return true;
    }

    // Does somebody drive over `at` just now (what is left of his turn)?
    bool driven_on(const VBox& at, float room = 0.0f) const { for (const Ground& g : grounds_) if (g.goes() && near(g, at) && on(g, at, room)) return true; return false; }

    // ---- each step
    void tick(float dt, const VehicleSpace& space) {
        for (Ground& g : grounds_) {
            g.quiet += dt; g.look -= dt; if (!g.given) g.waited += dt;
            if (std::abs(g.driven - g.was) > 0.05f) { g.was = g.driven; g.stood = 0.0f; } else g.stood += dt;
        }
        std::erase_if(grounds_, [](const Ground& g) { return g.quiet > kForget; });
        for (Owed& o : owed_) {
            o.t += dt;
            const VBox* b = space.get(o.key);
            if (!o.key) continue;
            if (!b) { o.t = 1e9f; continue; }
            if (o.from.x > 1e8f) o.from = b->c;
            if (glm::distance(b->c, o.from) > o.r + 2.0f * b->hl) { o.key = 0; o.t = kOwed - kNext; }      // (he is past the place)
        }
        std::erase_if(owed_, [](const Owed& o) { return o.t > kOwed; });
        for (Claim& o : claims_) o.quiet += dt;
        std::erase_if(claims_, [](const Claim& o) { return o.quiet > kForget; });
        for (Ground& g : grounds_) {            // (in the order they asked)
            if (g.moving) continue;
            if (g.given) {
                g.unused += dt;
                if ((g.by = in_the_way(g, space, false)) || (g.by = in_the_way(g, space, true)) || g.unused > kUse) { if (!g.by) g.waited = 0.0f; g.given = false; g.unused = 0.0f; ++n_back_; }
                continue;
            }
            if (g.look > 0.0f) continue;
            g.look = kLook;
            if ((g.by = turn_of(g)) || (g.by = nearer(g)) || (g.by = touches_given(g, space.get(g.key))) || (g.by = in_the_way(g, space, true))) continue;
            g.given = true; ++n_given_; worst_ = std::max(worst_, g.waited);
        }
    }

    const Ground* find(uint32_t key) const { for (const Ground& g : grounds_) if (g.key == key) return &g; return nullptr; }
    bool anything_near(glm::vec2 p, float d) const {
        for (const Ground& g : grounds_) if (glm::distance(g.c, p) < g.r + d) return true;
        for (const Claim& o : claims_) if (glm::distance(o.c, p) < o.r + d) return true;
        return false;
    }
    // Is he on a ground somebody waits for? Then he goes on, off it, whoever else would like to pass.
    bool stands_on(uint32_t key, const VBox& now) const {
        for (const Ground& g : grounds_) if (g.key != key && g.says((now.flags & kVsPerson) != 0) != Say::Go && near(g, now) && on(g, now)) return true;
        return false;
    }
    static bool on(const Claim& o, const VBox& b) { for (const VBox& w : o.way) if (vs_gap(w, b) < 0.1f) return true; return false; }
    // (`room`: how far into the ground's edge does not count - it is kRoom wider than its car)
    static bool on(const Ground& g, const VBox& b, float room = 0.0f) { for (const Step& s : g.sweep) if (vs_gap(s.box, b) < -room) return true; return false; }
    const std::vector<Ground>& grounds() const { return grounds_; }
    const std::vector<Claim>& claims() const { return claims_; }
    void clear() { grounds_.clear(); claims_.clear(); owed_.clear(); }
    int   n_given() const { return n_given_; }          // grounds given, and taken back because somebody went after all
    int   n_back() const { return n_back_; }
    float worst() const { return worst_; }              // s the longest that somebody waited for his

   private:
    static bool near(const Ground& g, const VBox& b) { return std::abs(g.y - b.y) < 2.0f && glm::distance(g.c, b.c) < g.r + b.hl + b.hw; }
    Claim& claim_of(const VBox& now, std::vector<VBox>&& way) {
        Claim* mine = nullptr;
        for (Claim& o : claims_) if (o.key == now.key) mine = &o;
        if (!mine) { claims_.emplace_back(); mine = &claims_.back(); mine->key = now.key; }
        mine->way = std::move(way); mine->quiet = 0.0f; mine->y = now.y;
        mine->c = 0.5f * (now.c + mine->way.back().c); mine->r = 0.0f;
        for (const VBox& b : mine->way) mine->r = std::max(mine->r, glm::distance(mine->c, b.c) + b.hl + b.hw);
        return *mine;
    }
    static bool near(const Claim& o, const VBox& b) { return std::abs(o.y - b.y) < 2.0f && glm::distance(o.c, b.c) < o.r + b.hl + b.hw; }
    template <class Make>
    Ground& at(uint32_t key, Make&& make) {
        for (Ground& g : grounds_) if (g.key == key) return g;
        Ground g; g.key = key; g.sweep = make();
        for (const Step& s : g.sweep) { g.c += s.box.c / float(g.sweep.size()); g.y = s.box.y; }
        for (const Step& s : g.sweep) g.r = std::max(g.r, glm::distance(g.c, s.box.c) + glm::length(glm::vec2(s.box.hl, s.box.hw)));
        grounds_.push_back(std::move(g));
        return grounds_.back();
    }
    uint32_t turn_of(const Ground& g) const { if (g.yields) for (const Owed& o : owed_) if (o.key && o.key != g.key && glm::distance(o.place, g.c) < 4.0f) return o.key; return 0; }
    // Who asks from further off than kAsk (he waits for somebody else's turn, and will want his own after it) does not get it before one who
    // waits right before his, where the two touch: that one could not go, and he could not get past him.
    uint32_t nearer(const Ground& g) const {
        if (g.driven > -kAsk) return 0;
        for (const Ground& o : grounds_) {
            if (o.key == g.key || o.given || o.driven < -1.0f || std::abs(o.y - g.y) > 2.0f || glm::distance(o.c, g.c) > o.r + g.r) continue;
            for (const Step& s : o.sweep) if (on(g, s.box)) return o.key;
        }
        return 0;
    }
    // WHO GOES AHEAD OF HIM where two ways meet - the same way, and already some metres on - he follows, as in any queue; he does not wait
    // until the place is empty (that let six cars a minute out of the hotel's car park).
    // The same for who turns round in the road: a car that drives away along his new way is no hindrance.
    // (`left`: metres until he is over it)
    static bool ahead(const Ground& g, const VBox& o, glm::vec2 dir, float left) {
        if (!(g.yields || g.backs) || g.sweep.empty() || glm::dot(dir, g.sweep.back().box.fwd()) < 0.8f || glm::dot(o.c - g.c, dir) < 0.0f) return false;
        for (const Step& s : g.sweep) if (s.s - std::max(g.driven, 0.0f) < kHead + left && vs_gap(s.box, o) < 0.0f) return false;
        return true;
    }
    // (`me`: where he is now. Whose ground ends right behind him, the way he goes himself, comes to stand behind him in the same queue: that
    //  one waits for him, not he for that one. Two buses, one pulling out behind the other, waited for each other so: npc_bus_station.cpp)
    uint32_t touches_given(const Ground& g, const VBox* me = nullptr) const {
        for (const Ground& o : grounds_) {
            if (!o.given || o.key == g.key || std::abs(o.y - g.y) > 2.0f || glm::distance(o.c, g.c) > o.r + g.r) continue;
            if (me && g.yields && !o.sweep.empty() && follows(o.sweep.back().box, *me)) continue;
            if (o.goes() && !o.sweep.empty() && std::all_of(o.sweep.begin(), o.sweep.end(), [&](const Step& s) { return ahead(g, s.box, o.sweep.back().box.fwd(), o.sweep.back().s - o.driven); })) continue;
            for (const Step& s : o.sweep) if (on(g, s.box)) return o.key;
        }
        for (const Claim& o : claims_) {
            if (!o.drives || o.key == g.key || std::abs(o.y - g.y) > 2.0f || glm::distance(o.c, g.c) > o.r + g.r) continue;
            for (const VBox& b : o.way) if (on(g, b)) return o.key;
        }
        return 0;
    }
    static bool follows(const VBox& o, const VBox& car) {
        const glm::vec2 rel = o.c - car.c;
        return glm::dot(o.fwd(), car.fwd()) > 0.8f && glm::dot(rel, car.fwd()) < -car.hl && std::abs(glm::dot(rel, car.right())) < 1.5f;
    }
    uint32_t walked_on(const Ground& g, const VehicleSpace& space) const {
        near_.clear(); space.around(g.c, g.r + 4.0f, near_);
        for (const VBox* o : near_) if ((o->flags & kVsPerson) && o->owner != g.key && glm::length(o->vel) > 0.2f && foot_on(g, *o)) return o->key;
        return 0;
    }
    // Will somebody on foot be at one of the next steps of it when the car gets there?
    bool foot_on(const Ground& g, const VBox& o) const {
        for (const Step& s : g.sweep) {
            if (s.s - g.driven > kFootAhead) continue;
            const float t = (s.s - g.driven) / kPace;
            if (vs_gap(s.box, between(o, std::max(t - kSpare, 0.0f), t + kSpare)) < 0.0f) return true;
        }
        return false;
    }
    bool stood_on(const Ground& g, const VehicleSpace& space) const {
        near_.clear();
        space.around(g.c, g.r + 6.0f, near_);
        const VBox* car = space.get(g.key);
        for (const VBox* o : near_) {
            const float v = glm::length(o->vel);
            if (o->key == g.key || o->owner == g.key || vs_sys(o->key) == VSys::None || (o->flags & (kVsPerson | kVsParked)) || v > kSlow || (car && follows(*o, *car)) || (v > kFlows && ahead(g, *o, o->fwd(), 0.0f))) continue;
            const VBox b = between(*o, 0.0f, 0.5f + v / 4.0f);
            if (near(g, b) && on(g, b)) return true;
        }
        return false;
    }
    // The ground somebody going v covers from t0 to t1 s on: round the bend he is in (VBox::turn). Drawn straight on, a car half-way round
    // the corner of an aisle was "not coming"; the one that was let back out before it stood across its way, and the car park with them.
    static VBox between(const VBox& o, float t0, float t1) {
        const float v = glm::length(o.vel);
        if (v < 0.2f) return o;
        const float a = std::atan2(o.vel.x, -o.vel.y), long_h = std::max(o.hl, o.hw), wide_h = std::min(o.hl, o.hw);
        const auto at = [&](float s) {
            const float k = std::abs(o.turn * s) > 1.4f ? std::copysign(1.4f / std::abs(s), o.turn) : o.turn;      // (no bend goes on for ever)
            if (std::abs(k) < 1e-3f) return o.c + s * glm::vec2(std::sin(a), -std::cos(a));
            return o.c + glm::vec2(std::cos(a) - std::cos(a + k * s), std::sin(a) - std::sin(a + k * s)) / k;
        };
        const glm::vec2 p = at(v * t0), q = at(v * t1), d = q - p, m = 0.5f * (p + q);
        const float chord = glm::length(d), bow = std::min(0.125f * std::abs(o.turn) * chord * chord, 1.0f);
        VBox b = vs_box(o.key, glm::vec3(m.x, o.y, m.y), chord > 1e-3f ? std::atan2(d.x, -d.y) : a, long_h, wide_h + 0.5f * bow);
        b.hl = long_h + 0.5f * chord;       // (set, not asked for: vs_box makes nobody longer than 14 m, and of what a fast car covers only the middle was looked at)
        return b;
    }
    // Does who stands so near (`now`, m) come no nearer on the way? Then he stands beside it, not in it: a lorry that set out round a
    // corner waited for ever for a car that had pulled over 17 cm beside it - a ground is kRoom wider than its car (2026-12-29).
    static bool beside(const Ground& g, const VBox& o, float now) {
        if (now >= kRoom || now < 0.02f) return false;
        for (const Step& s : g.sweep) if (s.s > g.driven && vs_gap(s.box, o) + kRoom < now - 0.02f) return false;
        return true;
    }
    // Who is in the way (0: it is empty)? A car on it (`coming`: or about to be, too fast to stop before it), or somebody on foot who
    // will be at one of its steps when the car gets there. What is parked does not count - the turn was chosen clear of it (npc/bay_turn.h) - nor who belongs to the car.
    uint32_t in_the_way(const Ground& g, const VehicleSpace& space, bool coming) const {
        near_.clear();
        const bool gap = coming && g.yields && (g.waited < kLetIn || owes(0, g));
        // (as far as the fastest gets in the time that is looked at. It was 9 m here, 24 m for a gap: enough in a car park, but at a mouth on the
        //  coast road who had been waved in turned left before a car that did 26 m/s 45 m off; the two stood nose to nose in the middle, and
        //  the road behind them for two days. 2026-12-29)
        const auto looks = [&](float v) { return std::max(gap ? kGap : 0.0f, stops_in(v)); };
        space.around(g.c, g.r + (coming && (g.yields || g.backs) ? kFastest * looks(kFastest) : 9.0f), near_);
        const VBox* car = space.get(g.key);
        for (const VBox* o : near_) {
            const bool person = (o->flags & kVsPerson) != 0;
            if (o->key == g.key || o->owner == g.key || vs_sys(o->key) == VSys::None || ((o->flags & kVsParked) && !person)) continue;
            if (person) {
                const bool stands = glm::length(o->vel) < 0.2f;
                if (stands && g.waited > kClaimFoot) continue;      // (he has seen the car wait: he steps aside when it comes)
                const float now = car ? vs_gap(*car, *o) : 1e9f;
                for (const Step& s : g.sweep) {
                    if (s.s - g.driven > kFootAhead) continue;
                    const float t = (s.s - g.driven) / kPace, gap = vs_gap(s.box, between(*o, std::max(t - kSpare, 0.0f), t + kSpare));
                    if (gap < 0.0f && !(stands && gap + kRoom > now - 0.02f)) return o->key;      // (who stands behind the car or beside it is not in its way)
                }
                continue;
            }
            if (glm::length(o->vel) > 1.0f && ahead(g, *o, o->fwd(), 0.0f)) continue;
            if (coming && car && !g.backs && follows(*o, *car)) continue;      // (it stops behind him)
            if (car && glm::length(o->vel) < 0.2f && beside(g, *o, vs_gap(*car, *o))) continue;
            const VBox b = coming ? between(*o, 0.0f, looks(glm::length(o->vel))) : *o;
            if (near(g, b) && on(g, b)) return o->key;
        }
        return 0;
    }
    std::vector<Ground> grounds_;
    std::vector<Claim> claims_;
    std::vector<Owed> owed_;
    mutable std::vector<const VBox*> near_;
    int n_given_ = 0, n_back_ = 0; float worst_ = 0.0f;
};

}  // namespace vibe::npc
