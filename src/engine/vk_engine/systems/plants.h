#pragma once
// nature/plant_gpu.cpp, nature/tree_shadows.cpp, nature/veg_stream.cpp, nature/veg_zones.cpp, nature/vegetation.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"
#include "engine/vk_engine/rock_formations.h"

namespace vibe {

using PlantsSys = VulkanEngine::Sys<struct PlantsSysTag>;

template<> struct VulkanEngine::Sys<PlantsSysTag> : SysBase {
    using SysBase::SysBase;

    // Trees / bushes inside a ground blast are destroyed: hidden (scale 0
    // in the instance buffer), trunk collider disabled, RT list refreshed,
    // and the trunk thrown out as burning / smoking wood splinters.
    void blast_vegetation(glm::vec3 pos, float radius);
    void wv_nf_invalidate();      // (veg_stream.cpp) the near ground is baked again
    void wv_nf_refresh();         // ... the same, but the old bake stands until the new one lands: the grass does not blink
    void wv_ground_changed(glm::vec2 c, float radius);      // (veg_stream.cpp) the ground there changed: the woods' cells are made again
    void wv_rechart(const globe::Chart& from, const globe::Chart& to, const globe::Chart* from_ptr);      // (veg_stream.cpp) the streamed woods carried into another chart
    // The globe (engine/globe.h; vk_engine/rocket.cpp): the player's chart follows them round the planet.
    bool wv_nf_ok() const;
    struct RainBake wv_rain_bake() const;
    float veg_lod_res_scale() const;
    void record_nf_upload(VkCommandBuffer cmd, uint32_t slot);
    uint32_t  wv_quota(size_t arch) const;      // pool slots one archetype may use (its visible lists are sized for it)
    void      wv_insert_pool();      // (after the instance list was built / rebuilt)
    void      wv_reset();      // every cell re-applies (the buffers were re-made)
    void      wv_update(glm::vec3 eye);
    void      wv_shutdown();
    void      wv_nf_poll();      // the baked ground around the camera for the world's grass (frame start)
    void      wv_plants_set(const std::string& owner, const std::vector<garden::Spot>& spots);      // (veg_stream.cpp) a far package's planting, in the streamed woods' cells (home coordinates)
    void init_plant_gpu();
    // (rock_plants.cpp) What hangs over the rock: engine/rock_plants.h.
    void rock_plants_poll(const std::vector<rockf::Inst>& all, uint32_t gen, const rockf::Ground& ground);
    void rock_plants_leave();
    void rock_plants_stop();
    void rock_plants_record(VkCommandBuffer cmd);
    struct Stage { VkBuffer buf = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; void* map = nullptr; uint64_t frame = 0; };
    Stage rock_stage_[3];
    int   rock_stage_at_ = 0;
    void destroy_plant_gpu();
    void write_plant_hiz_binding();
    void cull_plants(VkCommandBuffer cmd);
    void upload_tuft_ground(bool first);      // (plant_gpu.cpp) the rules picture tuft_place.comp reads
    void write_tuft_ground_bindings();      // ... and the height map and lawn mask it reads
    bool turf_on() const;      // the short grass is drawn as turf clumps (not the raymarched lawn)
    bool draw_plants_gpu(VkCommandBuffer cmd, int species, int levels = 3);
    void draw_sea_life_depth(VkCommandBuffer cmd);      // (plant_gpu.cpp) what lives under water, into the depth pre-pass
    bool veg_flat_cards_ready() const;
    void init_tree_shadows();
    void destroy_tree_shadows();
    void prepare_tree_shadows(struct SceneUBO& data);
    void record_tree_shadows(VkCommandBuffer cmd);
    void occlusion_begin(VkCommandBuffer cmd);      // vegetation.cpp: layer 0, the camera-cut test, the mode
    void build_terrain_hiz(VkCommandBuffer cmd);      // vegetation.cpp: layer 1 from the patch depth
    void create_veg_hiz();
    void destroy_veg_hiz();
    void destroy_veg_hiz_pipeline();
    void write_veg_hiz_binding();
    void build_veg_hiz(VkCommandBuffer cmd, bool previous);
    void init_vegetation_data(const Heightmap& hm);
    void prepare_vegetation_draw_pipelines();
    void init_vegetation_pipelines();
    void build_veg_blas();
    void veg_cut_grass_rings();      // the home tile's lawn mask: a ring of bare soil round every tree's foot (vegetation.cpp, tree_roots.h)
    void prepare_veg_groups(VkCommandBuffer cmd);
    void cull_vegetation(VkCommandBuffer cmd);
    void draw_vegetation(VkCommandBuffer cmd, bool depth_only);
    void destroy_vegetation();
    void collect_veg_rt_instances(glm::vec3 eye, uint32_t cap, const vegrt::Slots& previous, std::vector<uint32_t>& out);
    void  load_paint();
    bool  save_paint();
    void  paint_veg(bool erase);
    void  request_paint_apply(bool everything);
    void  replant_vegetation();
    void  start_veg_replant();
    void  finish_veg_replant(VegJobResult&& r);
    void  build_scatter_from(const Heightmap& hm);
    void  rebuild_scatter();
    void  build_edit_ui();
    WorldPropParams veg_place_params() const;
    // The small plants' pipelines (scatter.frag "THREE BUILDS OF THIS FILE"; pipelines_setup.cpp init_scatter_pipeline): the grass and
    // the heath, the loose stones, all the rest (the engine's scatter_plant_pipeline_).
    struct ScatterBuild { VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE; VkPipeline pipeline = VK_NULL_HANDLE; };
    ScatterBuild blades_, stones_;
    VkPipeline scatter_pipeline(int species) const {
        using S = ScatterSet;
        if (species >= S::kStoneSpecies0 && species <= S::kStoneSpecies1) return stones_.pipeline;
        const bool grass = species == 15 || species == 17 || species == 18 || species == S::kPlumeSpecies || species == S::kHeatherSpecies || species == S::kRockPlants;
        return grass ? blades_.pipeline : eng.scatter_plant_pipeline_;
    }
};

} // namespace vibe
