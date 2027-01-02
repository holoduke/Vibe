// The soldiers in the ray-traced scene. Skinned characters are deformed in the vertex shader,
// so the ray tracer never saw them: no shadow on walls, props or each other, no reflection, no
// bounce light. Here the nearest few get a ray-tracing copy every frame:
//
//   bone palette --(skin_rt.comp)--> positions --(BLAS build)--> an instance in the TLAS
//
// on the compute queue, in the same command buffer as the TLAS build (rebuild_tlas, rt.cpp).
// The copy is the lowest level of detail (body + head, ~9k triangles), in the character's model
// space; its TLAS transform is the character's model matrix. Everything that changes per frame
// exists once per frame in flight (positions, BLAS, scratch): the graphics queue may still be
// tracing the previous frame's.
//
// Only close by (kRange, the nearest kBodies): a shadow of a soldier 60 m away is a few pixels
// and the small-object shadow map (clutter_shadow.cpp) already puts it on the ground.

#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/face_mix.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/game_settings.h"
#include "engine/vk_engine/internal.h"
#include "engine/net/net.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/body_rt_kinds.h"
#include "engine/vk_engine/state/people.h"

#include "engine/log.h"
#include "engine/vk_pipelines.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>

#ifndef VIBE_SHADER_DIR
#define VIBE_SHADER_DIR "shaders"
#endif

namespace vibe {

namespace {
const float kRange = 40.0f;         // metres from the camera
constexpr int kRtBodiesOut = 10;    // how many of the nearest; in a crowd under many lamps all there is room for (2026-12-22, the owner: "people in
                                    // the club not casting shadows" - ten of forty dancers did)

// Whose copy lies in which of a frame slot's structures (2026-12-29). A copy was built from nothing in every frame: 0.5 -
// 1.7 ms of the compute queue for ten people. The same body in its next pose only needs its boxes moved (an update in
// place: the same triangles, so the same picture), and every kRebuild-th time a new build, before the tree of boxes made
// for an older pose costs the rays more than it saves.
struct Place { const void* who = nullptr; uint32_t kind = UINT32_MAX, age = 0; uint64_t used = 0; };
Place copy_places[kFrameOverlap][64];
constexpr uint32_t kRebuild = 8;    // (of its own slot: every 16th frame)

// The structures themselves: kRtBodiesOut of them from the start, the crowd's other 38 when there is a crowd (0.5 MB each and
// their build space, twice: they lay there unused by everybody who never went dancing).
uint32_t ready = 0;
VkDeviceSize as_bytes = 0, scratch_bytes = 0;
template <class Body>
void make_places(VkDevice device, VmaAllocator allocator, const uint32_t (&families)[2], bool shared, Body& slots, uint32_t upto) {
    auto make = [&](VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer& b, VmaAllocation& alloc) {
        VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bci.size = size;
        bci.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        bci.sharingMode = shared ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
        bci.queueFamilyIndexCount = shared ? 2u : 0u;
        bci.pQueueFamilyIndices = shared ? families : nullptr;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateBuffer(allocator, &bci, &aci, &b, &alloc, nullptr), "body blas buffer");
    };
    for (; ready < upto; ++ready)
        for (auto& slot : slots) {
            auto& b = slot[ready];
            make(as_bytes, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, b.buf, b.alloc);
            VkAccelerationStructureCreateInfoKHR ci{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR };
            ci.buffer = b.buf;
            ci.size = as_bytes;
            ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            vk_check(g_rt.create_as(device, &ci, nullptr, &b.as), "body blas");
            b.addr = as_device_address(device, b.as);
            make(scratch_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, b.scratch, b.scratch_alloc);
            b.scratch_addr = scratch_device_address(device, b.scratch);
        }
}
}

std::vector<RtBodyPoint>& rt_body_points() {
    static std::vector<RtBodyPoint> points;
    return points;
}

std::vector<RtBodyKind>& rt_body_kinds() {
    static std::vector<RtBodyKind> kinds;
    return kinds;
}

