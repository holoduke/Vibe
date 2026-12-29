// A car after the physics step: its drawn pose, the camera behind it and in the seat, the lens, the dials.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/sector_tunnel.h"
#include "engine/vk_engine/systems/film.h"
#include "engine/vk_engine/systems/tunnels.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_crash.h"

namespace vibe {
namespace {

float hash_f(float v) { return std::floor(v * 4.0f); }
}  // namespace

// Road movie owns a single car per shot. No contacts or velocity are carried
// over from the parked fleet or from the previous location.
template<class Car> static bool road_movie_pose(Car& J, float dt, int frame) {
    static showcase::RoadMovie movie;
    const int index = showcase::leg();
    const auto& leg = showcase::drives[index];
    const bool start = index != movie.legIndex;
    if (start) {
        std::vector<glm::vec4> route;
        const std::string spec(leg.route);
        if (!((spec == "hill" && hill_route(route)) || line_route(spec, route) || dirt_route(spec, route))
            || !movie.start(index, std::move(route), leg)) {
            log::warnf("[demo] cannot load route %s", leg.route);
            return false;
        }
        J.cam_init = false;
        J.door_hold = J.door[0] = J.door[1] = 0.f;
        J.st = {};
        log::infof("[demo] leg %d, %s, %s", index, J.dir.c_str(), leg.route);
    }
    const auto motion = movie.advance(dt);
    auto& pose = J.st;
    pose.active = true;
    pose.velocity = motion.velocity;
    pose.angular_velocity = {0, motion.yawRate, 0};
    const auto base = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.f), motion.position),
        motion.heading, glm::vec3(0,1,0)), motion.pitch, glm::vec3(1,0,0));
    // Lean the sprung body about its roll centre. Keep the wheels on the road.
    const glm::vec3 centre(0,J.tune.com_height,0);
    pose.body = glm::translate(glm::rotate(glm::translate(base, centre),
        movie.bank, glm::vec3(0,0,1)), -centre);
    pose.steer = std::clamp(-movie.steer*2.f, -1.f, 1.f);
    J.throttle_in = motion.throttle;
    pose.gear = std::clamp(1+int(movie.speed/8.f),1,6);
    pose.rpm = J.tune.engine_max_rpm * std::clamp(.22f+.78f*movie.speed/(8.f*pose.gear), .2f, .97f);
    const float radius = std::max(J.wheel_radius,.1f);
    for (int w=0; w<4; ++w) {
        const bool front = w<2;
        const auto hub = glm::rotate(glm::translate(base, J.wheel_pos[w]),
            front ? movie.steer : 0.f, glm::vec3(0,1,0));
        pose.wheel[w] = glm::rotate(hub,-(front ? movie.distance : movie.rearTravel)/radius,glm::vec3(1,0,0));
        pose.wheel_contact[w] = true;
        pose.wheel_slip[w] = front ? 0.f : std::abs(movie.slide);
        pose.wheel_spin[w] = movie.speed*(1.f+.68f*pose.wheel_slip[w])/radius;
    }
    if (frame%60==0)
        log::infof("[demo] drive %d: %.1f m, %.1f km/h, slide %.1f deg, height %.2f m",
            index, movie.distance, movie.speed*3.6f, glm::degrees(movie.slide), motion.position.y);
    return true;
}

