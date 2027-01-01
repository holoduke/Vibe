#pragma once
// BODIES OF MANY SHAPES (2027-01-01, the owner: "a human system to have randomized faces, body types etc"; docs/systems/characters.md
// "Body types"). The cast has some fifty bodies, each with its clothes sewn to it. A person's own body is one of them with more or less
// flesh: fat on the belly, the flanks, the hips and the seat, the thighs and the upper arms, the neck; muscle on the shoulders, the chest,
// the back, the arms and the calves. It is a field of moves round the body at rest, straight out from its middle and as much for the
// clothes as for the skin under them, so what lay outside stays outside. Nothing at the hands, the feet and the face (face_mix.h fills
// that out); the joints stay where they are.
#include "engine/face_mix.h"

#include <cstdint>
#include <glm/glm.hpp>
#include <span>

namespace vibe::bodytype {

struct Type {
    float fat = 0.0f;                                  // -1 thin .. 0 as the cast's body is .. 1.6 heavy
    float muscle = 0.0f;                               // 0 .. 1
    float belly = 1.0f, hips = 1.0f, bust = 0.5f;      // where it sits
    bool any() const { return fat != 0.0f || muscle != 0.0f; }
    bool operator==(const Type&) const = default;
};

// The left half's joints of a body at rest (x taken as positive; metres of the cast's files).
struct Joints { glm::vec3 hips, chest, neck, shoulder, elbow, wrist, thigh, knee, ankle; };

enum class Trade : uint8_t { Civilian, Soldier, Police, Worker, Beach, Sport };
// A person's type comes from his number. `girth`: how stout the cast's body is already (the rig's "girth"); `grey`: 0 .. 1, his hair.
Type of(uint32_t person, bool woman, float girth, float grey, Trade trade);

// shaders/face_mix.glsl kBodyBox: the same numbers
inline const facemix::Box kBodyBox{ { 16, 42, 16 }, { 0.0f, 0.050f, -0.320f }, { 0.600f, 1.690f, 0.280f }, 0.090f };

glm::vec3 pad(const Type& t, const Joints& j, glm::vec3 p);                       // the move at a place of the body at rest
void bake(const Type& t, const Joints& j, std::span<uint32_t> out);               // ... over kBodyBox, as spline coefficients
// How much wider the whole of him is, for what only knows one number (people_caps.h capsules).
inline float girth(const Type& t) { return 1.0f + 0.13f * (t.fat > 0.0f ? t.fat : 0.5f * t.fat) + 0.05f * t.muscle; }

}  // namespace vibe::bodytype
