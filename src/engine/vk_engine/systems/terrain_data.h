#pragma once
// terrain/regions.cpp, terrain/terrain_bake.cpp, terrain/terrain_edit.cpp, terrain/terrain_textures.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"
#include "engine/region_tile.h"
#include <array>
#include <vector>

namespace vibe {

using TerrainDataSys = VulkanEngine::Sys<struct TerrainDataSysTag>;

template<> struct VulkanEngine::Sys<TerrainDataSysTag> : SysBase {
    using SysBase::SysBase;

    // Lazy-build paths for the rasterised terrain mesh/chunks and the
    // 800k-blade grass buffer. init_world skips these when the matching
    // raymarch flag is on (saves hundreds of MB of VRAM). If the user
    // toggles the flag OFF at runtime, the per-frame settings tick calls
    // these to materialise the buffers on demand. Idempotent — no-op
    // when already built.
    void ensure_terrain_raster_built();
    void ensure_grass_raster_built();
    void init_grass_mask_texture();
    // Terrain aux bake (AAA Phases 4/5): RG8 1024² — R = curvature
    // (0.5 flat), G = sky visibility (horizon AO). Binding 26.
    void init_terrain_aux_texture();
    void destroy_terrain_aux_texture();
    void destroy_grass_mask_texture();
    void init_fog_wisp_texture();
    void destroy_fog_wisp_texture();
    void init_noise_table();      // the picture a value noise reads its numbers from (terrain/noise_table.cpp), and its descriptor
    void destroy_noise_table();
    // The land round about, 8 km each way at 16 m: heights and the lie of the land (terrain/land_map.cpp).
    void      land_map_poll();
    void      land_map_shift(glm::dvec2 s);              // the coordinates moved by whole tiles (charts.cpp)
    glm::vec4 land_maps_more() const;                   // the corners of the 4 m and the 64 m pictures
    void      land_map_upload(VkCommandBuffer cmd);      // (with the frame's uploads)
    void      destroy_land_map();
    glm::vec4 land_map() const;                          // the chart place of its first height; z 1 = it is there
    bool      land_map_here() const;                     // ... round the eye: the baked ground waits for it (nobody waits above kTop)
    float     land_loose(float x, float z) const;        // how much loose rock gathers there, 0 .. 1 (engine/land_lie.h loose)
    float     land_lie(float x, float z) const;          // +1 in a hollow .. -1 on a crest (engine/land_lie.h); 0 where it is not known
    static constexpr float kTop = 4000.0f;
    void init_terrain_bake();
    void destroy_terrain_bake();
    void update_terrain_bake(VkCommandBuffer cmd);      // draw what is missing of the pictures (before the world pass)
    void terrain_bake_signature(const struct SceneUBO& d);      // hash what the material depends on (update_scene_ubo)
    void terrain_bake_invalidate();      // the ground itself was changed
    void terrain_bake_redraw(float x0, float z0, float x1, float z1, bool later = false);      // ... inside this box only (chart x, z); later: the old picture serves until there is time
    void init_regions();      // the tiles' array texture and the shaders' table
    void destroy_regions();
    void regions_update();      // once a frame: what is in reach, read / free, the loaded set
    void regions_stage_table();      // the changed table -> the frame's upload ring (draw(), before the flush)
    void record_region_uploads(VkCommandBuffer cmd, uint32_t slot);      // a read or edited tile -> its layer
    void ground_guest(region::Guest g);      // a place's own ground (place.pkg `heights`) joins the stored ground; again: replaced; without tiles: taken away
    void green_land(glm::vec4 (&out)[2]) const;      // the hills of places' own that stay green (engine/green_land.h), in the chart: x, z, how far round, up to which height
    void regions_disc_changed(glm::dvec2 c, float r, bool home = true);      // ... under a disc (chart x, z); `home` false: home is told apart
    void regions_home_changed(glm::dvec2 lo, glm::dvec2 hi);      // ... over home: its height texture, physics ground and ray-tracing mesh follow
    void regions_ground_changed(uint64_t tile, const std::vector<std::array<int, 4>>* only = nullptr);      // tell what stands on the ground under that tile (sector::Id::v)
    void regions_box_changed(float x0, float z0, float x1, float z1);      // ... the cheap part of it, inside a box
    const std::vector<float>& regions_home_heights(std::vector<float>& buf) const;      // home's heightmap + the tiles over it
    void regions_refresh_home();
    uint32_t regions_lift_trees(glm::vec4 box);      // home's fixed trees in a box (chart x0, z0, x1, z1) on the ground with its tiles -> how many moved
    bool regions_edit_on() const;      // the terrain brush works on region tiles
    void regions_brush_aim();
    bool regions_brush(float dt);
    void regions_stroke_end();
    bool regions_new_tile_here();
    void regions_stamp_here(int shape, float radius, float height);
    void regions_menu();
    VkDescriptorImageInfo terrain_bake_picture(int i) const;      // 0 the colour + height, 1 the normal, 2 what it is and where it is whole
    bool terrain_bake_ready() const;      // the terrain pass may read the pictures this frame
    bool terrain_bake_readable() const;      // ... or some of them: a fill is under way
    float terrain_bake_t0() const;      // ... and the distance their first level is made for
    float terrain_bake_near() const;      // ... and the levels finer than 0 it may read before the feet, by what share of the pixels
    float terrain_bake_read_t0() const;      // ... as the terrain pass reads it (+4: no far levels)
    void reupload_grass_mask();
    bool save_grass_mask();
    bool load_grass_mask();
    void init_terrain_clod();
    void destroy_terrain_clod();
    // Selects quadtree nodes + fills this frame's instance ranges.
    // Camera list culled by current_frame_view_.frustum, shadow list by
    // the sun_shadow_light_vp_ frustum.
    void update_terrain_clod_instances();
    // Fills the shared heightmap-mapping push-constant slots (emissive)
    // used by terrain.vert / terrain_shadow.vert.
    glm::vec4 terrain_clod_hm_params() const;
    void init_terrain_height_texture();
    void destroy_terrain_height_texture();
    void write_height_full_bindings();
    void init_terrain_height_full_texture();
    void refresh_terrain_height_full_texture();
    void upload_terrain_height_full_payload(VkImageLayout src_layout);
    // Persist / load the live (possibly sculpt-edited) heightmap to
    // assets/level1_heights.bin. Save writes dim/cell/origin header +
    // raw float data; load is automatic in init_world if the file
    // exists and metadata matches.
    bool save_terrain_heights();
    // Re-upload the heightmap delta (current - baseline) into binding
    // 8 so the raymarch shader's terrainM picks up sculpt edits +
    // plateau-noise + saved-overlay changes. Baseline is captured at
    // level load (the procedural FBM result); only deltas are sent.
    // Cheap (one staging copy of dim×dim×4 bytes); use sparingly.
    void refresh_terrain_height_texture();
    // Add stratified noise to the heightmap inside the rectangular
    // plateau region — gives the castle pad some natural relief
    // instead of being a perfect flat. Modifies terrain_data_ in
    // place; caller can save it. Amplitude is in metres.
    void add_plateau_noise(float amplitude_m, float frequency);
    // Re-bake an FBM erosion-style perturbation into every cell that
    // has been raised above the procedural baseline. The result is
    // that smooth dome-shaped sculpt strokes pick up natural-looking
    // ridges + valleys + grain. amplitude_factor controls how strong
    // the perturbation is relative to the local sculpt amount;
    // frequency is the base FBM scale (cycles per metre). Marks all
    // chunks dirty + triggers a delta-texture refresh.
    void add_fbm_erosion_to_sculpted(float amplitude_factor, float frequency);
    // Shared upload helper for init_/refresh_terrain_height_texture.
    void upload_terrain_height_payload(VkImageLayout src_layout);
    void apply_terrain_brush(float dt);
    void refresh_terrain_blas();
    void refresh_terrain_collision();
};

} // namespace vibe
