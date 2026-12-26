// npc/walk_path.h + npc/walk_ahead.h: a walker's way as a curve - arcs through the corners that stay where one can walk,
// slower into a bend, a heading that turns at a bounded rate, and the samples ahead the animation reads (2026-12-11, the
// owner: "when they make a turn it looks very robotic").
#include "npc/walk_path.h"
#include "npc/avoid.h"
#include "npc/people_grid.h"
#include "npc/social_walk.h"
#include "npc/walking_pair.h"
#include "npc/walk_ahead.h"
#include "npc/npc.h"

#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

using namespace vibe::npc;
namespace wp = vibe::npc::walkpath;

namespace {

// An L-shaped corridor, 2 m wide: along +x from x = 0 to 10 (z 0 .. 2), then along +z from z = 0 to 10 (x 8 .. 10).
// Inside is walkable. The inner corner of the bend is (8, 2).
bool in_L(glm::vec2 p) {
    const bool leg1 = p.x >= 0.0f && p.x <= 10.0f && p.y >= 0.0f && p.y <= 2.0f;
    const bool leg2 = p.x >= 8.0f && p.x <= 10.0f && p.y >= 0.0f && p.y <= 10.0f;
    return leg1 || leg2;
}
bool walk_L(glm::vec3 a, glm::vec3 b) {
    for (int i = 0; i <= 40; ++i) { const glm::vec3 q = glm::mix(a, b, float(i) / 40.0f); if (!in_L(glm::vec2(q.x, q.z))) return false; }
    return true;
}
// The string-pulled path a navmesh gives in it for somebody 0.35 m round: tight round the inner corner.
std::vector<glm::vec3> l_path() { return { glm::vec3(1.0f, 0.0f, 1.0f), glm::vec3(8.35f, 0.0f, 1.65f), glm::vec3(9.0f, 0.0f, 9.0f) }; }

float dist_to_plan(const wp::Plan& P, glm::vec2 p) {
    float best = 1e9f;
    for (size_t i = 1; i < P.pts.size(); ++i) {
        const glm::vec2 a(P.pts[i - 1].p.x, P.pts[i - 1].p.z), b(P.pts[i].p.x, P.pts[i].p.z), ab = b - a;
        const float f = glm::dot(ab, ab) > 1e-9f ? std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0.0f;
        best = std::min(best, glm::length(p - (a + ab * f)));
    }
    return best;
}

}  // namespace

TEST_CASE("Pedestrians and players share the nearest neighbour budget on one floor", "[npc][walkpath]") {
    WalkNeighbours nb;
    for (int i=0;i<kAvoidNb+4;++i)
        nb.add({}, {3.8f-.1f*i,0,0}, {}, .34f, i);
    nb.player({}, {0,2,0}, {}, 11);
    nb.player({}, {0,0,4.1f}, {}, 12);
    nb.player({}, {1,0,0}, {0,1.3f}, 37);
    REQUIRE(nb.count==kAvoidNb);
    CHECK(nb.items[0].player());
    CHECK(nb.items[0].v.y==1.3f);
    CHECK(nb.items[1].id==kAvoidNb+3);
    CHECK(nb.items[kAvoidNb-1].id==5);
    WalkNeighbours reordered;
    reordered.player({}, {1,0,0}, {}, 37);
    reordered.player({}, {2,0,0}, {}, 13);
    CHECK(nb.items[0].id==reordered.items[0].id);
    CHECK(nb.items[0].id!=reordered.items[1].id);
}

TEST_CASE("Walkers give crossing players room from either side and then resume", "[npc][walkpath]") {
    const glm::vec2 wish(1.35f,0.f);
    for (float side : {1.f,-1.f}) {
        WalkNeighbours nb;
        nb.player({}, {1.65f,0,1.6f*side}, {0,-1.35f*side}, 5);
        const auto& player=nb.items[0];
        social::Mind mind;
        const auto style=social::traits(3,5);
        const float pace=social::decide(mind,style,0,{},wish,nb.items,nb.count);
        CHECK(mind.cue.intent==social::Intent::Yield);
        CHECK(mind.cue.peer==player.id);
        CHECK(pace>0.f);
        CHECK(pace<1.f);
        const auto v=avoid_velocity({},wish,{pace,0},.34f,1.55f,nb.items,nb.count);
        CHECK(avoid_sweep(-player.p,v-player.v,.69f)>2.f);
        nb.items[0].p.y=-1.2f*side;
        CHECK(social::decide(mind,style,1.f,{},wish,nb.items,nb.count)==wish.x);
        CHECK(mind.cue.intent==social::Intent::Travel);
        CHECK(avoid_velocity({},v,wish,.34f,1.55f,nb.items,nb.count)==wish);
        // Parallel travel with a player cannot form a town relationship.
        nb.items[0].p={0,1.f};
        nb.items[0].v=wish;
        for (int i=0;i<20;++i)
            social::decide(mind,{1,1,1},2.f+.1f*i,{},wish,nb.items,nb.count);
        CHECK(mind.cue.intent==social::Intent::Travel);
        for (const auto& seen:mind.recent) CHECK(seen.id==-1);
    }
}

