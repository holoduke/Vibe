// WHO TAKES THE TRAIN (npc/train_ride.h, npc/npc_train_ride.cpp): the ways in and out of a car, and a line with platforms on which people wait, get on,
// ride and get off again.
#include "engine/sector_logic.h"
#include "engine/train_cabin.h"
#include "game/player.h"
#include "npc/npc.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace vibe;
using namespace vibe::npc;
namespace tr = vibe::npc::trainride;

namespace {
// A round of two straights with a platform on each: on the left of the way at the first, on the right at the second. Two trains of three cars.
const char* kLine = R"(vibe-logic 1
track line speed 12 wait 20
  via 0 5 0 stop left  60 5 0  100 5 0  122 5 9  130 5 30  130 5 90  122 5 111  100 5 120  0 5 120 stop right  -60 5 120
  via -100 5 120  -122 5 111  -130 5 90  -130 5 30  -122 5 9  -100 5 0  -60 5 0
prop t0a at 0 0 0 on line start 0.1 reach 3.6
prop t0b at 0 0 0 on line start 0.1 behind 11.6 reach 3.6
prop t0c at 0 0 0 on line start 0.1 behind 23.2 reach 3.6
prop t1a at 0 0 0 on line start 0.6 reach 3.6
prop t1b at 0 0 0 on line start 0.6 behind 11.6 reach 3.6
prop t1c at 0 0 0 on line start 0.6 behind 23.2 reach 3.6
)";
constexpr float kRail = 5.0f, kCar = 11.6f;

tr::Line line_of(const std::shared_ptr<sector_logic::Program>& P, const std::shared_ptr<glm::vec3>& off) {
    tr::Line l; l.trains = 2; l.cars = 3;
    l.stand = [P](int k, double t) {
        const auto& T = *P->tracks[0]; const auto s = T.stand(t + (k ? .6f : .1f) * T.round);
        return tr::Standing{ s.stop, s.since, s.left, s.stop < 0 ? 0 : -int(T.side[size_t(s.stop)]), sector_logic::Track::doors(s) };
    };
    l.car = [P, off](int k, int c, double t) { return glm::translate(glm::mat4(1.0f), *off) * sector_logic::Motion{}.pose(P->props[size_t(k * 3 + c)], t); };
    return l;
}
// The platform of stop k as tools/planet/neo_line.py write_people makes it: u along the way from its middle, v to its own side.
struct Platform {
    glm::vec2 mid, d; float m;
    glm::vec2 at(float u, float v) const { return mid + d * u + glm::vec2(d.y, -d.x) * (v * m); }
    glm::vec2 back(glm::vec2 p) const { return { glm::dot(p - mid, d), glm::dot(p - mid, glm::vec2(d.y, -d.x)) * m }; }
    float look(float u, float v) const { const glm::vec2 q = d * u + glm::vec2(d.y, -d.x) * (v * m); return std::atan2(q.x, -q.y); }
};
const Platform kPlat[2] = { { { -kCar, 0 }, { 1, 0 }, 1.0f }, { { kCar, 120 }, { -1, 0 }, -1.0f } };
std::string site(int k, int riders) {
    const Platform& P = kPlat[k]; std::string s; char b[160];
    const float y = kRail + tr::kFloor;
    const float N[] = { -16.2f, -12.6f, -9.0f, -5.0f, -2.0f, 1.0f, 4.6f, 8.0f, 11.0f, 15.6f };
    for (int i = 0; i < 10; ++i) { const auto p = P.at(N[i], 3.2f); std::snprintf(b, sizeof b, "node n%d %.2f %.2f %.2f\n", i, p.x, y, p.y); s += b; }
    for (int i = 0; i < 9; ++i) { std::snprintf(b, sizeof b, "link n%d n%d\n", i, i + 1); s += b; }
    { const auto p = P.at(17.0f, 4.5f), q = P.at(17.0f, 6.3f); std::snprintf(b, sizeof b, "node lift %.2f %.2f %.2f\nnode in %.2f %.2f %.2f\nlink n9 lift\nlink lift in\n", p.x, y, p.y, q.x, y, q.y); s += b; }
    { const auto p = P.at(17.98f, 6.7f); std::snprintf(b, sizeof b, "spot porch0 %.2f %.2f %.2f %.2f\n", p.x, y, p.y, P.look(-1, -.3f)); s += b; }
    for (int c = -1; c <= 1; ++c) for (const float e : { -3.1f, 3.1f }) for (const float w : { -.95f, .95f }) {
        const auto p = P.at(float(c) * kCar + e + w, 2.75f); std::snprintf(b, sizeof b, "spot trainside %.2f %.2f %.2f %.2f\n", p.x, y, p.y, P.look(0, -1)); s += b;
    }
    for (const float q : { -9.0f, 1.0f, 11.0f }) for (const float e : { -.75f, .75f }) {
        const auto p = P.at(q + e, 4.80f); std::snprintf(b, sizeof b, "seat bench %.2f %.2f %.2f %.2f\n", p.x, y + .5f, p.y, P.look(0, -1)); s += b;
    }
    std::snprintf(b, sizeof b, "station %d\nriders %d\n", k, riders); s += b;
    return s;
}
void begin(World& w, std::shared_ptr<sector_logic::Program>& P, const std::shared_ptr<glm::vec3>& off, int riders) {
    P = std::make_shared<sector_logic::Program>(); std::string err;
    REQUIRE(sector_logic::parse(kLine, *P, &err));
    w.configure_town({}, {}, kTownSlots); w.set_hikers(false);
    w.set_ground([](float, float) { return 0.0f; }, [](float, float) { return true; });
    for (int k = 0; k < 2; ++k) REQUIRE(w.add_site_text(site(k, riders), glm::vec3(0.0f)));
    w.set_train(line_of(P, off));
    w.populate(77u, 0);
}
}  // namespace

