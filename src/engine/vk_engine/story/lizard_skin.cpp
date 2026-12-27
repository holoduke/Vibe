// THE LIZARD'S SKIN, BENT EVERY FRAME (2026-12-23). The rule is game/story_lizard.h lizard_skin (a vertex follows its station
// along the animal; near a joint both sides' frames are mixed). Here: the seven skin parts' vertices as the files have them, and
// kSets sets of buffers for them. A frame writes the next set - in a submit of its own before the frame's, as a dented car's
// meshes are (car_damage.cpp car_mesh_write) - and draws it at once. The rays follow a frame or two behind: their structure is
// taken from the newest set whose fence says that it is built (the ray scene may be made on the other queue). The parts keep
// their own frames, so the motion vectors are the parts' own. Runs while a scene shows the lizard within kNear of the lens.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/story.h"
#include "engine/cpu_prof.h"
#include "engine/log.h"
#include "engine/queue_thread.h"

namespace vibe {
namespace st = game::story;

struct VulkanEngine::StoryState::LizardSkin {
    static constexpr int kSets = 6;                      // (two frames in flight, a set drawn and its structure traced three frames on)
    struct Part { size_t group = 0; std::vector<Vertex> rest; std::vector<st::LizVertex> in, out; std::vector<uint32_t> idx; };
    std::vector<Part> part;                              // by st::liz_skin_part's order
    struct Set { std::vector<CastleMeshGpu> g; VkCommandBuffer cb = VK_NULL_HANDLE; VkFence fence = VK_NULL_HANDLE; std::vector<std::pair<VkBuffer, VmaAllocation>> temp; uint64_t frame = 0; bool built = false; } set[kSets];
    VkCommandPool pool = VK_NULL_HANDLE;
    int now = -1, traced = -1;
    bool ok = false;
};

namespace { constexpr float kNear = 12.0f; }

void StorySys::story_lizard_skin(std::vector<CastleMeshGpu>* parts, const st::LizardPose& pose) {
    StoryState& S = *eng.story_;
    if (glm::distance(glm::vec3(pose.part[0][3]), S.eye) > kNear) return;
    CPU_SCOPE("+lizard-skin");
    using Skin = StoryState::LizardSkin;
    if (!S.liz_skin) {
        S.liz_skin = new Skin(); Skin& K = *S.liz_skin; K.ok = true;
        K.part.resize(size_t(st::kLizSkins));
        for (int i = 0; i < st::kLizSkins && K.ok; ++i) {
            const int p = st::liz_skin_part(i); bool found = false; size_t at = 0;
            for (auto& g : game::load_mesh_groups((std::string("assets/story/lizard/") + st::liz::part_file(p) + ".mesh").c_str())) {
                if (g.name == "l_skin" && at < S.liz_proto[p].size()) {
                    Skin::Part& q = K.part[size_t(i)]; q.group = at; q.idx = g.mesh.idx; found = true;
                    for (const auto& v : g.mesh.verts) { q.rest.push_back({ v.p, v.n, glm::vec2(v.u, v.v) }); q.in.push_back({ v.p, v.n }); }
                }
                ++at;
            }
            K.ok = found;
        }
        if (!K.ok) { log::warnf("[story] the lizard's skin is not whole: drawn stiff"); return; }
        VkCommandPoolCreateInfo pci{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pci.queueFamilyIndex = eng.graphics_queue_family_;
        vk_check(vkCreateCommandPool(eng.device_, &pci, nullptr, &K.pool), "lizard skin pool");
        for (auto& s : K.set) {
            VkCommandBufferAllocateInfo ai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
            ai.commandPool = K.pool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
            vk_check(vkAllocateCommandBuffers(eng.device_, &ai, &s.cb), "lizard skin cb");
            VkFenceCreateInfo fci{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
            vk_check(vkCreateFence(eng.device_, &fci, nullptr, &s.fence), "lizard skin fence");
        }
        size_t nv = 0, nt = 0; for (const auto& q : K.part) { nv += q.rest.size(); nt += q.idx.size() / 3; }
        log::infof("[story] the lizard's skin: %zu vertices, %zu triangles, bent every frame", nv, nt);
    }
    Skin& K = *S.liz_skin;
    if (!K.ok) return;
    const auto done = [&](Skin::Set& s) { return s.built && vkGetFenceStatus(eng.device_, s.fence) == VK_SUCCESS; };
    for (auto& s : K.set) if (!s.temp.empty() && done(s)) { for (auto& t : s.temp) vmaDestroyBuffer(eng.allocator_, t.first, t.second); s.temp.clear(); }
    const int w = (K.now + 1) % Skin::kSets;
    Skin::Set& W = K.set[w];
    if (!W.built || (w != K.traced && done(W) && eng.frame_number_ > W.frame + kFrameOverlap + 1)) {      // (never one that a frame in flight reads)
        std::vector<std::vector<Vertex>> verts(K.part.size()); std::vector<const std::vector<uint32_t>*> idx(K.part.size());
        for (size_t i = 0; i < K.part.size(); ++i) {
            Skin::Part& q = K.part[i];
            st::lizard_skin(pose, int(i), q.in, q.out);
            verts[i] = q.rest; idx[i] = &q.idx;
            for (size_t v = 0; v < q.out.size(); ++v) { verts[i][v].position = q.out[v].p; verts[i][v].normal = q.out[v].n; }
        }
        const bool create = W.g.empty();
        if (create) for (size_t i = 0; i < K.part.size(); ++i) W.g.push_back(S.liz_proto[st::liz_skin_part(int(i))][K.part[i].group]);
        vkResetFences(eng.device_, 1, &W.fence);
        vkResetCommandBuffer(W.cb, 0);
        VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(W.cb, &bi);
        eng.sys<CarCrashSys>().car_mesh_write(W.g, verts, idx, create, W.cb, W.temp);
        vkEndCommandBuffer(W.cb);
        VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO }; si.commandBufferCount = 1; si.pCommandBuffers = &W.cb;
        queue_thread::check("lizard skin submit");
        vk_check(vkQueueSubmit(eng.graphics_queue_, 1, &si, W.fence), "lizard skin submit");
        W.built = true; W.frame = eng.frame_number_; K.now = w;
    }
    // the structure the rays take: the newest that is built
    uint64_t newest = 0; K.traced = -1;
    for (int k = 0; k < Skin::kSets; ++k) if (done(K.set[k]) && K.set[k].frame + 3 >= eng.frame_number_ && K.set[k].frame >= newest) { newest = K.set[k].frame; K.traced = k; }
    if (K.now < 0) return;
    for (size_t i = 0; i < K.part.size(); ++i) {
        CastleMeshGpu& g = parts[st::liz_skin_part(int(i))][K.part[i].group];
        const CastleMeshGpu& a = K.set[K.now].g[i]; const CastleMeshGpu& b = K.traced >= 0 ? K.set[K.traced].g[i] : S.liz_proto[st::liz_skin_part(int(i))][K.part[i].group];
        g.mesh = a.mesh; g.lod_levels = 0;
        g.blas = b.blas; g.blas_buf = b.blas_buf; g.blas_alloc = b.blas_alloc; g.blas_addr = b.blas_addr; g.blas_id = b.blas_id; g.blas_live = b.blas_live; g.blas_live_gen = b.blas_live_gen;
    }
}

}  // namespace vibe