TEST_CASE("Stopping mid-turn preserves a clear passing side but gives way to a wall", "[npc][walkpath]") {
    WalkNeighbours nb;
    nb.player({}, {.7f,0,0}, {}, 9);
    for (int side : {-1,1}) {
        AvoidParams params;
        params.preferred_side=side;
        const auto choose=[&] { return avoid_velocity({}, {}, {1.35f,0}, .34f, 1.55f, nb.items, 1, params); };
        const auto free=choose();
        CHECK(free.y*side>.3f);
        CHECK(free.x<=0.f);
        params.blocked_side=side;
        CHECK(choose().y*side<-.3f);
    }
}

TEST_CASE("A walker can step around a player who stops suddenly even next to a wall", "[npc][walkpath]") {
    const glm::vec2 wish(1.35f,0);
    for (float gap : {1.25f,.8f,.55f}) {
        WalkNeighbours nb;
        nb.player({}, {gap,0,0}, {}, 9);
        social::Mind mind;
        CHECK(social::decide(mind,social::traits(3,5),0,{},wish,nb.items,1)==wish.x);
        CHECK(mind.cue.intent==social::Intent::Pass);
        CHECK(mind.cue.queue==0.f);
        for (int wall : {-1,1}) {
            CAPTURE(gap,wall);
            AvoidParams params;
            params.blocked_side=wall;
            auto v=avoid_velocity({},wish,wish,.34f,1.55f,nb.items,1,params);
            CHECK(v.y*wall<-.3f);
            if (gap<.69f) CHECK(v.x<=0.f);
            else CHECK(avoid_sweep(-nb.items[0].p,v,.69f)>2.f);
        }
    }
}

TEST_CASE("walk path: a corner's arc stays on the walkable area", "[npc][walkpath]") {
    wp::Params prm; prm.v_cruise = 1.35f; prm.shift = 1.0f;
    wp::Plan P;
    wp::build(P, l_path(), prm, walk_L);
    REQUIRE(P.valid());
    int on_arc = 0;
    for (size_t i = 0; i < P.pts.size(); ++i) {
        CHECK(in_L(glm::vec2(P.pts[i].p.x, P.pts[i].p.z)));
        if (i) CHECK(walk_L(P.pts[i - 1].p, P.pts[i].p));
        on_arc += P.pts[i].v < prm.v_cruise - 0.01f && P.pts[i].v > 0.0f;
    }
    CHECK(on_arc > 3);
    // it is a curve: nowhere does it turn more than an arc step between two points
    for (size_t i = 2; i < P.pts.size(); ++i) {
        const glm::vec2 a(P.pts[i - 1].p.x - P.pts[i - 2].p.x, P.pts[i - 1].p.z - P.pts[i - 2].p.z), b(P.pts[i].p.x - P.pts[i - 1].p.x, P.pts[i].p.z - P.pts[i - 1].p.z);
        if (glm::length(a) < 1e-3f || glm::length(b) < 1e-3f) continue;
        CHECK(std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f)) < 0.45f);
    }
    // a corridor too narrow for the arc moved out: it is made smaller (or sharp) - never off the walkable area
    auto narrow = [](glm::vec3 a, glm::vec3 b) {
        for (int i = 0; i <= 40; ++i) {
            const glm::vec3 q = glm::mix(a, b, float(i) / 40.0f);
            const bool l1 = q.x >= 0.0f && q.x <= 8.2f && q.z >= 1.2f && q.z <= 2.0f, l2 = q.x >= 7.2f && q.x <= 8.2f && q.z >= 1.2f && q.z <= 10.0f;
            if (!l1 && !l2) return false;
        }
        return true;
    };
    wp::Plan N;
    wp::build(N, { glm::vec3(1.0f, 0.0f, 1.6f), glm::vec3(7.6f, 0.0f, 1.6f), glm::vec3(7.6f, 0.0f, 9.0f) }, prm, narrow);
    REQUIRE(N.valid());
    for (size_t i = 1; i < N.pts.size(); ++i) CHECK(narrow(N.pts[i - 1].p, N.pts[i].p));
}

