// The sharks in the sea (npc/shark.h): how the body moves, where they swim, what they do about
// somebody in the water, a noise, a shot.
#include <catch2/catch_test_macros.hpp>

#include "npc/shark.h"

using namespace vibe::npc::shark;

namespace {
// A coast along x = 0: land to the west, the bed falling 8 cm a metre to the east down to 40 m.
float bed_fn(void*, float x, float) { return x < 0.0f ? -x * 0.08f : std::max(-x * 0.08f, -40.0f); }
float top_fn(void*, float, float) { return 0.0f; }
Sea coast() { Sea s; s.bed = bed_fn; s.top = top_fn; return s; }
Shark at(World& W, int k, float x, float z, float yaw = 0.0f) {
    Shark s = make(W, k, glm::vec3(x, -0.5f * x * 0.08f, z), yaw);
    W.s.push_back(s);
    return s;
}
void run(World& W, const Sea& sea, float secs, const Prey* prey = nullptr, int n = 0, Events* ev = nullptr) {
    Events e;
    for (float t = 0.0f; t < secs; t += 1.0f / 30.0f) step(W, sea, prey, n, 1.0f / 30.0f, ev ? *ev : e);
}
}  // namespace

TEST_CASE("the body wave: small at the head, widest at the tail, running from head to tail, the length kept", "[shark]") {
    CHECK(wave_amp(0.2f, 0.6f) < 0.02f);                     // the head: under 2 cm
    CHECK(wave_amp(kModelLen, 0.6f) > 0.25f);                // the tail's tip: over a quarter of a metre
    CHECK(wave_amp(kModelLen, 1.0f) > wave_amp(kModelLen, 0.1f) * 3.0f);      // a rush beats wider than a glide
    for (float z = 0.5f; z < kModelLen; z += 0.5f) CHECK(wave_amp(z, 0.6f) > wave_amp(z - 0.5f, 0.6f));
    // the crest moves back as the phase grows
    auto crest = [](float phase) { float bz = 0.0f, b = -1.0f; for (float z = 2.0f; z <= kModelLen; z += 0.01f) { const float v = wave_side(z, phase, 0.6f) / wave_amp(z, 0.6f); if (v > b) { b = v; bz = z; } } return bz; };
    CHECK(crest(3.4f) > crest(3.0f));
    // the joints: arc length kept, the origin where it was, the head hardly turned
    const float z[13] = { 0.0f, 0.78f, 1.13f, 1.48f, 1.83f, 2.18f, 2.53f, 2.85f, 3.16f, 3.43f, 3.7f, 3.98f, 4.25f };
    glm::vec2 j[13]; float h[13];
    float tail_min = 1e9f, tail_max = -1e9f, head_max = 0.0f;
    for (float ph = 0.0f; ph < 6.28f; ph += 0.2f) {
        pose_spine(z, 13, 4.56f, ph, 0.7f, 0.0f, j, h);
        for (int k = 0; k + 1 < 13; ++k) CHECK(std::abs(glm::distance(j[k], j[k + 1]) - (z[k + 1] - z[k])) < 1e-3f);
        tail_min = std::min(tail_min, j[12].x); tail_max = std::max(tail_max, j[12].x);
        head_max = std::max(head_max, std::abs(j[0].x));
        CHECK(std::abs(h[0]) < 0.03f);
    }
    CHECK(tail_max - tail_min > 0.35f);      // the tail sweeps
    CHECK(head_max < 0.05f);                 // the snout stays within 5 cm
    // a turn bends the body along the path: both ends to the inside
    pose_spine(z, 13, 4.56f, 0.0f, 0.0f, 0.12f, j, h);
    CHECK(j[12].x > 0.3f);
    CHECK(j[0].x > 0.05f);
}

