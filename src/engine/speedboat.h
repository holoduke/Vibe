#pragma once
// THE SPEEDBOATS (2026-12-22; the owner: "add a few speedboats that we can use"): how one floats, planes, turns and
// comes to rest. Three lie at Port Shoreside's middle pontoon, two at Gannet Rock's piers, one at the river jetty (kBerth); the engine side - boarding, controls, camera,
// spray, sound, the network - is vk_engine/vehicles/speedboat.cpp, the model tools/harbor/make_speedboat.py.
// The boat's frame: x right, y up, -z ahead, the origin on the waterline at rest. SI units throughout; the game's own
// stronger gravity (made for jumps) is taken off. Tests: tests/test_speedboat.cpp.
#include "engine/physics_world.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace vibe::speedboat {
using glm::vec2; using glm::vec3; using glm::mat4;

constexpr int   kCount   = 6;
constexpr int   kHulls   = 5;            // as many are kept dry / stir the water at once (the scene block's and the solver's room; the berths lie kilometres apart)
constexpr float kDrawn   = 1100.f;
constexpr float kMass    = 1450.0f;
constexpr float kDraft   = 0.42f;            // the hull's depth in the water at rest
constexpr float kLength  = 6.9f, kBeam = 2.36f;
constexpr float kPush    = 7.2f;             // m/s2, flat out from a standstill
constexpr float kSwing   = 0.50f;            // rad: the outboards' greatest angle
// The two mounting pins and shaft centres in tools/harbor/make_speedboat.py.
constexpr vec3 pin(int side) { return {side ? .31f : -.31f, .42f, 3.60f}; }
constexpr vec3 hub(int side) { return {side ? .31f : -.31f, -.50f, 4.025f}; }
constexpr float kBladeRadius = .165f;
constexpr float kShaftRpm = 5800.f / 1.85f; // engine redline and lower unit reduction
inline mat4 motor_pose(int side, float steer) {
    const vec3 p=pin(side);
    return glm::translate(glm::rotate(glm::translate(mat4(1.f),p),steer,vec3(0,1,0)),-p);
}
inline mat4 prop_pose(int side, const mat4& motor, float phase) {
    const vec3 p=hub(side);
    return glm::translate(glm::rotate(glm::translate(motor,p),side ? -phase : phase,vec3(0,0,1)),-p);
}
inline float advance_shaft(float phase, float shaft_rpm, float dt) {
    constexpr float tau=6.28318530718f;
    return std::remainder(phase+shaft_rpm*(tau/60.f)*dt,tau);
}
constexpr vec3  kHelm    { 0.36f, 0.72f, 0.30f };    // the driver's hips (the cushion's top 13 cm under them)
constexpr vec3  kWheel   { 0.36f, 1.12f, -0.17f };   // the steering wheel's hub
constexpr float kWheelTilt = 0.62f;                  // rad: how far its axis leans up from level
constexpr float kReach   = 3.0f;             // boarded from this near her side (seen from above), up to a jetty's height over her
// How far somebody stands from a boat (seen from above, from the line of her keel); far off when too high over her or under her.
inline float beside(const glm::mat4& body, glm::vec3 p) {
    const glm::vec3 d = p - glm::vec3(body[3]);
    if (d.y > 6.4f || d.y < -2.5f) return 1e6f;
    const float along = std::clamp(glm::dot(d, glm::vec3(body[2])), -2.6f, 2.6f);
    const glm::vec3 r = d - glm::vec3(body[2]) * along;
    return std::sqrt(r.x * r.x + r.z * r.z);
}