TEST_CASE("walk path: slower before a right-angle turn, back up to pace after, down to a stop at the end", "[npc][walkpath]") {
    wp::Params prm; prm.v_cruise = 1.35f; prm.v_start = 1.35f; prm.stop_end = true;
    wp::Plan P;
    wp::build(P, { glm::vec3(0.0f), glm::vec3(20.0f, 0.0f, 0.0f), glm::vec3(20.0f, 0.0f, 20.0f) }, prm);
    REQUIRE(P.valid());
    const float s_corner = P.corner_s[1];
    float v_far = 0.0f, v_before = 0.0f, v_mid = 0.0f, v_after = 0.0f;
    wp::at(P, s_corner - 6.0f, nullptr, &v_far);
    wp::at(P, s_corner - 1.2f, nullptr, &v_before);        // (just before the arc, which begins ~0.95 m before the corner)
    wp::at(P, s_corner, nullptr, &v_mid);
    wp::at(P, s_corner + 6.0f, nullptr, &v_after);
    CHECK(v_far > 1.3f);
    CHECK(v_before < v_far - 0.02f);                       // (braking already)
    CHECK(v_mid < 1.2f);
    CHECK(v_mid > 0.6f);                                   // (a walker's bend, not a stop)
    CHECK(v_after > 1.3f);
    float v_end = 1.0f; wp::at(P, P.len, nullptr, &v_end);
    CHECK(v_end == 0.0f);
    // a gentle bend: no slowing
    wp::Plan G;
    wp::build(G, { glm::vec3(0.0f), glm::vec3(20.0f, 0.0f, 0.0f), glm::vec3(40.0f, 0.0f, 2.0f) }, prm);
    float v_g = 0.0f; wp::at(G, G.corner_s[1], nullptr, &v_g);
    CHECK(v_g > 1.3f);
}

TEST_CASE("walk path: the heading turns at a bounded rate, and the follower stays on the curve", "[npc][walkpath]") {
    wp::Params prm; prm.v_cruise = 1.35f; prm.shift = 1.0f;
    wp::Plan P;
    wp::build(P, l_path(), prm, walk_L);
    REQUIRE(P.valid());
    // a follower as npc_people.cpp follow_plan / walk_toward does it, without the people round him
    glm::vec2 p(1.0f, 1.0f); float yaw = wp::yaw_of2(glm::vec2(1.0f, 0.0f)), rate = 0.0f, v = 0.0f, s = 0.0f;
    const float dt = 0.1f, w_max = 2.0f, w_acc = 7.0f;
    float worst_rate = 0.0f, worst_acc = 0.0f, worst_off = 0.0f;
    int steps = 0;
    while (s < P.len - 0.15f && steps < 400) {
        s = wp::project(P, p, s);
        float vh = 0.0f, vo = 0.0f; wp::at(P, s, nullptr, &vh); wp::at(P, std::min(s + 0.4f, P.len), nullptr, &vo);
        const float L = wp::lookahead(std::max(vh, 0.3f));
        const glm::vec3 tg = s + L >= P.len ? P.pts.back().p : wp::at(P, s + L);
        const glm::vec2 d(tg.x - p.x, tg.z - p.y);
        if (glm::length(d) < 0.05f) break;
        const float y0 = yaw, r0 = rate;
        yaw = wp::steer_yaw(yaw, rate, wp::yaw_of2(d), dt, w_max, w_acc);
        worst_rate = std::max(worst_rate, std::abs(wp::wrap(yaw - y0)) / dt);
        worst_acc = std::max(worst_acc, std::abs(rate - r0) / dt);
        const float err = std::abs(wp::wrap(wp::yaw_of2(d) - yaw));
        const float vw = std::min(1.35f, std::max({ vh, vo, 0.25f })) * std::clamp(1.0f - (err - 0.25f) / 1.1f, 0.1f, 1.0f);
        v += std::clamp(vw - v, -3.0f * dt, 2.2f * dt);
        p += wp::dir_of_yaw(yaw) * (v * dt);
        worst_off = std::max(worst_off, dist_to_plan(P, p));
        CHECK(in_L(p));
        ++steps;
    }
    CHECK(s > P.len - 1.0f);                       // (got round)
    CHECK(worst_rate <= w_max + 1e-3f);
    CHECK(worst_acc <= w_acc + 1e-3f);
    CHECK(worst_off < 0.25f);
    // steer_yaw on its own: a half turn is made at no more than w_max, and it does not swing past
    float y = 0.0f, r = 0.0f, prev = 0.0f;
    for (int i = 0; i < 60; ++i) { prev = y; y = wp::steer_yaw(y, r, 3.0f, 0.1f, 2.0f, 7.0f); CHECK(std::abs(y - prev) <= 0.2f + 1e-4f); CHECK(y <= 3.0f + 1e-4f); }
    CHECK(std::abs(y - 3.0f) < 0.01f);
}

