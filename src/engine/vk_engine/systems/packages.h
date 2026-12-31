#pragma once
// places/package_stream.cpp, places/place_packages.cpp, places/castle_mesh.cpp, places/join_shots.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using PackagesSys = VulkanEngine::Sys<struct PackagesSysTag>;
namespace sector_logic { class Place; struct Program; }
struct PkgLogic { const std::string* id; sector_logic::Place* place; glm::mat4 X, Xi; };      // (X: the place's own frame -> the chart; Xi back)

namespace place_package { struct Package; }
struct PkgNear { const std::string* id; const place_package::Package* p; glm::mat4 X, Xi; };

namespace sector_roads { struct Line; }
namespace npc { struct RoadPiece; }
struct RoadSurface { std::shared_ptr<const std::vector<glm::vec3>> tri; glm::mat4 X; };      // (a hosted place's roads: three points a triangle in its own frame, and that frame -> the chart)
struct PkgPeople { std::string id, city, nav; glm::dvec3 base{0.0}; float reach = 0.0f; std::shared_ptr<const std::vector<sector_roads::Line>> roads;
                   std::shared_ptr<const sector_logic::Program> logic; };      // (city: the one it is a quarter of, or nothing; nav: its file; base: home's coordinates; reach: m from there to its furthest corner)