TEST_CASE("sharks cruise in the sea: never in the shallows, never through the surface or the bed", "[shark]") {
    World W; const Sea sea = coast();
    at(W, 0, 120.0f, 0.0f, -1.571f);         // a great white, heading for the shore
    at(W, 1, 60.0f, 40.0f, -1.571f);         // a reef shark
    at(W, 0, 200.0f, -60.0f, 0.5f);
    float least[2] = { 1e9f, 1e9f };
    bool glided = false, surfaced = false;
    for (int i = 0; i < 30 * 900; ++i) {
        Events ev;
        step(W, sea, nullptr, 0, 1.0f / 30.0f, ev);
        for (const Shark& s : W.s) {
            const float col = sea.column(s.pos.x, s.pos.z);
            least[s.kind] = std::min(least[s.kind], col);
            REQUIRE(s.pos.y < 0.0f);
            REQUIRE(s.pos.y > bed_fn(nullptr, s.pos.x, s.pos.z));
            glided = glided || s.beat < 0.2f;
            surfaced = surfaced || (s.mood == Mood::Surface && s.pos.y + kFinTop * scale_of(s) > 0.1f);
        }
    }
    CHECK(least[0] > kind(0).min_col * 0.75f);
    CHECK(least[1] > kind(1).min_col * 0.75f);
    CHECK(glided);                            // between the beats it glides
    CHECK(surfaced);                          // and now and then the fin cuts the surface
}

TEST_CASE("sharks keep away from each other", "[shark]") {
    World W; const Sea sea = coast();
    at(W, 0, 300.0f, -40.0f, 0.0f);
    at(W, 0, 300.0f, 40.0f, 3.14159f);       // head on
    W.s[0].pos.y = W.s[1].pos.y = -10.0f;
    W.s[0].goal = glm::vec2(300.0f, 60.0f); W.s[1].goal = glm::vec2(300.0f, -60.0f);
    W.s[0].mood_len = W.s[1].mood_len = 60.0f;
    float least = 1e9f;
    for (int i = 0; i < 30 * 60; ++i) { Events ev; step(W, sea, nullptr, 0, 1.0f / 30.0f, ev); least = std::min(least, glm::distance(W.s[0].pos, W.s[1].pos)); }
    CHECK(least > 2.0f);
}

TEST_CASE("somebody in the water: the great white comes, circles, attacks and bites; the reef shark only looks", "[shark]") {
    const Sea sea = coast();
    Prey p; p.pos = glm::vec3(300.0f, -0.4f, 0.0f); p.in_water = true;
    {
        World W; at(W, 0, 300.0f, 40.0f, 0.0f);
        Events ev;
        bool stalked = false, orbited = false, attacked = false, jaw_open = false;
        float hz_cruise = 0.0f, hz_attack = 0.0f;
        for (int i = 0; i < 30 * 120 && ev.bites.empty(); ++i) {
            const float ph = W.s[0].phase;
            step(W, sea, &p, 1, 1.0f / 30.0f, ev);
            float d = W.s[0].phase - ph; if (d < 0.0f) d += 6.2831853f;
            stalked = stalked || W.s[0].mood == Mood::Stalk;
            orbited = orbited || W.s[0].mood == Mood::Orbit;
            attacked = attacked || W.s[0].mood == Mood::Attack;
            jaw_open = jaw_open || W.s[0].jaw > 0.6f;
            if (W.s[0].mood == Mood::Orbit) hz_cruise = std::max(hz_cruise, d);
            if (W.s[0].mood == Mood::Attack) hz_attack = std::max(hz_attack, d);
        }
        CHECK(stalked); CHECK(orbited); CHECK(attacked); CHECK(jaw_open);
        REQUIRE(ev.bites.size() == 1);
        CHECK(ev.bites[0].damage > 20.0f);
        CHECK(glm::distance(ev.bites[0].at, p.pos) < 1.2f);
        CHECK(hz_attack > hz_cruise * 1.8f);          // the tail beats with the speed
        // out of the water: it loses interest
        p.in_water = false;
        run(W, sea, 1.0f, &p, 1);
        CHECK(W.s[0].target == -1);
        p.in_water = true;
    }
    {
        World W; at(W, 1, 300.0f, 20.0f, 0.0f);
        Events ev;
        bool orbited = false;
        for (int i = 0; i < 30 * 150; ++i) { step(W, sea, &p, 1, 1.0f / 30.0f, ev); orbited = orbited || W.s[0].mood == Mood::Orbit; }
        CHECK(orbited);
        CHECK(ev.bites.empty());
    }
}

