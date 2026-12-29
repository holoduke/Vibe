// state/tier_pool.h: models drawn through copies, held at the detail their nearest copy asks for.
#include "engine/vk_engine/state/tier_pool.h"
#include "engine/facade_glass.h"

#include "engine/cache_dir.h"
#include "engine/cpu_prof.h"
#include "engine/frame_budget.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/mesh_lod.h"
#include "engine/stream_director.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/state/part_blas.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace vibe {
namespace {
constexpr uint64_t kKey = uint64_t(1) << 61;
}  // namespace

VulkanEngine::CastleMeshGpu VulkanEngine::TierPool::add(VulkanEngine& E, const std::string& name, const game::LevelMesh& lm) {
    static const bool off = std::getenv("VIBE_NO_CHUNK_TIERS") != nullptr || std::getenv("VIBE_NO_MESH_LOD") != nullptr;
    if (off || lm.sway || lm.tex_albedo == -3 || facade::draws_itself(lm.tex_albedo) || lm.full_emissive || lm.idx.size() < chunks::kLeastTris * 3) return E.sys<PackagesSys>().make_mesh_part(lm);
    const Vertex* v = reinterpret_cast<const Vertex*>(lm.verts.data());
    MeshLods lods = build_mesh_lods_cached(v, lm.verts.size(), lm.idx.data(), lm.idx.size());
    const std::vector<chunks::Source> src{ { v, lm.verts.size(), lm.idx.data(), lm.idx.size(), &lods } };
    auto store = std::make_shared<chunks::Store>();
    chunks::Arrays a;
    int t = 0;
    if (lods.levels > 0 && chunks::open_or_make(cache_path("chunks"), name, src, *store)) t = store->chunks[0].tiers - 1;
    if (t < 1 || !chunks::make_tier(src[0], t, a)) {
        stash_mesh_lods(v, lm.verts.size(), lm.idx.data(), lm.idx.size(), std::move(lods));
        return E.sys<PackagesSys>().make_mesh_part(lm);
    }
    if (!E.tier_pool_) E.tier_pool_ = new TierPool();
    game::LevelMesh m = lm;
    static_assert(sizeof(game::LevelVertex) == sizeof(Vertex));
    m.verts.resize(a.verts.size());
    std::memcpy(m.verts.data(), a.verts.data(), a.verts.size() * sizeof(Vertex));
    m.idx = std::move(a.idx);
    stash_mesh_lods(reinterpret_cast<const Vertex*>(m.verts.data()), m.verts.size(), m.idx.data(), m.idx.size(), std::move(a.lods));
    CastleMeshGpu g = E.sys<PackagesSys>().make_mesh_part(m);
    g.lod_whole = uint32_t(lm.idx.size());
    Item it;
    it.store = std::move(store); it.tier = t; it.ssdm = lm.ssdm; it.lo = lm.bmin; it.hi = lm.bmax;
    E.tier_pool_->items.push_back(std::move(it));
    g.chunk_key = kKey | uint64_t(E.tier_pool_->items.size());
    return g;
}

void VulkanEngine::TierPool::bind(CastleMeshGpu& g) {
    if (!(g.chunk_key & kKey)) return;
    const size_t i = size_t(g.chunk_key & ~kKey) - 1;
    if (i < items.size()) items[i].at = &g;
}

void VulkanEngine::TierPool::near_by(const CastleMeshGpu& g, float d, uint64_t frame) {
    if (!(g.chunk_key & kKey)) return;
    const size_t i = size_t(g.chunk_key & ~kKey) - 1;
    if (i >= items.size()) return;
    Item& it = items[i];
    it.d = it.seen == frame ? std::min(it.d, d) : d;
    it.seen = frame;
}

float VulkanEngine::TierPool::waiting() const { return ready.empty() ? 1e9f : ready.back().d; }

