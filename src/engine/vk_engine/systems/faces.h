#pragma once
// people/face_morph.cpp, people/people_caps.cpp, people/hiker_gear.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"
#include "engine/face_person.h"

namespace vibe {

using FacesSys = VulkanEngine::Sys<struct FacesSysTag>;

template<> struct VulkanEngine::Sys<FacesSysTag> : SysBase {
    using SysBase::SysBase;

    void people_caps_fill(struct SceneUBO& d);      // people's capsules for the light (people/people_caps.cpp; engine/people_caps.h)
    VkBuffer people_near_buffer();      // (the same people's, by the tile of the picture: the lighting's binding 30, a region a frame slot; made on first use)
    void     people_near_destroy();
    void face_morph_stream(std::vector<std::pair<float, int>>& want);      // (whose face shapes are in memory: the nearest people's)
    void face_morph_create_output();      // (descriptors.cpp) the state, the output buffer, binding 77
    void face_morph_destroy_output();
    void init_face_morph();      // (init_people) the heads' shapes from their files, the pass
    void destroy_face_morph();
    bool face_morph_dispatch(VkCommandBuffer cmd);      // (frame.cpp, after the poses, before any draw) this frame's faces
    float face_morph_gp_w(uint32_t avatar_id, const SkinMesh* drawn) const;      // pc.grass_params.w for that avatar's head when `drawn` is the shaped mesh (0 = not shaped)
    void face_live(uint32_t avatar_id, const facemorph::Live& now);      // (npc_world.cpp) what he does with his face this frame besides the expression
    bool face_morph_drives(uint32_t avatar_id) const;      // its jaw, brows and lids are shapes, not bones (npc_world.cpp)
    void      hiker_gear_parts(std::vector<const CastleMeshGpu*>& out);
    void      hiker_gear_destroy();
};

} // namespace vibe
