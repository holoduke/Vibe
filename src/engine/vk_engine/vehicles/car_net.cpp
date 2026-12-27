// The cars between players: what is sent, what is received.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/car_lamps.h"

namespace vibe {

// ---- Multiplayer: cars (net_state.h "Cars") ---------------------------------------------------
// A car is simulated where its driver sits, and stays that machine's after the driver has got
// out, until somebody else gets in. That machine sends its state (30 times a second while it
// moves, once a second standing - so a player who joins later sees it where it is); every
// other machine draws it from those states and does not simulate it.

// After the simulation (vk_engine.cpp, behind jeep_after_sim): the states of the cars this
// machine simulates, as they are in this frame, stamped with this frame's time. (The session's
// update runs earlier in the frame, before the physics: sent from there, a state was last
// frame's with this frame's time on it - off by one frame's travel, a different amount every
// frame, which other machines saw as a car that jerks.)
void CarStreamSys::jeep_net_send(float dt) {
    // The time these states are of: the frame's, less what the simulation is behind the clock
    // (sim_debt_s_). After a long frame the car has moved less than the clock: stamped with
    // the clock it reached others as a car that slowed down and sped up again. The debt
    // drains at 1 % of the time passing (the car looks 1 % slow meanwhile); too much to make
    // up (the game stood still for a moment) is told as a jump.
    eng.sim_debt_s_ = std::max(0.0f, eng.sim_debt_s_ - 0.01f * dt);
    const bool stood = eng.sim_debt_s_ > 0.4f;
    if (stood) eng.sim_debt_s_ = 0.0f;
    if (!eng.net_) return;
    for (size_t i = 0; i < eng.jeep_all_.size() && i < size_t(net::kMaxCars); ++i) {
        JeepState& J = *eng.jeep_all_[i];
        if (!J.net_mine || !J.posed) continue;
        // A dropped tick is gone permanently. Backdating a driver by the
        // accumulated startup stalls makes fresh packets expire for seconds.
        // Only the fraction waiting for the next physics tick is still owed.
        const bool local=&J==eng.jeep_ && J.spawned;
        const double stamp = eng.frame_clock_s_ - double(local
            ? std::clamp(eng.physics_accumulator_, 0.f, 1.f / 120.f) : eng.sim_debt_s_);
        // VIBE_LOG_CAR_TRUTH=1: every frame, where each car simulated here IS, on the machine's shared clock (ms of
        // std::chrono::steady_clock, the same in two copies on one PC) - the receiver logs where it SHOWS it ("[cartruth]
        // SH"); tools/dev/car_truth.pl lines them up (docs/ARCHITECTURE.md "Remote cars: where they really are").
        // jeep_after_sim blends adjacent poses for drawing. Use the fixed
        // tick's body and wheels together with that tick's velocities.
        static const bool trace=std::getenv("VIBE_LOG_CAR_TRUTH")!=nullptr;
        PhysicsWorld::VehicleState tick;
        bool converging=false;
        if (local && J.driving) {
            for (const auto* other:eng.jeep_all_) {
                if (other==&J || !other->net_driven || other->net_mine || !other->posed || other->net_prediction_s<0) continue;
                const auto p=other->st.body[3]-J.st.body[3];
                const auto v=other->st.velocity-J.st.velocity;
                if (net::approaching_driver(p.x,p.z,v.x,v.z)) { converging=true; break; }
            }
            if (J.net_last_brake!=J.braking() || std::abs(J.net_last_steer-J.st.steer)>.045f)
                J.net_send=0;
        }
        const bool capture=local && (trace || J.net_send<=dt) && eng.physics_->vehicle_state(tick);
        const auto& state=capture ? tick:J.st;
        if (trace && glm::length(state.velocity) > 0.5f) {      // where a car simulated here is, every frame; the receiver: where it is shown (tools/dev/car_truth.pl)
            const double wall = stamp * 1000.0 + (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count() - glfwGetTime() * 1000.0);
            log::infof("[cartruth] TX %.3f %zu %.3f %.3f %.3f %.2f", wall, i, double(state.body[3].x), double(state.body[3].y), double(state.body[3].z), double(glm::length(state.velocity)));
        }
        // (live: it moves - driven or rolling here, or struck and sliding: cars_collide)
        bool live = &J == eng.jeep_ && J.spawned && (J.driving || glm::length(J.st.velocity) > 0.15f);
        if (&J != eng.jeep_ && eng.cars_x_) {
            if (auto it=eng.cars_x_->shove.find(&J); it!=eng.cars_x_->shove.end()) {
                const auto& shove=it->second;
                // The solver can stop or reverse the centre in one tick
                // while the chassis is still rotating about the contact.
                live=shove.claim>0 || glm::length(shove.v)>.03f || std::abs(shove.w)>.03f ||
                     glm::length(J.st.velocity)>.05f || glm::length(J.st.angular_velocity)>.05f;
            }
        }
        J.net_send -= dt;
        // Cover closing traffic and the collision. Distant traffic keeps its cadence.
        const bool impact=live && &J==eng.jeep_ && J.driving && eng.physics_->vehicle_has_pair();
        const float interval=(impact || converging) ? 1.f/60.f : (live ? 1.f/30.f:1.f);
        if (live) J.net_send=std::min(J.net_send,interval);
        if (J.net_send > 0.0f) continue;
        J.net_send=std::max(0.f,J.net_send+interval);
        net::CarState c;
        c.car = uint8_t(i);
        c.key = J.net_key;                                       // (A CAR'S KEY: which car the number is)
        const glm::mat4& B = state.body;
        const glm::quat q = glm::normalize(glm::quat_cast(glm::mat3(B)));
        const glm::mat4 inv = glm::inverse(B);
        for (int k = 0; k < 3; ++k) { c.p[k] = B[3][k]; c.v[k] = state.velocity[k]; c.w[k] = state.angular_velocity[k]; }
        c.q[0] = q.x; c.q[1] = q.y; c.q[2] = q.z; c.q[3] = q.w;
        c.steer = state.steer;
        c.flags = uint8_t((J.driving ? net::kCarDriven : 0) | (J.lights_on ? net::kCarLights : 0) | (J.braking() ? net::kCarBrake : 0));
        c.extra = uint8_t((J.siren ? 1 : 0) | (int(std::lround(glm::clamp(J.tip, 0.0f, 1.0f) * 15.0f)) << 1) | (int(std::lround(glm::clamp(J.load, 0.0f, 1.0f) * 7.0f)) << 5));      // (its own work: car_work_tick)
        for (int w = 0; w < 4; ++w) {
            const float travel = (inv * state.wheel[w][3]).y - J.wheel_pos[w].y;
            c.susp[w] = remote_travel(travel, J.wheel_radius, rolling_radius(state,w,J.wheel_radius));
            c.spin[w] = live ? state.wheel_spin[w] : 0.0f;
            if (state.wheel_contact[w]) c.flags |= uint8_t(net::kCarContact0 << w);
        }
        if (stood) c.flags |= net::kCarTeleport;
        J.net_last_brake=J.braking(); J.net_last_steer=c.steer;
        eng.net_->queue_car(c, stamp);
        // VIBE_TEST_CAR_ECHO=1: what a receiver makes of this state against what is drawn here
        // (the wheels' places and axles, and which way they roll) - once a second.
        if (static const bool echo = std::getenv("VIBE_TEST_CAR_ECHO") != nullptr; echo && live) {
            static float roll_prev[4] = { 0, 0, 0, 0 };
            const net::CarState r = net::unpack_car(net::pack_car(c));
            const auto* damage = eng.cdmg_ ? eng.cdmg_->car(J,false) : nullptr;
            auto echo_state = state;
            echo_state.steer = r.steer;
            float worst_p = 0.0f, worst_ax = 0.0f, rate[4];
            for (int w = 0; w < 4; ++w) {
                echo_state.suspension[w] = r.susp[w];
                auto& m = echo_state.wheel[w];
                m = jeep_wheel_from(J, B, w, r.steer, r.susp[w], 0.0f);
                if (damage) place_remote_hub(echo_state,w,J.wheel_pos[w],J.wheel_radius,
                                             damage->st.wheel_shift(w,J.wheel_pos[w],J.wheel_radius),
                                             (damage->st.flat & (1u<<w))!=0,0,damage->st.history[w],damage->st.hub_bend[w]);
                worst_p = std::max(worst_p, glm::distance(glm::vec3(m[3]), glm::vec3(state.wheel[w][3])));
                worst_ax = std::max(worst_ax, glm::distance(glm::vec3(m[0]), glm::vec3(state.wheel[w][0])));
                // the drawn wheel's roll: its y axis in the frame of the steered, unrolled wheel
                const glm::vec3 y = glm::vec3(glm::inverse(m) * state.wheel[w][1]);
                const float roll = std::atan2(y.z, y.y);
                rate[w] = std::remainder(roll - roll_prev[w], 6.2831853f);
                roll_prev[w] = roll;
            }
            if (eng.frame_number_ % 30 == 0)
                log::infof("[jeep] echo: wheel place off by %.3f m, axle by %.3f; steer %.2f; roll step %.3f (spin x dt %.3f)",
                           double(worst_p), double(worst_ax), double(c.steer), double(rate[2]), double(c.spin[2] / 30.0f));
        }
    }
}

// A car's wheel from what is sent about it: its place under the body, steered, turned.
// (Jolt's wheel frame with the axle along +x: steering is a turn about y, rolling about x.)
glm::mat4 CarStreamSys::jeep_wheel_from(const JeepState& J, const glm::mat4& body, int w, float steer, float susp, float roll) {
    return body * glm::translate(glm::mat4(1.0f), J.wheel_pos[w] + glm::vec3(0.0f, susp, 0.0f)) *
           glm::rotate(glm::mat4(1.0f), w < 2 ? steer : 0.0f, glm::vec3(0.0f, 1.0f, 0.0f)) *
           glm::rotate(glm::mat4(1.0f), roll, glm::vec3(1.0f, 0.0f, 0.0f));
}

// After the session's update: the cars other machines simulate, where their states put them.
void CarStreamSys::jeep_net_receive(float dt) {
    if (!eng.net_) return;
    for (const net::RemoteCar& rc : eng.net_->cars()) {
        if (!rc.fresh) continue;
        // (A CAR'S KEY: the sender's number names the car only when that car here has the state's key - else the car
        //  with that key, wherever it is in this list; none: left alone, never drawn on another car)
        const int ci = net::car_index_for(rc.state.key, int(rc.car), int(eng.jeep_all_.size()), [&](int i) { return eng.jeep_all_[size_t(i)]->net_key; });
        if (ci != int(rc.car)) {
            static std::vector<uint32_t> told;
            const uint32_t id = (uint32_t(rc.car) << 16) | rc.state.key;
            if (std::find(told.begin(), told.end(), id) == told.end() && told.size() < 256) {
                told.push_back(id);
                if (ci < 0) log::warnf("[net] car %d of %08X (key %04X) is no car here: its states are left alone", int(rc.car), rc.sender, unsigned(rc.state.key));
                else log::infof("[net] car %d of %08X (key %04X) is number %d here", int(rc.car), rc.sender, unsigned(rc.state.key), ci);
            }
        }
        if (ci < 0) continue;
        JeepState& J = *eng.jeep_all_[size_t(ci)];
        const net::CarState& s = rc.state;
        const bool driven = (s.flags & net::kCarDriven) != 0 && rc.age < 3.0;
        if (&J == eng.jeep_ && eng.sys<CarSeatsSys>().car_entry_busy()) {
            // During the walk to the seat the car is spawned here, but the
            // driver flag is only set at the end of the animation. A parked
            // heartbeat must not remove the chassis underneath the entrant.
            if (!driven) continue;
            eng.sys<CarSeatsSys>().car_entry_cancel();
        }
        if (J.net_mine) {
            // Two machines with the same car. Old news (it was theirs before it became ours) is
            // passed over. Otherwise whoever sits in it has it; both sitting in it (they got in
            // in the same moment): the lower id, the same answer on both machines.
            if (rc.age > 3.0) continue;
            if (!driven && eng.cars_x_) { const auto sh = eng.cars_x_->shove.find(&J); if (sh != eng.cars_x_->shove.end() && sh->second.claim > 0.0f) continue; }      // (struck and taken over a moment ago: cars_collide)
            if (J.driving && (!driven || eng.net_->id() < rc.sender)) continue;
            J.net_mine = false;
            if (J.driving && &J == eng.jeep_) eng.jeep_use(true);                  // (out of it)
        }
        if (&J == eng.jeep_ && J.spawned) {                                // (no longer simulated here)
            if (J.patch_busy && J.patch_job.valid()) J.patch_job.wait();
            J.patch_busy = false;
            eng.physics_->vehicle_remove();
            J.spawned = false;
        }
        const bool jump = rc.teleported || J.net_owner != rc.sender || !J.posed;
        J.net_owner = rc.sender;
        J.net_driven = driven;
        J.net_jump = jump || (s.flags & net::kCarTeleport);
        J.net_prediction_s = 0;
        if (s.flags & net::kCarDriven) {
            J.net_prediction_s = rc.buf.contact_current(rc.shown_ms, rc.age)
                ? float(std::clamp((rc.shown_ms - rc.buf.snaps.back().t) * .001, 0., .25)) : -1.f;
        }
        const PhysicsWorld::VehicleState prev = J.st;
        glm::mat4 B = glm::mat4_cast(glm::quat(s.q[3], s.q[0], s.q[1], s.q[2]));
        B[3] = glm::vec4(s.p[0], s.p[1], s.p[2], 1.0f);
        // During the round trip, an extrapolated pre-impact packet drives
        // through the local car. Use only the part of its position error
        // along the locally solved change of speed. Once speeds agree, the
        // incoming state has caught up and is the sole source again.
        bool predicted_contact=false;
        if (driven && !J.net_jump && rc.extrapolated && J.net_prediction_s>=0 && eng.physics_) {
            glm::mat4 contact(1);
            glm::vec2 speed(0);
            if (eng.physics_->vehicle_partner_motion(uint32_t(ci),contact,speed)) {
                const glm::vec2 dv=speed-glm::vec2(s.v[0],s.v[2]);
                predicted_contact=true;
                if (J.net_contact_since<0) J.net_contact_since=rc.shown_ms;
                // The network update runs before this frame's physics ticks.
                // Compare positions at the same instant, then fade out when
                // the samples cover the driver's actual post-impact motion.
                const float ahead=std::clamp(dt+eng.physics_accumulator_,0.f,.030f);
                const glm::vec2 offset=glm::vec2(contact[3].x-B[3].x,contact[3].z-B[3].z)+speed*ahead;
                const auto correction=car_crash::peer_visual_shift(offset,dv,J.net_prediction_s,
                    float(rc.buf.snaps.back().t-J.net_contact_since)*.001f);
                B[3].x+=correction.x;
                B[3].z+=correction.y;
            }
        }
        if (!predicted_contact) J.net_contact_since=-1;
        J.st.body = B;
        J.st.velocity = glm::vec3(s.v[0], s.v[1], s.v[2]);
        J.st.angular_velocity = glm::vec3(s.w[0], s.w[1], s.w[2]);
        J.st.steer = s.steer;
        const auto* damage = eng.cdmg_ ? eng.cdmg_->car(J,false) : nullptr;
        for (int w = 0; w < 4; ++w) {
            J.st.wheel_contact[w] = (s.flags & (net::kCarContact0 << w)) != 0;
            J.st.wheel_spin[w] = s.spin[w];
            // (the wheels' turn is carried on here from their speed: a wheel goes round several
            //  times between two states, so its angle cannot be sent and blended)
            J.net_roll[w] = std::remainder(J.net_roll[w] - s.spin[w] * dt, 6.2831853f);       // (the mesh's frame turns the other way to Jolt's wheel angle)
            J.st.suspension[w] = s.susp[w];
            J.st.rolling_scale[w] = 0;
            if (damage) place_remote_hub(J.st,w,J.wheel_pos[w],J.wheel_radius,
                                         damage->st.wheel_shift(w,J.wheel_pos[w],J.wheel_radius),
                                         (damage->st.flat & (1u<<w))!=0,J.net_roll[w],damage->st.history[w],damage->st.hub_bend[w]);
            else J.st.wheel[w] = jeep_wheel_from(J, B, w, s.steer, s.susp[w], J.net_roll[w]);
        }
        J.lights_on = (s.flags & net::kCarLights) != 0;
        J.siren = (s.extra & 1) != 0; J.tip = float((s.extra >> 1) & 15) / 15.0f; J.load = float(s.extra >> 5) / 7.0f;      // (its own work: car_work_tick)
        J.brake_in = (s.flags & net::kCarBrake) ? 1.0f : 0.0f;
        J.body_prev = jump ? B : prev.body;
        J.posed = true;
        eng.sys<CarSeatsSys>().jeep_place(J, jump ? J.st : prev, dt);
        eng.sys<CarLampsSys>().jeep_marks(J, dt);
        if (static const bool tr = std::getenv("VIBE_LOG_CAR_TRUTH") != nullptr; tr && glm::length(J.st.velocity) > 0.5f) {      // (where it is shown: jeep_net_send's TX lines)
            const double wall = eng.frame_clock_s_ * 1000.0 + (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count() - glfwGetTime() * 1000.0);
            if (rc.extrapolated && !rc.buf.snaps.empty() && rc.shown_ms-rc.buf.last_impact_ms<2000.) {
                const auto& raw=rc.buf.snaps.back().s;
                log::infof("[cardrift] %.3f %d %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f",
                    wall,int(rc.car),raw.p[0],raw.p[2],raw.v[0],raw.v[2],s.p[0],s.p[2],rc.buf.drift[0],rc.buf.drift[2],
                    rc.buf.smooth.corr[0],rc.buf.smooth.corr[2],rc.shown_ms-rc.buf.snaps.back().t);
            }
            log::infof("[cartruth] SH %.3f %d %.3f %.3f %.3f %.2f %d %.1f", wall, int(rc.car), double(B[3].x), double(B[3].y), double(B[3].z), double(glm::length(J.st.velocity)), int(rc.extrapolated), rc.buf.snaps.empty() ? 0.0 : rc.buf.snaps.back().t - rc.shown_ms);
        }
        if (static const bool lg = std::getenv("VIBE_LOG_JEEP") != nullptr; lg) {
            // (how evenly it moves here. A frame's step against speed x time: `off`. A steady
            //  difference is a car shown a per cent slow or fast while the delay or the sender's
            //  clock is brought in line - nobody sees that. What is seen as a jerk is that
            //  difference CHANGING from one frame to the next: `worst`.)
            static float worst = 0.0f, off_last = 0.0f;
            static double shown_last = 0.0;
            const float off = glm::length(glm::vec3(B[3]) - glm::vec3(prev.body[3])) - glm::length(J.st.velocity) * dt;
            const float err = std::abs(off - off_last);
            off_last = off;
            if (!jump) worst = std::max(worst, err);
            if (static const char* lv = std::getenv("VIBE_LOG_JEEP_NET"); lv && lv[0] == '2')
                log::infof("[jeep] SH %.3f %.4f %.4f %.4f %.3f %.3f %.3f %.3f", rc.shown_ms, double(s.p[0]), double(s.p[1]), double(s.p[2]), double(s.v[0]), double(s.v[1]), double(s.v[2]), double(dt) * 1000.0);
            if (!jump && err > 0.01f && std::getenv("VIBE_LOG_JEEP_NET"))
                log::infof("[jeep] net step off by %.3f m: frame %.2f ms, shown time moved %.2f ms, extrapolated %d, newest state %.1f ms ahead, %zu states",
                           double(err), double(dt) * 1000.0, rc.shown_ms - shown_last, int(rc.extrapolated), rc.buf.snaps.empty() ? 0.0 : rc.buf.snaps.back().t - rc.shown_ms, rc.buf.snaps.size());
            shown_last = rc.shown_ms;
            if (eng.frame_number_ % 60 == 0) {
                log::infof("[jeep] remote car %d from %08X: pos (%.1f, %.2f, %.1f) %.1f km/h driven %d, a frame's step changed by %.3f m at most",
                           int(rc.car), rc.sender, double(B[3].x), double(B[3].y), double(B[3].z), double(glm::length(J.st.velocity) * 3.6f), int(driven), double(worst));
                worst = 0.0f;
            }
        }
    }
}

}  // namespace vibe