TEST_CASE("walk ahead: six samples, later and later, on the way; the stop and its facing", "[npc][walkpath]") {
    wp::Params prm; prm.v_cruise = 1.35f; prm.v_start = 1.0f; prm.stop_end = true;
    wp::Plan P;
    wp::build(P, { glm::vec3(0.0f), glm::vec3(3.0f, 0.0f, 0.0f), glm::vec3(3.0f, 0.0f, 1.5f) }, prm);
    REQUIRE(P.valid());
    WalkAhead wa; WalkStop st;
    wp::ahead(P, 0.0f, 1.0f, glm::vec2(1.0f, 0.0f), wa, st);
    REQUIRE(wa.n == 6);
    float s_prev = -1.0f;
    for (int i = 0; i < 6; ++i) {
        CHECK(wa.t[i] == kWalkAheadT[i]);
        if (i) CHECK(wa.t[i] > wa.t[i - 1]);
        CHECK(dist_to_plan(P, wa.pos[i]) < 1e-3f);           // (on the way)
        const float s = wp::project(P, wa.pos[i], std::max(s_prev, 0.0f));
        CHECK(s >= s_prev - 1e-3f);                           // (and further along it each time)
        s_prev = s;
        CHECK(std::abs(glm::length(wa.dir[i]) - 1.0f) < 1e-3f);
        CHECK(wa.speed[i] >= 0.0f);
        CHECK(wa.speed[i] <= 1.35f + 1e-3f);
    }
    CHECK(st.stop);
    CHECK(glm::distance(st.pos, glm::vec2(3.0f, 1.5f)) < 1e-3f);
    CHECK(glm::distance(st.dir, glm::vec2(1.0f, 0.0f)) < 1e-3f);
    CHECK(st.in > 1.4f);
    CHECK(st.in < 6.0f);
    // pushed off his way (half a metre to the side): the samples start from where he is and are back on it by the last
    const glm::vec2 off_way(0.5f, 0.5f);
    wp::ahead(P, 0.5f, 1.0f, glm::vec2(1.0f, 0.0f), wa, st, &off_way);
    REQUIRE(wa.n == 6);
    CHECK(glm::distance(wa.pos[0], off_way) < 0.45f);
    CHECK(dist_to_plan(P, wa.pos[5]) < 1e-3f);
    for (int i = 1; i < 5; ++i) CHECK(dist_to_plan(P, wa.pos[i]) <= dist_to_plan(P, wa.pos[i - 1]) + 1e-3f);
    // the sample at the stop: standing, facing the way he will turn to
    wp::ahead(P, P.len - 0.3f, 0.3f, glm::vec2(1.0f, 0.0f), wa, st);
    REQUIRE(wa.n == 6);
    CHECK(wa.speed[5] == 0.0f);
    CHECK(glm::distance(wa.pos[5], glm::vec2(3.0f, 1.5f)) < 1e-3f);
    CHECK(glm::distance(wa.dir[5], glm::vec2(1.0f, 0.0f)) < 1e-3f);
}