// Every part of a car where the car's state says it is.
void CarSeatsSys::jeep_place(JeepState& J, const PhysicsWorld::VehicleState& prev, float dt) {
    const glm::mat4& B = J.st.body;
    if (J.shuttle_slot >= 0 && B[3].y > -5000.f) {
        // Damage can also request a new pose outside the vehicle collision tick.
        J.shuttle_hit = true;
        if (size_t(J.shuttle_slot) < eng.bus_shown_.size()) eng.bus_shown_[J.shuttle_slot] = 0;
    }
    // Bridge the worker and GPU latency using the measured end shortening.
    // Only the attached skin is affected. Wheels and debris keep their poses.
    glm::mat4 skin = B;
    if (eng.cdmg_) if (auto* c=eng.cdmg_->car(J,false); c && c->changes!=c->drawn) {
        const auto& cage=c->st.cage;
        const auto& shown=c->draw_pos.size()==cage.pos.size() ? c->draw_pos : cage.rest;
        if (cage.valid() && cage.pos.size()>=8) {
            auto ends=[](const auto& points) {
                glm::vec2 z(0);
                for (size_t i=0;i<4;++i) z+=glm::vec2(points[i].z,points[points.size()-4+i].z);
                return z*0.25f;
            };
            const auto from=ends(shown), to=ends(cage.pos);
            const float length=from.y-from.x;
            if (length>1 && to.y-to.x<length-0.01f) {
                const float scale=std::max(0.6f,(to.y-to.x)/length);
                skin[2]=B[2]*scale;
                skin[3]+=B[2]*(0.5f*(to.x+to.y-scale*(from.x+from.y)));
            }
        }
    }
    // -- the parts --
    auto place = [&](size_t i, const glm::mat4& m, const glm::mat4& m_prev, bool rolling = false) {
        CastleMeshGpu& g = eng.jeep_draw_[i];
        g.rolling_wheel = rolling;
        g.xf_prev = m_prev; g.xf = m;
        // (lamps: lit when they are on - emissive.a = 2: by day as by night)
        const uint8_t kd = J.kind[i - J.draw_first];
        // (2026-12-03: each lamp SECTION by itself - low beam, running lights, tail, brake, indicators, reverse: car_lamps.cpp)
        if (kd) g.emissive = eng.sys<CarLampsSys>().car_lamp_emissive(J, kd);
        glm::vec3 lo(1e9f), hi(-1e9f);
        const auto& b = J.local[i - J.draw_first];
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 c((k & 1) ? b.second.x : b.first.x, (k & 2) ? b.second.y : b.first.y, (k & 4) ? b.second.z : b.first.z);
            const glm::vec3 w(m * glm::vec4(c, 1.0f));
            lo = glm::min(lo, w); hi = glm::max(hi, w);
        }
        g.bmin = lo; g.bmax = hi;
    };
    size_t at = J.draw_first;
    for (size_t i = 0; i < J.n_body; ++i) place(at++, skin, J.body_prev);
    const glm::mat4 flip = glm::rotate(glm::mat4(1.0f), 3.14159265f, glm::vec3(0.0f, 1.0f, 0.0f));
    // (2026-12-05, an articulated machine - the roller: its front half turned about the pivot by what drives the circle the
    //  physics' steered front wheels drive; the front wheels drawn with it - engine/machine_drive.h)
    const float art_d = J.n_front ? machine::wheel_yaw(B, J.st.wheel[0]) : 0.0f, art_dp = J.n_front ? machine::wheel_yaw(J.body_prev, prev.wheel[0]) : 0.0f;
    const float art_g = machine::artic_angle(art_d), art_gp = machine::artic_angle(art_dp);
    glm::mat4 rear_m[2], rear_mp[2];
    bool rear_rolling[2]{};
    for (int w = 0; w < 4; ++w) {
        const bool left = (w % 2) == 0;                      // (the mesh's outer face looks to +x)
        glm::mat4 m = eng.sys<CarCrashSys>().car_wheel_m(J, w, left ? J.st.wheel[w] * flip : J.st.wheel[w]);      // (or come off: car_damage.cpp)
        glm::mat4 mp = eng.sys<CarCrashSys>().car_wheel_m(J, w, left ? prev.wheel[w] * flip : prev.wheel[w]);
        if (J.n_front && w < 2) { m = machine::front_wheel_m(B, m, art_d, J.front_pivot, art_g); mp = machine::front_wheel_m(J.body_prev, mp, art_dp, J.front_pivot, art_gp); }
        if (w >= 2 && J.rear_lift > 0.0f) {      // (larger rear wheels: state/jeep.h rear_lift)
            m[3] += glm::vec4(glm::normalize(glm::vec3(B[1])) * J.rear_lift, 0.0f);
            mp[3] += glm::vec4(glm::normalize(glm::vec3(J.body_prev[1])) * J.rear_lift, 0.0f);
        }
        if (w >= 2) { rear_m[w - 2] = m; rear_mp[w - 2] = mp; }
        // THE HUB CARRIER: the wheel's place and axle (so it steers, and rides the suspension), the body's up -
        // no spin. A wheel that has come off takes its caliper along (car_wheel_m).
        const glm::mat4 hm = car_hub::carrier(m, B), hmp = car_hub::carrier(mp, J.body_prev);
        const bool rolling = car_hub::rolling(m, hm, mp, hmp);
        if (w >= 2) rear_rolling[w - 2] = rolling;
        for (size_t i = 0; i < J.n_wheel; ++i) {
            const bool hub = i < 32 && (J.wheel_hub >> i & 1u);
            place(at++, hub ? hm : m, hub ? hmp : mp, rolling && !hub);
        }
    }
    J.steer_wheel += (J.st.steer - J.steer_wheel) * std::min(1.0f, dt * 12.0f);
    auto steer_m = [&](const glm::mat4& body, float a) {
        return body * glm::translate(glm::mat4(1.0f), J.steering_hub) *
               glm::rotate(glm::mat4(1.0f), glm::radians(-J.steering_tilt), glm::vec3(1.0f, 0.0f, 0.0f)) *
               glm::rotate(glm::mat4(1.0f), a * 9.0f, glm::vec3(0.0f, 0.0f, 1.0f));
    };
    for (size_t i = 0; i < J.n_steer; ++i) place(at++, steer_m(skin, J.steer_wheel), steer_m(J.body_prev, J.steer_wheel));
    // The doors: the driver's stands open for a moment when the player gets in or out; either
    // opens for an NPC getting in or out (door_want). Open and shut in under half a second.
    glm::mat4 door_now[2] = { B, B }, door_was[2] = { J.body_prev, J.body_prev };      // (each door's place: its window goes with it)
    if (J.driving != J.was_driving) { J.was_driving = J.driving; J.door_hold = 1.0f; }
    J.door_hold = std::max(0.0f, J.door_hold - dt);
    for (int sd = 0; sd < 2; ++sd) {
        const float want = std::max(J.door_want[sd], sd == 0 && J.door_hold > 0.0f ? 1.0f : 0.0f);
        J.door[sd] += std::clamp(want - J.door[sd], -dt / 0.45f, dt / 0.40f);
        float k = J.door[sd] * J.door[sd] * (3.0f - 2.0f * J.door[sd]);
        if (J.door_drive[sd] >= 0.0f) { k = std::min(J.door_drive[sd], 1.0f); J.door[sd] = k; }      // (a hand on it: car_entry.cpp - the angle is the hand's, eased already)
        // A buckled door aperture limits hinge travel. Keep the exit
        // controls available even when the opening animation is obstructed.
        if (eng.cdmg_) if (auto* damage=eng.cdmg_->car(J,false); damage && (damage->st.jammed&(1u<<sd))) k*=.07f;
        // VIBE_TEST_DOORS=<0..1>: every car's front doors held that far open - for pictures of their edges and the opening
        static const float held = std::getenv("VIBE_TEST_DOORS") ? std::clamp(float(std::atof(std::getenv("VIBE_TEST_DOORS"))), 0.0f, 1.0f) : -1.0f;
        if (held >= 0.0f) k = held;
        const float ang = (sd == 0 ? -1.0f : 1.0f) * J.door_open_rad * k;              // (64 degrees or so by kind, outward)
        auto door_m = [&](const glm::mat4& body) {
            return body * glm::translate(glm::mat4(1.0f), J.door_hinge[sd]) * glm::rotate(glm::mat4(1.0f), ang, glm::vec3(0.0f, 1.0f, 0.0f)) *
                   glm::translate(glm::mat4(1.0f), -J.door_hinge[sd]);
        };
        door_now[sd] = eng.sys<CarCrashSys>().car_piece_m(J, sd + 1, door_m(skin), false); door_was[sd] = eng.sys<CarCrashSys>().car_piece_m(J, sd + 1, door_m(J.body_prev), true);
        for (size_t i = 0; i < J.n_door[sd]; ++i) place(at++, door_now[sd], door_was[sd]);
    }
    // The pieces that come off (car_damage.cpp): attached, hanging loose, or fallen.
    for (int p = 3; p < car_damage::kPieces; ++p)
        for (size_t i = 0; i < J.n_piece[p]; ++i) place(at++, eng.sys<CarCrashSys>().car_piece_m(J, p, skin, false), eng.sys<CarCrashSys>().car_piece_m(J, p, J.body_prev, true));
    for (size_t w=0;w<J.n_cap[0];++w) {
        const int key=car_damage::kWheelBit+int(w);
        place(at++,eng.sys<CarCrashSys>().car_cap_m(J,key,skin),eng.sys<CarCrashSys>().car_cap_m(J,key,J.body_prev));
    }
    for (int p = 1; p < car_damage::kPieces; ++p)
        for (size_t i = 0; i < J.n_cap[p]; ++i) place(at++, eng.sys<CarCrashSys>().car_cap_m(J, p, skin), eng.sys<CarCrashSys>().car_cap_m(J, p, J.body_prev));
    // The windows (car_damage.cpp car_window_m): with the piece that holds them; broken, gone; a door's wound down.
    for (int w = 0; w < 6; ++w) {
        const int h = J.win_host[w];
        const glm::mat4 now = h == 1 || h == 2 ? door_now[h - 1] : h > 2 ? eng.sys<CarCrashSys>().car_piece_m(J, h, skin, false) : skin;
        const glm::mat4 was = h == 1 || h == 2 ? door_was[h - 1] : h > 2 ? eng.sys<CarCrashSys>().car_piece_m(J, h, J.body_prev, true) : J.body_prev;
        for (size_t i = 0; i < J.n_win[w]; ++i) place(at++, eng.sys<CarCrashSys>().car_window_m(J, w, now), eng.sys<CarCrashSys>().car_window_m(J, w, was));
    }
    // (2026-12-05) the machines' own: a tandem's other axle, as the rear wheel of its side; an articulated front half
    for (size_t a = 0; a < J.n_xaxle; ++a)
        for (int s = 0; s < 2; ++s)
            for (size_t i = 0; i < J.n_xwheel; ++i)
                place(at++, machine::extra_axle_m(B, rear_m[s], J.xaxle_dz[a]), machine::extra_axle_m(J.body_prev, rear_mp[s], J.xaxle_dz[a]), rear_rolling[s]);
    for (size_t i = 0; i < J.n_front; ++i) place(at++, machine::artic_m(B, J.front_pivot, art_g), machine::artic_m(J.body_prev, J.front_pivot, art_gp));
}

