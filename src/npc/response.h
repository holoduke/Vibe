#pragma once
#include "npc/car_kinds.h"

namespace vibe::npc {

// Only interpret these looks on a police car. The regular fleet uses
// saloons. Keeping the chassis in the look also preserves it on theft.
enum class Response : uint8_t { Patrol, MilitaryPolice, Armour };
constexpr uint8_t kMilitaryLook = 18 * kCarKinds + kSuv;
constexpr uint8_t kArmourLook = 18 * kCarKinds + kVan;
inline constexpr Response response_of(uint8_t look) {
    return look == kArmourLook ? Response::Armour :
           look == kMilitaryLook ? Response::MilitaryPolice : Response::Patrol;
}
inline constexpr const char* response_name(Response type) {
    return type==Response::Armour ? "armoured carrier" :
           type==Response::MilitaryPolice ? "military police" : "patrol";
}
inline constexpr int response_model(uint8_t look) {
    return kPoliceCar + int(response_of(look));
}
inline constexpr int kMilitaryModel = response_model(kMilitaryLook);
inline constexpr int kArmourModel = response_model(kArmourLook);
inline constexpr const char* kMilitaryDir = "assets/fleet/military_police/suv";
inline constexpr const char* kArmourDir = "assets/fleet/armoured/van";

} // namespace vibe::npc