template<> struct VulkanEngine::Sys<PackagesSysTag> : SysBase {
    using SysBase::SysBase;

    bool pkg_see_through(glm::vec3 p, glm::vec3 dir, float& through) const;      // (package_stream.cpp) p on a see-through collider (`box .. see`): how far along dir to its far side
    bool pkg_collider_see(size_t i) const;      // (package_stream.cpp) the packages' collider i (pkg_colliders) is see-through
    void pkg_people_list(std::vector<PkgPeople>& out) const;      // (package_stream.cpp) the places from outside within reach that have a `nav` file: whose people live there (places/sector_people.cpp)
    void pkg_nav_list(std::vector<PkgNav>& out, bool probes = false) const;      // (package_stream.cpp) the packages whose sidecar is in, with a baked navmesh
    void      place_packages();      // (places/place_packages.cpp) every place package's model and sidecars (engine/place_package.h)
    const std::vector<const CastleMeshGpu*>& mesh_parts_now();
    const std::vector<MeshPartGroup>& mesh_part_groups();
    bool mesh_part_moves(const CastleMeshGpu* gp) const;
    CastleMeshGpu make_mesh_part(const game::LevelMesh& lm);
    void destroy_mesh_parts(std::vector<CastleMeshGpu>& parts);
    void pkg_glass_collider(size_t i, const collision::AABB& box, bool glass);      // (package_stream.cpp: a glass sheet's box in the packages' colliders - moved, and out of the physics' group or back)
    const std::vector<collision::AABB>& place_colliders(const char* id) const;      // (package_stream.cpp: a place package's colliders by its id)
    bool      place_drawn_near(const char* id) const;
    // THE PLACE PACKAGES' COLLIDERS, A SET OF THEIR OWN (2026-12-09, step F): the boxes of the packages whose sidecars
    // are in - those within reach of the player, read when they come within it. Everything that asks the level's
    // list (world_.aabbs) for what is solid asks this one too; `gen` changes when the set does.
    const std::vector<collision::AABB>& pkg_colliders() const;
    const std::vector<collision::AABB>& pkg_colliders_own() const;      // ... in the packages' own terms (home coordinates), whatever the chart: what pkg_glass_collider numbers and writes
    uint64_t  pkg_colliders_gen() const;
    uint64_t  pkg_prop_gen() const;      // boxes of what logic moves that were put or taken (they do not count in pkg_colliders_gen)
    bool      pkg_stream_arrive(const std::string& folder);      // a package that arrives while the game runs (a server's): package_stream.cpp
    void      pkg_arrive_poll();      // (package_stream.cpp: an arrival prepared on a worker is put in place)
    bool      pkg_slot_add(const void* record);      // (a place_package::Record)
    bool      pkg_near_waits(float within) const;      // (package_stream.cpp) something of a place within that many metres is still on its way: its sidecar, or a file that is read or built
    bool      pkg_arriving() const;      // one is on its way (its worker has it, or it waits its turn)
    bool      pkg_slot_drop(uint32_t slot);      // (package_stream.cpp) a late place far behind gives everything back
    int       pkg_slot_of(std::string_view id) const;      // -1: no such place in the level now
    void      pkg_heath();      // (package_stream.cpp) the purple heath of the nearest place that has some of its own (place_package.h `heath`; engine/heath.h place_rows)
    void      pkg_air_light(glm::vec4 (&out)[8]) const;      // (package_stream.cpp) the light in the air at night over the nearest place that has any (place_package.h `air`)
    void      pkg_logic_list(std::vector<PkgLogic>& out) const;      // (package_stream.cpp) the places within reach whose rules are read
    void      pkg_near_list(std::vector<PkgNear>& out) const;      // (package_stream.cpp) the places within reach, with their manifests
    void      pkg_lists_sync();      // (package_stream.cpp) the sidecars' roofs, pads, grass cuts, beds and walks in the chart the engine is in
    std::vector<RoadSurface> pkg_road_surfaces() const;      // (package_stream.cpp) the hosted places' roads near here, for the physics: changes with pkg_lists_gen
    const std::vector<npc::RoadPiece>& pkg_road_pieces() const;      // (package_stream.cpp) the middle lines of the roads that are in (npc/through.h), in the chart: changes with pkg_lists_gen
    bool      pkg_traffic_by(double x, double z, double m) const;      // (package_stream.cpp) a hosted place with cars on its road, within m of its road's end from there (home coordinates)
    uint64_t  pkg_lists_gen() const;      // ... counts their changes (shelters_, drive_pads_, home_grass_cuts_ / _mown_ are the CHART's lists)
    bool      pkg_frame(int slot, glm::mat4& X) const;      // a package's frame (model -> chart) while it is within reach
    bool      pkg_models_in(int slot) const;      // (package_stream.cpp) its models - any of its levels - are there and drawn while it is within reach
    float     pkg_models_to(int slot, float usual) const;      // (package_stream.cpp) as far as that is so now (m from it): `usual`, further for towers on plots that are read from further; 0: not there
    void pkg_ground(uint32_t slot, bool here);      // its own height tiles join the stored ground, or leave it
    void      pkg_side_apply(uint32_t slot, void* side);      // (package_stream.cpp's SideData, read on a worker)
    void      pkg_stream_init();
    void      pkg_stream_poll();
    void      scene_clear_set(const std::vector<game::story::Clear>& clears);      // (package_stream.cpp) a story scene's `clear` lines, while it plays (engine/scene_clear.h); empty: none
    void      ar_parked(arhud::Scan& scan) const;
    bool      pkg_parked(glm::vec3 at, float reach, ParkedCar& out) const;      // the nearest one drawn within reach of `at`
    bool      pkg_parked_id(uint32_t id, ParkedCar& out) const;
    bool      pkg_parked_take(glm::vec3 at, glm::vec3& paint);      // out of its bay for good: its picture, box and place among the vehicles
    void      pkg_stream_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      pkg_tiers_tick(double& ms);      // (its blocks between their tiers of detail: engine/chunk_store.h)
    std::future<std::vector<glm::vec3>> pkg_triangles_near(glm::vec3 lo, glm::vec3 hi) const;      // (package_stream.cpp: the streamed places' triangles that touch the box, read again from their files on a worker)
    void      pkg_stream_destroy();
    void      pkg_stream_lamps_near(glm::vec3 eye, float reach, std::vector<glm::vec3>& out, std::vector<float>& power, std::vector<glm::vec3>* in_rooms = nullptr) const;      // (in_rooms: the `roomlights .. day` lamps at night - lamps in rooms, a lantern's light kept low)
    bool      pkg_stream_room_lights(glm::vec3 eye, std::vector<glm::vec4>& out) const;      // (appends; true if it added any)
    void      join_shots_tick();      // (vk_engine/places/join_shots.cpp, VIBE_JOIN_SHOTS: the road joins' pictures and numbers)
    void mesh_part_consts(const CastleMeshGpu* gp, glm::vec4 out[4]);
    void init_castle_meshes();      // GPU upload (init_world)
    void build_castle_mesh_blas();      // BLAS per part (init_rt)
    // `compact`: the structures are exchanged for compacted copies once built (state/part_blas.h) - only for parts
    // whose geometry never changes and that are freed through destroy_mesh_parts / partblas::destroy.
    void build_mesh_part_blas(std::vector<CastleMeshGpu>& parts, bool compact = false, const std::vector<char>* compact_only = nullptr);      // (compact_only: per part, when not all of them may be)
    void destroy_castle_meshes();
    // Draws every visible castle mesh with the bound pipeline. `depth_only`
    // pushes the depth-prepass constants; `shadow_layout` != null pushes
    // just the light MVP (sun shadow-map pipeline).
    void draw_castle_meshes(VkCommandBuffer cmd, const glm::mat4& vp,
                            const glm::mat4& prev_vp, const Frustum& fr,
                            bool depth_only, VkPipelineLayout shadow_layout);
    void pkg_paint_list(std::vector<PkgPaint>& out) const;      // (package_stream.cpp) the packages whose sidecar is in, with a paint file
};

} // namespace vibe
