#pragma once
// POLICE VOICES, the sound (2026-12-13; the rules: npc/police_voice.h). The wanted system (people/wanted_world.cpp) says
// WHEN - police_voice::say at an officer's moments - and this plays the officer's recording at his head through
// WorldSound, with what the world does to any sound: the distance, what is between, the surroundings' echo.
#include "npc/police_voice.h"

#include <glm/vec3.hpp>
#include <cstdint>
#include <span>
#include <vector>

namespace vibe {
class WorldSound;
namespace npc { struct View; }

namespace police_voice {

// THE HOST (or a game alone): officer `view` (his index in the views) may say a line of this group now - asked of
// npc::voice::Chooser. True: he says it; `said` is what the clients are told (heard()).
// after_s: said that much later (the report to the dispatcher after the arrest).
bool say(uint32_t view, const npc::View& v, npc::voice::Line l, npc::voice::Say* said = nullptr, float after_s = 0.0f);
// A CLIENT: the host's word - that officer says this recording (after that many seconds).
void heard(uint32_t view, int voice, npc::voice::Line l, int clip, float after_s = 0.0f);

// THE MOMENTS (the host): what the wanted system knows, once a frame, and what happened since - watch() turns them into
// lines (police_voice.cpp "THE MOMENTS"): the challenge and the arrest when the officer's duty calls them
// (npc/officer_duty.h: Out::call, Out::arrest_call), the challenge of a fight's first officer within 16 m, the chase when
// the suspect runs, shots, a reload, lost when the search begins or the stars go, in custody after an arrest, an officer down.
struct Suspect { uint32_t id = 0; glm::vec3 feet{0.0f}, vel{0.0f}; int stars = 0, fire_from = 2; bool in_car = false, searching = false; };
struct Told { uint32_t view = 0; npc::voice::Say say; npc::voice::Line line = npc::voice::Line::Challenge; float after_s = 0.0f; };
enum class Note : uint8_t { Shot, Arrested, OfficerDown, Reload, Quiet, Call, ArrestCall };
// Shot: a player fired at `at`. Arrested: a player was arrested at `at`. OfficerDown: an officer was killed at `at`.
// Reload: officer `view` reloads. Quiet: player `view` died or left - nothing is said about his stars going.
// Call: officer `view` challenges the suspect (at.x > 0.5: who sits in a car). ArrestCall: officer `view` begins the arrest.
void gate_warning(glm::vec3 gate, glm::vec3 feet);
void note(Note what, glm::vec3 at, uint32_t view = 0);
// tell: every line that began (the host sends them to the clients).
void watch(std::span<const npc::View> views, std::span<const Suspect> suspects, float dt, std::vector<Told>& tell);
// Once a frame: the speakers follow their officers; recordings of officers near the listener are read (workers).
// ear_vel: the listener's velocity (a voice has no Doppler: its source is given the same).
void tick(WorldSound* ws, std::span<const npc::View> views, glm::vec3 ear, glm::vec3 ear_fwd, glm::vec3 ear_vel, float dt, uint64_t frame);

}  // namespace police_voice
}  // namespace vibe