uint32_t rt_body_kind_index(int build, const PersonLook* npc, int player_outfit) {
    const auto& kinds = rt_body_kinds();
    const auto valid = [&](size_t i) {
        return i < kinds.size() && kinds[i].vcount && kinds[i].icount;
    };
    if (const int mh = mh_of_build(build); mh >= 0) {
        const int outfit = npc ? (npc->mh == mh ? mh_outfit_of_slot(npc->outfit) : 0) : player_outfit;
        if (outfit > 0 && outfit <= mhp::kMaxOutfits) {
            const auto idx = uint32_t(mh_outfit_rt_kind(mh, outfit));
            if (valid(idx)) return idx;
        }
    }
    const auto idx = build > 0 ? 1u + uint32_t(build) : (npc && npc->outfit != kOutfitKit ? 1u : 0u);
    return valid(idx) ? idx : 0u;
}

void VulkanEngine::init_body_rt() {
    static const bool kOff = std::getenv("VIBE_NO_BODY_RT") != nullptr;
    if (kOff || !rt_initialized_ || body_rt_idx_.empty() || !body_palette_buf_) {
        if (!kOff && rt_initialized_) log::info("[body] no level 2 meshes: the soldiers are not in the ray-traced scene");
        return;
    }
    const uint32_t nv = uint32_t(body_rt_rest_.size()), ni = uint32_t(body_rt_idx_.size());
    const uint32_t shared_families[2] = { graphics_queue_family_, compute_queue_family_ };
    auto make = [&](VkDeviceSize size, VkBufferUsageFlags usage, bool mapped, VmaAllocation& alloc, void** map) {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = size;
        bci.usage = usage;
        bci.sharingMode = compute_queue_distinct_ ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
        bci.queueFamilyIndexCount = compute_queue_distinct_ ? 2u : 0u;
        bci.pQueueFamilyIndices = compute_queue_distinct_ ? shared_families : nullptr;
        VmaAllocationCreateInfo aci{};
        aci.usage = mapped ? VMA_MEMORY_USAGE_AUTO : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        if (mapped) aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info{};
        VkBuffer b = VK_NULL_HANDLE;
        vk_check(vmaCreateBuffer(allocator_, &bci, &aci, &b, &alloc, &info), "body rt buffer");
        if (map) *map = info.pMappedData;
        return b;
    };
    // The mesh: written once (host-visible is fine for 7k vertices read by a compute shader).
    const VkBufferUsageFlags ssbo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const VkBufferUsageFlags as_in = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                                     VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    void* map = nullptr;
    body_rt_rest_buf_ = make(sizeof(Vertex) * nv, ssbo | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, true, body_rt_rest_alloc_, &map);
    std::memcpy(map, body_rt_rest_.data(), sizeof(Vertex) * nv);
    body_rt_skin_buf_ = make(sizeof(Vertex) * nv, ssbo, true, body_rt_skin_alloc_, &map);
    std::memcpy(map, body_rt_skin_.data(), sizeof(Vertex) * nv);
    body_rt_index_buf_ = make(sizeof(uint32_t) * ni, as_in, true, body_rt_index_alloc_, &map);
    std::memcpy(map, body_rt_idx_.data(), sizeof(uint32_t) * ni);
    vmaFlushAllocation(allocator_, body_rt_rest_alloc_, 0, VK_WHOLE_SIZE);
    vmaFlushAllocation(allocator_, body_rt_skin_alloc_, 0, VK_WHOLE_SIZE);
    vmaFlushAllocation(allocator_, body_rt_index_alloc_, 0, VK_WHOLE_SIZE);
    // (a slot holds one body of any kind: the largest kind's vertices and triangles - state/body_rt_kinds.h)
    std::vector<RtBodyKind>& kinds = rt_body_kinds();
    if (kinds.empty()) kinds.assign(1, RtBodyKind{ 0u, nv, 0u, ni });
    body_rt_verts_ = 0; body_rt_tris_ = 0;
    for (const RtBodyKind& k : kinds) { body_rt_verts_ = std::max(body_rt_verts_, k.vcount); body_rt_tris_ = std::max(body_rt_tris_, k.icount / 3); }
    const uint32_t slot_verts = body_rt_verts_;

    // Size of one soldier's BLAS (`copy_places`: updated in place, built anew now and then).
    VkAccelerationStructureGeometryKHR geom{};
    geom.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR | VK_GEOMETRY_NO_DUPLICATE_ANY_HIT_INVOCATION_BIT_KHR;
    geom.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    geom.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    geom.geometry.triangles.vertexStride = sizeof(glm::vec4);
    geom.geometry.triangles.maxVertex = slot_verts - 1;
    geom.geometry.triangles.indexType = VK_INDEX_TYPE_UINT32;
    VkAccelerationStructureBuildGeometryInfoKHR bgi{};
    bgi.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    bgi.flags = blas_data_access_flag() | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR;
    bgi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    bgi.geometryCount = 1;
    bgi.pGeometries = &geom;
    static_assert(kRtBodies <= std::size(copy_places[0]));
    for (auto& slot : copy_places) for (Place& p : slot) p = Place{};
    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    g_rt.get_as_build_sizes(device_, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bgi, &body_rt_tris_, &sizes);

    for (uint32_t s = 0; s < kFrameOverlap; ++s) {
        body_rt_out_buf_[s] = make(sizeof(glm::vec4) * slot_verts * kRtBodies, ssbo | as_in, false, body_rt_out_alloc_[s], nullptr);
        body_rt_out_addr_[s] = buffer_device_address(device_, body_rt_out_buf_[s]);
    }
    ready = 0;
    as_bytes = sizes.accelerationStructureSize;
    scratch_bytes = std::max(sizes.buildScratchSize, sizes.updateScratchSize) + kAsScratchPad;
    make_places(device_, allocator_, shared_families, compute_queue_distinct_, body_rt_, kRtBodiesOut);
    body_rt_index_addr_ = buffer_device_address(device_, body_rt_index_buf_);

    // The skinning pass.
    VkDescriptorSetLayoutBinding lb[5]{};
    for (uint32_t i = 0; i < 5; ++i) {
        lb[i].binding = i;
        lb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        lb[i].descriptorCount = 1;
        lb[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo lci{};
    lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    lci.bindingCount = 5;
    lci.pBindings = lb;
    vk_check(vkCreateDescriptorSetLayout(device_, &lci, nullptr, &body_rt_set_layout_), "body rt set layout");
    VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 5 * kFrameOverlap };
    VkDescriptorPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pci.maxSets = kFrameOverlap;
    pci.poolSizeCount = 1;
    pci.pPoolSizes = &ps;
    vk_check(vkCreateDescriptorPool(device_, &pci, nullptr, &body_rt_pool_), "body rt pool");
    for (uint32_t s = 0; s < kFrameOverlap; ++s) {
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = body_rt_pool_;
        dai.descriptorSetCount = 1;
        dai.pSetLayouts = &body_rt_set_layout_;
        vk_check(vkAllocateDescriptorSets(device_, &dai, &body_rt_set_[s]), "body rt set");
        VkDescriptorBufferInfo bi[5] = { { body_rt_rest_buf_, 0, VK_WHOLE_SIZE }, { body_rt_skin_buf_, 0, VK_WHOLE_SIZE },
                                         { body_palette_buf_, 0, VK_WHOLE_SIZE }, { body_rt_out_buf_[s], 0, VK_WHOLE_SIZE },
                                         { sys<FaceMixSys>().buffer(), 0, VK_WHOLE_SIZE } };      // (everybody's own body: shaders/face_mix.glsl)
        VkWriteDescriptorSet w[5]{};
        for (uint32_t i = 0; i < 5; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = body_rt_set_[s];
            w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w[i].pBufferInfo = &bi[i];
        }
        vkUpdateDescriptorSets(device_, 5, w, 0, nullptr);
    }
    VkPushConstantRange pcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 28 };      // (skin_rt.comp PC: + the head's and the jaw's bones)
    VkPipelineLayoutCreateInfo pli{};
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &body_rt_set_layout_;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
    vk_check(vkCreatePipelineLayout(device_, &pli, nullptr, &body_rt_layout_), "body rt layout");
    body_rt_module_ = vkpipe::load_shader_module(device_, std::string(VIBE_SHADER_DIR) + "/skin_rt.comp.spv");
    if (!body_rt_module_) { log::warn("[body] skin_rt.comp.spv missing: the soldiers are not in the ray-traced scene"); return; }
    VkComputePipelineCreateInfo cci{};
    cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cci.stage.module = body_rt_module_;
    cci.stage.pName = "main";
    cci.layout = body_rt_layout_;
    vk_check(vkCreateComputePipelines(device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &body_rt_pipeline_), "body rt pipeline");
    log::infof("[body] ray-traced soldiers: up to %u within %.0f m, %u triangles each (%.0f + %.0f kB a body, twice; room for %u until there is a crowd)",
               kRtBodies, double(kRange), body_rt_tris_, double(as_bytes) / 1024.0, double(scratch_bytes) / 1024.0, ready);
}

