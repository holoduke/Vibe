#pragma once
// A FACE FROM MANY (2027-01-01; docs/systems/characters.md "A face from many"). The owner: "randomized faces ... it's a bit too
// similar right now". Fifty heads played everybody. Each of them is now known as a way from the mean face (assets/people_mh/faces.mix,
// tools/character/face_fields.py), so a person wears the nose of one, the jaw and mouth of another and the cheeks and brow of a third
// on the head he had: fifty heads make some hundred thousand faces a sex.
//
// And as all heads have the same picture layout, he also has the skin of another (with most of the face that belongs to it, and the
// colour of that one's hair), and the haircut of yet another, carried over from head to head; a beard is worn or shaved off.
//
// A person's recipe comes from his number - the same person on every machine and every time he is seen. What it makes of his head is
// worked out once (bake, a worker, ~2 ms) into small fields of moves over boxes round it; shaders/face_mix.glsl looks them up for each
// vertex of the head, its eyes, teeth, brows, beard and hair.
#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vibe::facemix {

constexpr float kMost = 0.0125f;      // no part of a face moves farther than about this
constexpr float kEyeMost = 0.002f;    // the eyes: as one piece, and hardly (they turn about a joint that stays)

struct Head {
    std::string name;
    int       layer = 0;              // (an identity in uniform and off duty: one head, one layer)
    bool      woman = false;
    glm::vec3 eye{ 0.0f };            // the left eye's centre
    float     size = 1.0f;            // a place of the mean face = size x a place here + shift (+ the field D)
    glm::vec3 shift{ 0.0f };
    std::array<uint32_t, 3> scalp{};  // his hair files' indices, per level, that are hair of the head: the beard comes after them
    uint32_t  hair = 0;               // kHair | kChains | kBeard
    bool      trimmed = false;        // (cut for a helmet: the same person off duty has the whole haircut)
};
constexpr uint32_t kHair = 1, kChains = 2, kBeard = 4;      // has hair cards; some hang on chain bones of his own (they stay his); has a beard
// The boxes of the baked fields (shaders/face_mix.glsl has the same numbers)
struct Box {
    int n[3];
    glm::vec3 lo, hi;
    float range;                      // metres at 511
    size_t texels() const { return size_t(n[0]) * size_t(n[1]) * size_t(n[2]); }
};
inline const Box kFaceBox{ { 16, 44, 28 }, { 0.0f, 1.580f, -0.175f }, { 0.100f, 1.900f, 0.065f }, 0.016f };
inline const Box kHairBox{ { 10, 30, 20 }, { 0.0f, 1.440f, -0.190f }, { 0.180f, 2.020f, 0.190f }, 0.060f };
struct Cast {
    int nx = 0, ny = 0, nz = 0, layers = 0;
    glm::vec3 lo{ 0.0f }, hi{ 1.0f };
    float range_d = 0.0f, range_g = 0.0f;
    std::vector<Head> heads;
    std::vector<uint32_t> texels;     // layers x (D, G) x nz ny nx: spline coefficients, 3 x 10 bits
    bool ok() const { return !heads.empty() && !texels.empty(); }
    size_t brick() const { return size_t(nx) * size_t(ny) * size_t(nz); }
    int find(std::string_view name) const;
};
// false: not such a file, or cut short (`out` is empty then)
bool read(std::span<const uint8_t> file, Cast& out);

enum Part { Nose, Lower, Middle, kParts };      // the nose; jaw, chin and mouth; cheeks, temples and brow
struct Recipe {
    int   own = -1;                             // a head's number in Cast::heads
    int   skin = -1;                            // whose skin he has (his own, often)
    int   hair = -1;                            // whose haircut; -1: cropped to what is painted on the skin
    bool  beard = false;                        // his own, worn (only who has one)
    std::array<int, kParts> from{ -1, -1, -1 };     // whose
    std::array<float, kParts> much{};               // 0 his own .. 1 wholly the other's
};
// `hat`: he wears one with this outfit - his own hair, cut for it.
Recipe recipe(const Cast& c, int own, uint32_t person, bool hat = false);

// How much each part counts at a place of the mean face (their sum is 1 in the face, 0 at the hair, the ears, the neck).
glm::vec3 parts_at(glm::vec3 q);
// A field of the file at a place: which = 0 D, 1 G.
glm::vec3 look(const Cast& c, int layer, int which, glm::vec3 p);
// The recipe's moves over kFaceBox, as spline coefficients. `full`: a fuller face (1) or a leaner one (-1), body_type.h.
void bake(const Cast& c, const Recipe& r, std::span<uint32_t> out, float full = 0.0f);
// The way of each place round the head of `from` to the same place round the head of `to`, over kHairBox.
void bake_hair(const Cast& c, int from, int to, std::span<uint32_t> out);
// (for who bakes a field of his own: a node's place; the coefficients whose spline goes through these values, packed - f is used up)
glm::vec3 place(const Box& b, int x, int y, int z);
void fit_spline(const Box& b, std::vector<glm::vec3>& f, std::span<uint32_t> out);
// What the shader reads from a baked field at a place.
glm::vec3 moved(const Box& b, std::span<const uint32_t> baked, glm::vec3 p);

}  // namespace vibe::facemix
