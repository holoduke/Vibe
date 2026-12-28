#pragma once
// A player as the network carries him (engine/net/net_state.h has everything else: the packed form, events, cars,
// the buffers). This struct alone is what vk_engine.h needs of the network code - every drawn body holds one by value -
// so it has a header of its own: a change to an event or a packet no longer rebuilds the whole engine
// (docs/systems/build-and-release.md "Build speed"). A new field here still does: keep to what a player's state is.
#include <cstdint>

namespace vibe::net {

struct PlayerState {
    float px = 0, py = 0, pz = 0;              // AABB centre (Player::position)
    int8_t fine_x = 0, fine_z = 0;            // centimetres left over at planetary distances
    float vx = 0, vy = 0, vz = 0;
    float yaw = 0, pitch = 0;                  // the AIM, from the eye to what the crosshair is on (first person: the view). Not the hips: body_drive.h Facing turns them, on every machine by the same rule (protocol 56)
    float crouch = 0;                          // 0 standing .. 1 crawling
    uint8_t flags = 0;                         // kFlag*
    uint8_t health = 100;                      // 0..100
    uint8_t weapon = 0;                        // low bits: 0 Rook, 1 airstrike tablet, 2 rifle, 3 empty hands
    bool pistol = false;                       // Distinguish the sidearm from a rifle without losing a passenger slot.
    uint8_t move = 0;                          // kMove*: the movement keys held (what the player wants, for prediction)
    uint16_t shot_seq = 0;                     // shots fired so far (wraps): recoil survives a lost event
    uint8_t lean = 0;                          // a passenger leaning out of the window: 0 in .. 255 out (car_entry.cpp / the passenger's gun)
    uint16_t ride_key = 0;                     // the key of the car it rides in (protocol 37; the weapon byte's number is only a hint: car_index_for)
    uint8_t body = 0;                          // (protocol 48) who the player is drawn as: 0 the soldier, 1 the MetaHuman man, 2 the woman (settings player_mh; a machine without the files draws the soldier)
    uint8_t outfit = 0;                        // (protocol 54) which of that identity's outfits: 0 its first, k its .outfits file's k-th (0..7; VulkanEngine::player_outfit_now)
    // (protocol 56) what the body is driven by besides (engine/body_drive.h Drive; net_anim.h drive_to_state / drive_from_state):
    float aim_dist = 0;                        // metres from the eye to what the crosshair is on, 0 = not known (on the wire: a byte, 3.4 % steps from 0.3 m to 1.5 km)
    float wish_yaw = 0;                        // the way the keys or the stick ask to go (world yaw; a byte: 1.4 degrees)
    float wish_push = 0;                       // ... and how much of the pace (sprint / crawl / aim: pace_mult) they ask for, 0 = nothing .. 1 (a stick part way, wading)
    // (protocol 53) ON A SEAT (vk_engine/player/seat.cpp; state/player_seat.h seat_from_net): seat - 0x80 on, 0x40 getting up,
    // the low two bits the kind (0 chair, 1 stool, 2 sunbed, 3 towel); seat_t how far he sat down (getting up: how far up), 0..1;
    // the seat's point and the way its sitter faces (PlayerSeat::seat_pos, seat_yaw).
    uint8_t seat = 0;
    float seat_t = 0, seat_x = 0, seat_y = 0, seat_z = 0, seat_yaw = 0;
    uint8_t dance = 0;                         // dancing in the club: 1 + which dance (levels/city/code/party_centre.cpp party_dance_net), 0 not. Everybody sees it on the beat he hears himself. (On the wire: seat_t's byte of one who is on no seat.)
    // Mutually exclusive with sitting and walking. The snapshot carries
    // the canopy controls, not the simulated cloth or its velocities.
    struct Wing {
        bool active = false;
        float lines = 0, fill = 0, left = 0, right = 0, front = 0;
        float bank = 0, pitch = 0, lean = 0, swing = 0;
    } wing{};
};

}  // namespace vibe::net