TEST_CASE("walk ahead: the slot is read whole while it is written", "[npc][walkpath]") {
    WalkAheadSlot slot;
    std::atomic<bool> stop{ false }, ready{ false };
    std::thread writer([&] {
        for (uint32_t k = 1; !stop.load(); ++k) {
            WalkAhead a{}; a.n = 6;
            for (int i = 0; i < 6; ++i) { a.t[i] = float(k); a.pos[i] = glm::vec2(float(k)); a.dir[i] = glm::vec2(float(k)); a.speed[i] = float(k); }
            WalkStop s; s.step = k; s.in = float(k);
            slot.write(a, s);
            if (k==1) ready=true;
            // Leave read windows even on machines where a tight writer
            // can exhaust all retries for almost every read.
            if (k%32==0) std::this_thread::yield();
        }
    });
    while (!ready.load()) std::this_thread::yield();
    int reads = 0, torn = 0;
    for (int i = 0; i < 20000; ++i) {
        WalkAhead a; WalkStop s;
        if (!slot.read(a, s)) continue;
        ++reads;
        if (a.n == 0) continue;
        const float k = a.t[0];
        for (int j = 0; j < 6; ++j) torn += a.t[j] != k || a.pos[j].x != k || a.dir[j].y != k || a.speed[j] != k;
        torn += s.in != k || float(s.step) != k;
    }
    stop = true;
    writer.join();
    CHECK(reads > 1000);
    CHECK(torn == 0);
}

TEST_CASE("Passing pedestrians choose a free side and leave parallel walkers alone", "[npc][walkpath]") {
    const glm::vec2 p(0), v(1.4f,0);
    AvoidNb person{{2.4f,0},{0,0},.34f};
    const auto pass=avoid_velocity(p,v,v,.34f,1.61f,&person,1);
    CHECK(pass.x>0.f);
    CHECK(pass.y>0.f);
    CHECK(avoid_sweep(p-person.p,pass,.68f)>2.2f);
    AvoidParams wall;
    wall.blocked_side=1;
    const auto other=avoid_velocity(p,v,v,.34f,1.61f,&person,1,wall);
    CHECK(other.y<0.f);
    CHECK(avoid_sweep(p-person.p,other,.68f)>2.2f);
    person={{0,.78f},v,.34f};
    CHECK(avoid_velocity(p,v,v,.34f,1.61f,&person,1)==v);
    CHECK(avoid_velocity(p,p,p,.34f,1.61f,&person,1)==p);
}

TEST_CASE("A detour extends straight paths and moves the near animation samples", "[npc][walkpath]") {
    wp::Plan path;
    wp::Params prm; prm.v_start=1.2f;
    wp::build(path,{{0,0,0},{8,0,0}},prm,{});
    REQUIRE(path.valid());
    CHECK(wp::passing_target(path,0,1,8,1)>3.f);
    CHECK(wp::passing_target(path,0,1,2,1)<=2.f);
    CHECK(wp::passing_target(path,0,1,8,0)==1.f);
    WalkAhead ahead{};
    WalkStop stop{};
    wp::ahead(path,0,1.2f,{1,0},ahead,stop);
    REQUIRE(ahead.n==6);
    const auto original=ahead;
    wp::passing_ahead(ahead,stop,{0,0},{.8f,.6f},.8f,1.f);
    CHECK(ahead.pos[0].y>.07f);
    CHECK(ahead.dir[0].y>.4f);
    CHECK(ahead.speed[0]<original.speed[0]);
    CHECK(ahead.pos[5]==original.pos[5]);
    stop.stop=true;
    stop.in=.6f;
    ahead=original;
    wp::passing_ahead(ahead,stop,{0,0},{0,1},1.f,1.f);
    CHECK(ahead.pos[0]==original.pos[0]);
    wp::build(path,l_path(),prm,walk_L);
    REQUIRE(path.valid());
    CHECK(wp::passing_target(path,path.corner_s[1]-1.f,path.corner_s[1],path.len,1.f)==path.corner_s[1]);
}

TEST_CASE("Pedestrian grid preserves neighbours across negative cells, moves and resets", "[npc][walkpath]") {
    PeopleGrid grid;
    for (int i=0;i<kMaxAgents;++i) grid.move(i,{float(i-256),0,-6.1f});
    for (int x=-255;x<kMaxAgents-256;x+=5) {
        int prev=-1, count=0;
        for (int i:grid.nearby({float(x),0,-.61f})) {
            REQUIRE(i>prev);
            prev=i;
            if (std::abs(i-256-x)<=5) ++count;
        }
        CHECK(count==std::min(x+5,kMaxAgents-257)-std::max(x-5,-256)+1);
    }
    grid.reset();
    grid.move(0,{0,0,0});
    grid.move(0,{70,0,80});
    int count=0;
    for (int id:grid.nearby({70,0,80})) { CHECK(id==0); ++count; }
    CHECK(count==1);
    for (int id:grid.nearby({0,0,0})) FAIL("stale id " << id);
}

