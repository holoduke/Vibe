#pragma once

#include <glm/vec3.hpp>
#include <cstdint>
#include <glm/vec4.hpp>
#include <functional>
#include <string>
#include <vector>

#include "game/collision.h"

namespace vibe::game {

struct Brush {
    glm::vec3 center;
    glm::vec3 size;   // full size on each axis
    glm::vec4 color;  // texture-tint (multiplies the sampled texture)
    glm::vec3 emissive = glm::vec3(0.0f);  // rgb light output (lantern lamps)
    bool full_emissive = false;            // skip diffuse lighting entirely
    // Texture indices into the engine's bound array (-1 = no texture).
    // uv_scale multiplies the per-vertex UV — bigger walls want bigger numbers
    // so the brick/stone repeats at a sensible scale rather than stretches.
    int   tex_albedo = -1;
    int   tex_normal = -1;
    float uv_scale   = 1.0f;
    // Color used when textures are globally disabled. With textures on,
    // `color` is treated as a near-white tint and the texture supplies the
    // actual hue. With textures off there's no texture to tint, so a
    // near-white color reads as boring/glowing flat white. `fallback_color`
    // is the saturated "prototype look" — distinct per-wall hues etc.
    glm::vec4 fallback_color = glm::vec4(0.7f, 0.7f, 0.7f, 1.0f);
};

// Non-box castle geometry (round towers, conical roofs, the gate arch).
// Same vertex layout as the engine's Vertex (pos, normal, uv) so it can be
// uploaded as-is. UVs are pre-scaled to texture repeats (uv_scale = 1).
struct LevelVertex {
    glm::vec3 p;
    glm::vec3 n;
    float u, v;
};
struct LevelMesh {
    std::vector<LevelVertex> verts;
    std::vector<uint32_t>    idx;
    int       tex_albedo = -1;
    int       tex_normal = -1;
    glm::vec3 tint{1.0f};
    glm::vec3 fallback{0.6f};
    glm::vec3 bmin{1e9f}, bmax{-1e9f};
    // World props: world-space triplanar texturing (uv_scale = repeats
    // per metre) instead of vertex UVs; the UVs then carry wind sway
    // (u = sway weight, v = phase) when `sway` is set.
    // GPU vegetation: index of the first leaf-card triangle (cards follow the
    // branches, two triangles each) and their foliage-atlas cell. The ray
    // tracing BLAS puts the cards in a separate, alpha-tested geometry.
    uint32_t card_index_start = 0xFFFFFFFFu;
    int      card_cell = 0;
    // GPU vegetation: the triangles before this index are drawn but left out of the ray-tracing
    // shape (a tree's far roots, which veg.vert lays on the ground where the shape cannot follow:
    // engine/tree_roots.h). 0 = all traced.
    uint32_t rt_index_start = 0;
    glm::vec3 emissive{0.0f};      // self-lit meshes (lantern glass)
    bool  full_emissive = false;
    bool  lit_by_day = false;      // a full-emissive part that glows as much by day (screens, room lights); lantern glass does not
    float show_m = 0.0f;           // > 0: fine detail, drawn only within this many metres of the eye (part_lod.h part_far_cut)
    bool  untraced = false;        // no part in the ray-traced scene: small things no mirror and no shadow misses
    bool  buried = false;          // under the ground (a road's tunnel): not on the far ground's picture of what stands on it (ground_lsd.glsl)
    float point_lamp = 0.0f;       // > 0: its lit surfaces are lamps about this big (m) that have a glow sprite of their own (fx.cpp): under ~2 px the surface fades out and the sprite carries the light (castle_mesh.cpp mesh_part_consts)
    bool  triplanar = false;
    bool  sway      = false;
    float uv_scale  = 1.0f;
    // Depth of the stone relief on this mesh: 1 = as the texture gives it
    // (~20 cm on castle masonry), less for thin or small parts (steps,
    // plinths), 0 = flat.
    float relief    = 1.0f;
    // Screen-space displacement mapping (engine ssdm.cpp): how far the stones stand out (m) -
    // real displaced outlines. 0 = taken from `relief` for masonry with a height texture,
    // none for everything else. (While that pass is on, the part is drawn without the
    // parallax relief, whatever `relief` says.)
    float ssdm      = 0.0f;
    // Kept clean of the paste into the ground (shaders/ground_paste.glsl): a part that stands on a slab or a floor,
    // not on the ground (a place package's `slab` / a material's `clean`; the cars are kept clean their own way).
    bool  clean     = false;
};

struct Level {
    std::vector<Brush> brushes;
    // Mesh parts (castle towers / roofs / arch). Their player collision
    // boxes are appended to `aabbs` AFTER the brush entries (index
    // >= brushes.size()); render_aabbs stays brush-aligned.
    std::vector<LevelMesh> meshes;
    std::vector<collision::AABB> aabbs;  // mirrored from brushes for collision
    // Render-cull AABBs. Identical to `aabbs` for most brushes, but
    // SPOM-wall brushes carry a small per-axis inflation to cover the
    // shell-mapping extrusion done in cube.vert (kShellThickness =
    // 0.04 m along each face normal). MUST NOT be used for physics --
    // inflating the collision box would push the player off the wall.
    std::vector<collision::AABB> render_aabbs;
    // Where the castle wants lamp posts (castle-local base point, arm
    // direction); the engine builds them after the castle is placed.
    struct LampSpot { glm::vec3 base, arm; };
    std::vector<LampSpot> lamp_spots;
    // Small things that stand on the ground and can lose it (a bomb crater under them): lamp
    // posts and gravestones. They are merged into shared meshes, so each records which
    // vertices are its own: the engine collapses those and lets a physics body fall in its
    // place (craters.cpp drop_loose_objects).
    struct Loose {
        int       kind = 0;                 // 0 lamp post, 1 gravestone
        glm::vec3 lo{0.0f}, hi{0.0f};       // its box
        int       aabb = -1;                // its collider in `aabbs` (-1 none)
        int       mesh[3] = { -1, -1, -1 }; // index into `meshes`
        uint32_t  v0[3] = { 0, 0, 0 }, v1[3] = { 0, 0, 0 };
        bool      gone = false;
    };
    std::vector<Loose> loose;
};

// Built-in starter level: floor + four walls + a few obstacle cubes.
Level make_arena(float radius = 30.0f, float wall_height = 8.0f);

// Appends a free-standing stone tower in WORLD space (base = ground point):
// style 0 watchtower, 1 beacon, 2 ruin, 3 two-storey keep. Adds its mesh
// parts and player colliders to the level.
void append_outpost_tower(Level& lv, glm::vec3 base, int style, uint32_t seed);
// The little stone chapel (levels/city/church/church.mesh, built in Blender by
// tools/church/make_church.py). `base` = ground point under its centre; the
// long axis runs along world x, the door faces -x. Returns false if the
// mesh file is missing.
bool append_church(Level& lv, glm::vec3 base);
// Old gravestones (levels/city/church/graves.mesh, tools/church/make_graves.py)
// set out in rows beside the chapel. `ground(x, z)` gives the terrain
// height. Returns how many stones were placed (0 = mesh file missing).
int append_graveyard(Level& lv, glm::vec3 church, const std::function<float(float, float)>& ground);
// ... in two halves (2026-12-13): where each stone goes (the author's tool writes these as the package
// castle_grounds' `grave` marks), and the stones on the ground as it is (the game: each a Loose a crater
// collapses). `model` is a group of levels/city/church/graves.mesh; x z world; us vs its patch of the texture.
struct GravePlace { std::string model; float x = 0, z = 0, yaw = 0, lean = 0, lean_dir = 0, sink = 0, scale = 1, us = 0, vs = 0; };
std::vector<GravePlace> graveyard_layout(glm::vec3 church);
int append_graves(Level& lv, const std::vector<GravePlace>& stones, const std::function<float(float, float)>& ground);
// A Roman stone bridge from `a` to `b` (world space, .y = the deck's height at each end): three
// arches on massive piers, solid abutments, parapets. `width` = clear deck width; `ground` gives
// the terrain height. Adds its mesh and player colliders.
void append_stone_bridge(Level& lv, glm::vec3 a, glm::vec3 b, float width,
                         const std::function<float(float, float)>& ground);
// A .mesh file (the text format the Blender scripts under tools/ write): one group per
// material name, positions as in the file, uv in metres. Empty when the file is missing.
struct MeshGroup { std::string name; LevelMesh mesh; };
// `keep`: only the groups whose names it says yes to (the rest is not even read once the model has its cooked copy).
std::vector<MeshGroup> load_mesh_groups(const char* path, const std::function<bool(const char*)>& keep = {});
// The bridge's deck as a smooth floor (it has no collision boxes): its height at (x, z), or
// -1e9 where (x, z) is not over the deck.
float stone_bridge_deck_height(glm::vec3 a, glm::vec3 b, float width, float x, float z);
// Timber lamp post with a hanging lantern; returns the lantern's centre.
glm::vec3 append_lamp_post(Level& lv, glm::vec3 base, glm::vec3 arm_dir, uint32_t seed);

} // namespace vibe::game
