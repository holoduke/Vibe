#pragma once
// THE WALKER'S TEST COURSE (2026-12-26): places and keys from a file, one case after the other in one run, with every frame's
// numbers in a table and pictures of each case - how the player goes over, along or into things (game/vault.h, stairs, kerbs,
// furniture). VIBE_TEST_COURSE=<frame>,<file>[,<table>] (run without VIBE_TEST_HOLD: NOHOLD=X=1 bash tools/dev/run.sh ...).
// The file, one line each (# a comment):
//   origin <x> <y> <z>                           what the cases' places are measured from (a place's own origin)
//   (a yaw of 900 + d: turned to the nearest rail or wall of a road and put d m before it)
//   case <name> <x> <y> <z> <yaw deg> <keys> <wait s> <keys s> [<picture camera, as VIBE_TEST_TPS_ORBIT> [<frames a picture>]]
// y: the feet; `g`: on the ground there. Yaw 0 looks at -z, 90 at +x. The keys: f b l r, s sprint, w a walk (the stick at 45 %),
// c crouched, any of them with a number only until that second (`f1.2`), j<s> jump at that second (`fsj0.4`), t<deg/s> turning all the while (`ft40`). `wait`: standing there first (a place far off streams in).
// The table (default build/trshot/course.tsv): case, second, feet, speed, grounded, vault, drawn hips, ankles and hands (world), the water there,
// and while he goes over a barrier how far the nearest part of his legs is from it (m, as thick as legs are; below 0: in it) and which part.

#include <glm/glm.hpp>
#include <cstdint>
#include <string>

namespace vibe { struct InputFrame; }
namespace vibe::game { struct Player; }

namespace vibe::walk_course {

bool on();
float rail_ahead();      // (the case just begun asks for a rail this far before him; -1: no)
// This frame's keys, and at a case's first frame the player put there (true: he was moved). `orbit`: the picture's camera of the case.
// `ground(x, z)`: the ground for `g`. `shot`: a picture asked for this frame (else empty)
bool keys(InputFrame& in, game::Player& p, uint64_t frame, std::string& orbit, std::string& shot, float (*ground)(void*, float, float), void* user);
// After the pose: the drawn joints' places in the world
struct Drawn { glm::vec3 hips{0}, ankle[2]{}, hand[2]{}, thigh[2]{}, knee[2]{}, toe[2]{}, neck{0}; const char* clip = "-"; int mb_state = 0; bool mb_model = false; float water = 0.0f; };
void after(const game::Player& p, const Drawn& d);

}  // namespace vibe::walk_course
