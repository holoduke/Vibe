// Screens that play a film: systems/live_screens.h.
#include "engine/vk_engine/systems/live_screens.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/resource.h"
#include "engine/video_play.h"
#include "engine/vk_initializers.h"

#include <vk_mem_alloc.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

namespace vibe {
namespace live_screens {
namespace {
std::mutex g_names_m;
std::vector<std::string> g_names;
}
int slot_of(const std::string& uri) {
    std::lock_guard<std::mutex> l(g_names_m);
    for (size_t i = 0; i < g_names.size(); ++i) if (g_names[i] == uri) return int(i);
    if (g_names.size() >= size_t(kFilms)) return -1;
    g_names.push_back(uri);
    return int(g_names.size()) - 1;
}
static std::string name_of(int slot) {
    std::lock_guard<std::mutex> l(g_names_m);
    return size_t(slot) < g_names.size() ? g_names[size_t(slot)] : std::string();
}
}  // namespace live_screens

using namespace live_screens;

namespace {
constexpr int   kAhead = 4;                 // frames read ahead of the picture, each in a buffer of its own
constexpr int   kLeast = 5;                 // (the coarsest first level a frame is sent from)
constexpr size_t kAtOnce = 9u << 20;         // (bytes) that much goes to the card in one picture; a film over it waits for the next
constexpr float kFar = 900.0f;              // (m) a screen further off stands still
constexpr double kPatience = 20.0;          // (s) out of the picture that long: its reader is given back
struct Pic { VkImage image = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; VkImageView view = VK_NULL_HANDLE; };
struct Buf {
    enum : int { kFree, kReady, kOnCard };
    VkBuffer buffer = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; void* map = nullptr;
    int state = kFree; uint64_t order = 0, until = 0; video_play::Mean mean;
};
struct Film {
    // (the reading thread's)
    std::unique_ptr<video_play::Reader> reader;
    uint64_t read = 0;
    // (both, under the lock)
    bool wanted = false, dead = false, made = false;
    std::array<Buf, kAhead> buf;
    double idle = 0.0;
    // (made once by the reading thread, before `made`)
    video_play::Layout layout;
    double fps = 24.0;
    Pic pic[2];
    // (the frame thread's)
    bool in_view = false, first = true, bound = false;
    int need = kLeast, sent = 0;           // the finest level a screen in the picture can show (this frame), and the finest one the last frame came with
    double due = 0.0;
    glm::vec3 light{ 0.0f };
};
}  // namespace

struct LiveScreensSys::State {
    VkDevice device = VK_NULL_HANDLE; VmaAllocator alloc = nullptr;
    VkSampler sampler = VK_NULL_HANDLE;
    Pic dark[2];
    std::array<Film, kFilms> film;
    std::mutex m;
    std::condition_variable cv;
    std::thread worker;
    bool stop = false;
    double read_ms = 0.0; uint64_t read_n = 0, copied = 0; double t = 0.0, bytes = 0.0; int turn = 0;

