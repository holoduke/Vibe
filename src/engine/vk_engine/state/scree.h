#pragma once
// Scree streamed round the camera (vk_engine/scree_stream.cpp). Private to that file and the
// two passes that draw it; vk_engine.h only knows the name (scree_).

#include "engine/vk_engine.h"
#include "engine/scatter.h"
#include "engine/bruna_fall.h"

#include <map>
#include <utility>
#include <vector>

namespace vibe {

struct VulkanEngine::ScreeState {
    ScatterParams params{};                  // the rule's inputs (build_scatter_from; trees not kept)
    bool          have_params = false;
    Mesh          mesh[kScreeMeshes]{};      // the angular scree meshes
    // The same four shapes in motion on Mount Bruna.
    std::vector<glm::vec3> hull[kScreeMeshes];
    volcano::fall::Sequence sequence;
    volcano::fall::Fall fall;
    struct Loose {
        uint32_t id{}, handle{};
        glm::mat4 model{1}, previous{1};
        glm::vec3 velocity{};
        float cooldown{};
        float dust{};                        // what a blow still gives off (it dies away within half a second)
        bool  struck{};                      // ... and it is new: sprites, once, where the smoke volume does not reach
    };
    std::array<Loose,volcano::fall::capacity> loose{};
    uint32_t ground{};
    float age{};
    int released{};
    glm::vec3 cloud_at{0.f};             // the dust cloud the smoke volume holds, how long ago it was fed, and the stone that leads it (dust_fall)
    float cloud_t{1e9f};
    int cloud_lead{-1};
    void tick_fall(VulkanEngine& engine, float dt);
    void clear_fall(PhysicsWorld& physics);
    void dust_fall(VulkanEngine& engine, float dt);

    template<class Draw>
    void draw_fall(VkCommandBuffer cmd, const Mesh& cube, Draw draw) const {
        if (!ground) return;
        const VkDeviceSize offset = 0;
        for (int i=0; i<released; ++i) {
            if (!loose[i].id) continue;
            const auto& rock = mesh[fall.stones[i].kind];
            vkCmdBindVertexBuffers(cmd, 0, 1, &rock.vertex_buffer, &offset);
            vkCmdBindIndexBuffer(cmd, rock.index_buffer, 0, VK_INDEX_TYPE_UINT32);
            draw(loose[i], rock.index_count);
        }
        vkCmdBindVertexBuffers(cmd, 0, 1, &cube.vertex_buffer, &offset);
        vkCmdBindIndexBuffer(cmd, cube.index_buffer, 0, VK_INDEX_TYPE_UINT32);
    }
    // A chunk = kChunkCells x kChunkCells of the rule's 5 m cells.
    static constexpr int   kChunkCells = 8;  // 40 m
    struct Chunk { std::vector<ScatterInstance> rocks[kScreeMeshes]; glm::vec3 mn{ 0.0f }, mx{ 0.0f }; };
    std::map<std::pair<int, int>, Chunk> chunks;
    // The instances on the GPU: kBuffers ring buffers (one is rewritten while the others may
    // still be read by the frames in flight), each sorted by mesh then chunk.
    static constexpr int      kBuffers = 3;
    static constexpr uint32_t kCapacity = 60000;
    VkBuffer      buf[kBuffers]{};
    VmaAllocation alloc[kBuffers]{};
    void*         mapped[kBuffers]{};
    int           cur = -1;                  // the buffer drawn from (-1 = none yet)
    std::vector<ScatterCell> cells[kScreeMeshes];        // per mesh: per chunk, a range in buf[cur]
    uint32_t      count = 0;
    bool          dirty = false;
    uint64_t      last_upload = 0;
};

} // namespace vibe
