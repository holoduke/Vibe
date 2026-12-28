// What a road feels like (engine/road_ride.h): as uneven as real ones are measured to be, and a car on it bounces with its wheels down.
#include <catch2/catch_test_macros.hpp>

#include "engine/cage_car.h"
#include "engine/car_damage.h"
#include "engine/road_ride.h"

#include <cmath>
#include <vector>

using namespace vibe;

namespace {
struct Flat : cage_car::World {
    void collide(const cage_car::Car&, std::vector<cage_car::Contact>&) override {}
    bool ray(glm::vec3 from, glm::vec3 dir, float len, float& t, glm::vec3& n) override {
        if (dir.y >= -1e-4f || from.y < 0.0f) return false;
        t = from.y / -dir.y; n = glm::vec3(0, 1, 0);
        return t <= len;
    }
};
cage_car::Params car_of(float hz, float damping, float up, float down) {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= 10; ++i) for (int j = 0; j <= 6; ++j) for (int k = 0; k <= 22; ++k)
        if (i == 0 || i == 10 || j == 0 || j == 6 || k == 0 || k == 22) pts.push_back({ -0.9f + 0.18f * float(i), 0.2f + 0.2333f * float(j), -2.2f + 0.2f * float(k) });
    const car_damage::Cage cage = car_damage::build_cage(pts.data(), pts.size(), { -0.9f, 0.2f, -2.2f }, { 0.9f, 1.6f, 2.2f });
    cage_car::Params p;
    p.nodes = cage.rest;
    for (const auto& b : cage.beams) p.beams.push_back({ b.a, b.b });
    p.chassis_k = 2.0e7f;
    auto& d = p.d;
    d.mass = 1500.0f; d.gravity = 14.2f; d.com_height = 0.52f; d.front_weight = 0.52f;
    d.wheel_pos[0] = { -0.8f, 0.35f, -1.4f }; d.wheel_pos[1] = { 0.8f, 0.35f, -1.4f }; d.wheel_pos[2] = { -0.8f, 0.35f, 1.4f }; d.wheel_pos[3] = { 0.8f, 0.35f, 1.4f };
    d.wheel_radius = 0.35f; d.suspension_rest = 0.30f; d.suspension_travel_up = up; d.suspension_travel_down = down;
    d.suspension_hz = hz; d.suspension_damping = damping; d.antiroll = 5500.0f;
    d.engine_torque = 400.0f; d.engine_max_rpm = 6500.0f; d.final_drive = 3.9f; d.bump_stop = 1.0f;
    return p;
}
struct Ride { float bounce = 0.0f, most = 0.0f, down = 0.0f, travel = 0.0f, gap = 0.0f; };      // (gap: how far a tyre is ever shown over or in the road, m)
// Rolling 8 s at `speed` (m/s) from `at` on a road of `rough`: the body's up and down (m/s2, root of the mean square), the share of the time the wheels are down.
Ride ride(const cage_car::Params& p, float speed, float rough, glm::vec3 at) {
    Flat road; cage_car::Car car;
    car.init(p, glm::translate(glm::mat4(1.0f), at));
    PhysicsWorld::WheelFit fit[4]{}; for (auto& f : fit) { f.rough = rough; f.rolling = true; }
    const float grip[4] = { 1, 1, 1, 1 }, drag[4]{};
    car.set_surface(grip, drag, fit);
    const float dt = 1.0f / 120.0f;
    for (int i = 0; i < 120; ++i) car.step(dt, road);
    car.start_motion({ 0.0f, 0.0f, -speed }, 0.0f);
    Ride r; float was = car.velocity().y, lo = 9.0f, hi = 0.0f; double sum = 0.0; int n = 0, down = 0;
    for (int i = 0; i < 960; ++i) {
        car.set_surface(grip, drag, fit);
        car.step(dt, road);
        if (i < 120) { was = car.velocity().y; continue; }
        const float a = (car.velocity().y - was) / dt; was = car.velocity().y;
        sum += double(a) * double(a); r.most = std::max(r.most, std::abs(a)); ++n;
        PhysicsWorld::VehicleState shown; car.read_motion(shown);
        for (int w = 0; w < 4; ++w) if (car.wheel(w).contact) r.gap = std::max(r.gap, std::abs(shown.wheel[w][3].y - p.d.wheel_radius));
        for (int w = 0; w < 4; ++w) { down += car.wheel(w).contact ? 1 : 0; lo = std::min(lo, car.wheel(w).len); hi = std::max(hi, car.wheel(w).len); }
    }
    r.bounce = float(std::sqrt(sum / n)); r.down = float(down) / float(4 * n); r.travel = hi - lo;
    return r;
}
}  // namespace