TEST_CASE("Commuters face the return route as they emerge from a doorway", "[npc][walkpath]") {
    const std::vector<glm::vec3> path={{0,0,0},{0,0,0},{0,.2f,0},{0,.2f,3},{4,.2f,3}};
    CHECK(wp::dir_of_yaw(wp::departure_yaw(path,0.f)).y>.999f);
    CHECK(wp::departure_yaw({{1,1,1},{1,2,1}},.7f)==.7f);
    CHECK(wp::departure_yaw({},-.3f)==-.3f);
}

TEST_CASE("Walkers stay abreast at different natural speeds without tucking a shoulder", "[npc][walkpath]") {
    const social::Traits friendly{1,1,.5f};
    for (float dt : {.0333333f,.1f,.2f}) {
        social::Mind left,right;
        AvoidNb a{{0,0},{1.4f,0},.34f,1}, b{{0,1},{1.24f,0},.34f,2};
        for (int i=0; i*dt<18.f; ++i) {
            const float va=social::decide(left,friendly,i*dt,a.p,{1.4f,0},&b,1);
            const float vb=social::decide(right,friendly,i*dt,b.p,{1.24f,0},&a,1);
            a.v.x=va; b.v.x=vb;
            a.p+=dt*a.v; b.p+=dt*b.v;
            REQUIRE(std::abs(a.p.x-b.p.x)<.42f);
            REQUIRE(left.cue.shoulder==0.f);
            REQUIRE(right.cue.shoulder==0.f);
        }
        CHECK(left.cue.intent==social::Intent::Together);
        CHECK(right.cue.intent==social::Intent::Together);
        CHECK(std::abs(a.v.x-b.v.x)<.01f);
        AvoidNb crowd[]={b,{a.p+glm::vec2(.90f,0),{0,0},.34f,3}};
        CHECK(social::decide(left,friendly,18.f,a.p,{1.4f,0},crowd,2)==0.f);
        CHECK(left.cue.intent==social::Intent::Wait);
    }
}

TEST_CASE("A passing player tucks the near shoulder and crosses the centre smoothly", "[npc][walkpath]") {
    using social::player_shoulder;
    CHECK(player_shoulder(.5f,-.5f,0.f)==.5f);
    for (float sign : {-1.f,1.f}) {
        CHECK(player_shoulder(0.f,sign*.55f,1.f)==sign);
        CHECK(player_shoulder(0.f,sign*.01f,1.f)==0.f);
        CHECK(player_shoulder(-sign,sign*.55f,.5f)==0.f);
        const float turn=sign*player_shoulder(0.f,sign*.16f,1.f);
        CHECK(turn>0.f);
        CHECK(turn<.5f);
    }
}

TEST_CASE("A close pass starts a mirrored shoulder turn before contact", "[npc][walkpath]") {
    for (float sign : {-1.f,1.f}) {
        social::Mind mind;
        AvoidNb peer{{1.35f,.86f*sign},{-1.6f,0},.34f,5};
        auto step=[&](float t) {
            social::decide(mind,{.5f,.5f,.5f},t,{0,0},{1.6f,0},&peer,1);
            return sign*mind.cue.shoulder;
        };
        const float early=step(0);
        CHECK(early>0.f);
        CHECK(early<.7f);
        CHECK(mind.cue.bump==0.f);
        peer.p.x=.12f;
        CHECK(step(.38f)>.7f);
        peer.p.x=-1.f;
        CHECK(step(.78f)==0.f);
        peer.p={1.35f,1.66f*sign};
        CHECK(step(1.f)==0.f);
    }
}