void VulkanEngine::TierPool::tick(VulkanEngine& E, double& ms) {
    if (!E.tier_pool_) return;
    TierPool& S = *E.tier_pool_;
    CPU_SCOPE("+tier-pool");
    for (auto it = S.retired.begin(); it != S.retired.end();) {
        if (--it->first > 0) { ++it; continue; }
        E.sys<PackagesSys>().destroy_mesh_parts(it->second);
        it = S.retired.erase(it);
    }
    // on the card and its ray-tracing structure built: into the template
    if (!S.coming.empty()) {
        std::vector<CastleMeshGpu> old;
        std::erase_if(S.coming, [&](Coming& c) {
            if (partblas::pending(c.g) || gpu_async_as_pending(uint64_t(c.g.mesh.vertex_buffer)) || gpu_async_as_pending(uint64_t(c.g.mesh.index_buffer))) return false;
            Item& it = S.items[c.item];
            old.push_back(*it.at);
            take_tier(*it.at, c.g, it.store->chunks[0], it.tier, c.tier);
            it.tier = c.tier; it.coming = false; ++S.swaps;
            return true;
        });
        if (!old.empty()) { S.retired.emplace_back(12, std::move(old)); ++E.hw_gen_; }
    }
    // read: onto the card
    if (S.job.valid() && S.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) S.ready = S.job.get();
    if (!S.ready.empty() && ms > 0.0) {
        const FrameBudget fb(ms);
        std::optional<GpuAsyncBatch> batch;
        std::vector<CastleMeshGpu> made;
        for (int n = 0; n < 8 && !S.ready.empty() && (n == 0 || !fb.spent()); ++n) {
            Ask a = std::move(S.ready.back());
            S.ready.pop_back();
            Item& it = S.items[a.item];
            if (!a.ok) { it.coming = false; it.store.reset(); log::warnf("[chunks] an aircraft's block could not be read: it stays as it is"); continue; }
            if (!batch) batch.emplace(E.device_, E.graphics_queue_, E.graphics_queue_family_);
            made.push_back(tier_mesh(*it.at, a.a, [&](const Vertex* v, uint32_t nv, const uint32_t* i, uint32_t ni) {
                return create_mesh_from_data(E.device_, E.allocator_, E.graphics_queue_, E.graphics_queue_family_, v, nv, i, ni); }));
            S.coming.push_back({ a.item, a.tier, {} });
        }
        if (!made.empty()) {
            E.sys<PackagesSys>().build_mesh_part_blas(made);      // (not compacted: the copies take the structure field by field - state/part_blas.h)
            for (size_t k = 0; k < made.size(); ++k) S.coming[S.coming.size() - made.size() + k].g = made[k];
        }
        batch.reset();
        ms = std::max(ms - fb.used_ms(), 0.0);
    }
    if (S.job.valid() || !S.ready.empty() || E.frame_number_ % 6 != 3) return;
    PView view;
    view.half_h = 0.5f * float(E.render_extent_.height); view.px_m = view.half_h * std::max(std::abs(E.current_frame_view_.proj[1][1]), 0.1f);
    const float scale = director::the().room.scale;
    std::vector<Ask> ask;
    for (size_t i = 0; i < S.items.size(); ++i) {
        Item& it = S.items[i];
        if (!it.at || !it.store || it.coming) continue;
        const float d = E.frame_number_ - it.seen > 120 ? 1e9f : it.d / scale;
        const int t = d >= 1e8f ? it.store->chunks[0].tiers - 1 : p_tier_at(it.store->chunks[0], it.tier, it.ssdm, it.lo, it.hi, d, view);
        if (t != it.tier) ask.push_back({ i, t, d, it.store, {}, false });
    }
    if (ask.empty()) return;
    std::sort(ask.begin(), ask.end(), [](const Ask& a, const Ask& b) { return a.d > b.d; });      // (the nearest last: taken from the back)
    if (ask.size() > 32) ask.erase(ask.begin(), ask.end() - 32);
    for (const Ask& a : ask) S.items[a.item].coming = true;
    S.job = std::async(std::launch::async, [ask = std::move(ask)]() mutable {
        jobs::Background bg(ask.back().d < 60.0f ? jobs::Background::Nearby : jobs::Background::Normal);
        for (Ask& a : ask) a.ok = a.store->read(0, a.tier, a.a);
        return std::move(ask);
    });
}

void VulkanEngine::TierPool::destroy(VulkanEngine& E) {      // (the templates are their owner's; here: what is on its way or was exchanged)
    if (!E.tier_pool_) return;
    TierPool& S = *E.tier_pool_;
    if (S.job.valid()) S.job.wait();
    for (Coming& c : S.coming) { std::vector<CastleMeshGpu> one{ c.g }; E.sys<PackagesSys>().destroy_mesh_parts(one); }
    for (auto& r : S.retired) E.sys<PackagesSys>().destroy_mesh_parts(r.second);
    delete E.tier_pool_;
    E.tier_pool_ = nullptr;
}

}  // namespace vibe