void VulkanEngine::destroy_body_rt() {
    if (body_rt_pipeline_) vkDestroyPipeline(device_, body_rt_pipeline_, nullptr);
    if (body_rt_module_) vkDestroyShaderModule(device_, body_rt_module_, nullptr);
    if (body_rt_layout_) vkDestroyPipelineLayout(device_, body_rt_layout_, nullptr);
    if (body_rt_pool_) vkDestroyDescriptorPool(device_, body_rt_pool_, nullptr);
    if (body_rt_set_layout_) vkDestroyDescriptorSetLayout(device_, body_rt_set_layout_, nullptr);
    body_rt_pipeline_ = VK_NULL_HANDLE; body_rt_module_ = VK_NULL_HANDLE; body_rt_layout_ = VK_NULL_HANDLE;
    body_rt_pool_ = VK_NULL_HANDLE; body_rt_set_layout_ = VK_NULL_HANDLE;
    for (uint32_t s = 0; s < kFrameOverlap; ++s) {
        for (uint32_t k = 0; k < kRtBodies; ++k) {
            RtBody& b = body_rt_[s][k];
            if (b.as) g_rt.destroy_as(device_, b.as, nullptr);
            if (b.buf) vmaDestroyBuffer(allocator_, b.buf, b.alloc);
            if (b.scratch) vmaDestroyBuffer(allocator_, b.scratch, b.scratch_alloc);
            b = RtBody{};
        }
        if (body_rt_out_buf_[s]) vmaDestroyBuffer(allocator_, body_rt_out_buf_[s], body_rt_out_alloc_[s]);
        body_rt_out_buf_[s] = VK_NULL_HANDLE;
        body_rt_set_[s] = VK_NULL_HANDLE;
    }
    if (body_rt_rest_buf_) vmaDestroyBuffer(allocator_, body_rt_rest_buf_, body_rt_rest_alloc_);
    if (body_rt_skin_buf_) vmaDestroyBuffer(allocator_, body_rt_skin_buf_, body_rt_skin_alloc_);
    if (body_rt_index_buf_) vmaDestroyBuffer(allocator_, body_rt_index_buf_, body_rt_index_alloc_);
    body_rt_rest_buf_ = body_rt_skin_buf_ = body_rt_index_buf_ = VK_NULL_HANDLE;
    body_rt_list_.clear();
}