// The berths, from the origin of the package they lie in (east, south), and the way the bows point (the game's yaw).
constexpr vec3  kPlace { 2200.0f, 24.08f, 4470.0f };          // (levels/city/places/harbor/harbor.places `at`)
constexpr vec3  kGannet{ 3500.0f, 22.20f,  830.0f };          // (levels/city/places/gannet/gannet.places `at`)
constexpr vec3  kRiver { 1420.0f, 21.55f, -3066.0f };         // (levels/city/places/river_jetty/jetty.places `at`)
struct Berth {
    vec3 port; float x, z, yaw;
    constexpr vec3 at() const { return { port.x + x, 0.0f, port.z + z }; }      // (its height is the water's)
};
constexpr Berth kBerth[kCount] = { { kPlace, 59.1f, 30.75f, 0.0f }, { kPlace, 63.3f, 30.75f, 0.0f }, { kPlace, 67.5f, 30.75f, 0.0f },
                                   { kGannet, -70.0f, -12.55f, -1.57079633f }, { kGannet, -73.0f, 12.55f, -1.57079633f },      // (inside the two piers, bows to the channel)
                                   { kRiver, 14.0f, -2.75f, 1.57079633f } };      // (along the jetty's north side, bows to the sea)

struct Sea { float y; vec2 current; float bed; };             // the surface there, the water's own motion, the ground under it
struct Controls { float throttle = 0.0f, steer = 0.0f; };     // -1 (astern) .. 1, -1 (left) .. 1