TEST_CASE("a noise frightens them off; a shot hurts; out of health they roll over and sink", "[shark]") {
    World W; const Sea sea = coast();
    at(W, 0, 300.0f, 0.0f, 0.0f);
    run(W, sea, 3.0f);
    const glm::vec3 noise = W.s[0].pos + glm::vec3(8.0f, 3.0f, 0.0f);
    scare(W, noise, 50.0f);
    CHECK(W.s[0].mood == Mood::Flee);
    run(W, sea, 6.0f);
    CHECK(glm::distance(W.s[0].pos, noise) > 30.0f);
    CHECK(W.s[0].speed > kind(0).cruise * 1.5f);
    // a bolt through the body hits, one beside it does not
    const glm::vec3 c = W.s[0].pos;
    float t = 0.0f;
    CHECK(hit(W, c + glm::vec3(0.0f, 5.0f, 0.0f), c - glm::vec3(0.0f, 5.0f, 0.0f), t) == 0);
    CHECK(t > 0.4f); CHECK(t < 0.49f);
    CHECK(hit(W, c + glm::vec3(3.0f, 5.0f, 3.0f), c + glm::vec3(3.0f, -5.0f, 3.0f), t) == -1);
    for (int i = 0; i < 4; ++i) hurt(W, 0, 22.0f, c + glm::vec3(0.0f, 10.0f, 0.0f));
    CHECK(alive(W.s[0]));
    hurt(W, 0, 22.0f, c);
    run(W, sea, 1.0f);
    CHECK(W.s[0].mood == Mood::Dying);
    run(W, sea, 90.0f);
    CHECK(W.s[0].mood == Mood::Dead);
    CHECK(std::abs(W.s[0].roll - 3.14159f) < 0.1f);          // belly-up
    CHECK(W.s[0].pos.y - bed_fn(nullptr, W.s[0].pos.x, W.s[0].pos.z) < 0.6f);      // on the bed
    CHECK(W.s[0].speed < 0.05f);
}

TEST_CASE("the population: made in deep water round the eye, freed far off, the same on every machine", "[shark]") {
    const Sea sea = coast();
    World A, B;
    glm::vec3 eye(150.0f, 2.0f, 0.0f);
    for (int i = 0; i < 30 * 120; ++i) {
        Events ev;
        stream(A, sea, &eye, 1, 1.0f / 30.0f); step(A, sea, nullptr, 0, 1.0f / 30.0f, ev);
        stream(B, sea, &eye, 1, 1.0f / 30.0f); step(B, sea, nullptr, 0, 1.0f / 30.0f, ev);
        CHECK(A.s.size() <= 5u);
    }
    REQUIRE(A.s.size() == 5u);
    REQUIRE(B.s.size() == A.s.size());
    for (size_t i = 0; i < A.s.size(); ++i) {
        CHECK(A.s[i].pos == B.s[i].pos);
        CHECK(A.s[i].phase == B.s[i].phase);
        CHECK(sea.column(A.s[i].pos.x, A.s[i].pos.z) > 1.0f);
    }
    // inland: none are made
    World C; glm::vec3 land(-600.0f, 30.0f, 0.0f);
    for (int i = 0; i < 30 * 30; ++i) stream(C, sea, &land, 1, 1.0f / 30.0f);
    CHECK(C.s.empty());
    // the eye goes away: they are freed
    eye.x = 5000.0f;
    for (int i = 0; i < 60; ++i) stream(A, sea, &eye, 1, 1.0f / 30.0f);
    for (const Shark& s : A.s) CHECK(std::abs(s.pos.x - 5000.0f) < 300.0f);
}