TEST_CASE("Every seat of a train has a way in and a way out through a doorway", "[npc][train]") {
    float longest_in = 0.0f, longest_out = 0.0f;
    for (int k = 0; k < tr::kSeats; ++k) for (const int side : { 1, -1 }) for (int d = 0; d < 2; ++d) for (int w = 0; w < 3; ++w) {
        INFO("seat " << k << ", side " << side << ", door " << d << ", way " << w);
        if (w == 2 && d != tr::near_door(k)) continue;      // (out by the nearest)
        const glm::vec3 from(float(side) * 2.75f, tr::kFloor, tr::door_z(d) + (w ? .95f : -.95f));
        const tr::Ride r = w == 2 ? tr::way_out(k, d, side) : tr::way_in(k, d, side, from);
        (w == 2 ? longest_out : longest_in) = std::max(w == 2 ? longest_out : longest_in, r.trip.total());
        glm::vec3 last = r.trip.at(0).pos;
        for (float t = 0; t <= r.trip.total(); t += .05f) {
            const Passenger q = r.trip.at(t); const glm::vec3 p = q.pos;
            INFO("at " << t << " s of " << r.trip.total() << ": " << p.x << " " << p.z);
            CHECK(glm::distance(p, last) < .09f); last = p;
            CHECK(p.y == Catch::Approx(tr::kFloor).margin(.001f));
            // through the car's side and the platform's wall of glass only in the opening; nobody through a bench (its front 26 cm before a cushion's middle)
            for (const float wall : { tr::kSide, tr::kWall }) if (std::abs(std::abs(p.x) - wall) < .12f) CHECK(std::abs(p.z - tr::door_z(d)) < .42f);
            if (q.progress >= 1 && q.seat_lift <= 0 && std::abs(p.x) < 1.2f && std::abs(std::abs(p.z) - tr::kDoor) > .62f) CHECK(std::abs(p.x) < .60f);
            if (p.x * float(side) < -1.0f) CHECK((q.seat_lift > 0.0f || q.progress < 1.0f || std::abs(p.x) < 1.0f));
        }
        const Passenger end = r.trip.at(w == 2 ? 0.0f : r.trip.total());
        CHECK(end.seat_lift > .4f); CHECK(std::abs(end.pos.x) == Catch::Approx(tr::kSeatX));
        CHECK(r.door > 0.0f); CHECK(r.clear > r.door); CHECK(r.clear < r.trip.total());
    }
    INFO("in at most " << longest_in << " s, out " << longest_out);
    CHECK(longest_in < 15.5f); CHECK(longest_out < 12.0f);
    // no two seats in one place, and a full car gives none
    for (int a = 0; a < tr::kSeats; ++a) for (int b = 0; b < a; ++b) CHECK(glm::distance(tr::seated(a).pos, tr::seated(b).pos) > .5f);
    uint32_t taken = 0; int got = 0;
    for (int k; (k = tr::pick_seat(taken, 7u, tr::Car::Head, 0)) >= 0; ++got) { REQUIRE_FALSE(taken >> k & 1u); taken |= 1u << k; REQUIRE(got < 24); }
    CHECK(got == 20);
}