TEST_CASE("road ride: as uneven as a road in fair use, smooth, and its slope is its slope", "[ride]") {
    double sum = 0.0; float most = 0.0f, wrong = 0.0f; int n = 0;
    for (float x = -9000.0f; x < -7000.0f; x += 0.37f) {
        const float z = 1300.0f + 0.3f * x; const auto p = road_ride::at(x, z);
        sum += double(p.h) * double(p.h); most = std::max(most, std::abs(p.h)); ++n;
        const float e = 0.01f;
        const float sx = (road_ride::at(x - 100.0f + 9000.0f + e, z).h - road_ride::at(x - 100.0f + 9000.0f - e, z).h) / (2.0f * e);
        wrong = std::max(wrong, std::abs(sx - road_ride::at(x - 100.0f + 9000.0f, z).slope.x));
    }
    const double rms = std::sqrt(sum / n);
    INFO("rms " << rms * 1000.0 << " mm, most " << most * 1000.0f << " mm, slope off by " << wrong);
    CHECK(rms > 0.007); CHECK(rms < 0.014);      // (ISO 8608: class B 5 mm, class C 9 mm over waves of 1 to 40 m)
    CHECK(most < 0.045f); CHECK(wrong < 0.004f);
    CHECK(road_ride::share(0.0f) == 0.0f); CHECK(road_ride::share(25.0f) == 1.0f); CHECK(road_ride::share(52.0f) == 0.5f);
    float lo = 9.0f, hi = 0.0f; int rough = 0, all = 0;
    for (float x = -4000.0f; x < 4000.0f; x += 5.0f) { const float k = road_ride::strength(x, 0.4f * x); lo = std::min(lo, k); hi = std::max(hi, k); rough += k > 1.2f; ++all; }
    INFO("strength " << lo << " .. " << hi << ", rough stretches " << 100 * rough / all << " %");
    CHECK(lo > 0.55f); CHECK(hi < 1.75f); CHECK(rough > all / 20); CHECK(rough < all / 3);
}

TEST_CASE("road ride: a car bounces on it at any speed and keeps its wheels on the road", "[ride][cage_car]") {
    struct Kind { const char* name; float hz, damping, up, down; };
    for (const Kind k : { Kind{ "saloon", 1.70f, 0.58f, 0.105f, 0.105f }, Kind{ "sports car", 3.12f, 0.69f, 0.065f, 0.072f }, Kind{ "off-roader", 1.47f, 0.53f, 0.16f, 0.105f } }) {
        const auto p = car_of(k.hz, k.damping, k.up, k.down);
        const Ride still = ride(p, 25.0f, 0.0f, { 0, 0, 0 });
        CHECK(still.most < 0.5f);
        for (const float speed : { 10.0f, 25.0f, 38.0f, 60.0f }) {
            const Ride r = ride(p, speed, 1.0f, { 120.0f, 0.0f, -40.0f });
            INFO(k.name << " at " << speed * 3.6f << " km/h: up and down " << r.bounce << " m/s2 (most " << r.most << "), springs " << r.travel * 1000.0f << " mm, wheels down " << 100.0f * r.down << " %");
            INFO("a tyre is shown " << r.gap * 1000.0f << " mm off the road at most");
            CHECK(r.gap < 0.02f);
            CHECK(r.down > 0.995f); CHECK(r.bounce > 0.20f); CHECK(r.bounce < 2.6f); CHECK(r.most < 12.0f);
        }
    }
}
