// THE CITY'S OWN CODE (engine/level_code.h): the library levels/city/city.dll. Everything the city does that no other place on the
// planet does lives in this folder; the engine knows it only by the systems named below, whose functions do nothing without it.
//
// A part of the engine becomes the city's in three steps:
//   1. src/engine/vk_engine/systems/<part>.h: the functions the engine calls become `virtual .. {}` (what it gives without a city)
//   2. levels/city/code/<part>.h: a system that inherits from it, with the variables and the functions only it uses
//   3. one line here
#include "engine/level_code.h"
#include "engine/systems.h"
#include "engine_stamp.h"
#include "race_game_city.h"
#include "story_city.h"
#include "bus_boards_city.h"
#include "tow_yard_city.h"
#include "strongbox_city.h"
#include "tower_city.h"
#include "cargo_ship_city.h"
#include "yachts_city.h"
#include "balloons_city.h"
#include "airfield_city.h"
#include "power_station_city.h"
#include "party_city.h"
#include "rocket_city.h"
#include "beach_city.h"
#include "spotting_city.h"
#include "city_roads.h"
#include "engine/highway_net.h"

extern "C" __declspec(dllexport) int vibe_level_code(uint64_t game) {
    using namespace vibe;
    if (game != VIBE_ENGINE_STAMP) return 0;
    int n = 0;
    systems::stand_in<RaceGameSys, RaceGameCity>(); ++n;      // the race track: its race, crew, pit and what stands along it
    systems::stand_in<StorySys, StoryCity>(); ++n;            // the storyline: its scenes, their actors, camera, light and sound
    systems::stand_in<BusBoardsSys, BusBoardsCity>(); ++n;      // the bus station's boards
    systems::stand_in<TowYardSys, TowYardCity>(); ++n;      // the recovery yard: the bays, the cars brought in
    systems::stand_in<StrongboxSys, StrongboxCity>(); ++n;      // the metal box in the old cabin
    systems::stand_in<TowerSys, TowerCity>(); ++n;      // the hotel tower's lifts and the apartment as home
    systems::stand_in<CargoShipSys, CargoShipCity>(); ++n;      // the ship that calls at the quay
    systems::stand_in<YachtsSys, YachtsCity>(); ++n;      // the yachts, and the harbour's own life
    systems::stand_in<BalloonsSys, BalloonsCity>(); ++n;      // balloons over the land, kites at the beach
    systems::stand_in<AirfieldSys, AirfieldCity>(); ++n;      // its lamps, the aircraft drawn as parts, their gear, flames and heat, the gliders
    systems::stand_in<PowerStationSys, PowerStationCity>(); ++n;      // its steam and lights, the quarry's lorries and crusher, the diner's jukebox
    systems::stand_in<PartySys, PartyCity>(); ++n;      // the party centre: its evening, guests, show, music and games
    systems::stand_in<RocketSys, RocketCity>(); ++n;      // the space base: the launch, the flight, its camera, fire, smoke and alarm
    systems::stand_in<BeachSys, BeachCity>(); ++n;      // the beach: its bar's evening, music, lamps and lights
    systems::stand_in<SpottingSys, SpottingCity>(); ++n;      // the plane spotters' caravan
    highway::net::planned_by(highway::plan_city_roads); ++n;      // where its main roads run (asked when the land under them changed: city_roads.cpp)
    return n;
}