TEST_CASE("People wait on a platform, get on a train, ride and get off at the next one", "[npc][train]") {
    World w; std::shared_ptr<sector_logic::Program> P; const auto off = std::make_shared<glm::vec3>(0.0f);
    begin(w, P, off, 14);
    const tr::Line L = line_of(P, off);
    // where somebody is in a train: which car, in its own metres
    const auto car_of = [&](glm::vec3 p, double t, glm::vec3& in) {
        for (int k = 0; k < 2; ++k) for (int c = 0; c < 3; ++c) {
            in = tr::to_car(L.car(k, c, t), p);
            if (std::abs(in.x) < 1.25f && std::abs(in.z) < 5.7f && in.y > .3f && in.y < 2.5f) return k * 3 + c;
        }
        return -1;
    };
    struct Seen { int car = -1; glm::vec3 in{0}; bool hidden = true; glm::vec3 pos{0}; int how = 0; };      // (how: a place means the feet, or the seat)
    std::vector<Seen> last;
    int on = 0, offs = 0, most_wait = 0, most_ride = 0, slid = 0, through = 0, jumps = 0, born = 0, on_rails = 0, drift = 0; double t = 5.0;
    const float dt = 1.0f / 30.0f;
    for (int i = 0; i < 30 * 900; ++i, t += double(dt)) {
        const glm::vec3 eye = i < 30 * 600 ? glm::vec3(-11.6f, 7.5f, -30.0f) : glm::vec3(11.6f, 7.5f, 150.0f);
        w.set_time_of_day(13.0f); w.set_eyes({ eye }); w.train_clock(t); w.update(dt);
        std::vector<View> v; w.views(v); last.resize(v.size());
        int wait = 0, ride = 0;
        for (size_t k = 0; k < v.size(); ++k) {
            Seen now; now.hidden = v[k].hidden; now.pos = v[k].pos; now.how = int(v[k].act) * 8 + int(v[k].pose == Pose::Sit);
            if (!now.hidden) {
                now.car = car_of(v[k].pos, t, now.in);
                (now.car >= 0 ? ride : wait)++;
                const Seen& was = last[k];
                const Platform& Q = kPlat[v[k].pos.z > 60.0f]; const glm::vec2 uv = Q.back({ v[k].pos.x, v[k].pos.z });
                if (now.car < 0 && uv.y < 1.25f) ++on_rails;
                if (now.car >= 0 && v[k].pose == Pose::Sit && v[k].style == kStyleRider) {
                    float d = 1e9f; for (int q = 0; q < tr::kSeats; ++q) { const auto s = tr::seated(q); d = std::min(d, glm::distance(now.in, s.pos + glm::vec3(0, s.seat_lift, 0))); }
                    if (d > .03f) ++drift;
                }
                if (!was.hidden) {
                    if (now.car >= 0 && now.car == was.car && now.how == was.how && glm::distance(now.in, was.in) > .12f) { ++slid; UNSCOPED_INFO("person " << k << " slid " << glm::distance(now.in, was.in) << " m in car " << now.car << " at " << t); }
                    if ((now.car >= 0) != (was.car >= 0)) {
                        const int c = now.car >= 0 ? now.car : was.car; const auto s = L.stand(c / 3, t);
                        (now.car >= 0 ? on : offs)++;
                        if (s.doors < .95f || s.since < 0) { ++through; UNSCOPED_INFO("person " << k << " through a door " << s.doors << " open at " << t); }
                    }
                    // (not in the lift's cabin: two who meet in it are put apart at once, behind its door)
                    if (now.car < 0 && was.car < 0) { const float step = glm::distance(now.pos, was.pos); if (now.how == was.how && step > .20f && uv.y < 5.6f) { ++jumps; UNSCOPED_INFO("person " << k << " jumped " << step << " m at " << t); } }
                } else if (now.car < 0 && i > 60) {      // (who appears on the platform before one's eyes comes out of the lift)
                    const bool lift = uv.y > 5.6f && uv.x > 15.0f; if (!lift && glm::distance(eye, now.pos) < 80.0f) { ++born; UNSCOPED_INFO("person " << k << " appeared at " << uv.x << " " << uv.y << " at " << t); }
                }
            }
            last[k] = now;
        }
        if (i > 300) { most_wait = std::max(most_wait, wait); most_ride = std::max(most_ride, ride); }
    }
    REQUIRE(w.sane());
    INFO(on << " got on, " << offs << " off; at most " << most_wait << " on the platform and " << most_ride << " in the trains");
    CHECK(on >= 12); CHECK(offs >= 12); CHECK(most_wait >= 4); CHECK(most_wait <= 28); CHECK(most_ride >= 6);
    CHECK(slid == 0); CHECK(through == 0); CHECK(jumps == 0); CHECK(born <= 14); CHECK(on_rails == 0); CHECK(drift == 0);
}

