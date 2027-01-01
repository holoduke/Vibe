#pragma once
// people/drape_people.cpp: a system of the engine (engine/systems.h) - the nearest people's clothes, simulated on the card (engine/drape.h,
// shaders/drape.comp).
#include "engine/vk_engine.h"
#include "engine/drape.h"
#include "engine/jobs.h"

#include <array>
#include <atomic>
#include <memory>

namespace vibe {

using DrapeSys = VulkanEngine::Sys<struct DrapeSysTag>;

template<> struct VulkanEngine::Sys<DrapeSysTag> : SysBase {
    using SysBase::SysBase;
    static constexpr uint32_t kBinding = 92;         // in the scene set (core/descriptors.cpp; shaders/cube_skin.vert)
    static constexpr int kSlots = 8;                 // people whose clothes are simulated: the nearest with their finest mesh
    static constexpr int kPacks = 12;                // outfits whose net is on the card
    static constexpr uint32_t kParticles = 98304;    // all slots' together (drape.comp N)
    // The scene's buffer, in vec4s: a header a slot, each pack's vertices -> particles (16 bits each), then two vec4 a particle.
    static constexpr uint32_t kMapVec4 = drape::kMostVertices / 8, kOutVec4 = kSlots + kPacks * kMapVec4;
    static constexpr float kDrawn = 8388608.0f;      // 2^23 + the slot: pc.grass_params.w of a body whose clothes are (cube_skin.vert)

    void create();                                   // (descriptors.cpp) the scene's buffer and its binding
    void init();                                     // (init_people) the pass
    void destroy();
    bool record(VkCommandBuffer cmd);                // (frame.cpp, after the poses, before any draw); false: nobody
    float drawn(const MpAvatar* who, const SkinMesh* body) const;      // what his body is drawn with; 0: as it is skinned

private:
    struct Pack {
        enum St { Empty, Reading, Copying, In, Bad } st = Empty;
        const SkinMesh* mesh = nullptr;
        uint64_t used = 0;
        jobs::Group job;
        std::atomic<bool> copied{ false };
        drape::Net net;
        uint32_t count = 0;
        VkBuffer buf[2] = {};
        VmaAllocation alloc[2] = {};
        VkDescriptorSet set[kFrameOverlap] = {};
    };
    struct Slot {
        const MpAvatar* who = nullptr;
        uint32_t id = 0;
        const SkinMesh* mesh = nullptr;
        uint32_t base = 0, count = 0;
        bool fresh = true, shown = false;
        glm::mat3 turn{ 1.0f };                      // how he stood last frame
        glm::vec3 at{ 0.0f }, speed{ 0.0f };         // where; how fast, smoothed
        uint64_t frame = 0;
    };
    Pack packs_[kPacks];
    Slot slots_[kSlots];
    std::shared_ptr<std::vector<uint8_t>> room_;     // assets/people_mh/cloth.room
    VkBuffer scene_ = VK_NULL_HANDLE, state_ = VK_NULL_HANDLE, params_ = VK_NULL_HANDLE;
    VmaAllocation scene_a_ = nullptr, state_a_ = nullptr, params_a_ = nullptr;
    void* params_map_ = nullptr;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipe_[3] = {};
    VkShaderModule module_ = VK_NULL_HANDLE;

    VkBuffer make(VkDeviceSize size, VkBufferUsageFlags use, bool host, VmaAllocation& a, void** map = nullptr);
    void stream(const std::vector<std::pair<float, const SkinMesh*>>& want);
    void release(Pack& p);
    Pack* pack_of(const SkinMesh* mesh);
    bool place(Slot& s, uint32_t count);             // room for its particles between the others'
};

} // namespace vibe
