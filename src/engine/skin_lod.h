#pragma once
// LEVELS OF DETAIL FOR PEOPLE (2027-01-02, the owner: "we need many people and still high fps", "make sure we have proper lod for people").
//
// A person has three sets of files - whole, a third, a twentieth of the points - and was drawn with all of one of them: 44 000 points from a nose away
// to four and a half metres, 15 000 from there to fourteen. A crowd drew three million points, half of them hair. Here every mesh of every set gets up
// to kLevels coarser index lists over THE SAME VERTICES, each with the error it makes in metres (engine/mesh_lod.h does the same for things; the
// skinning, the face shapes and the cloth see the vertices they know). What is drawn is the coarsest list whose error is under kPx pixels on the screen:
// the detail follows the size on the screen step by step and no step shows.
//
// What is different from a thing's levels:
//   * nothing is joined across a seam: a person's picture coordinates carry what the surface is (4 x region + u: skin, shirt, hair), and a triangle from one
//     to the other would run through all the pictures between;
//   * hair is some hundreds of loose cards. Cards are made simpler along their length, never let go and never narrowed: a level that lost more than
//     kKeepArea of the surface ends the chain (thin hair is seen sooner than a corner in a curl);
//   * short hair is thousands of cards of two triangles each: nothing in one to take away. There a level draws one card in two, in four, in eight - every
//     other one along a curve through the head, so no place goes bare -, each as much larger as its neighbours are missing. Those larger cards are points of
//     their own, after the file's (`copy_of`, `copy_at`): a hair the face shapes write (face_morph.cpp) is drawn whole, they know only the file's points;
//   * a hair file holds the hair of the head first and the beard after it (engine/face_mix.h draws one without the other): each level keeps that order,
//     and `before` says how many of its indices belong to the first part.
//
// Made once a mesh on a worker, kept in cache/skl_<hash>.bin.
#include "engine/mesh.h"

#include <cstdint>
#include <vector>

namespace vibe::skinlod {

constexpr int   kLevels = 6;
constexpr float kPx = 0.6f;              // pixels: the error that may be drawn
constexpr float kHeadPart = 0.15f;       // of it for a head: a lip or a lid three millimetres back is under a pixel too, and the teeth and the whites shine through it
constexpr float kKeepArea = 0.90f;       // of the surface of the mesh itself, in every level

struct Lods {
    std::vector<uint32_t> indices;       // the levels, back to back
    uint32_t first[kLevels] = {}, count[kLevels] = {}, before[kLevels] = {};
    float    error[kLevels] = {};        // m
    int      levels = 0;
    std::vector<uint32_t>  copy_of;      // points after the mesh's own: like this one of it ...
    std::vector<glm::vec3> copy_at;      // ... but here
};

// split: how many of `indices` belong to the first part (the count: all of it).
Lods build(const Vertex* verts, size_t vertex_count, const uint32_t* indices, size_t index_count, size_t split);
Lods cached(const Vertex* verts, size_t vertex_count, const uint32_t* indices, size_t index_count, size_t split);

// The level to draw: -1 the mesh itself. px_m: pixels a metre covers where it stands.
inline int pick(const float* error, int levels, float px_m, float px = kPx) {
    for (int k = levels - 1; k >= 0; --k) if (error[k] * px_m < px) return k;
    return -1;
}

}  // namespace vibe::skinlod
