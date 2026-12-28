// THE PLACES SEEN FROM FAR AWAY (systems/far_sectors.h; docs/systems/places.md "Places seen from far away").
//
// A round, on one worker: the central register is asked for everything within sight - 60 km from the ground, 700 km from space - and
// for its files' overviews (`overview <file>`: hundreds of places in one small answer, engine/sector_card.h); the planet's own villages
// are found by their rule and their cards made from the kit's far models; all of it is packed into the half of the buffer no frame
// reads. The frame thread starts a round when the player has gone some way, and says which half is the newest. Nothing here waits for
// a file or a server on the frame thread, and with nothing in sight a frame costs nothing.
#include "engine/vk_engine/systems/far_sectors.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/terrain_raymarch.h"
#include "engine/vk_pipelines.h"

#include "engine/cpu_prof.h"
#include "engine/far_window.h"
#include "engine/globe.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/resource.h"
#include "engine/sector.h"
#include "engine/sector_register.h"
#include "engine/settlements.h"
#include "engine/world_sources.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <future>
#include <set>
#include <unordered_map>

namespace vibe {
namespace {
namespace sr = sector_register;
constexpr size_t kHalf = 4u << 20;               // bytes a half
constexpr int    kNewVillages = 160;             // looked for in one round: the next one goes on
constexpr double kFarOnly = 150000.0;            // beyond this a card without its finest sizes will do
constexpr double kBlocksTo = 48000.0;            // the simple models are drawn out to here
constexpr uint64_t kInFlight = 6;                // frames until nothing reads the half before
double steady() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
struct Push { glm::mat4 mvp; glm::vec4 origin, axes, grid, eye; glm::uvec4 cells; glm::vec4 light, ends; };
static_assert(sizeof(Push) <= sizeof(PushConstants));
}  // namespace

struct FarPlan {
    // the worker's own (one round at a time; the frame thread touches none of it)
    std::unique_ptr<sr::Register> reg;
    settlements::Kit kit;
    sector_card::KitPieces pieces;
    bool kit_read = false, villages = true;
    struct Village { std::shared_ptr<const far_window::Sizes> sizes; glm::dvec3 G{0.0}; bool coarse = false; };
    std::unordered_map<uint64_t, Village> found;                 // sector (and wish) -> its card; sizes null: none stands there
    struct Overview { std::unordered_map<std::string, std::pair<glm::dvec3, std::shared_ptr<const far_window::Sizes>>> of; double next = 0.0; bool told = false; };
    std::unordered_map<std::string, Overview> overviews;         // by address
    std::string level; std::vector<std::pair<glm::dvec3, std::shared_ptr<const far_window::Sizes>>> level_places;      // the level's own (the city), of its world/home.cards
    // the frame thread's
    struct Round { far_window::Block block; std::vector<std::string> log; double ms = 0.0; bool more = false; size_t looked = 0, villages = 0, hosted = 0, level = 0; int half = 0; };
    std::future<Round> round;
    bool off = false, more = false, tried = false;      // (more: the last round did not get to the end)
    glm::dvec3 at{0.0}; double at_t = -1e9; float at_over = 0.0f;
    VkBuffer buf = VK_NULL_HANDLE; VmaAllocation alloc = VK_NULL_HANDLE; uint8_t* mapped = nullptr; uint64_t address = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;
    int half = 0; uint64_t flipped = 0; bool have = false;
    std::vector<far_window::Placed> places;
    // this frame's
    struct Draw { Push push; uint32_t cells = 0; float d = 0.0f; };
    std::vector<Draw> draws; uint64_t draws_frame = ~0ull;