    Pic picture(int w, int h, int levels, VkFormat f) {
        Pic p;
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO; ici.imageType = VK_IMAGE_TYPE_2D; ici.format = f;
        ici.extent = { uint32_t(w), uint32_t(h), 1 }; ici.mipLevels = uint32_t(levels); ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT; ici.tiling = VK_IMAGE_TILING_OPTIMAL; ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{}; aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(alloc, &ici, &aci, &p.image, &p.alloc, nullptr), "live screen image");
        VkImageViewCreateInfo vci{};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO; vci.image = p.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = f;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(levels), 0, 1 };
        vk_check(vkCreateImageView(device, &vci, nullptr, &p.view), "live screen view");
        return p;
    }
    void make(Film& f) {                    // (the reading thread: its pictures and buffers, once)
        f.layout = f.reader->layout(); f.fps = f.reader->fps();
        for (int p = 0; p < 2; ++p) f.pic[p] = picture(f.layout.plane[p][0].w, f.layout.plane[p][0].h, int(f.layout.plane[p].size()), p ? VK_FORMAT_R8G8_UNORM : VK_FORMAT_R8_UNORM);
        for (Buf& b : f.buf) {
            VkBufferCreateInfo bci{}; bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO; bci.size = f.layout.bytes; bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
            VmaAllocationCreateInfo sci{}; sci.usage = VMA_MEMORY_USAGE_AUTO; sci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
            VmaAllocationInfo info{};
            vk_check(vmaCreateBuffer(alloc, &bci, &sci, &b.buffer, &b.alloc, &info), "live screen buffer");
            b.map = info.pMappedData;
        }
    }
    void run() {
        std::vector<uint8_t> frame;
        std::unique_lock<std::mutex> l(m);
        while (!stop) {
            // the film with the fewest frames in hand
            int at = -1, fewest = kAhead, room = -1;
            for (int i = 0; i < kFilms; ++i) {
                Film& f = film[size_t(i)];
                if (f.dead) continue;
                if (!f.wanted) { if (f.reader && f.idle > kPatience) { auto r = std::move(f.reader); l.unlock(); r.reset(); l.lock(); } continue; }
                int free = -1, have = 0;
                for (int k = 0; k < kAhead; ++k) { if (f.buf[size_t(k)].state == Buf::kFree) free = k; if (f.buf[size_t(k)].state == Buf::kReady) ++have; }
                if ((free >= 0 || !f.made) && have < fewest) { fewest = have; at = i; room = free < 0 ? 0 : free; }
            }
            if (at < 0) { cv.wait(l); continue; }
            Film& f = film[size_t(at)];
            Buf& b = f.buf[size_t(room)];
            const bool made = f.made;
            l.unlock();
            bool ok = true;
            const auto t0 = std::chrono::steady_clock::now();
            if (!f.reader) {
                std::string err;
                f.reader = video_play::Reader::open(res::where(name_of(at)), &err);
                if (!f.reader || (made && f.reader->layout().bytes != f.layout.bytes)) { ok = false; log::warnf("[screens] %s: %s", name_of(at).c_str(), f.reader ? "another size than before" : err.c_str()); }
                else if (!made) { make(f); log::infof("[screens] %s: %d x %d, %.0f a second", name_of(at).c_str(), f.reader->width(), f.reader->height(), f.fps); }
            }
            video_play::Mean mean;
            if (ok) {
                frame.resize(f.layout.bytes);
                ok = f.reader->next(frame.data());
                if (ok) { std::memcpy(b.map, frame.data(), frame.size()); vmaFlushAllocation(alloc, b.alloc, 0, VK_WHOLE_SIZE); mean = video_play::mean_of(f.layout, frame.data()); }
                else log::warnf("[screens] %s: cannot be read on", name_of(at).c_str());
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            l.lock();
            if (ok) { f.made = true; b.mean = mean; b.order = ++f.read; b.state = Buf::kReady; read_ms += ms; ++read_n; }
            else f.dead = true;
        }
        for (Film& f : film) f.reader.reset();      // (on the thread that opened them)
    }
    void bind(VkDescriptorSet set, int slot, const Pic p[2]) {
        VkDescriptorImageInfo ii[2]; VkWriteDescriptorSet wr[2]{};
        for (int k = 0; k < 2; ++k) {
            ii[k] = { sampler, p[k].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            wr[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[k].dstSet = set; wr[k].dstBinding = kBinding; wr[k].dstArrayElement = uint32_t(slot + k * kFilms);
            wr[k].descriptorCount = 1; wr[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wr[k].pImageInfo = &ii[k];
        }
        vkUpdateDescriptorSets(device, 2, wr, 0, nullptr);
    }
};

void LiveScreensSys::init() {
    s = std::make_shared<State>();
    s->device = eng.device_; s->alloc = eng.allocator_;
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO; si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.anisotropyEnable = VK_TRUE; si.maxAnisotropy = 8.0f; si.maxLod = VK_LOD_CLAMP_NONE;
    vk_check(vkCreateSampler(s->device, &si, nullptr, &s->sampler), "live screen sampler");
    s->dark[0] = s->picture(1, 1, 1, VK_FORMAT_R8_UNORM); s->dark[1] = s->picture(1, 1, 1, VK_FORMAT_R8G8_UNORM);
    vkinit::one_time_submit(s->device, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        for (int k = 0; k < 2; ++k) {
            vkinit::transition_image(cb, s->dark[k].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkClearColorValue c{}; c.float32[0] = k ? 128.0f / 255.0f : 16.0f / 255.0f; c.float32[1] = 128.0f / 255.0f;
            const VkImageSubresourceRange r{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCmdClearColorImage(cb, s->dark[k].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &r);
            vkinit::transition_image(cb, s->dark[k].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
    });
    for (int i = 0; i < kFilms; ++i) s->bind(eng.scene_desc_set_, i, s->dark);
}

void LiveScreensSys::destroy() {
    if (!s) return;
    { std::lock_guard<std::mutex> l(s->m); s->stop = true; }
    s->cv.notify_all();
    if (s->worker.joinable()) s->worker.join();
    if (s->read_n) log::infof("[screens] %llu frames read, %.2f ms each on the reading thread; %llu copied, %.2f MB each", (unsigned long long)s->read_n, s->read_ms / double(s->read_n), (unsigned long long)s->copied, s->bytes / 1048576.0 / double(std::max<uint64_t>(s->copied, 1)));
    const auto drop = [&](Pic& p) { if (p.view) vkDestroyImageView(s->device, p.view, nullptr); if (p.image) vmaDestroyImage(s->alloc, p.image, p.alloc); p = Pic{}; };
    for (Film& f : s->film) { for (Pic& p : f.pic) drop(p); for (Buf& b : f.buf) if (b.buffer) vmaDestroyBuffer(s->alloc, b.buffer, b.alloc); }
    for (Pic& p : s->dark) drop(p);
    if (s->sampler) vkDestroySampler(s->device, s->sampler, nullptr);
    s.reset();
}

float LiveScreensSys::shown(int slot, const glm::vec3& lo, const glm::vec3& hi) {
    if (!s || slot < 0 || slot >= kFilms) return 0.0f;
    std::lock_guard<std::mutex> l(s->m);
    Film& f = s->film[size_t(slot)];
    if (f.dead) return 0.0f;
    {
        // (a box all of whose corners lie past one side of the picture is out of it; the eye within 25 m counts as seeing it - in a mirror)
        const auto& fv = eng.current_frame_view_;
        const float d = glm::distance(fv.eye_pos, glm::clamp(fv.eye_pos, lo, hi));
        bool in = d < 25.0f;
        if (!in && d < kFar) {
            int out[5] = {};
            for (int k = 0; k < 8; ++k) {
                const glm::vec4 q = fv.vp * glm::vec4((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z, 1.0f);
                out[0] += q.x < -q.w; out[1] += q.x > q.w; out[2] += q.y < -q.w; out[3] += q.y > q.w; out[4] += q.w <= 0.0f;
            }
            in = true;
            for (int k : out) if (k == 8) in = false;
        }
        f.in_view |= in;
        if (in && f.made) {      // (how many lines of the film there are to a line of the picture, there where the screen is nearest: one level finer than that)
            const float px = 0.5f * float(eng.swapchain_extent_.height) * std::abs(fv.proj[1][1]) * (hi.y - lo.y) / std::max(d, 0.5f);
            f.need = std::min(f.need, std::clamp(int(std::floor(std::log2(std::max(float(f.layout.plane[0][0].h) / std::max(px, 1.0f), 1.0f)))) - 1, 0, kLeast));
        }
    }
    return f.bound ? 4.0f + float(slot) : 4.0f + float(kFilms);
}

glm::vec3 LiveScreensSys::light(int slot) const {
    return s && slot >= 0 && slot < kFilms ? s->film[size_t(slot)].light : glm::vec3(0.0f);
}

// The first level of a film's plane that is sent when its brightness goes from level `from` on (a plane never without its last).
static int level(const Film& f, int plane, int from) { return std::min(from, int(f.layout.plane[plane].size()) - 1); }

void LiveScreensSys::record(VkCommandBuffer cmd, float dt) {
    if (!s) return;
    static const bool off = std::getenv("VIBE_NO_SCREENS") != nullptr;      // VIBE_NO_SCREENS=1: the towers' film screens stay dark (nothing read, nothing copied)
    if (off) return;
    uint64_t done = 0;
    bool asked = false;
    for (const Film& f : s->film) asked |= f.in_view || f.made;
    if (!asked) return;
    vkGetSemaphoreCounterValue(s->device, eng.gfx_timeline_, &done);
    const double step = std::clamp(double(dt), 0.0, 0.1);
    s->t += step;
    std::array<Buf*, kFilms> go{};
    std::array<int, kFilms> from{};
    size_t sum = 0;
    {
        std::lock_guard<std::mutex> l(s->m);
        s->turn = (s->turn + 1) % kFilms;
        for (int n = 0; n < kFilms; ++n) {
            const int i = (n + s->turn) % kFilms;
            Film& f = s->film[size_t(i)];
            f.wanted = f.in_view; f.idle = f.in_view ? 0.0 : f.idle + step;
            for (Buf& b : f.buf) if (b.state == Buf::kOnCard && b.until <= done) b.state = Buf::kFree;
            if (!f.in_view || !f.made) continue;
            f.in_view = false;
            f.due -= step;
            const int lv = f.first ? 0 : f.need;
            if (f.due > 0.0 && lv >= f.sent) continue;      // (somebody came nearer: the finer levels at once)
            const size_t bytes = f.layout.bytes >> (2 * lv);
            if (sum && sum + bytes > kAtOnce) continue;
            Buf* next = nullptr;
            for (Buf& b : f.buf) if (b.state == Buf::kReady && (!next || b.order < next->order)) next = &b;
            if (!next) { f.due = 0.0; continue; }      // (the reader is behind: the film waits, it does not skip)
            next->state = Buf::kOnCard; next->until = eng.gfx_timeline_value_ + 1;
            f.due = std::max(f.due + 1.0 / f.fps, 0.0);
            go[size_t(i)] = next; from[size_t(i)] = f.sent = lv; sum += bytes;
        }
        for (Film& f : s->film) { f.in_view = false; f.need = kLeast; }
        if (!s->worker.joinable()) s->worker = std::thread([st = s.get()] { jobs::LowPriority low; st->run(); });
    }
    s->cv.notify_one();
    for (int i = 0; i < kFilms; ++i) {
        if (!go[size_t(i)]) continue;
        Film& f = s->film[size_t(i)];
        VkImageMemoryBarrier2 br[2]{};
        for (int p = 0; p < 2; ++p) {
            br[p].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            br[p].srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT; br[p].srcAccessMask = VK_ACCESS_2_NONE;
            br[p].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; br[p].dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            br[p].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; br[p].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;      // (the whole picture is written)
            br[p].srcQueueFamilyIndex = br[p].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            br[p].image = f.pic[p].image; br[p].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(level(f, p, from[size_t(i)])), VK_REMAINING_MIP_LEVELS, 0, 1 };
        }
        VkDependencyInfo dep{}; dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO; dep.imageMemoryBarrierCount = 2; dep.pImageMemoryBarriers = br;
        vkCmdPipelineBarrier2(cmd, &dep);
        for (int p = 0; p < 2; ++p) {
            std::array<VkBufferImageCopy, 16> cp{};
            const auto& lv = f.layout.plane[p];
            uint32_t n = 0;
            for (size_t k = size_t(level(f, p, from[size_t(i)])); k < lv.size() && n < cp.size(); ++k) {
                cp[n].bufferOffset = lv[k].at; cp[n].imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(k), 0, 1 };
                cp[n++].imageExtent = { uint32_t(lv[k].w), uint32_t(lv[k].h), 1 };
            }
            vkCmdCopyBufferToImage(cmd, go[size_t(i)]->buffer, f.pic[p].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, n, cp.data());
            br[p].srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; br[p].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            br[p].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT; br[p].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            br[p].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; br[p].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        vkCmdPipelineBarrier2(cmd, &dep);
        const video_play::Mean q = go[size_t(i)]->mean;
        f.light = f.first ? glm::vec3(q.r, q.g, q.b) : glm::mix(f.light, glm::vec3(q.r, q.g, q.b), 0.35f);      // (a cut in the film: the street's light follows in a few frames)
        f.first = false; ++s->copied; s->bytes += double(f.layout.bytes >> (2 * from[size_t(i)]));
        if (!f.bound) { s->bind(eng.scene_desc_set_, i, f.pic); f.bound = true; }      // (until now no part was told to read this one: `shown`)
    }
}

}  // namespace vibe