TEST_CASE("The player walks through a whole train and leaves it only by an open door", "[npc][train]") {
    std::vector<collision::AABB> b;
    const auto train = [&](float left, float right) { b.clear(); for (int c = 0; c < 3; ++c) train_cabin::car(b, c == 0 ? tr::Car::Head : c == 2 ? tr::Car::Tail : tr::Car::Middle, float(1 - c) * train_cabin::kCarLong, left, right); };
    // from `at` (the middle car's metres), looking `yaw`, so many seconds ahead
    const auto go = [&](glm::vec3 at, float yaw, float s, float* lowest = nullptr) {
        game::Player p; p.position = at; p.yaw = yaw; game::PlayerInput in; in.fwd = true;
        for (int i = 0; i < int(s * 120.0f); ++i) { game::update_player(p, in, b, 1.0f / 120.0f, b.size()); if (lowest) *lowest = std::min(*lowest, p.position.y - .9f); }
        return p.position;
    };
    const float y = tr::kFloor + .92f, pi = 3.14159265f; float low = 9.0f;
    train(0.0f, 0.0f);
    // to the cab at the front, and from there to the one at the back: on the floor all the way
    glm::vec3 p = go({ 0, y, 0 }, 0.0f, 8.0f, &low);
    CHECK(p.z < -(train_cabin::kCarLong + 3.4f)); CHECK(p.z > -(train_cabin::kCarLong + 4.0f));
    p = go(p, pi, 14.0f, &low);
    CHECK(p.z > train_cabin::kCarLong + 3.4f); CHECK(p.z < train_cabin::kCarLong + 4.0f); CHECK(low > tr::kFloor - .02f); CHECK(std::abs(p.x) < .3f);
    // against shut doors, windows and benches he stops
    for (const float z : { -tr::kDoor, 0.0f, tr::kDoor }) for (const float yaw : { .5f * pi, -.5f * pi }) CHECK(std::abs(go({ 0, y, z }, yaw, 3.0f).x) < .92f);
    // where they are open he gets off, on that side only
    train(1.0f, 0.0f); low = 9.0f;
    CHECK(go({ 0, y, tr::kDoor }, -.5f * pi, 1.2f, &low).x < -3.0f); CHECK(low > tr::kFloor - .02f); CHECK(go({ 0, y, tr::kDoor }, .5f * pi, 2.0f).x < .92f); CHECK(go({ 0, y, 0 }, -.5f * pi, 2.0f).x > -.5f);
}

TEST_CASE("Nobody gets on or off before the doors, and the ground's coordinates may change under the train", "[npc][train]") {
    World w; std::shared_ptr<sector_logic::Program> P; const auto off = std::make_shared<glm::vec3>(0.0f);
    begin(w, P, off, 14);
    double t = 5.0;
    const auto run = [&](int n) { for (int i = 0; i < n; ++i) { t += .1; w.set_time_of_day(13.0f); w.set_eyes({ *off + glm::vec3(-11.6f, 7.5f, -30.0f) }); w.train_clock(t); w.update(.1f); } };
    run(1500);
    std::vector<View> a, b; w.views(a);
    const glm::vec3 d(40960.0f, 0.0f, -8192.0f);
    *off += d; REQUIRE(w.shift(d)); w.views(b);
    REQUIRE(a.size() == b.size()); int there = 0;
    for (size_t i = 0; i < a.size(); ++i) if (!a[i].hidden) { ++there; CHECK(glm::distance(a[i].pos + d, b[i].pos) < .05f); }
    CHECK(there > 8);
    run(600); REQUIRE(w.sane());
    // what it costs
    const auto t0 = std::chrono::steady_clock::now(); run(600);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 600.0;
    INFO("a step " << ms << " ms"); CHECK(ms < 1.0);
}