    Round make(glm::dvec3 G, float over, float wl, double now, int half);
};

FarPlan::Round FarPlan::make(glm::dvec3 G, float over, float wl, double now, int to) {
    const auto t0 = std::chrono::steady_clock::now();
    Round R; R.half = to;
    if (!reg) {
        reg = std::make_unique<sr::Register>(sr::read_address);
        reg->add_source(res::where("asset:sectors"));
        for (const std::string& s : world_sources::get().registers) reg->add_source(s);
        if (const char* e = std::getenv("VIBE_TEST_REGISTER")) reg->add_source(e);
    }
    if (!kit_read) {
        kit_read = true;
        const res::Blob b = res::read("asset:kits/village/kit.txt");
        if (b.ok) { kit = settlements::parse_kit(b.text()); res::mount("village_kit", res::where("asset:kits/village")); }
        villages = villages && b.ok && kit.ok() && sector_card::read_kit(kit, pieces);
    }
    const double radius = std::clamp(60000.0 + 9.0 * double(over), 60000.0, 700000.0);
    struct Seen { double d; std::shared_ptr<const far_window::Sizes> sizes; };
    std::vector<Seen> seen;
    std::vector<sr::Entry> said; std::vector<sr::Overview> overs;
    reg->around(G, radius, now, said, &overs);
    reg->take_log();                                             // (places/sectors.cpp tells the same register's troubles)
    // the level's own places: the city, seen from another sector as others are from it
    if (const std::string root = res::no_level() ? std::string() : res::level_root(); root != level) {
        level = root; level_places.clear();
        const res::Blob b = root.empty() ? res::Blob{} : res::read("asset:world/home.cards");
        std::vector<sector_card::Card> cards; std::string err;
        if (b.ok && !sector_card::read(b.text(), cards, &err)) R.log.push_back("world/home.cards: " + err);
        for (sector_card::Card& c : cards) { const glm::dvec3 p = c.G; level_places.push_back({ p, far_window::sizes_of(std::move(c)) }); }
    }
    for (const auto& [p, sizes] : level_places) if (const double d = globe::ground_distance(p, G); d < radius) { seen.push_back({ d, sizes }); ++R.level; }
    // the hosted places' cards, by the register's overviews
    int fresh = 0;
    for (const sr::Overview& o : overs) {
        Overview& v = overviews[o.address];
        if (now >= v.next && fresh < 8) {
            ++fresh;
            std::string bytes, err; bool gone = false;
            std::vector<sector_card::Card> cards;
            if (sr::read_overview(o.address, bytes, gone, &err) && sector_card::read(bytes, cards, &err)) {
                v.of.clear();
                for (sector_card::Card& c : cards) { const std::string id = c.id; const glm::dvec3 at = c.G; v.of[id] = { at, far_window::sizes_of(std::move(c)) }; }
                v.next = o.address.find("://") == std::string::npos ? 1e18 : now + sr::kFresh;
                v.told = false;
            } else {
                if (!v.told) R.log.push_back("the overview " + o.address + ": " + (gone ? "is not there" : err));
                v.told = true; v.next = now + 120.0;
            }
        } else if (now >= v.next) R.more = true;
        for (const sr::Entry& e : o.places) {
            if (world_sources::get().leaves_out(e.id)) continue;
            const auto it = v.of.find(e.id);
            // (a file speaks for its own places only: the card must lie where the register has the place)
            if (it == v.of.end() || sector::cell_at(it->second.first, e.sector.level()) != e.sector) continue;
            seen.push_back({ globe::ground_distance(it->second.first, G), it->second.second }); ++R.hosted;
        }
    }
    // the planet's own villages
    if (villages && world_sources::get().villages) {
        std::vector<sector::Id> cells;
        sector::cover(G, radius, settlements::kLevel, cells);
        std::vector<std::pair<double, sector::Id>> by;
        by.reserve(cells.size());
        for (const sector::Id c : cells) by.push_back({ globe::ground_distance(sector::centre(c), G), c });
        std::sort(by.begin(), by.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        // (what the register says, by the sector: most of a wide window it says nothing about)
        const bool any_said = !said.empty();
        int made = 0;
        for (const auto& [d, c] : by) {
            const sr::Entry* e = any_said ? sr::of_sector(said, c) : nullptr;
            if (e && e->what != sr::Entry::Village) continue;
            uint64_t key = c.v;
            if (e) { const std::string w = e->name + "/" + std::to_string(int(e->wish.kind)) + "/" + std::to_string(e->wish.houses); key ^= res::fnv1a64(w.data(), w.size()) | 1u; }
            auto it = found.find(key);
            const bool close_by = d < kFarOnly;
            if (it == found.end() || (close_by && it->second.coarse && it->second.sizes)) {
                if (made >= kNewVillages) { R.more = true; continue; }
                ++made; ++R.looked;
                Village v; v.coarse = !close_by;
                settlements::Village V; sector_card::Card card;
                if (settlements::find(c, wl, kit, V, e ? e->wish : settlements::Wish{}) && sector_card::of_village(V, kit, pieces, card)) {
                    v.G = card.G; v.sizes = far_window::sizes_of(std::move(card), close_by ? 0 : 2);
                }
                it = found.insert_or_assign(key, std::move(v)).first;
            }
            if (!it->second.sizes) continue;
            const glm::dvec3 at = it->second.G;
            if (std::any_of(said.begin(), said.end(), [&](const sr::Entry& s) { return s.what == sr::Entry::Place && globe::ground_distance(sector::centre(s.sector), at) < 700.0; })) continue;
            seen.push_back({ globe::ground_distance(at, G), it->second.sizes }); ++R.villages;
        }
        // (far behind: forgotten, and found again when the player comes back)
        if (found.size() > 12000) { const auto all = std::move(found); found.clear(); for (const auto& [d, c] : by) if (const auto it = all.find(c.v); it != all.end()) found.insert(*it); }
    }
    std::sort(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) { return a.d < b.d; });
    std::vector<far_window::Item> items;
    items.reserve(seen.size());
    for (Seen& s : seen) items.push_back({ std::move(s.sizes) });
    far_window::pack(G, radius, std::clamp(0.008f * over, 60.0f, 6000.0f), items, kHalf, R.block);
    if (!R.block.bytes.empty()) std::memcpy(mapped + size_t(to) * kHalf, R.block.bytes.data(), R.block.bytes.size());
    R.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return R;
}

FarSectorsSys::Sys(VulkanEngine& engine) : SysBase(engine), plan_(std::make_unique<FarPlan>()) {
    const char* e = std::getenv("VIBE_SECTORS");
    plan_->off = std::getenv("VIBE_NO_FAR_SECTORS") != nullptr || (e && *e == '0');      // VIBE_NO_FAR_SECTORS=1: no place is seen from further off than its real models are drawn
    if (e && *e == '1') plan_->villages = false;
}
FarSectorsSys::~Sys() = default;

void FarSectorsSys::stop() {
    FarPlan& P = *plan_;
    P.off = true;
    if (P.round.valid()) P.round.wait();
}
void FarSectorsSys::destroy() {
    stop();
    FarPlan& P = *plan_;
    P.have = false;
    if (P.pipeline) vkDestroyPipeline(eng.device_, P.pipeline, nullptr);
    if (P.buf) vmaDestroyBuffer(eng.allocator_, P.buf, P.alloc);
    P.pipeline = VK_NULL_HANDLE; P.buf = VK_NULL_HANDLE;
}

uint64_t FarSectorsSys::window() const { return plan_->have ? plan_->address + uint64_t(plan_->half) * kHalf : 0ull; }

void FarSectorsSys::tick() {
    FarPlan& P = *plan_;
    if (P.off || !eng.pkgs_ || !eng.scene_desc_set_) return;
    CPU_SCOPE("+far-sectors");
    if (!P.tried) {
        P.tried = true;
        VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bi.size = kHalf * 2;
        bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO;
        ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        ai.requiredFlags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        VmaAllocationInfo info{};
        if (vmaCreateBuffer(eng.allocator_, &bi, &ai, &P.buf, &P.alloc, &info) != VK_SUCCESS || !info.pMappedData) { log::warnf("[far] no memory for the places seen from far away"); P.off = true; return; }
        P.mapped = static_cast<uint8_t*>(info.pMappedData);
        P.address = buffer_device_address(eng.device_, P.buf);
        const std::string sd = VIBE_SHADER_DIR;
        vkpipe::GraphicsPipelineConfig c{};
        c.vert = vkpipe::load_shader_module(eng.device_, sd + "/far_sectors.vert.spv");
        c.frag = vkpipe::load_shader_module(eng.device_, sd + "/far_sectors.frag.spv");
        c.layout = eng.pipeline_layout_;
        c.color_format = eng.scene_color_format_;
        c.color_attachment_count = 1;
        c.depth_format = VK_FORMAT_UNDEFINED;
        c.cull = VK_CULL_MODE_NONE;
        c.depth_test = false;                     // (far_sectors.frag: the far land has no depth to test against)
        c.depth_write = false;
        c.premultiplied_blend = true;
        if (c.vert && c.frag) P.pipeline = vkpipe::build_graphics_pipeline(eng.device_, c);
        vkDestroyShaderModule(eng.device_, c.vert, nullptr);
        vkDestroyShaderModule(eng.device_, c.frag, nullptr);
    }
    static const bool lg = std::getenv("VIBE_LOG_SECTORS") != nullptr;
    if (P.round.valid()) {
        if (P.round.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        FarPlan::Round R = P.round.get();
        for (const std::string& l : R.log) log::warnf("[far] %s", l.c_str());
        if (lg) log::infof("[far] a round: %zu villages, %zu hosted places and %zu of the level's own in sight, %zu sectors looked at anew, %.0f KB (%zu left out), %.1f ms on its worker%s",
                           R.villages, R.hosted, R.level, R.looked, double(R.block.bytes.size()) / 1024.0, R.block.left_out, R.ms, R.more ? ", more to come" : "");
        P.places = std::move(R.block.places);
        P.have = !R.block.bytes.empty();
        P.half = R.half; P.flipped = eng.frame_number_; P.more = R.more;
    }
    if (eng.frame_number_ < P.flipped + kInFlight) return;
    const double now = steady();
    const glm::vec3 eye = eng.player_.eye_position();
    const glm::dvec3 G = globe::to_planet(globe::current(), double(eye.x), double(eye.z));
    const float over = std::max(eye.y - eng.rt_.water_level, 1.0f);
    const double went = globe::ground_distance(G, P.at), dt = now - P.at_t;
    const bool moved = went > 5000.0 + 0.5 * double(over), climbed = std::abs(std::log((over + 1500.0f) / (P.at_over + 1500.0f))) > 0.3f;
    if (dt < 0.25 || !(P.more || moved || climbed || dt > 180.0)) return;
    P.at = G; P.at_t = now; P.at_over = over;
    P.round = std::async(std::launch::async, [this, G, over, wl = eng.rt_.water_level, now, to = P.have ? 1 - P.half : P.half] { jobs::Background bg; return plan_->make(G, over, wl, now, to); });
}

// THIS FRAME'S SIMPLE MODELS: which places are in the view, how far off, and which size of their cells is about a pixel wide there.
bool FarSectorsSys::any() const {
    FarPlan& P = *plan_;
    if (P.off || !P.have || !P.pipeline || P.places.empty()) return false;
    if (P.draws_frame == eng.frame_number_) return !P.draws.empty();
    P.draws_frame = eng.frame_number_;
    P.draws.clear();
    CPU_SCOPE("+far-sectors-view");
    const FrameView& fv = eng.current_frame_view_;
    const glm::vec3 eye = fv.eye_pos;
    // (how far the land is marched at this height, compose.frag `fl`: what lies beyond is in the planet's own picture)
    const float marched = glm::clamp(1500.0f + std::max(eye.y, 0.0f) * 100.0f, 1500.0f, 80000.0f) * (1.0f - glm::smoothstep(25000.0f, 60000.0f, eye.y));
    if (marched < 1000.0f) return false;
    const globe::Chart& C = globe::current();
    const float px = 2.0f / (std::abs(fv.proj[1][1]) * std::max(1.0f, float(eng.render_extent_.height)));
    const float night = glm::clamp(eng.env_->night >= 0.0f ? eng.env_->night : 1.0f - glm::smoothstep(4.0f, 16.0f, eng.rt_.sun_pitch_deg), 0.0f, 1.0f);
    const VkExtent2D part = eng.tr_use_lowres() ? eng.tr_->lr_extent : eng.render_extent_;
    const glm::vec2 hits(float(part.width) / float(eng.render_extent_.width), float(part.height) / float(eng.render_extent_.height));
    const glm::dvec3 up = globe::to_planet(C, double(eye.x), double(eye.z));
    auto& packs = eng.sys<PackagesSys>();
    for (const far_window::Placed& q : P.places) {
        if (globe::ground_distance(q.G, up) > kBlocksTo) break;      // (nearest first, as of the round's start: good enough at this distance)
        const glm::dvec2 at = globe::to_chart(C, q.G);
        const glm::vec3 o(float(at.x), q.y, float(at.y));
        const float d = glm::distance(o, eye);
        if (d + q.half < 200.0f || d - q.half > 0.95f * marched) continue;
        const glm::vec3 r(q.half, q.high + 5.0f, q.half);
        if (!aabb_visible(fv.frustum, o - r, o + r)) continue;
        // where the real models stand there are no blocks
        float from = 0.0f;
        if (!q.id.empty() && packs.pkg_models_in(packs.pkg_slot_of(q.id))) from = eng.object_far_ * 0.94f;
        if (d + q.half < from) continue;
        FarPlan::Draw D; D.d = d;
        size_t k = 0;
        while (k + 1 < q.sizes.size() && q.sizes[k].cell < 1.3f * px * std::max(d - q.half, 1.0f)) ++k;
        const far_window::Placed::Size& s = q.sizes[k];
        const auto toward = [&](const glm::dvec3& v) { const glm::dvec2 e = globe::to_chart(C, glm::normalize(q.G + v * (100.0 / globe::kR))) - at; return glm::normalize(glm::vec2(e)); };
        const glm::vec2 ax = toward(q.E), az = toward(q.S);
        const glm::vec2 e2(eye.x - o.x, eye.z - o.z);
        const float ex = glm::dot(e2, ax), ez = glm::dot(e2, az);
        Push& p = D.push;
        p.mvp = fv.vp;
        p.origin = glm::vec4(o, s.cell);
        p.axes = glm::vec4(ax, az);
        p.grid = glm::vec4(q.x0, q.z0, q.step, px);
        p.eye = glm::vec4(eye, from);
        const uint64_t a = window() + s.first;
        // (far to near: along the axis the eye looks along first)
        p.cells = glm::uvec4(uint32_t(a), uint32_t(a >> 32), uint32_t(s.nx) | uint32_t(s.nz) << 8, (ex < 0.0f ? 1u : 0u) | (ez < 0.0f ? 2u : 0u) | (std::abs(ex) > std::abs(ez) ? 4u : 0u));
        p.light = glm::vec4(night, eng.env_->snow, hits);
        p.ends = glm::vec4(marched, 0.0f, 0.0f, 0.0f);
        D.cells = uint32_t(s.nx) * uint32_t(s.nz);
        P.draws.push_back(D);
    }
    std::sort(P.draws.begin(), P.draws.end(), [](const auto& a, const auto& b) { return a.d > b.d; });
    static const bool lg = std::getenv("VIBE_LOG_SECTORS") != nullptr;
    if (lg && eng.frame_number_ % 200 == 0) {
        log::infof("[far] %zu places in the picture, the nearest %.0f m off, %.0f m across, drawn from %.0f m", P.draws.size(), P.draws.empty() ? 0.0 : double(P.draws.back().d), P.draws.empty() ? 0.0 : double(P.draws.back().push.origin.w) * double(P.draws.back().push.cells.z & 255u), P.draws.empty() ? 0.0 : double(P.draws.back().push.eye.w));
    }
    return !P.draws.empty();
}

void FarSectorsSys::draw(VkCommandBuffer cmd) {
    if (!any()) return;
    FarPlan& P = *plan_;
    vkinit::transition_image(cmd, eng.scene_color_image_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    const VkRenderingAttachmentInfo ca = vkinit::color_attachment_info(eng.scene_color_view_, nullptr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, eng.render_extent_ };
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vpt{ 0.0f, 0.0f, float(eng.render_extent_.width), float(eng.render_extent_.height), 0.0f, 1.0f };
    const VkRect2D sc{ { 0, 0 }, eng.render_extent_ };
    vkCmdSetViewport(cmd, 0, 1, &vpt);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_layout_, 0, 1, &eng.scene_desc_set_, 0, nullptr);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, P.pipeline);
    for (const FarPlan::Draw& d : P.draws) {
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(Push), &d.push);
        vkCmdDraw(cmd, 18, d.cells, 0, 0);
    }
    vkCmdEndRendering(cmd);
    vkinit::transition_image(cmd, eng.scene_color_image_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    eng.prof_mark(cmd, "far_sectors");
}

}  // namespace vibe