// After the physics ticks: where everything is now - the parts, the driver, the camera.
void CarSeatsSys::jeep_after_sim(float dt) {
    jeep_ride_place();
    eng.sys<CarLampsSys>().cars_snow_tick(dt);
    eng.sys<CarCrashSys>().car_damage_tick(dt);                    // (blows and scrapes of this step, fallen pieces, bent meshes: car_damage.cpp)
    if (eng.rock_fall_) eng.rock_fall_->dust_fall(eng, dt);      // (a rockfall's dust goes into the same smoke)
    eng.sys<CarCrashSys>().car_smoke_tick(dt);                     // (exhaust puffs, NPC cars' locked wheels, the vortons smoke rolls with: car_smoke.cpp)
    car_entry_tick(dt);                     // (getting in or out: the body's plan, the door, the camera - car_entry.cpp)
    // A DAMAGED ENGINE SMOKES (car_damage.cpp car_engine_health): from its deck, below 75 % - thin and pale
    // at first, thick and black when it is nearly gone, a dark column from a dead one. For every car near
    // the eye (a crashed car left standing goes on smoking); the puffs rise from it and are not kept out of
    // the body's box as the tyres' are. (2026-12-04: only where the GPU particles are off - else car_smoke.cpp puts it into the
    // smoke volume, one fluid with the tyre smoke)
    if (eng.cdmg_ && !gpup::on())
        for (JeepState* c : eng.jeep_all_) {
            if (!c || !c->posed) continue;
            auto it = eng.cdmg_->cars.find(c);
            if (it == eng.cdmg_->cars.end() || !it->second) continue;
            const float h = eng.sys<CarCrashSys>().car_engine_health(*c);
            if (h >= 0.75f || glm::distance(glm::vec3(c->st.body[3]), eng.player_.eye_position()) > 250.0f) continue;
            CarDamageState::Car& C = *it->second;
            const float k = glm::smoothstep(0.75f, 0.08f, h);
            C.smoke_acc += dt * (3.0f + 16.0f * k);
            const glm::vec3 lo = C.model ? C.model->shape.lo : glm::vec3(-0.9f, 0.2f, -2.2f);
            const glm::vec3 hi = C.model ? C.model->shape.hi : glm::vec3(0.9f, 1.4f, 2.2f);
            static const car_damage::Pieces fallback{};
            const auto& parts=C.model ? C.model->pieces:fallback;
            const float deck=C.model ? parts.deck_height(C.model->shape):lo.y+.55f*(hi.y-lo.y);
            const glm::mat4& B = c->st.body;
            const glm::vec3 up = glm::normalize(glm::vec3(B[1]));
            while (C.smoke_acc >= 1.0f) {
                C.smoke_acc -= 1.0f;
                if (c->puffs.size() >= 480u) break;
                JeepState::Puff p;
                const glm::vec3 l((rnd01()-.5f)*.5f*(hi.x-lo.x),deck+.03f,parts.engine_z(lo.z,hi.z,.15f+.2f*rnd01()));
                p.p = glm::vec3(B * glm::vec4(car_damage::on_crushed(C.st.cage,l),1.f));
                p.v = c->st.velocity * 0.3f + up * (0.7f + 1.3f * k) + glm::vec3(rnd01() - 0.5f, 0.0f, rnd01() - 0.5f) * 0.4f;
                p.age = 0.0f; p.life = (2.2f + 2.5f * k) * (0.75f + 0.5f * rnd01());
                p.size = 0.22f + 0.35f * k + 0.1f * rnd01(); p.seed = rnd01() * 40.0f;
                p.bright = glm::mix(0.85f, 0.10f, glm::smoothstep(0.55f, 0.15f, h));
                p.engine = true;
                c->puffs.push_back(p);
            }
        }
    // TYRE SMOKE AGES FOR EVERY CAR, EVERY FRAME. It aged only inside jeep_marks, which runs for the car
    // simulated here and for another machine's car when its state comes in: the smoke of a car left
    // (another one taken, the car no longer simulated here, a remote car whose states stopped) stood
    // in the air for ever. Making it and ageing it are apart now: every puff has its life, always spent.
    for (JeepState* c : eng.jeep_all_)
        if (c && !c->puffs.empty()) {
            for (auto& p : c->puffs) {
                p.age += dt; p.p += p.v * dt;
                p.v *= std::exp(-2.2f * dt); p.v.y += 0.5f * dt;
                p.size += (1.5f - 0.5f * std::min(p.age, 1.0f)) * dt;
            }
            c->puffs.erase(std::remove_if(c->puffs.begin(), c->puffs.end(), [](const JeepState::Puff& p) { return !(p.age < p.life); }), c->puffs.end());
        }
    if (static const bool ls = std::getenv("VIBE_LOG_JEEP") != nullptr; ls && eng.frame_number_ % 60 == 0) {
        size_t n = 0, cars = 0; float oldest = 0.0f;
        for (const JeepState* c : eng.jeep_all_) if (c && !c->puffs.empty()) { n += c->puffs.size(); ++cars; for (const auto& p : c->puffs) oldest = std::max(oldest, p.age); }
        log::infof("[jeep] tyre smoke: %zu puffs on %zu cars, the oldest %.1f s", n, cars, double(oldest));
    }
    const bool movie = showcase::active == showcase::Drive && eng.jeep_ && eng.jeep_->driving;
    if (!eng.jeep_ || (!movie && !eng.jeep_->spawned) || !eng.physics_) return;
    JeepState& J = *eng.jeep_;
    J.body_prev = J.st.body;
    PhysicsWorld::VehicleState prev = J.st;
    if (movie) {
        if (!road_movie_pose(J,dt,int(eng.frame_number_))) return;
        if (!J.cam_init || showcase::cut) {
            prev = J.st;
            J.body_prev = J.st.body;
            eng.prev_view_proj_valid_ = false;
        }
    } else {
        // The physics moves in steps of 1 / 120 s and a frame holds one of them, or two, or none:
        // drawn where the last step left it, the car moved by a different amount every frame
        // (at 100 km/h a step is 23 cm) - it shook against the road and the camera. So it is
        // drawn between the last two steps, as far along as the time not yet simulated
        // (the player is drawn the same way: world_render.cpp, render_pos).
        PhysicsWorld::VehicleState cur, old;
        eng.physics_->vehicle_state(cur);
        J.st = cur;
        static const bool kRaw = std::getenv("VIBE_TEST_JEEP_RAW") != nullptr;      // (tests: as it was, the last step's place)
        if (!kRaw && eng.physics_->vehicle_state_prev(old)) {
            vehicle_pose::interpolate(J.st, old, eng.physics_accumulator_ * 120.0f);
        }
    }
    const glm::mat4& B = J.st.body;
    jeep_place(J, prev, dt);
    eng.sys<CarLampsSys>().jeep_marks(J, dt);
    // VIBE_LOG_CAR_RIDE=1: how the driven car rides, every second - the most body roll and pitch,
    // the springs' shortest and longest, the most sideways g, how long all four wheels were down,
    // and what the cage's simulation cost (ms a frame).
    if (static const bool lr = std::getenv("VIBE_LOG_CAR_RIDE") != nullptr; lr && J.driving && dt > 0.0f) {
        static float t_acc = 0.0f, roll_max = 0.0f, pitch_max = 0.0f, smin = 9.0f, smax = 0.0f, g_max = 0.0f, down_t = 0.0f, twist_max = 0.0f;
        static int frames = 0;
        const glm::mat4& Bb = J.st.body;
        roll_max = std::max(roll_max, std::abs(glm::degrees(std::asin(glm::clamp(Bb[0].y, -1.0f, 1.0f)))));
        pitch_max = std::max(pitch_max, std::abs(glm::degrees(std::asin(glm::clamp(Bb[2].y, -1.0f, 1.0f)))));
        for (int w = 0; w < 4; ++w) { smin = std::min(smin, J.st.suspension[w]); smax = std::max(smax, J.st.suspension[w]); }
        const glm::vec3 vh(J.st.velocity.x, 0.0f, J.st.velocity.z);
        g_max = std::max(g_max, std::abs(J.st.angular_velocity.y) * glm::length(vh) / 9.81f);
        if (J.st.wheel_contact[0] && J.st.wheel_contact[1] && J.st.wheel_contact[2] && J.st.wheel_contact[3]) down_t += dt;
        twist_max = std::max(twist_max, std::abs(eng.sys<CarCrashSys>().jeep_flex().x) * 4.0f * 57.2958f);
        t_acc += dt; ++frames;
        if (t_acc >= 1.0f) {
            const double cms = eng.physics_->vehicle_take_cage_ms();
            log::infof("[car ride] %s%s %.0f km/h: roll up to %.1f deg, pitch up to %.1f deg, springs %.3f .. %.3f m, up to %.2f g across, four wheels down %.0f %% of the time; cage %.3f ms a frame; gear %d, %.0f rpm, rear wheel %.1f rad/s, throttle %.2f; body twist as drawn up to %.2f deg over 4 m (x%.1f)",
                       J.dir.c_str(), eng.physics_->vehicle_is_cage() ? " (cage)" : " (rigid)", double(glm::length(J.st.velocity) * 3.6f), double(roll_max), double(pitch_max),
                       double(smin), double(smax), double(g_max), double(100.0f * down_t / t_acc), cms / std::max(frames, 1), J.st.gear, double(J.st.rpm), double(J.st.wheel_spin[2]), double(J.throttle_in), double(twist_max), double(J.flex_show));
            t_acc = 0.0f; roll_max = pitch_max = g_max = down_t = twist_max = 0.0f; smin = 9.0f; smax = 0.0f; frames = 0;
        }
    }

    // -- on its roof or its side and at rest: it is put back on its wheels --
    const float up_y = B[1].y;
    if (up_y < 0.35f && glm::length(J.st.velocity) < 0.8f) {
        J.upside_t += dt;
        if (J.upside_t > 2.5f) {
            const glm::vec3 p(B[3]);
            const glm::vec3 f = -glm::vec3(B[2]);
            eng.physics_->vehicle_teleport(p + glm::vec3(0.0f, 1.0f, 0.0f), std::atan2(-f.x, -f.z));
            J.upside_t = 0.0f;
        }
    } else J.upside_t = 0.0f;

    // (how evenly it moves in the picture: the most a frame's step differed from speed x time)
    static float uneven = 0.0f;
    if (dt > 0.0f) uneven = std::max(uneven, std::abs(glm::length(glm::vec3(B[3]) - glm::vec3(J.body_prev[3])) - glm::length(J.st.velocity) * dt));
    if (static const bool lg2 = std::getenv("VIBE_LOG_JEEP") != nullptr; lg2 && eng.frame_number_ % 60 == 0) {
        log::infof("[jeep] uneven by %.3f m at most over the last 60 frames (frame %.1f ms)", double(uneven), double(dt) * 1000.0);
        uneven = 0.0f;
    }
    // (VIBE_LOG_JEEP: every change of gear - from which engine speed, at what road speed, how hard the pedal was down)
    if (static const bool lg3 = std::getenv("VIBE_LOG_JEEP") != nullptr; lg3) {
        static int gear_was = 0; static float rpm_was = 0.0f, rpm_top = 0.0f;
        rpm_top = std::max(rpm_top, J.st.rpm);
        if (J.st.gear != gear_was) {
            log::infof("[jeep] %s: gear %d -> %d from %.0f rpm (the most in that gear %.0f of %.0f) at %.0f km/h, pedal %.2f", J.dir.c_str(), gear_was, J.st.gear,
                       double(rpm_was), double(rpm_top), double(J.tune.engine_max_rpm), double(glm::length(J.st.velocity) * 3.6f), double(J.throttle_in));
            gear_was = J.st.gear; rpm_top = 0.0f;
        }
        rpm_was = J.st.rpm;
    }
    if (static const bool lg = std::getenv("VIBE_LOG_JEEP") != nullptr; lg && eng.frame_number_ % 60 == 0)
        log::infof("[jeep] pos (%.1f, %.2f, %.1f) speed %.1f km/h gear %d rpm %.0f contact %d%d%d%d up %.2f driving %d | springs %.2f %.2f %.2f %.2f ground %.2f",
                   double(B[3].x), double(B[3].y), double(B[3].z), double(glm::length(J.st.velocity) * 3.6f), J.st.gear, double(J.st.rpm),
                   int(J.st.wheel_contact[0]), int(J.st.wheel_contact[1]), int(J.st.wheel_contact[2]), int(J.st.wheel_contact[3]), double(B[1].y), int(J.driving),
                   double(J.st.suspension[0]), double(J.st.suspension[1]), double(J.st.suspension[2]), double(J.st.suspension[3]),
                   double(world_ground_height(B[3].x, B[3].z, eng.rt_.water_level, 9)));
    if (!J.driving) { J.fov_extra = 0.0f; J.boost_k = 0.0f; return; }
    // -- the camera: behind and above, looking where the player looks --
    // The player's yaw / pitch are the camera's (the mouse and the stick turn them as on
    // foot). Left alone for a moment while moving, the view swings back behind the jeep.
    const glm::vec3 f = -glm::vec3(B[2]);
    const float speed = glm::length(J.st.velocity);
    // -- the speed in the view: a few degrees wider with speed, more with the boost, eased in
    //    and out; and a small shake while the boost pushes (jeep_fov_extra, world_render.cpp) --
    {
        J.boost_k += ((J.boosting ? 1.0f : 0.0f) - J.boost_k) * (1.0f - std::exp(-dt * (J.boosting ? 4.0f : 1.6f)));
        static const float kFovSpeed = std::getenv("VIBE_CAR_FOV_SPEED") ? float(std::atof(std::getenv("VIBE_CAR_FOV_SPEED"))) : 5.0f;
        static const float kFovBoost = std::getenv("VIBE_CAR_FOV_BOOST") ? float(std::atof(std::getenv("VIBE_CAR_FOV_BOOST"))) : 6.0f;
        const float want = kFovSpeed * glm::smoothstep(15.0f, 55.0f, speed) + kFovBoost * J.boost_k;
        J.fov_extra += (want - J.fov_extra) * (1.0f - std::exp(-dt * (want > J.fov_extra ? 3.0f : 1.5f)));
    }
    static const bool kCamOld = std::getenv("VIBE_CAR_CAM_OLD") != nullptr;      // (tests: the chase view as before 2026-11-27 - no easing in a roll, the origin as pivot)
    // HOW MUCH IT TUMBLES (0 on its wheels .. 1 rolling or in the air): on its side, wheels off
    // the ground, turning fast about a level axis. The chase view goes soft while it does - it
    // keeps the horizon and its own heading and lets the car turn over in front of it, instead
    // of following every turn of the body (2026-11-27: "when the car is rolling the camera moves
    // erratically"). On its wheels again it closes in as before.
    {
        int down = 0;
        for (int w = 0; w < 4; ++w) down += J.st.wheel_contact[w] ? 1 : 0;
        const glm::vec3 av = J.st.angular_velocity;
        const float level_spin = glm::length(glm::vec2(av.x, av.z));
        const float want = std::max({ 1.0f - glm::smoothstep(0.55f, 0.85f, B[1].y), down == 0 ? glm::smoothstep(0.2f, 0.6f, std::abs(J.st.velocity.y) + level_spin * 0.3f) : 0.0f,
                                       glm::smoothstep(1.2f, 3.0f, level_spin) });
        J.cam_tumble += (want - J.cam_tumble) * (1.0f - std::exp(-dt * (want > J.cam_tumble ? 10.0f : 1.6f)));
        if (kCamOld) J.cam_tumble = 0.0f;
    }
    // The way it heads on the ground plan: its nose flattened - but a nose that points at the sky
    // or the ground says nothing of that, so then the way it moves, and with neither the last one.
    {
        glm::vec2 h(f.x, f.z);
        const float hl = glm::length(h);
        glm::vec2 want = J.cam_head;
        const glm::vec2 vel(J.st.velocity.x, J.st.velocity.z);
        const float w_nose = glm::smoothstep(0.25f, 0.6f, hl) * (1.0f - J.cam_tumble), w_vel = glm::smoothstep(2.0f, 6.0f, glm::length(vel)) * J.cam_tumble;
        if (w_nose + w_vel > 1e-3f) {
            glm::vec2 m = (hl > 1e-3f ? h / hl : glm::vec2(0.0f)) * w_nose + (glm::length(vel) > 1e-3f ? glm::normalize(vel) : glm::vec2(0.0f)) * w_vel;
            if (glm::length(m) > 1e-3f) want = glm::normalize(m);
        }
        if (!J.cam_init) J.cam_head = want;
        J.cam_head = glm::normalize(J.cam_head + (want - J.cam_head) * std::min(1.0f, dt * glm::mix(12.0f, 2.0f, J.cam_tumble)) + glm::vec2(1e-6f, 0.0f));
    }
    const float car_yaw = kCamOld ? std::atan2(f.x, -f.z) : std::atan2(J.cam_head.x, -J.cam_head.y);
    // As in other driving games: the view stays behind the jeep by itself and turns with it,
    // a little late. Holding the right mouse button the mouse looks round the jeep; let go
    // and the view comes back behind it.
    static float last_yaw = 0.0f, last_pitch = 0.0f;
    // (2026-12-03, "when stepping in a car the camera position is too low": the chase view looked at the boot
    //  from just over the roof - 0.35 m higher and a little steeper now, so the road ahead shows over the car.
    //  VIBE_CAR_CAM_LOW=1: as it was.)
    static const bool kCamLow = std::getenv("VIBE_CAR_CAM_LOW") != nullptr;
    const float kPitch = kCamLow ? -0.20f : -0.25f;
    if (!J.cam_init) { J.cam_yaw = car_yaw; J.orbit_yaw = J.orbit_pitch = 0.0f; J.cockpit_yaw = J.cockpit_pitch = 0.0f; last_yaw = eng.player_.yaw; last_pitch = eng.player_.pitch; }
    const float d_yaw = std::remainder(eng.player_.yaw - last_yaw, 6.2831853f), d_pitch = eng.player_.pitch - last_pitch;
    // FROM THE DRIVER'S SEAT (the fourth view of the middle mouse button): the eye where the
    // driver's is, looking along the car - with its pitch AND its roll (the view is fixed to the body).
    // The right mouse button held: the head turns where the mouse says, as far as a neck turns
    // (110 degrees each way, 60 up, 45 down); let go and it comes back to the road.
    // VIBE_COCKPIT_EYE=<x>,<y>,<z>: where the eye is from the driver's hips (the car's frame).
    if (J.cam_mode == 3) {
        if (J.look_held) {
            J.cockpit_yaw = glm::clamp(J.cockpit_yaw + d_yaw, -1.92f, 1.92f);
            J.cockpit_pitch = glm::clamp(J.cockpit_pitch + d_pitch, -0.78f, 1.05f);
        } else {
            J.cockpit_yaw -= J.cockpit_yaw * std::min(1.0f, dt * 5.0f);
            J.cockpit_pitch -= J.cockpit_pitch * std::min(1.0f, dt * 5.0f);
        }
        if (J.look_back) { J.cockpit_yaw = 3.14159265f; J.cockpit_pitch = 0.0f; }      // (the controller's look back: through the rear window)
        static const bool kEyeSet = std::getenv("VIBE_COCKPIT_EYE") != nullptr;
        static const glm::vec3 kEye = [] { glm::vec3 e(0.0f, 0.70f, -0.10f); if (const char* s = std::getenv("VIBE_COCKPIT_EYE")) std::sscanf(s, "%f,%f,%f", &e.x, &e.y, &e.z); return e; }();
        glm::vec3 eye(B * glm::vec4(kEyeSet ? J.hip + kEye : J.seat_eye(), 1.0f));      // (per car: state/jeep.h seat_eye)
        // (2026-11-27, "in-car view is not rotating when the car crashes": the view is the BODY's -
        //  pitch, roll, upside down and all - followed within ~50 ms so a jolt's sharpest edge is
        //  taken off, never held level; the head's turn is laid on top in the car's own frame.
        //  The yaw and pitch of the line of sight go to the player as ever, the roll about it to
        //  world_render.cpp (jeep_view_roll). VIBE_COCKPIT_LEVEL=1: as before - pitch only.)
        // (VIBE_TEST_COCKPIT_LOOK=<yaw>,<pitch>: the head turned that far, radians - a passenger looking out of the side: captures)
        if (static const char* cl = std::getenv("VIBE_TEST_COCKPIT_LOOK"); cl) std::sscanf(cl, "%f,%f", &J.cockpit_yaw, &J.cockpit_pitch);
        static const bool kLevel = std::getenv("VIBE_COCKPIT_LEVEL") != nullptr;
        if (kLevel) {
            const float car_pitch = std::asin(glm::clamp(f.y / std::max(glm::length(f), 1e-3f), -1.0f, 1.0f));
            eng.player_.yaw = std::atan2(f.x, -f.z) + J.cockpit_yaw;
            eng.player_.pitch = glm::clamp(car_pitch * 0.85f + J.cockpit_pitch - 0.04f, -1.45f, 1.45f);
            J.view_roll = 0.0f;
        } else {
            const glm::mat3 R(glm::normalize(glm::vec3(B[0])), glm::normalize(glm::vec3(B[1])), glm::normalize(glm::vec3(B[2])));
            const glm::quat qc = glm::normalize(glm::quat_cast(R));
            // (2026-12-26, the owner: "onboard camera of car is very jerky": every bump of the body went into the picture. Now the
            //  driver has a neck: engine/driver_head.h. VIBE_COCKPIT_RAW=1: the body's own movement, as a comparison)
            static const bool kRaw = std::getenv("VIBE_COCKPIT_RAW") != nullptr;
            if (kRaw) { J.neck.set = false; J.neck.step(eye, qc, J.st.velocity, 1.0f, dt); } else J.neck.step(eye, qc, J.st.velocity + glm::cross(J.st.angular_velocity, eye - glm::vec3(B[3])), J.cam_tumble, dt);
            if (static const bool lc = std::getenv("VIBE_LOG_JEEP_CAM") != nullptr; lc) {
                static driver_head::Shake body, view;
                body.add(qc, dt); view.add(J.neck.q, dt);
                if (body.t > 1.0) { log::infof("[jeep] seat view: the body nods and rolls at %.2f deg/s, the view at %.2f; the eye %.1f cm from its place, %.0f km/h", body.rate(), view.rate(), double(glm::length(J.neck.p - eye)) * 100.0, double(speed) * 3.6); body.clear(); view.clear(); }
            }
            eye = J.neck.p;
            const glm::quat qv = J.neck.q * glm::angleAxis(-J.cockpit_yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(J.cockpit_pitch - 0.04f, glm::vec3(1.0f, 0.0f, 0.0f));
            const glm::vec3 vf = qv * glm::vec3(0.0f, 0.0f, -1.0f), vu = qv * glm::vec3(0.0f, 1.0f, 0.0f);
            eng.player_.yaw = std::atan2(vf.x, -vf.z);
            eng.player_.pitch = glm::clamp(std::asin(glm::clamp(vf.y, -1.0f, 1.0f)), -1.55f, 1.55f);
            // the roll: the body's up in the frame a level view of that yaw and pitch has
            const glm::vec3 lf = eng.player_.forward();
            glm::vec3 lr = glm::cross(lf, glm::vec3(0.0f, 1.0f, 0.0f));
            lr = glm::length(lr) > 1e-4f ? glm::normalize(lr) : glm::vec3(std::cos(eng.player_.yaw), 0.0f, std::sin(eng.player_.yaw));
            const glm::vec3 lu = glm::cross(lr, lf);
            J.view_roll = std::atan2(glm::dot(vu, lr), glm::dot(vu, lu));
        }
        last_yaw = eng.player_.yaw; last_pitch = eng.player_.pitch;
        J.cam_yaw = car_yaw; J.orbit_yaw = J.orbit_pitch = 0.0f;
        J.cam_pos = eye; J.cam_init = true;
        eng.player_.position = eye - (eng.player_.eye_position() - eng.player_.position);
        eng.player_.velocity = J.st.velocity;
        eng.player_.on_ground = true;
        eng.prev_player_position_ = eng.player_.position;
        return;
    }
    J.neck.set = false; J.view_roll = 0.0f;
    if (J.look_held) {
        J.orbit_yaw = std::remainder(J.orbit_yaw + d_yaw, 6.2831853f);
        J.orbit_pitch = glm::clamp(J.orbit_pitch + d_pitch, -0.9f, 0.55f);
    } else {
        J.orbit_yaw -= J.orbit_yaw * std::min(1.0f, dt * 7.0f);
        J.orbit_pitch -= J.orbit_pitch * std::min(1.0f, dt * 7.0f);
    }
    if (J.look_back) { J.orbit_yaw = 3.14159265f; J.orbit_pitch = 0.0f; }      // (the controller's look back, held: the view from in front, back at the road behind)
    // (it swings round after the car more slowly while the car tumbles)
    J.cam_yaw += std::remainder(car_yaw - J.cam_yaw, 6.2831853f) * std::min(1.0f, dt * glm::mix(4.5f, 1.2f, J.cam_tumble));
    // (VIBE_TEST_JEEP_ORBIT=<yaw>[,<pitch>][,<distance>][,<rad/s>[,<fixed>]]: the view held round the car, or going round it at a steady rate - tests.
    //  <fixed> 1: <yaw> is the world's, the view does not turn with the car (a slide seen from one side); 2: and it stays where the car was when
    //  the hook first ran (a doughnut seen from a place that stands still))
    int orbit_fixed = 0;
    if (static const char* ob = std::getenv("VIBE_TEST_JEEP_ORBIT"); ob) { float d = J.cam_dist, spin = 0.0f; static float turned = 0.0f; std::sscanf(ob, "%f,%f,%f,%f,%d", &J.orbit_yaw, &J.orbit_pitch, &d, &spin, &orbit_fixed); J.cam_dist = d; turned += spin * dt; J.orbit_yaw += turned; }
    // VIBE_TEST_JEEP_DRONE="[w]<frame>:<yaw>,<pitch>,<distance>[,<height>];<frame>:...": a drone that follows the driven car (video captures) -
    // the view round it (as VIBE_TEST_JEEP_ORBIT: yaw 0 behind the car, a pitch below 0 looks down on it) goes smoothly from each key to the next
    // (up to 8 keys); <height>: the pivot over the ground line (default 1.65 m; 0.5: by the wheels); w: the yaws are the world's - the view does
    // not turn with the car (a drone flying beside it on a straight course)
    float drone_h = -1.0f;
    static const char* drone = std::getenv("VIBE_TEST_JEEP_DRONE");      // VIBE_TEST_JEEP_DRONE="[w]<frame>:<yaw>,<pitch>,<distance>[,<height>];...": a drone that follows the driven car, from key to key (video captures)
    if (drone) {
        struct Key { float f, yaw, pitch, dist, h; };
        static const std::vector<Key> keys = [] {
            std::vector<Key> k;
            for (const char* q = drone + (*drone == 'w' ? 1 : 0); q && *q && k.size() < 8;) {
                Key e{ 0.0f, 0.0f, 0.0f, 8.0f, 1.65f };
                if (std::sscanf(q, "%f:%f,%f,%f,%f", &e.f, &e.yaw, &e.pitch, &e.dist, &e.h) >= 4) k.push_back(e);
                q = std::strchr(q, ';'); if (q) ++q;
            }
            return k;
        }();
        if (!keys.empty()) {
            size_t i = 0;
            while (i + 1 < keys.size() && float(eng.frame_number_) >= keys[i + 1].f) ++i;
            const Key& k0 = keys[i]; const Key& k1 = keys[std::min(i + 1, keys.size() - 1)];
            const float u = glm::smoothstep(0.0f, 1.0f, glm::clamp((float(eng.frame_number_) - k0.f) / std::max(k1.f - k0.f, 1.0f), 0.0f, 1.0f));
            J.orbit_yaw = glm::mix(k0.yaw, k1.yaw, u); J.orbit_pitch = glm::mix(k0.pitch, k1.pitch, u) - kPitch;
            J.cam_dist = glm::mix(k0.dist, k1.dist, u); drone_h = glm::mix(k0.h, k1.h, u);
            if (*drone == 'w') orbit_fixed = 1;
        }
    }
    if (showcase::active == showcase::Drive) {
        const auto view = showcase::angle();
        J.orbit_yaw = view.yaw;
        J.orbit_pitch = view.pitch - kPitch;
        J.cam_dist = view.radius;
        drone_h = view.pivot;
    }
    eng.player_.yaw = (orbit_fixed ? 0.0f : J.cam_yaw) + J.orbit_yaw;
    eng.player_.pitch = kPitch + J.orbit_pitch;
    last_yaw = eng.player_.yaw; last_pitch = eng.player_.pitch;
    const glm::vec3 look(std::sin(eng.player_.yaw) * std::cos(eng.player_.pitch), std::sin(eng.player_.pitch), -std::cos(eng.player_.yaw) * std::cos(eng.player_.pitch));
    // (2026-11-23: nearer than the first 4.3 / 6.4 / 10.5; 2.7 / 3.3 / 4.0 was too near)
    static const float kDist[3] = { 3.6f, 4.6f, 5.8f }, kHighLow[3] = { 1.30f, 1.45f, 1.65f }, kHighNow[3] = { 1.65f, 1.80f, 2.00f };
    const float* kHigh = kCamLow ? kHighLow : kHighNow;
    const int vm = std::clamp(J.cam_mode, 0, 2);
    // (by the car's size: those distances are for a car - from a truck the view was almost inside
    //  its cab. Half its length and its height from its collision boxes: a car keeps its distance, a truck is
    //  much further back and higher up)
    float half_len = 0.0f, top = 0.0f;
    for (const auto& b : J.boxes) { half_len = std::max(half_len, std::abs(b.center.z) + b.half_extents.z); top = std::max(top, b.center.y + b.half_extents.y); }
    const float big = glm::clamp(1.0f + std::max(0.0f, half_len - 2.4f) * 0.9f, 1.0f, 3.0f);      // (cars to 2.4 m half length as before; the truck, 3.3 m, 1.8 x: 8.3 m back)
    const float lift = std::max(0.0f, top - 1.9f) * 0.9f;
    if (!std::getenv("VIBE_TEST_JEEP_ORBIT") && !drone && showcase::active != showcase::Drive) J.cam_dist += (kDist[vm] * big + 0.7f * J.boost_k - J.cam_dist) * std::min(1.0f, dt * 6.0f);      // (the boost: the view falls back 0.7 m as it comes in - 2026-12-03)
    J.cam_h += (kHigh[vm] + lift - J.cam_h) * std::min(1.0f, dt * 6.0f);
    if (drone_h >= 0.0f) J.cam_h = drone_h;
    const float dist = J.cam_dist + std::min(speed * 0.03f, 1.2f) + 0.9f * J.cam_tumble;      // (it drops back a little at speed, and while it tumbles)
    // (the pivot is the car's centre of mass, not its origin on the ground line: rolling over,
    //  the origin swings round the centre by a metre and the view swung with it)
    const glm::vec3 com(B * glm::vec4(0.0f, J.tune.com_height, 0.5f * (J.wheel_pos[0].z + J.wheel_pos[2].z), 1.0f));
    const glm::vec3 pivot = kCamOld ? glm::vec3(B[3]) + glm::vec3(0.0f, J.cam_h, 0.0f) : com + glm::vec3(0.0f, J.cam_h - J.tune.com_height, 0.0f);
    glm::vec3 want = pivot - look * dist;
    if (orbit_fixed == 2) { static const glm::vec3 stood = pivot; want = stood - look * J.cam_dist; }
    // (not under the ground, and not through a hill between it and the car: the ground along
    //  the line from the car to the view is looked at, and the view goes up over it)
    {
        const float wl = eng.rt_.water_level;
        for (int k = 1; k <= 4; ++k) {
            const float s = float(k) / 4.0f;
            const glm::vec3 q = glm::mix(pivot, want, s);
            const float g = std::max(sector_roads::near_tubes().ground(q.x, q.z, world_ground_height(q.x, q.z, wl, 7)), wl) + 0.6f;
            if (q.y < g) want.y += (g - q.y) / s;
        }
    }
    const bool filmCut = showcase::active == showcase::Drive && (!J.cam_init || showcase::cut);
    if (!J.cam_init || filmCut) { J.cam_pos = want; J.cam_init = true; }
    // (the position follows stiffly: a lagging camera on a bumpy road makes one seasick.
    //  It first goes along with the car, then closes what is left: following alone it hung
    //  back by speed x a time that depends on the frame's length, so with uneven frames
    //  the car moved back and forth in the picture. While it tumbles it follows softly - the
    //  centre's own speed, and a slower closing.)
    if (!filmCut) {
        J.cam_pos += J.st.velocity * dt;          // (the body's velocity is its centre of mass's)
        J.cam_pos += (want - J.cam_pos) * (1.0f - std::exp(-dt * glm::mix(14.0f, 3.5f, J.cam_tumble)));
        const float g = std::max(sector_roads::near_tubes().ground(J.cam_pos.x, J.cam_pos.z, world_ground_height(J.cam_pos.x, J.cam_pos.z, eng.rt_.water_level, 7)), eng.rt_.water_level) + 0.45f;
        if (J.cam_pos.y < g) J.cam_pos.y = g;
        eng.sys<TunnelsSys>().keep_view(J.cam_pos, glm::vec3(B[3]));
    }
    if (showcase::active == showcase::Drive) {
        // Terrain clearance can lift a low orbit above the requested rail.
        // Reframe from the actual eye or the car drops out below the picture.
        const glm::vec3 aim = pivot - J.cam_pos;
        eng.player_.yaw = last_yaw = std::atan2(aim.x, -aim.z);
        eng.player_.pitch = last_pitch = std::atan2(aim.y, std::hypot(aim.x, aim.z));
    }
    // (VIBE_LOG_JEEP_CAM=1: how calmly the chase view moves - every 30 frames the most it turned in
    //  one frame and the most its place jumped in one frame beyond what the car's own motion explains)
    if (static const bool lc = std::getenv("VIBE_LOG_JEEP_CAM") != nullptr; lc) {
        static glm::vec3 last_p(0.0f), last_look(0.0f, 0.0f, -1.0f); static float turn_max = 0.0f, jump_max = 0.0f; static bool has = false;
        if (has) {
            turn_max = std::max(turn_max, glm::degrees(std::acos(glm::clamp(glm::dot(look, last_look), -1.0f, 1.0f))));
            jump_max = std::max(jump_max, glm::length((J.cam_pos - last_p) - J.st.velocity * dt));
        }
        last_p = J.cam_pos; last_look = look; has = true;
        if (eng.frame_number_ % 30 == 0) {
            log::infof("[jeep] cam: tumble %.2f, up %.2f, most turn in a frame %.2f deg, most jump %.3f m, %.1f m/s", double(J.cam_tumble), double(B[1].y), double(turn_max), double(jump_max), double(speed));
            turn_max = jump_max = 0.0f;
        }
    }
    // (the boost: a small shake, a few centimetres, of the view - not of the aim)
    glm::vec3 shake(0.0f);
    if (J.boost_k > 0.01f) {
        const float t = float(eng.frame_clock_s_);
        shake = glm::vec3(std::sin(t * 37.0f) + 0.6f * std::sin(t * 71.0f + 1.3f), std::sin(t * 43.0f + 0.7f) + 0.5f * std::sin(t * 83.0f), 0.0f) * (0.012f * J.boost_k * glm::smoothstep(8.0f, 30.0f, speed));
    }
    if (glm::vec3 eye, at; eng.sys<FilmSys>().follows(B, J.st.velocity, eye, at)) {      // (a film: the world comes in round its camera, wherever the car is)
        J.cam_pos = eye; shake = glm::vec3(0.0f);
        eng.player_.yaw = last_yaw = std::atan2(at.x - eye.x, eye.z - at.z); eng.player_.pitch = last_pitch = std::atan2(at.y - eye.y, std::hypot(at.x - eye.x, at.z - eye.z));
    }
    eng.player_.position = J.cam_pos + shake - (eng.player_.eye_position() - eng.player_.position);
    // [marks2 2026-12-05] VIBE_TEST_JEEP_CAM_AT=<x>,<y>,<z>,<yaw>,<pitch>: while the car stands (after its test route), the view stands there (world, radians - tests: a whole lap's tyre marks from above)
    if (static const char* ca = std::getenv("VIBE_TEST_JEEP_CAM_AT"); ca && glm::length(J.st.velocity) < 0.3f && eng.frame_number_ > 600) {
        float x = 0.0f, y = 0.0f, z = 0.0f, yw = 0.0f, pt = 0.0f;
        if (std::sscanf(ca, "%f,%f,%f,%f,%f", &x, &y, &z, &yw, &pt) == 5) {
            eng.player_.yaw = yw; eng.player_.pitch = pt;
            eng.player_.position = glm::vec3(x, y, z) - (eng.player_.eye_position() - eng.player_.position);
        }
    }
    eng.player_.velocity = J.st.velocity;
    eng.player_.on_ground = true;
    eng.prev_player_position_ = eng.player_.position;
}

void CarSeatsSys::jeep_hud() {
    if (!eng.jeep_ || !eng.jeep_->spawned || eng.state_ != State::Playing || !eng.sys<HudSys>().hud_set().vehicle) return;   // (hud_mode.h)
    JeepState& J = *eng.jeep_;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* fs = eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont();      // (the look: ui/hud_style.h)
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    const float s = hud::scale(ds.y);
    if (J.driving) {
        // The speedometer: a dial with a needle, the speed in figures, the gear, the engine's
        // revs as a thin inner arc, and round the outside the turbo's tank.
        char buf[64];
        const float kmh = glm::length(J.st.velocity) * 3.6f;
        const float R = 108.0f * s;
        const ImVec2 c(ds.x - 34.0f * s - R - 22.0f * s, ds.y - R - 84.0f * s);       // (bottom right: the keys' line under it stays on the screen)
        const float a0 = 0.75f * 3.14159265f, a1 = 2.25f * 3.14159265f;      // (270 degrees, open at the bottom)
        const bool formula = northbank::is_formula(J.dir);
        const float vmax = formula ? 360.0f : J.tune.engine_max_rpm > 7000.0f ? 320.0f : 240.0f;
        auto arc = [&](float r, float f0, float f1, ImU32 col, float w) {
            if (f1 <= f0) return;
            dl->PathArcTo(c, r, a0 + (a1 - a0) * f0, a0 + (a1 - a0) * f1, 48);
            dl->PathStroke(col, 0, w);
        };
        dl->AddCircleFilled(c, R + 22.0f * s, hud::kPanel, 64);
        dl->AddCircle(c, R + 22.0f * s, hud::kLine, 64, 1.0f * s);
        arc(R, 0.0f, 1.0f, IM_COL32(255, 255, 255, 60), 3.0f * s);
        for (int v = 0; v <= int(vmax); v += 20) {
            const float a = a0 + (a1 - a0) * float(v) / vmax;
            const ImVec2 d(std::cos(a), std::sin(a));
            const bool big = v % 40 == 0;
            dl->AddLine(ImVec2(c.x + d.x * (R - (big ? 13.0f : 7.0f) * s), c.y + d.y * (R - (big ? 13.0f : 7.0f) * s)),
                        ImVec2(c.x + d.x * R, c.y + d.y * R), IM_COL32(255, 255, 255, big ? 230 : 130), (big ? 2.5f : 1.5f) * s);
            if (big) {
                std::snprintf(buf, sizeof buf, "%d", v);
                const ImVec2 ts = fs->CalcTextSizeA(15.0f * s, 1e9f, 0.0f, buf);
                dl->AddText(fs, 15.0f * s, ImVec2(c.x + d.x * (R - 30.0f * s) - ts.x * 0.5f, c.y + d.y * (R - 30.0f * s) - ts.y * 0.5f), IM_COL32(255, 255, 255, 190), buf);
            }
        }
        // revs (inner arc, red near the limit)
        const bool stopped=eng.sys<CarCrashSys>().car_engine_health(J)<car_engine::kDead;
        const float rv = stopped ? 0.f:glm::clamp(J.st.rpm / std::max(J.tune.engine_max_rpm, 1.0f), 0.0f, 1.0f);
        arc(R - 48.0f * s, 0.0f, 1.0f, IM_COL32(255, 255, 255, 30), 4.0f * s);
        arc(R - 48.0f * s, 0.0f, rv, rv > 0.9f ? hud::kBad : IM_COL32(230, 233, 238, 200), 4.0f * s);
        // the turbo's tank (outer arc): soft white, bright while it is in use, grey while it has run dry
        if (!formula && !stopped) {
            arc(R + 13.0f * s, 0.0f, 1.0f, IM_COL32(255, 255, 255, 35), 7.0f * s);
            arc(R + 13.0f * s, 0.0f, J.turbo, J.turbo_dry ? IM_COL32(120, 124, 130, 180) : (J.boosting ? hud::kText : IM_COL32(190, 196, 205, 170)), 7.0f * s);
        }
        // the needle
        {
            const float a = a0 + (a1 - a0) * glm::clamp(kmh / vmax, 0.0f, 1.0f);
            const ImVec2 d(std::cos(a), std::sin(a));
            dl->AddLine(ImVec2(c.x - d.x * 14.0f * s, c.y - d.y * 14.0f * s), ImVec2(c.x + d.x * (R - 16.0f * s), c.y + d.y * (R - 16.0f * s)), hud::kBad, 3.0f * s);
            dl->AddCircleFilled(c, 7.0f * s, IM_COL32(230, 230, 230, 255), 20);
        }
        std::snprintf(buf, sizeof buf, "%.0f", double(kmh));
        ImVec2 ts = fs->CalcTextSizeA(40.0f * s, 1e9f, 0.0f, buf);
        dl->AddText(fs, 40.0f * s, ImVec2(c.x - ts.x * 0.5f, c.y + 26.0f * s), IM_COL32(255, 255, 255, 245), buf);
        ts = fs->CalcTextSizeA(15.0f * s, 1e9f, 0.0f, "km/h");
        dl->AddText(fs, 15.0f * s, ImVec2(c.x - ts.x * 0.5f, c.y + 66.0f * s), IM_COL32(255, 255, 255, 150), "km/h");
        std::snprintf(buf, sizeof buf, "%d", J.st.gear);
        const char* g = J.st.gear < 0 ? "R" : J.st.gear == 0 ? "N" : buf;
        ts = fs->CalcTextSizeA(26.0f * s, 1e9f, 0.0f, g);
        dl->AddText(fs, 26.0f * s, ImVec2(c.x - ts.x * 0.5f, c.y - 62.0f * s), hud::kText, g);
        if (formula) std::snprintf(buf, sizeof buf, "V12   %.0f RPM", double(rv * J.tune.engine_max_rpm));
        const auto* damage=eng.cdmg_ ? eng.cdmg_->car(J,false):nullptr;
        const auto warning=damage ? damage->running_gear.alert():car_engine::RunningGear::Alert{};
        const char* tl = stopped ? "ENGINE OUT" : warning.label ? warning.label : formula ? buf : J.turbo_dry ? "TURBO  recharging" : "TURBO";
        const auto tint=stopped || warning.urgent ? hud::kBad : warning.label ? hud::kMission : J.boosting ? hud::kText : hud::kMute;
        ts = fs->CalcTextSizeA(14.0f * s, 1e9f, 0.0f, tl);
        dl->AddText(fs, 14.0f * s, ImVec2(c.x - ts.x * 0.5f, c.y + R + 26.0f * s), tint, tl);
        auto cp = [&](game::CarAct a) { return std::string(pad_binding_name(eng.input_.car_pad[static_cast<int>(a)])); };      // (the driver's pad table, game/pad_map.h)
        const std::string k = eng.in_using_pad_
            ? cp(game::CarAct::Throttle) + "/" + cp(game::CarAct::Brake) + " drive   " + cp(game::CarAct::Handbrake) + " handbrake   " +
              (formula || stopped ? "" : cp(game::CarAct::Boost) + " turbo   ") +
              cp(game::CarAct::Lights) + " lights   " + cp(game::CarAct::Camera) + " view   " + cp(game::CarAct::LookBack) + " look back   " + cp(game::CarAct::Exit) + " out"
            : eng.sys<HudSys>().bind_label(Action::Use) + (formula || stopped ? " out   " : " out   Shift turbo   ") + "L lights   MMB view";
        ts = fs->CalcTextSizeA(16.0f * s, 1e9f, 0.0f, k.c_str());
        dl->AddText(fs, 15.0f * s, ImVec2(std::min(c.x - ts.x * 0.47f, ds.x - ts.x - 12.0f * s), c.y + R + 46.0f * s), IM_COL32(255, 255, 255, 140), k.c_str());      // (kept on the screen: the controller's line is long)
        return;
    }
    if (!globe::current().home) return;
    if (eng.ar_vehicle_.mode != car_access::Mode::None || eng.jeep_ride_ >= 0) return;
    // Keep the normal HUD light. Only search traffic when using the key or
    // choosing between an existing fleet prompt and a closer car.
    for (const JeepState* c : eng.jeep_all_) {
        if (!c->posed || car_reach(*c,eng.player_.eye_position()) >= car_access::kReach) continue;
        const auto mode = nearby_car().mode;
        using car_access::Mode;
        if (mode == Mode::Hackable) hud::key_prompt(dl,fs,s,ds.x*.5f,ds.y*.62f,"`","AR HACK");
        else if (mode == Mode::Open || mode == Mode::Passenger)
            hud::key_prompt(dl,fs,s,ds.x*.5f,ds.y*.62f,eng.sys<HudSys>().bind_label(Action::Use).c_str(),mode == Mode::Passenger ? "RIDE" : "DRIVE");
        return;
    }
    if (const auto t = parked_access(eng.player_.eye_position()); t.within() && t.mode == car_access::Mode::Open && nearby_car().mode == t.mode)
        hud::key_prompt(dl,fs,s,ds.x*.5f,ds.y*.62f,eng.sys<HudSys>().bind_label(Action::Use).c_str(),"DRIVE");
}

// For the ray-tracing structure's signature: the jeep's place, to a quarter of a metre.
uint64_t CarSeatsSys::jeep_signature() const {
    uint64_t h = 1469598103934665603ull;
    h = (h ^ eng.sys<CarCrashSys>().car_damage_signature()) * 1099511628211ull;      // (a car's meshes were bent: car_damage.cpp)
    for (const JeepState* c : eng.jeep_all_) {
        if (!c->posed) continue;
        const glm::mat4& B = c->st.body;
        for (float v : { B[3].x * 16.0f, B[3].y * 16.0f, B[3].z * 16.0f, B[0].x * 64.0f, B[2].x * 64.0f, B[1].y * 64.0f, c->st.steer * 32.0f })
            h = (h ^ uint64_t(int64_t(hash_f(v)))) * 1099511628211ull;
    }
    for (const NpcCar& c : eng.npc_cars_) {
        if (c.agent < 0) continue;
        const glm::mat4& B = c.car->st.body;
        for (float v : { B[3].x * 16.0f, B[3].y * 16.0f, B[3].z * 16.0f, B[0].x * 64.0f, B[2].x * 64.0f, float(c.agent) })
            h = (h ^ uint64_t(int64_t(hash_f(v)))) * 1099511628211ull;
    }
    return h;
}


// THE VIEW WIDENS WITH SPEED (2026-11-27, "nicer effect when using boost, a little more FOV"):
// degrees added to the view's angle while driving - up to VIBE_CAR_FOV_SPEED (5) with the speed
// from 55 to 200 km/h, VIBE_CAR_FOV_BOOST (6) more while the boost pushes; eased in over a
// third of a second, out over two thirds (jeep_after_sim). Not in the seat view.
float CarSeatsSys::jeep_fov_extra() const {
    if (!has_driven_pose(eng.jeep_)) return 0.0f;
    return eng.jeep_->cam_mode == 3 ? 0.4f * eng.jeep_->fov_extra : eng.jeep_->fov_extra;
}

// The seat view: the eye is in the driver's head (its roll about the line of sight; the driver's
// head is not drawn - player_body.cpp).
bool CarSeatsSys::jeep_cockpit() const { return eng.jeep_ && eng.jeep_->driving && eng.jeep_->spawned && eng.jeep_->cam_mode == 3; }
float CarSeatsSys::jeep_view_roll() const { return jeep_cockpit() ? eng.jeep_->view_roll : 0.0f; }

}  // namespace vibe
