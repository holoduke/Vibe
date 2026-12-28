#pragma once
// The rockfalls of Mount Bruna (nature/rock_fall.cpp). Private to that file and the passes that draw them; vk_engine.h only knows
// the name (rock_fall_).

#include "engine/vk_engine.h"
#include "engine/bruna_fall.h"

#include <vector>

namespace vibe {

struct VulkanEngine::RockFall {
    Mesh                   mesh[volcano::fall::kinds]{};
    std::vector<glm::vec3> hull[volcano::fall::kinds];      // (the same stones for the physics)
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
};

} // namespace vibe