TEST_CASE("Companions exchange looks and take turns acknowledging each other", "[npc][walkpath]") {
    bool first=false,second=false,overlap=false,rest=false;
    for (int i=0;i<600;++i) {
        const double time=.04*i;
        const auto a=social::walking_look(3,8,time,{1,0,0},0,0);
        const auto b=social::walking_look(8,3,time,{-1,0,0},0,0);
        REQUIRE(a.turn>=0.f);
        REQUIRE(b.turn<=0.f);
        REQUIRE(a.nod*b.nod==0.f);
        if (a.nod>.5f || b.nod>.5f) REQUIRE(a.turn*b.turn<-.25f);
        first|=a.nod>.5f; second|=b.nod>.5f;
        overlap|=a.turn>.9f && b.turn<-.9f;
        rest|=a.turn==0.f && b.turn==0.f;
        CHECK(social::walking_look(3,8,time,{1,0,0},0,3.14f).turn==0.f);
        CHECK(social::walking_look(3,8,time,{1,2,0},0,0).turn==0.f);
        CHECK(social::walking_look(3,8,time,{0,0,-1},0,0).turn==0.f);
    }
    CHECK(first); CHECK(second); CHECK(overlap); CHECK(rest);
}

TEST_CASE("Social walking remembers companions and releases a stale encounter", "[npc][walkpath]") {
    social::Mind m;
    const social::Traits friendly{1,1,.5f};
    const glm::vec2 p(0), wish(1.35f,0);
    AvoidNb peer{{0,1},{1.2f,0},.34f,7};
    social::decide(m,friendly,0,p,wish,&peer,1);
    CHECK(m.cue.intent==social::Intent::Travel);
    CHECK(social::decide(m,friendly,1,p,wish,&peer,1)<1.35f);
    CHECK(m.cue.intent==social::Intent::Together);
    social::decide(m,friendly,4,p,wish,&peer,1);
    CHECK(m.cue.intent==social::Intent::Travel);
    peer={{1.3f,0},{1.f,0},.34f,8};
    CHECK(social::decide(m,friendly,5,p,wish,&peer,1)<1.35f);
    CHECK(m.cue.intent==social::Intent::Follow);
    peer={{1,1},{0,-1.35f},.34f,9};
    CHECK(social::decide(m,friendly,6,p,wish,&peer,1)<1.35f);
    CHECK(m.cue.intent==social::Intent::Yield);
    CHECK(social::decide(m,friendly,7,p,wish,nullptr,0)==1.35f);
    CHECK(m.cue.peer==-1);
    const float fresh=social::activity_score(m,friendly,2,100,.5f,1,0);
    m.activity_at[2]=100;
    CHECK(social::activity_score(m,friendly,2,105,.5f,1,0)<fresh);
    CHECK(social::activity_score(m,friendly,2,300,.5f,1,0)==fresh);
}

TEST_CASE("An encounter holds a passing side, yields in line and clears a blocked queue","[npc][walkpath]") {
    social::Mind m;
    const social::Traits traits{.5f,.5f,.5f};
    const glm::vec2 p(0), wish(1.25f,0);
    AvoidNb peer{{.92f,0},{0,0},.34f,7};
    CHECK(social::decide(m,traits,0,p,wish,&peer,1)==0.f);
    CHECK(m.cue.queue>.8f);
    peer.p.x=1.2f;
    const float step=social::decide(m,traits,.5f,p,wish,&peer,1);
    CHECK(step>0.f);
    CHECK(step<.65f);
    CHECK(social::decide(m,traits,2.f,p,wish,&peer,1)>.8f);
    peer.v={-1,0};
    m.pass_peer=7; m.pass_side=-1; m.pass_until=3.f;
    social::decide(m,traits,2.1f,p,wish,&peer,1);
    CHECK(m.pass_side==-1);
    social::decide(m,traits,2.2f,p,wish,nullptr,0);
    CHECK(m.pass_side==0);
}

TEST_CASE("Shoulder contact needs relative approach and has a refractory interval","[npc][walkpath]") {
    social::Mind m;
    const social::Traits traits{.5f,.5f,.5f};
    const glm::vec2 p(0), wish(1.25f,0);
    AvoidNb peer{{.42f,-.5f},wish,.34f,7};
    social::decide(m,traits,0,p,wish,&peer,1);
    CHECK(m.cue.bump==0.f);
    peer.v=-wish;
    social::decide(m,traits,.1f,p,wish,&peer,1);
    CHECK(m.cue.bump<0.f);
    social::decide(m,traits,.2f,p,wish,&peer,1);
    CHECK(m.cue.bump==0.f);
}

// ---- everybody his own line (npc/own_line.h, 2026-12-26)
#include "npc/own_line.h"

