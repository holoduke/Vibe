#pragma once
// places/world_textures.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using WorldTexturesSys = VulkanEngine::Sys<struct WorldTexturesSysTag>;

template<> struct VulkanEngine::Sys<WorldTexturesSysTag> : SysBase {
    using SysBase::SysBase;

    void init_skybox();
    void destroy_skybox_resources();
    void init_textures();
    // Background-decode kick-off — called BEFORE init_world() so JPG
    // decodes overlap with the terrain mesh upload. Stashes the handle
    // in world_tex_decode_handle_; init_textures() picks it back up.
    void start_world_texture_decodes();
    // CPU-generate the 5 seamless tiling terrain materials (albedo+normal)
    // into texture-array slots 7-11. Called at the end of init_textures().
    void bake_terrain_materials();
    // Phase 1 AAA terrain: photogrammetry PBR sets over the procedural
    // bakes (assets/terrain_pbr). AO baked into albedo, displacement
    // in a texture of its own (nheight.h).
    void load_terrain_pbr_overrides();
    void load_mesh_terrain_textures();      // (once, when the mesh terrain is first drawn)
    void load_foliage_textures();
    void      leaf_prep_start();
    void      early_texture_prep();
    void destroy_textures();
    // Recreate texture_sampler_ with the FSR2 mip-bias if applicable.
    // Idempotent — bias resolves to 0 when fsr2 is off or render scale
    // == 1.0, producing the same sampler as init_textures.
    void update_texture_sampler_for_fsr2();
    void refresh_material_sampler();
    std::vector<unsigned char> bake_veg_shade_pixels() const;      // world_textures.cpp: vegetation cover map
    void rebake_veg_shade();
};

} // namespace vibe