// ---- the megalodon (kind 2) ----
namespace {
float deep_bed(void*, float x, float) { return x < 0.0f ? 5.0f : std::max(-x * 0.4f, -65.0f); }
Sea deep() { Sea s; s.bed = deep_bed; s.top = top_fn; return s; }
struct Visit { bool act[6] = {}; int bites = 0; float high = -1e9f, near_ = 1e9f, jump = 0.0f, turn = 0.0f, gone = -1.0f, damage = 0.0f, nose = -1e9f; };
Visit visit(uint32_t seed, Prey q, const Sea& sea) {
    World W; W.rng = seed; StreamRule R;
    for (int i = 0; i < 40 && W.s.empty(); ++i) send_giant(W, sea, q.pos, R);
    REQUIRE(W.s.size() == 1);
    Visit v; const float dt = 1.0f / 60.0f;
    glm::vec3 was = W.s[0].pos, wv(0.0f); float wp = W.s[0].pitch, wy = W.s[0].yaw;
    for (int i = 0; i < 60 * 420; ++i) {
        Events ev; step(W, sea, &q, 1, dt, ev);
        const Shark& s = W.s[0];
        v.act[int(s.act)] = true; v.bites += int(ev.bites.size());
        for (const Bite& b : ev.bites) v.damage = std::max(v.damage, b.damage);
        v.high = std::max(v.high, s.pos.y);
        v.nose = std::max(v.nose, (s.pos + fwd3(s) * 5.1f).y);
        v.near_ = std::min(v.near_, glm::distance(s.pos, q.pos));
        const glm::vec3 vel = (s.pos - was) / dt;
        if (i > 1) v.jump = std::max(v.jump, glm::length(vel - wv));
        v.turn = std::max(v.turn, std::max(std::abs(s.pitch - wp), std::abs(wrap_pi(s.yaw - wy))) / dt);
        was = s.pos; wv = vel; wp = s.pitch; wy = s.yaw;
        CHECK(s.pos.y >= deep_bed(nullptr, s.pos.x, s.pos.z) + 1.0f);
        if (s.act != Act::Breach && s.act != Act::Away && s.act != Act::Strike) CHECK(s.pos.y < -0.9f);
        const glm::vec3 e = q.pos;
        stream(W, sea, &e, 1, dt, [] { StreamRule r; r.want = 0; r.giant = false; return r; }());
        if (W.s.empty()) { v.gone = float(i) * dt; break; }
    }
    return v;
}
}  // namespace

TEST_CASE("the megalodon visits a swimmer: passes, circles, vanishes, strikes from below, and is gone", "[shark]") {
    const Sea sea = deep();
    int bites = 0, breaches = 0;
    for (uint32_t seed : { 11u, 222u, 3333u, 44444u, 98765u, 1234567u }) {
        Prey q; q.pos = { 600.0f, -1.5f, 40.0f }; q.in_water = true;
        const Visit v = visit(seed, q, sea);
        INFO("seed " << seed << ": bites " << v.bites << ", highest " << v.high << ", nearest " << v.near_ << ", jolt " << v.jump << ", turn " << v.turn << ", gone after " << v.gone);
        CHECK(v.act[0]); CHECK(v.act[1]); CHECK(v.act[2]); CHECK(v.act[3]); CHECK(v.act[5]);
        CHECK(v.near_ < 8.0f);
        CHECK(v.damage < 100.0f);              // one bite leaves a healthy swimmer alive
        CHECK(v.jump < 1.6f);                  // no jolt: its speed never changes by more in a frame
        CHECK(v.turn < 2.0f);
        CHECK(v.gone > 60.0f);
        bites += v.bites; breaches += v.act[4];
    }
    CHECK(bites >= 4);
    CHECK(breaches >= 4);
}