TEST_CASE("own line: people going the same way each walk a line of their own, at a slant they can walk", "[npc][walkpath][ownline]") {
    wp::Params prm; prm.v_start = 1.0f; prm.shift = 0.0f;
    std::vector<float> at20;
    float most = 0.0f;
    for (uint32_t who = 0; who < 200; ++who) {
        prm.wide = wp::corner_of(who);
        CHECK(wp::pace_of(who) >= 0.94f); CHECK(wp::pace_of(who) <= 1.06f);
        wp::Plan P; wp::build(P, { { 0, 0, 0 }, { 40, 0, 0 }, { 40, 0, 30 } }, prm);
        wp::apply(P, wp::own_line(who, 7u), {});
        // from where he is, to where the way ends, the marks in order
        CHECK(glm::distance(P.pts.front().p, glm::vec3(0.0f)) < 1e-4f);
        CHECK(glm::distance(P.pts.back().p, glm::vec3(40.0f, 0.0f, 30.0f)) < 1e-3f);
        CHECK(P.corner_s[0] == 0.0f); CHECK(P.corner_s[2] == P.len); CHECK(std::abs(P.corner_s[1] - 40.0f) < 3.5f);
        for (size_t i = 1; i < P.pts.size(); ++i) {
            REQUIRE(P.pts[i].s > P.pts[i - 1].s);
            if (P.pts[i].p.x < 34.0f && i + 1 < P.pts.size()) {
                const glm::vec3 d = P.pts[i].p - P.pts[i - 1].p;
                most = std::max(most, std::abs(std::atan2(d.z, d.x)));
            }
        }
        glm::vec3 p = wp::at(P, 20.0f); at20.push_back(p.z);       // (walking to +x, his right is +z)
    }
    CHECK(most < 0.25f);                                           // (14 degrees at the very most, where he comes on to his line)
    std::sort(at20.begin(), at20.end());
    CHECK(at20[100] > 0.2f); CHECK(at20[100] < 0.6f);              // (most keep right)
    CHECK(at20[180] - at20[20] > 0.45f);                           // (and not all on one line)
    CHECK(at20.front() > -0.45f); CHECK(at20.back() < 1.25f);
    // the same person: the same line a moment later, another in a while
    CHECK(wp::own_line(5, 1).side == wp::own_line(5, 1).side);
    CHECK(wp::own_line(5, 1).side != wp::own_line(5, 2).side);
    // three who walk together: beside each other
    CHECK(wp::own_line(9, 1, 1).side - wp::own_line(9, 1, 0).side > 0.7f);
    CHECK(wp::own_line(9, 1, 2).side - wp::own_line(9, 1, 1).side > 0.7f);
}

TEST_CASE("own line: never off the ground there is, and in good time round a post", "[npc][walkpath][ownline]") {
    const auto path = l_path();
    wp::Params prm; prm.v_cruise = 1.35f; prm.shift = 1.0f;
    int moved = 0;
    for (uint32_t who = 0; who < 150; ++who) {
        prm.wide = wp::corner_of(who);
        wp::Plan P; wp::build(P, path, prm, walk_L);
        const wp::Plan Q = P;
        wp::apply(P, wp::own_line(who, 1u), walk_L);
        for (size_t i = 0; i < P.pts.size(); ++i) {
            if (in_L({ Q.pts[i].p.x, Q.pts[i].p.z })) CHECK(in_L({ P.pts[i].p.x, P.pts[i].p.z }));
            moved += glm::distance(P.pts[i].p, Q.pts[i].p) > 0.1f;
        }
    }
    CHECK(moved > 500);
    // a post of 60 cm on his side of the way
    const glm::vec2 post(20.0f, 0.75f);
    auto ok = [&](glm::vec3 a, glm::vec3 b) {
        for (int i = 0; i <= 20; ++i) { const glm::vec3 q = glm::mix(a, b, float(i) / 20.0f); if (glm::distance(glm::vec2(q.x, q.z), post) < 0.6f) return false; }
        return true;
    };
    for (uint32_t who = 0; who < 100; ++who) {
        wp::Plan P; wp::build(P, { { 0, 0, 0 }, { 40, 0, 0 } }, prm, ok);
        wp::apply(P, wp::own_line(who, 1u), ok);
        CHECK(dist_to_plan(P, post) > 0.5f);
        for (size_t i = 1; i + 1 < P.pts.size(); ++i) { const glm::vec3 d = P.pts[i].p - P.pts[i - 1].p; CHECK(std::abs(std::atan2(d.z, d.x)) < 0.27f); }
    }
}
