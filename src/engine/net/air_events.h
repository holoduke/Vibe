#pragma once
#include <cstdint>

namespace vibe::net {
// Low byte of an Air event. The next byte identifies the aircraft.
enum AirEv : uint32_t { EvGun = 1, EvBomb, EvFlares, EvMslLaunch, EvMslEnd, EvMslDecoy, EvPlaneHit, EvPlaneHp, EvHostile, EvAaDown };
}