// Picks this frame's ray-traced soldiers (the nearest with a pose), skins their copies and
// rebuilds their acceleration structures. Called at the top of rebuild_tlas, which then adds
// body_rt_list_ to the TLAS. The poses of this frame must exist (pose_characters_for_frame).
void VulkanEngine::record_body_rt(VkCommandBuffer cmd) {
    body_rt_list_.clear();
    if (!body_rt_pipeline_ || !game_.player_body) return;
    struct Cand { float d2; glm::mat4 model, prev; int palette; uint32_t person; uint8_t dress, build, outfit; bool own = false; const void* who = nullptr; };
    Cand cand[1 + net::kMaxPlayers + 8 + 72];
    int nc = 0;
    const glm::vec3 eye = current_frame_view_.eye_pos;
    // (2026-12-09, "peoplelit": somebody of the NPC world is DRAWN at model x scale(width, height, width) of their look -
    //  draw_player_body; a MetaHuman at its eye height over the man's, 0.88 - 1.03 - and the copy was traced at the
    //  model alone: the bartender's head 8 cm too high, the smallest women's 19 cm, standing out of the drawn face and
    //  shoulders, so a ray from the skin met the copy's own chin or cheek from the front. A body that fell has the
    //  scale in its pose.)
    auto add = [&](const glm::mat4& model, const glm::mat4& prev, int palette, uint32_t person = 0, uint8_t dress = 0, uint8_t build = 0, bool built_in = false, uint8_t outfit = 0, const void* who = nullptr) {
        if (palette < 0 || nc >= int(std::size(cand))) return;
        const glm::vec3 d = glm::vec3(model[3]) + glm::vec3(0.0f, 0.9f, 0.0f) - eye;
        const float d2 = glm::dot(d, d);
        if (d2 > kRange * kRange) return;
        glm::mat4 S(1.0f);
        if (person && !built_in && people_ && people_->ok) { const PersonLook L = people_look(person, dress); S = glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width)); }
        cand[nc++] = { d2, model * S, prev * S, palette, person, dress, build, outfit, false, who };
    };
    if (body_drawn_) { const int before = nc; add(body_model_, body_model_, body_palette_, 0u, 0u, uint8_t(player_build_), false, uint8_t(sys<BodySys>().player_outfit_now())); if (nc > before) { cand[before].own = true; cand[before].who = &body_model_; } }      // (at the wheel the player is not where the camera is: no body, no shadow of one)
    if (net_)
        for (const MpAvatar& a : mp_->avatars)
            if (a.id && a.drawn) add(a.model, a.prev_model, a.palette, a.person, a.dress, a.build, a.corpse, a.outfit, &a);
    for (const Corpse& c : corpses_)
        if (c.rag && c.av.drawn) {
            add(c.av.model, c.av.model, c.av.palette, c.av.person, c.av.dress, c.av.build, true, c.av.outfit, &c);
            for (const auto& p : c.av.pieces) add(c.av.model, c.av.model, p.palette, c.av.person, c.av.dress, c.av.build, true, c.av.outfit, &p);
        }
    // The people of the NPC engine (npc_world.cpp): the same rule - within kRange, the nearest
    // kRtBodies of everybody are in the ray-traced scene (they cast the sun's sharp shadow and
    // show in reflections); further off, the small-object shadow map has them (clutter_shadow.cpp).
    for (const MpAvatar& a : npc_bodies_)
        if (a.id && a.drawn) add(a.model, a.prev_model, a.palette, a.person, a.dress, a.build, a.corpse, 0, &a);
    // Test hook: VIBE_BODY_RT_TEST=<n> adds n copies of the nearest soldier, a metre apart (the cost of n more).
    static const int kTest = std::getenv("VIBE_BODY_RT_TEST") ? std::atoi(std::getenv("VIBE_BODY_RT_TEST")) : 0;
    for (int i = 0; i < kTest && nc > 0 && nc < int(std::size(cand)); ++i) {
        cand[nc] = cand[0];
        cand[nc].model[3].x += float(i + 1);
        cand[nc].prev = cand[nc].model;
        cand[nc].d2 += float(i + 1);
        ++nc;
    }
    if (nc == 0) return;
    std::sort(cand, cand + nc, [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });
    const bool crowd = sys<PartySys>().party_crowd();
    if (crowd && ready < kRtBodies) {      // (four a frame: nobody misses a dancer's shadow for ten frames)
        const uint32_t families[2] = { graphics_queue_family_, compute_queue_family_ };
        make_places(device_, allocator_, families, compute_queue_distinct_, body_rt_, std::min(ready + 4u, uint32_t(kRtBodies)));
    }
    const uint32_t n = uint32_t(std::min(nc, crowd ? int(ready) : kRtBodiesOut));
    const uint32_t slot = frame_number_ % kFrameOverlap;
    static const float kInset = std::getenv("VIBE_BODY_RT_INSET") ? float(std::atof(std::getenv("VIBE_BODY_RT_INSET"))) : 0.012f;

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, body_rt_pipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, body_rt_layout_, 0, 1, &body_rt_set_[slot], 0, nullptr);
    // Which kind of copy each is (state/body_rt_kinds.h): the body of ITS build - the drawn skin and clothes then lie on
    // the copy or outside it. (The soldier's for everybody had a slender or bare-armed person standing inside it.)
    const std::vector<RtBodyKind>& kinds = rt_body_kinds();
    RtBodyKind kind[kRtBodies]{};
    uint32_t kind_no[kRtBodies]{}, at[kRtBodies]{};      // (`at`: its place in this frame slot)
    PersonLook looks[kRtBodies];         // (their colours, for a mirror: shaders/hit_surface.glsl)
    for (uint32_t k = 0; k < n; ++k) {
        const Cand& c = cand[k];
        uint32_t ki = 0;
        if (people_ && people_->ok) {
            const int mh = mh_of_build(c.build);
            looks[k] = c.person ? people_look(c.person, c.dress) : mh >= 0 ? people_mh_player_look(mh, int(c.outfit)) : people_soldier_look();
        }
        if (people_ && people_->ok) {
            if (c.person && (!c.build || mh_of_build(c.build) >= 0)) {
                const PersonLook look = people_look(c.person, c.dress);
                ki = rt_body_kind_index(c.build, &look, 0);
            } else {
                ki = rt_body_kind_index(c.build, nullptr, c.outfit);
            }
        }
        // (his own body, before he is drawn - or when he is not: behind the eye he still throws a shadow)
        if (body_palette_map_) body_palette_map_[size_t(c.palette) + kFaceMixRow] = c.person && looks[k].mh >= 0 ? sys<FaceMixSys>().row(looks[k].mh, looks[k], 0) : glm::vec4(0.0f);
        kind[k] = kinds[ki];
        kind_no[k] = ki;
    }
    // Everybody keeps the place they had two frames ago; who is new gets the one unused the longest.
    bool taken[kRtBodies]{}, update[kRtBodies]{};
    static const bool kAnew = std::getenv("VIBE_BODY_RT_ANEW") != nullptr;      // (a new build in every frame, to compare)
    for (uint32_t k = 0; k < n; ++k) {
        at[k] = UINT32_MAX;
        for (uint32_t p = 0; p < ready; ++p)
            if (!taken[p] && cand[k].who && copy_places[slot][p].who == cand[k].who && copy_places[slot][p].kind == kind_no[k]) { at[k] = p; taken[p] = true; break; }
    }
    for (uint32_t k = 0; k < n; ++k) {
        const bool stays = at[k] != UINT32_MAX;
        if (!stays) {
            for (uint32_t p = 0; p < ready; ++p)
                if (!taken[p] && (at[k] == UINT32_MAX || copy_places[slot][p].used < copy_places[slot][at[k]].used)) at[k] = p;
            taken[at[k]] = true;
        }
        Place& p = copy_places[slot][at[k]];
        update[k] = stays && p.age < kRebuild && !kAnew;
        p = { cand[k].who, kind_no[k], update[k] ? p.age + 1u : at[k] % kRebuild, frame_number_ };      // (`at`: not all in the same frame)
    }
    for (uint32_t k = 0; k < n; ++k) {
        const Cand& c = cand[k];
        static const int kHeadBone = sys<BodySys>().body_bone("Head"), kFaceLast = sys<BodySys>().body_bone("RightBrow");      // (the face's front pulled in deeper - skin_rt.comp)
        struct { uint32_t palette, count, dst; float inset; uint32_t src, head, face_last; } pc{ uint32_t(c.palette), kind[k].vcount, at[k] * body_rt_verts_, kInset, kind[k].vfirst,
                                                                                    uint32_t(kHeadBone < 0 ? 0xFFFF : kHeadBone), uint32_t(kFaceLast < 0 ? 0 : kFaceLast) };
        vkCmdPushConstants(cmd, body_rt_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, (kind[k].vcount + 63u) / 64u, 1, 1);
    }
    compute_mark(cmd, kComputeSkin);
    {   // the positions are written before the builds read them
        VkMemoryBarrier2 mb{};
        mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        mb.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &dep);
    }
    const VkDeviceAddress rest_addr = buffer_device_address(device_, body_rt_rest_buf_);
    VkAccelerationStructureGeometryKHR geom[kRtBodies]{};
    VkAccelerationStructureBuildGeometryInfoKHR bgi[kRtBodies]{};
    VkAccelerationStructureBuildRangeInfoKHR range[kRtBodies]{};
    const VkAccelerationStructureBuildRangeInfoKHR* ranges[kRtBodies]{};
    for (uint32_t k = 0; k < n; ++k) {
        geom[k].sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
        geom[k].geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        geom[k].flags = VK_GEOMETRY_OPAQUE_BIT_KHR | VK_GEOMETRY_NO_DUPLICATE_ANY_HIT_INVOCATION_BIT_KHR;
        auto& tri = geom[k].geometry.triangles;
        tri.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        tri.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        tri.vertexData.deviceAddress = body_rt_out_addr_[slot] + VkDeviceAddress(at[k]) * body_rt_verts_ * sizeof(glm::vec4);
        tri.vertexStride = sizeof(glm::vec4);
        tri.maxVertex = kind[k].vcount - 1;
        tri.indexType = VK_INDEX_TYPE_UINT32;
        tri.indexData.deviceAddress = body_rt_index_addr_ + VkDeviceAddress(kind[k].ifirst) * sizeof(uint32_t);
        bgi[k].sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
        bgi[k].type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        bgi[k].flags = blas_data_access_flag() | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR;
        bgi[k].mode = update[k] ? VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR : VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bgi[k].srcAccelerationStructure = update[k] ? body_rt_[slot][at[k]].as : VK_NULL_HANDLE;
        bgi[k].dstAccelerationStructure = body_rt_[slot][at[k]].as;
        bgi[k].geometryCount = 1;
        bgi[k].pGeometries = &geom[k];
        bgi[k].scratchData.deviceAddress = body_rt_[slot][at[k]].scratch_addr;
        range[k].primitiveCount = kind[k].icount / 3;
        ranges[k] = &range[k];
        // (2026-12-22, the flat's mirror: the player's OWN copy is a warm neutral - skin and plain clothes averaged - to a
        //  reflection ray. Every copy was the soldier atlas' olive mean: he met a green figure in his bathroom mirror.
        //  Everybody else's copy keeps that colour.)
        body_rt_list_.push_back({ cand[k].model, cand[k].prev, body_rt_[slot][at[k]].addr });
        if (cand[k].own || crowd) body_rt_list_.back().color = glm::vec3(0.34f, 0.29f, 0.26f);
        if (people_ && people_->ok) {
            RtBodyInstance& in = body_rt_list_.back();
            in.rest = rest_addr + VkDeviceAddress(kind[k].vfirst) * sizeof(Vertex);
            in.indices = tri.indexData.deviceAddress;
            std::copy(std::begin(looks[k].row), std::end(looks[k].row), in.look);
        }
    }
    g_rt.cmd_build_as(cmd, n, bgi, ranges);
    compute_mark(cmd, kComputeBodies);
    // (rebuild_tlas follows with the barrier between these builds and the TLAS build)
}

} // namespace vibe
