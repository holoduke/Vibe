#pragma once
// CLOTH THAT IS SIMULATED (2027-01-01; docs/systems/characters.md "Cloth that is simulated"): the nearest people's clothes hang, lag behind
// and fold, on the card (shaders/drape.comp, people/drape_people.cpp). This is what it works on: the net of one cooked body's garments -
// a particle where the cloth's vertices meet, its neighbours in order round it, and how far it may go (assets/people_mh/cloth.room,
// tools/character/cloth_room.py). Pure: made by a worker when somebody in that outfit comes near.
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

namespace vibe::drape {

constexpr uint32_t kRing = 12;             // neighbours a particle at most
constexpr uint32_t kMostParticles = 24576; // one body's (a soldier's gear is 22 thousand)
constexpr uint32_t kMostVertices = 69632;
constexpr float kRoomUnit = 0.00025f;      // the file's quarter millimetres
enum Kind : uint32_t { Free = 0, Along = 1, Fixed = 2 };      // simulated; goes along with the cloth it lies on; as it is skinned

// What the shader reads of a particle (std430, 48 bytes).
struct Particle {
    float    rest[3]; uint32_t room;       // drawn metres; half floats: inward | outward << 16
    float    normal[3]; uint32_t how;      // out of the cloth; neighbours | kind << 8 | part << 12 (Part)
    uint32_t bones, weights, spare[2];
};
static_assert(sizeof(Particle) == 48);
enum Part : uint32_t { Body = 0, ArmL = 1, ArmR = 2 };      // what it hangs on: an arm presses into the cloth of everything but itself

struct Net {
    std::vector<Particle> particles;
    std::vector<uint16_t> ring;            // kRing a particle: a neighbour | 0x8000 when it and the next one (the first after the last) make a
                                           // triangle with it. Kind::Along: three hosts, then their three shares (of 65535)
    std::vector<uint16_t> of;              // per vertex: 1 + its particle; 0: not cloth
    uint32_t free = 0, along = 0, fixed = 0, sewn = 0;      // (sewn: of `along`, the edges of one piece that lie on another)
};

// The part of cloth.room that is `name`'s ("lena_body_shirt"): two bytes a vertex; empty: none, or for another number of vertices.
std::span<const uint8_t> room_of(std::span<const uint8_t> file, std::string_view name, uint32_t vertices);

// How much of each corner of a triangle the place of it nearest to `p` is.
glm::vec3 nearest_of(glm::vec3 p, glm::vec3 a, glm::vec3 b, glm::vec3 c);

// `qchar`: the cooked body's file; `scale`: how large it is drawn. False: no cloth on it, or more than fits.
bool build(std::span<const uint8_t> qchar, float scale, std::span<const uint8_t> room, Net& out);

} // namespace vibe::drape