TEST_CASE("the megalodon and a boat: under it, round it with the fin out, a breach beside it, never a bite", "[shark]") {
    const Sea sea = deep();
    int breaches = 0;
    for (uint32_t seed : { 5u, 66u, 777u, 8888u }) {
        Prey q; q.pos = { 700.0f, 1.2f, 0.0f }; q.in_water = false;
        const Visit v = visit(seed, q, sea);
        INFO("seed " << seed << ": highest " << v.high << ", its nose " << v.nose << ", nearest " << v.near_ << ", gone after " << v.gone);
        CHECK(v.bites == 0);
        CHECK(v.gone > 60.0f);
        CHECK(v.near_ > 6.0f);
        if (v.act[4]) { ++breaches; CHECK(v.nose > 7.0f); CHECK(v.high < 14.0f); }
    }
    CHECK(breaches >= 3);
}

TEST_CASE("the megalodon is rare: never near the shore, some minutes over deep water, one at a time; the others flee", "[shark]") {
    const Sea sea = deep(); const glm::vec3 shore(30.0f, 0.5f, 0.0f), out(900.0f, 1.0f, 0.0f), high(900.0f, 200.0f, 0.0f);
    auto first = [&](uint32_t seed, glm::vec3 eye, float secs) {
        World W; W.rng = seed; Events ev; Prey q; q.pos = eye;
        for (float t = 0.0f; t < secs; t += 0.1f) {
            stream(W, sea, &eye, 1, 0.1f); step(W, sea, &q, 1, 0.1f, ev);
            int n = 0; for (const Shark& s : W.s) n += s.kind == kGiant;
            CHECK(n <= 1);
            if (n) return t;
        }
        return -1.0f;
    };
    CHECK(first(7u, shore, 1500.0f) < 0.0f);
    CHECK(first(7u, high, 1500.0f) < 0.0f);
    for (uint32_t s : { 1u, 22u, 333u, 4444u }) { const float t = first(s, out, 800.0f); INFO("came after " << t); CHECK(t > 230.0f); CHECK(t < 760.0f); }
    World W; at(W, 0, 500.0f, 0.0f); at(W, 1, 520.0f, 10.0f);
    Shark g = make(W, kGiant, { 540.0f, -30.0f, 0.0f }, 0.0f); W.s.push_back(g);
    Events ev; step(W, sea, nullptr, 0, 0.05f, ev);
    CHECK(W.s[0].mood == Mood::Flee); CHECK(W.s[1].mood == Mood::Flee);
    scare(W, W.s[2].pos, 100.0f); CHECK(W.s[2].mood != Mood::Flee);
    hurt(W, 2, 50.0f, { 0, 0, 0 }); CHECK(W.s[2].act != Act::Pass);
}

TEST_CASE("sharks on land cost nothing: no animal, no step, one look for the sea every two seconds", "[shark]") {
    static int looks; looks = 0;
    Sea sea; sea.top = [](void*, float, float) { return 0.0f; };
    sea.bed = [](void*, float x, float) { ++looks; return x < 0.0f ? 40.0f : -40.0f; };
    World W; const glm::vec3 inland(-3000.0f, 41.0f, 0.0f), beach(-150.0f, 41.0f, 0.0f);
    for (int i = 0; i < 60 * 600; ++i) { stream(W, sea, &inland, 1, 1.0f / 60.0f); REQUIRE(W.s.empty()); }
    CHECK_FALSE(W.near_sea);
    CHECK(looks <= 300 * 27);                // ten minutes: 300 looks, not 36000 frames' worth
    for (int i = 0; i < 60 * 3 && !W.near_sea; ++i) stream(W, sea, &beach, 1, 1.0f / 60.0f);
    CHECK(W.near_sea);                       // and awake within two seconds of the coast coming near
    // back inland: what swims there is freed, and it sleeps again
    for (int i = 0; i < 60 * 30; ++i) stream(W, sea, &beach, 1, 1.0f / 60.0f);
    CHECK_FALSE(W.s.empty());
    for (int i = 0; i < 60 * 5; ++i) stream(W, sea, &inland, 1, 1.0f / 60.0f);
    CHECK(W.s.empty()); CHECK_FALSE(W.near_sea);
}