// Along its own length: the push left at speed u (falls to nothing at the top) and the water's drag. ~25 m/s flat out.
inline float drag(float u) { return 0.075f * u + 0.0089f * u * std::abs(u); }
inline float planing(float u) { const float t = std::clamp((u - 4.5f) / 9.0f, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

struct Boat {
    mat4 body{ 1.0f }, previous{ 1.0f };
    vec3 v{ 0.0f }, w{ 0.0f };
    vec3 berth{ 0.0f }; float berth_yaw = 0.0f;
    uint32_t id = 0;
    PhysicsWorld::BodyHandle handle = 0;
    Controls in;                                  // what is asked for
    float push = 0.0f, swing = 0.0f;              // what the engines and the steering do now (eased)
    float rpm = 0.0f;                             // 0..1 engine speed for sound, shafts and thrust
    float slam = 0.0f;                            // m/s: the hardest blow of the hull on the water since it was read
    float wet = 1.0f;                             // how much of the hull is in the water, 1 at rest
    float immersion[2]{1.f,1.f};                 // fraction of each propeller disc in water
    Sea at_prop[2]{};
    bool props_sampled=false;
    float over = 0.0f;                            // s it has lain on its side or its back
    bool  moored = true, aground = false;
    std::array<Sea, 8> sea{};
    int   tick = 0;

    static std::array<PhysicsWorld::StaticBox, 3> boxes() {
        return { { { { 0.0f, 0.18f, 0.55f }, { 1.12f, 0.50f, 2.75f } },       // the hull
                   { { 0.0f, 0.34f, -2.75f }, { 0.66f, 0.36f, 0.60f } },      // the bow
                   { { 0.0f, 0.95f, -0.62f }, { 0.86f, 0.30f, 0.22f } } } };   // the console and its screen
    }
    // The volume-weighted middle of the boxes: the compound's centre of mass.
    static vec3 centre() {
        vec3 c(0.0f); float t = 0.0f;
        for (const auto& b : boxes()) { const float m = b.half_extents.x * b.half_extents.y * b.half_extents.z; c += b.center * m; t += m; }
        return c / t;
    }
    vec3 point(vec3 p) const { return vec3(body * glm::vec4(p, 1.0f)); }
    vec3 ahead() const { return -vec3(body[2]); }
    float speed() const { return glm::dot(v, ahead()); }
    // The local +z shaft axis points aft. The hull feels the opposite of the jet.
    vec3 shaft_axis() const {
        return vec3(body[2])*std::cos(swing) + vec3(body[0])*std::sin(swing);
    }
    vec3 prop_centre(int side) const {
        return point({pin(side).x,hub(side).y,pin(side).z}) + shaft_axis()*(hub(side).z-pin(side).z);
    }
    bool engaged() const { return !moored && std::abs(push) > .01f; }
    float shaft_rpm() const {
        return engaged() ? kShaftRpm*rpm*std::clamp(push/.12f,-1.f,1.f) : 0.f;
    }
    float loaded_rpm() const {
        return std::min(1.f,.10f+.62f*std::abs(push)+.28f*std::abs(speed())/25.f);
    }
    float thrust(int side) const {
        // Until the engine spools up, propeller thrust rises with shaft speed squared.
        const float fraction=std::min(1.f,std::abs(shaft_rpm())/(kShaftRpm*loaded_rpm()));
        return push*immersion[side]*fraction*fraction;
    }
    template <class Sample>
    void sample_props(Sample&& sample, bool fresh) {
        if (!engaged()) { props_sampled=false; return; }
        for (int j=0;j<2;++j) {
            const vec3 p=prop_centre(j);
            if (fresh || !props_sampled) at_prop[j]=sample(p.x,p.z);
            const auto& s=at_prop[j];
            const float top=glm::smoothstep(-kBladeRadius,kBladeRadius,s.y-p.y);
            const float bottom=glm::smoothstep(-kBladeRadius,kBladeRadius,s.bed-p.y);
            immersion[j]=std::max(0.f,top-bottom);
        }
        props_sampled=true;
    }
    // Boats use only bit 0 (piloted) of the aircraft flags. In the remaining
    // bits send 15 steering positions and neutral, five ahead and two astern.
    uint8_t drive_flags() const {
        const int steer=8+int(std::lround(7.f*std::clamp(swing/kSwing,-1.f,1.f)));
        const int gear=!engaged() ? 0 : push<0.f ? (push<-.33f ? 7 : 6)
                         : std::clamp(int(std::lround(push*5.f)),1,5);
        return uint8_t((steer<<4)|(gear<<1));
    }
    void read_drive(uint8_t flags) {
        const int steer=flags>>4, gear=(flags>>1)&7;
        swing=steer ? float(steer-8)*(kSwing/7.f) : 0.f;
        // Earlier senders only supplied revs, including in neutral.
        push=!steer ? std::max(0.f,rpm-.1f) : gear==7 ? -.45f : gear==6 ? -.225f : float(gear)*.2f;
        if (moored) push=0.f;
    }

    void place(vec3 at, float yaw) {
        body = glm::translate(mat4(1.0f), at) * glm::mat4_cast(glm::angleAxis(-yaw, vec3(0, 1, 0)));
        previous = body; v = w = vec3(0.0f);
    }
    void go_home(float level) { place(vec3(berth.x, level, berth.z), berth_yaw); moored = true; in = {}; push = swing = rpm = 0.0f; props_sampled=false; }
    // Unoccupied, secured boats need collision only on the approach.
    // Boats under way and network replicas keep their original reach.
    bool in_range(float metres, bool driven, bool remote) const {
        const float reach=moored && !remote ? 140.f : 420.f;
        return driven || metres <= reach + (id ? 60.f : 0.f);
    }
    bool spawn(PhysicsWorld& world) {
        if (id) return true;
        tick=0;
        const auto b = boxes();
        id = world.add_debris_compound(b.data(), b.size(), vec3(body[3]), glm::quat_cast(body), kMass, v, w);
        handle = id ? world.handle_of(id) : 0;
        if (!handle) { id = 0; return false; }
        return true;
    }
    void release(PhysicsWorld& world) { if (id) world.remove_body(id); id = 0; handle = 0; }

    // One physics tick. `sample(x, z)` -> Sea; `blocked`: a solid thing that moves by itself (a ship under way).
    template <class Sample>
    void step(PhysicsWorld& world, float dt, Sample&& sample, float distance = 0.f) {
        if (!handle || !world.body_motion_h(handle, v, w)) return;
        previous = body;
        world.get_body_world_matrix_h(handle, body);
        const vec3 c = centre(), com = point(c), fwd = ahead(), right = vec3(body[0]), up = vec3(body[1]);
        auto vel = [&](vec3 at) { return v + glm::cross(w, at - com); };
        auto accel = [&](vec3 a, vec3 at) { world.apply_impulse_at_h(handle, a * (kMass * dt), at); };
        accel(vec3(0.0f, world.gravity() - 9.81f, 0.0f), com);
        const float u = speed();
        // the controls: the engines take half a second, the wheel a third to follow
        const float want = std::clamp(in.throttle, -0.45f, 1.0f);
        push += std::clamp(want - push, -2.2f * dt, 1.7f * dt);
        swing += std::clamp(std::clamp(in.steer, -1.0f, 1.0f) * kSwing * (1.0f - 0.45f * planing(std::abs(u))) - swing, -1.7f * dt, 1.7f * dt);

        // THE WATER on eight columns of the hull: pressure, the hull's own damping, the drag across it (which makes it carve)
        constexpr float along[4] = { -2.45f, -0.80f, 0.80f, 2.45f };
        // Keep fast hulls at 60 Hz. A moored boat outside boarding range
        // samples the bottom, current and wave together at 15 Hz.
        const bool fresh = tick % (moored && distance>65.f && std::abs(u)<2.f ? 8 : 2) == 0;
        tick=(tick+1)%120;
        const float lift = 0.42f * planing(u);                       // (the share of the weight the planing bottom carries)
        float all = 0.0f, stern = 0.0f; aground = false;
        for (int i = 0; i < 8; ++i) {
            const int row = i / 2;
            const vec3 p = point({ (i & 1 ? 1.0f : -1.0f) * (row == 0 ? 0.62f : 0.92f), 0.0f, c.z + along[row] });
            if (fresh) sea[size_t(i)] = sample(p.x, p.z);
            const Sea& s = sea[size_t(i)];
            const float deep = std::clamp(1.0f + (s.y - p.y) / kDraft, 0.0f, 2.6f);
            const vec3 pv = vel(p), rel = vec3(s.current.x, 0.0f, s.current.y) - pv;
            all += deep / 8.0f; if (row == 3) stern += deep / 2.0f;
            const float in_water = std::min(deep, 1.0f);
            if (deep > 0.05f && pv.y < -1.6f && deep < 1.4f) slam = std::max(slam, -pv.y);
            vec3 a(0.0f, 9.81f * deep, 0.0f);
            a.y += in_water * rel.y * (2.6f + 0.55f * std::abs(rel.y));
            const float side = glm::dot(rel, right);
            accel(a / 8.0f, p);
            // (the push across it acts at the height of its weight: lower down it would tip the boat out of every turn)
            accel(right * (in_water * side * (1.5f + 0.42f * std::abs(side)) / 8.0f), vec3(p.x, com.y, p.z));
            // the ground: a hull that touches is carried by it and scrapes to a stop
            const vec3 keel = p - up * kDraft;
            if (s.bed > keel.y) {
                aground = true;
                const vec3 kv = vel(keel);
                accel(vec3(0.0f, std::clamp(70.0f * (s.bed - keel.y) - 7.0f * kv.y, 0.0f, 60.0f), 0.0f) / 8.0f * 2.0f, keel);
                accel(-vec3(kv.x, 0.0f, kv.z) * (4.5f / 8.0f), keel);
            }
        }
        wet = all;
        const float grip = std::min(all * 1.6f, 1.0f), bite = std::clamp(stern * 1.6f, 0.0f, 1.0f);
        accel(vec3(0.0f, 9.81f * lift * grip, 0.0f), point({ 0.0f, 0.0f, c.z + 0.12f }));       // (a touch aft of the middle: the bow comes down again on the plane)
        accel(-fwd * drag(u) * grip, com);
        // THE ENGINES: they push where they point; coasting, the legs still steer a little
        const vec3 flat_right = glm::normalize(vec3(right.x, 0.0f, right.z) + vec3(1e-5f, 0.0f, 0.0f));
        sample_props(sample,fresh);
        const float load=engaged() ? .5f*(immersion[0]+immersion[1]) : bite;
        const float rev=std::min(1.f,loaded_rpm()+.25f*(1.f-load)*std::abs(push));
        rpm += (rev - rpm) * std::min(1.0f, dt * 6.0f);
        if (engaged()) {
            const vec3 axis=shaft_axis();
            for (int j=0;j<2;++j) {
                const vec3 p=prop_centre(j);
                // Keep the effective trim lever of the planing hull.
                accel(-axis*(.5f*kPush*thrust(j)),vec3(p.x,com.y-.34f,p.z));
            }
        }
        const vec3 legs=point({0,0,pin(0).z});
        accel(-right * (std::sin(swing) * bite * std::clamp(0.030f * u * std::abs(u), -5.0f, 5.0f)), vec3(legs.x, com.y, legs.z));
        // it leans INTO a turn, as a planing vee does, and its flat bottom stops it rolling and turning on
        const float turn = -w.y * std::clamp(u, 0.0f, 25.0f);                  // (> 0: turning right)
        const float heel = std::clamp(0.030f * turn, -0.42f, 0.42f);
        const float roll = std::asin(std::clamp(right.y, -1.0f, 1.0f));        // (> 0: the right side is up)
        const float rate = glm::dot(w, fwd);
        const float righting = grip * ((-heel - roll) * 7.0f + rate * 2.2f);   // rad/s2-ish, as a pair of forces 1 m either side
        accel(vec3(0.0f,  righting * 0.5f, 0.0f), com + flat_right);
        accel(vec3(0.0f, -righting * 0.5f, 0.0f), com - flat_right);
        const float yaw_drag = grip * w.y * 1.5f;
        accel( flat_right * -yaw_drag, com + fwd * 1.0f * -1.0f);
        accel( flat_right *  yaw_drag, com + fwd * 1.0f);
        // tied up: two lines hold it to its berth
        if (moored) {
            const vec3 off(berth.x - body[3].x, 0.0f, berth.z - body[3].z);
            accel(off * 2.2f - vec3(v.x, 0.0f, v.z) * 1.4f, com);
            const vec3 bow(std::sin(berth_yaw), 0.0f, -std::cos(berth_yaw));
            const float err = std::atan2(glm::cross(fwd, bow).y, glm::dot(fwd, bow));
            accel(flat_right * (-err * 1.6f), com + fwd); accel(flat_right * (err * 1.6f), com - fwd);
        }
        // on its back or its side: after three seconds it is set upright where it lies
        over = up.y < 0.25f ? over + dt : 0.0f;
        if (over > 3.0f) {
            over = 0.0f;
            const float yaw = std::atan2(fwd.x, -fwd.z);
            const vec3 at(com.x, sea[3].y + 0.3f, com.z);
            place(at, yaw);
            world.set_body_pose_h(handle, at, glm::quat_cast(body), true);
            world.set_body_motion_h(handle, vec3(0.0f), vec3(0.0f));
        }
    }
    // Kept out of an upright box that moves by itself (a ship under way, a crane's leg): x/z half sizes about `mid`.
    void keep_out(PhysicsWorld& world, float dt, vec3 mid, vec2 half, vec2 speed_of, vec2 along = vec2(1, 0)) {      // (along: the way its length lies)
        if (!handle) return;
        for (const vec3 q : { vec3(0, 0, -3.3f), vec3(-1.1f, 0, 0), vec3(1.1f, 0, 0), vec3(0, 0, 3.3f) }) {
            const vec3 p = point(q);
            const vec2 r(p.x - mid.x, p.z - mid.z), d(glm::dot(r, along), r.y * along.x - r.x * along.y), in_by = half - glm::abs(d);
            if (in_by.x <= 0.0f || in_by.y <= 0.0f) continue;
            const bool x = in_by.x < in_by.y;
            const vec2 m = x ? along * (d.x < 0 ? -1.f : 1.f) : vec2(-along.y, along.x) * (d.y < 0 ? -1.f : 1.f); const vec3 n(m.x, 0, m.y);
            const float closing = glm::dot(v - vec3(speed_of.x, 0, speed_of.y), n);
            world.apply_impulse_at_h(handle, n * (kMass * dt * std::max(0.0f, 60.0f * std::min(in_by.x, in_by.y) - 9.0f * closing)), vec3(p.x, point(centre()).y, p.z));
        }
    }
};

} // namespace vibe::speedboat
