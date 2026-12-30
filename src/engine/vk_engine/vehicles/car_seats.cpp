// Who sits where: hips, hands and feet of the driver and the passengers.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/speedboats.h"

namespace vibe {

// The seat beside the driver: the driver's, mirrored to the other side. The hands lie on the knees.
bool CarSeatsSys::jeep_passenger_seat(int car, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) const {
    if (car < 0 || size_t(car) >= eng.jeep_all_.size() || !eng.jeep_all_[size_t(car)]->posed) return false;
    const JeepState& J = *eng.jeep_all_[size_t(car)];
    const glm::vec3 seat(-J.hip.x, J.hip.y, J.hip.z);
    hip = J.st.body * glm::translate(glm::mat4(1.0f), seat);
    hand_l = glm::vec3(J.st.body * glm::vec4(seat + glm::vec3(-0.17f, 0.14f, -0.36f), 1.0f));
    hand_r = glm::vec3(J.st.body * glm::vec4(seat + glm::vec3( 0.17f, 0.14f, -0.36f), 1.0f));
    legs = J.legs;
    if (more) jeep_seat_feet(J, true, *more);
    return true;
}

// WHERE A CAR HAS ITS OCCUPANT'S FEET AND BACK (the car's file: JeepState::pedal ..). The
// driver: the right foot's ball on the accelerator's pad, its heel on the floor behind it; the
// left foot on the floor beside the pedals, the toes up the footwell's slope. Beside the
// driver: both feet so, in front of that seat. Nothing where the file does not say.
void CarSeatsSys::jeep_seat_feet(const JeepState& J, bool passenger, anim::CharacterAnimationInput::SeatExtras& e) {
    e.back = J.back_deg;
    if (!J.has_feet) return;
    const glm::mat4& B = J.st.body;
    auto w = [&](glm::vec3 p) { return glm::vec3(B * glm::vec4(p, 1.0f)); };
    const float foot = 0.19f;                                   // heel to the ball of the foot
    const glm::vec3 toes(0.0f, foot * 0.42f, -foot * 0.907f);   // (a resting foot: 25 degrees up)
    e.feet = true;
    if (passenger) {
        for (int s = 0; s < 2; ++s) {
            const glm::vec3 heel(-J.hip.x + (s == 0 ? -0.11f : 0.11f), J.floor_y, J.foot_rest.y);
            (s == 0 ? e.heel_l : e.heel_r) = w(heel);
            (s == 0 ? e.ball_l : e.ball_r) = w(heel + toes);
        }
        return;
    }
    const float rise = glm::clamp(J.pedal.y - J.floor_y, 0.02f, foot * 0.9f);
    const glm::vec3 heel_r(J.pedal.x, J.floor_y, J.pedal.z + std::sqrt(foot * foot - rise * rise));
    e.heel_r = w(heel_r);
    e.ball_r = w(glm::vec3(J.pedal.x, J.floor_y + rise, J.pedal.z));
    const glm::vec3 heel_l(J.foot_rest.x, J.floor_y, J.foot_rest.y);
    e.heel_l = w(heel_l);
    e.ball_l = w(heel_l + toes);
}

// The local player riding beside another player's driver: carried with the car, eye at the
// seat's head height. (Called after the simulation, so the walk's own step - gravity - does
// not show: the place is the seat's, every frame.)
void CarSeatsSys::jeep_ride_place() {
    if (eng.jeep_ride_ < 0) return;
    if (size_t(eng.jeep_ride_) >= eng.jeep_all_.size() || !eng.jeep_all_[size_t(eng.jeep_ride_)]->posed) { eng.jeep_ride_ = -1; return; }
    const JeepState& J = *eng.jeep_all_[size_t(eng.jeep_ride_)];
    const glm::vec3 eye(ride_hip(eng.jeep_ride_, eng.ride_lean_) * glm::vec4(0.0f, 0.74f, 0.0f, 1.0f));      // (leaned out: the head out of the window - car_entry.cpp)
    (void)J;
    eng.player_.position = eye - (eng.player_.eye_position() - eng.player_.position);
    eng.player_.velocity = J.st.velocity;
    eng.player_.on_ground = true;
    eng.prev_player_position_ = eng.player_.position;
    {   // (the side window being wound down: a parked car is not placed every frame - car_entry.cpp ride_lean_layer)
        static float last_wd = -1.0f;
        JeepState& R = *eng.jeep_all_[size_t(eng.jeep_ride_)];
        const float wd = R.win_down[0] + R.win_down[1];
        if (wd != last_wd) { last_wd = wd; jeep_place(R, R.st, 0.0f); }
    }
    ride_check_bump();
    ride_test_view();
}

// The seat of the car a player drives (another player's: multiplayer.cpp poses them in it).
bool CarSeatsSys::jeep_seat_of(uint32_t player, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) const {
    for (const JeepState* c : eng.jeep_all_)
        if (c->posed && c->net_owner == player && c->net_driven) { jeep_seat(*c, hip, hand_l, hand_r, legs, more); return true; }
    if (player && eng.sys<SpeedboatsSys>().boat_seat(player, hip, hand_l, hand_r, legs, more)) return true;      // (... or at a speedboat's wheel)
    return false;
}

// (`more`: for a body that is fitted to the car itself - CharacterAnimationInput::SeatExtras.
//  The hands are then points ON the rim, at a quarter to three, and the wheel's frame, the
//  feet's places and the backrest's lean come with them.)
void CarSeatsSys::jeep_seat(const JeepState& J, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) {
    const glm::mat4& B = J.st.body;
    hip = B * glm::translate(glm::mat4(1.0f), J.hip);
    // The wheel's own frame: +z along the column toward the driver. The hands hold the rim at
    // ten to two and go round with it - up to a third of a quarter turn, then the wheel slides through them.
    const glm::mat4 W = B * glm::translate(glm::mat4(1.0f), J.steering_hub) *
                        glm::rotate(glm::mat4(1.0f), glm::radians(-J.steering_tilt), glm::vec3(1.0f, 0.0f, 0.0f));
    const float phi = glm::clamp(J.steer_wheel * 9.0f, -1.5f, 1.5f);
    // (2026-11-27, "when turning the arms are blocking the entire camera view": the hands went
    //  round with the rim the whole 86 degrees - at full lock one hand was at the top of the
    //  wheel, its arm across the eye's line. They now go with it 34 degrees, then the rim slides
    //  through them: the high hand stays well under the wheel's top.)
    // (a yoke has no rim to slide: the hands stay on its grips, all the way)
    const float hphi = J.yoke ? phi : glm::clamp(phi, -0.60f, 0.60f);
    auto at = [&](float deg) {
        const float th = glm::radians(deg) + hphi;
        return glm::vec3(W * glm::vec4(J.rim_r * std::cos(th), J.rim_r * std::sin(th), 0.07f, 1.0f));
    };
    hand_l = at(160.0f);
    hand_r = at(20.0f);
    legs = J.legs;
    if (more) {
        auto rim = [&](float deg) {
            const float th = glm::radians(deg) + hphi;
            return glm::vec3(W * glm::vec4(J.rim_r * std::cos(th), J.rim_r * std::sin(th), 0.0f, 1.0f));
        };
        hand_l = rim(J.yoke ? 177.0f : 172.0f);
        hand_r = rim(J.yoke ? 3.0f : 8.0f);
        more->wheel = true;
        more->hub = glm::vec3(W[3]);
        more->axis = glm::vec3(W[2]);
        more->steer = -phi / 1.5f;
        jeep_seat_feet(J, false, *more);
    }
}

bool CarSeatsSys::jeep_driver(glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) const {
    if (!has_driven_pose(eng.jeep_)) return false;
    jeep_seat(*eng.jeep_, hip, hand_l, hand_r, legs, more);
    return true;
}

}  // namespace vibe
