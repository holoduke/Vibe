#pragma once
// THE CHUNK STORE: a place's model as blocks on disk, each in up to three TIERS OF DETAIL, read one tier at a time.
// No Vulkan here: tests/test_chunk_store.cpp, tag [chunks].
//
// A place's model is cut into room-sized blocks (package_stream.cpp p_cut_blocks) and each block has its chain of levels
// (engine/mesh_lod.h). But the card held every block WHOLE for as long as the place was in: on a drive through town 440 MB
// were held where the levels drawn needed 100. Now a block can be on the card as
//     tier 0   the block itself and all its levels,
//     tier 1   from the first level with a quarter of its triangles on, with only the corners those use,
//     tier 2   the same from a sixteenth on,
// and moves between them by the level that is drawn of it (`wanted`). The arrays come from ONE FILE PER MODEL under
// cache/chunks, made by the worker that first reads the model, a compressed record per block and tier: nothing of it is
// kept in RAM, and what is needed is read by its offset. The file's name holds a sum over the model as it was read - another
// model, another name; the file before it is deleted.
#include "engine/mesh_lod.h"

#include <cstdint>
#include <string>
#include <vector>

namespace vibe::chunks {

constexpr int kTiers = 3;
constexpr size_t kLeastTris = 400;            // smaller blocks are not worth a record: whole always
constexpr float kFetchAt = 0.70f;             // a finer tier is asked for at this share of the distance it is first drawn at ...
constexpr float kDropAt  = 0.50f;             // ... and given up only when even at half the distance the coarser one would do

struct Arrays {
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;                // the finest list this tier holds
    MeshLods lods;                            // the levels after it, errors counted from the whole block
};
struct Tier {
    uint64_t at = 0; uint32_t bytes = 0;      // its record in the file
    uint32_t verts = 0, idx = 0;
    int first = -1;                           // the level of the whole chain its finest list is (-1: the block itself)
};
struct Chunk {
    int tiers = 0; Tier tier[kTiers];         // (tiers 0: not in the store)
    // the whole chain, to pick a level by without its arrays
    uint32_t whole = 0; int levels = 0;
    uint32_t count[kMeshLods] = {}; float error[kMeshLods] = {};
};

struct Source { const Vertex* verts; size_t vertex_count; const uint32_t* idx; size_t index_count; const MeshLods* lods; };

// One tier's arrays, from the block itself. False: there is no such tier (not smaller enough to be worth it).
bool make_tier(const Source& s, int tier, Arrays& out, int* first = nullptr);

// What the table says of a block (its chain, the tiers it has and the level each starts at), without a file: for geometry
// that is made, not read (the roadside). `keep`: the tiers' arrays, when they are wanted.
Chunk plan(const Source& s, Arrays keep[kTiers] = nullptr);

struct Store {
    std::string path;                         // empty: nothing to read
    std::vector<Chunk> chunks;                // by the caller's block number
    bool read(int chunk, int tier, Arrays& out) const;      // any thread
};
// Opens `<dir>/<name>_<sum>.chunks`, or makes it. Blocks that are to stay whole are given with lods == nullptr.
// Any thread; two makers of the same file: the last rename wins, both files are the same.
bool open_or_make(const std::string& dir, const std::string& name, const std::vector<Source>& blocks, Store& out);

// Which tier a block should have: `at_fetch` / `at_drop` are the levels (mesh_lod pick: -1 whole) it would be drawn at from
// kFetchAt / kDropAt of its distance; `have` the tier it has now (-1: none yet).
int wanted(const Chunk& c, int have, int at_fetch, int at_drop);

}  // namespace vibe::chunks
