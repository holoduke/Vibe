#pragma once
// THE TIER POOL: models read once at start and drawn through copies placed each frame (the aircraft of the field), whose
// geometry is on the card at the detail their nearest copy asks for - engine/chunk_store.h, as the packages' blocks.
// At start each is only its COARSEST tier. Whoever places a copy says how far off it is (`near_by`); `tick` reads a finer or a
// coarser tier on a worker, puts it on the card and exchanges it in the template once its ray-tracing structure is built:
// next frame's copies have it. A template nobody placed for two seconds goes back to its coarsest.
// VIBE_NO_CHUNK_TIERS=1: every template whole from the start.
#include "engine/chunk_store.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/state/chunk_view.h"

#include <future>
#include <memory>
#include <string>
#include <vector>

namespace vibe {

struct VulkanEngine::TierPool {
    struct Item {
        CastleMeshGpu* at = nullptr;                  // the template (bind: its address once its list is complete)
        std::shared_ptr<chunks::Store> store;         // a file of one block
        int   tier = 0;
        float ssdm = 0.0f;
        glm::vec3 lo{0.0f}, hi{0.0f};                 // its box in its own frame
        float d = 1e9f; uint64_t seen = 0;            // the nearest copy of the last frame that had one
        bool  coming = false;
    };
    struct Ask { size_t item; int tier; float d; std::shared_ptr<chunks::Store> store; chunks::Arrays a; bool ok = false; };
    struct Coming { size_t item; int tier; CastleMeshGpu g; };
    std::vector<Item> items;
    std::future<std::vector<Ask>> job;
    std::vector<Ask> ready;                           // (the nearest last)
    std::vector<Coming> coming;
    std::vector<std::pair<int, std::vector<CastleMeshGpu>>> retired;
    size_t swaps = 0;

    static CastleMeshGpu add(VulkanEngine& E, const std::string& name, const game::LevelMesh& lm);   // instead of make_mesh_part
    void bind(CastleMeshGpu& g);                                          // it stays at this address from now on
    void near_by(const CastleMeshGpu& g, float d, uint64_t frame);        // a copy of it is placed `d` metres off
    float waiting() const;                                                // how far off the nearest piece read and not yet up is (1e9: none)
    static void tick(VulkanEngine& E, double& ms);
    static void destroy(VulkanEngine& E);
};

}  // namespace vibe
