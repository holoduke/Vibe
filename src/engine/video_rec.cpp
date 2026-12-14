// The movie recorder: engine/video_rec.h. docs/ARCHITECTURE.md "Movie recorder".
//
// Flow of one picture:
//   record_copy (render thread, in the frame's command buffer, after compose, before the UI)
//     -> a free Slot (host-visible buffer) gets the swapchain picture, stamped with the recording clock
//   poll (next frames): the timeline says the GPU is done -> the slot goes to the session's writer with the
//     number of video frames it fills (video_rec_logic.h frames_due; 0 = dropped)
//   writer thread: (HDR -> 8-bit sRGB) and the bytes to ffmpeg's stdin, as often as asked; the slot is free again.
// No free slot (the writer or ffmpeg is behind): the picture is not taken - the next one is held longer instead.
// The frame never waits for the GPU or for ffmpeg.

#include "engine/video_rec.h"
#include "engine/video_rec_logic.h"
#include "engine/log.h"
#include "engine/vk_initializers.h"

#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace vibe::video_rec {
namespace {

using clk = std::chrono::steady_clock;
double now_s() {
    static const clk::time_point t0 = clk::now();
    return std::chrono::duration<double>(clk::now() - t0).count();
}

constexpr int kSlots = 3;   // pictures in flight: copied by the GPU, waiting, or being written

struct Session;

struct Slot {
    VkBuffer buf = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
    enum Use { Free, Gpu, Writer };
    std::atomic<int> use{Free};
    uint64_t value = 0;      // timeline value the copy is done at
    double stamp = 0.0;      // recording clock when taken
    uint32_t w = 0, h = 0;
    bool hdr = false;
    float paper = 200.0f;
    Session* owner = nullptr;
};

struct Job { Slot* slot; int64_t repeats; };

struct Session {
    std::string path;              // videos/vibe_....mp4 (relative to the game folder)
    uint32_t w = 0, h = 0;
    int fps = 60;
    Clock clock;
    int64_t planned = 0;           // video frames handed to the writer (main thread)
    int pending_gpu = 0;           // slots copied, not yet handed over
    bool stop_requested = false;
    bool close_sent = false;
    // statistics
    int64_t captured = 0, dropped_busy = 0, dropped_early = 0;
    double game_ms_sum = 0.0; int64_t game_frames = 0; double game_ms_max = 0.0;
    double rec_ms_sum = 0.0;       // the recorder's own main-thread time
    // writer
    std::thread th;
    std::mutex m;
    std::condition_variable cv;
    std::deque<Job> q;
    bool closing = false;
    std::atomic<bool> failed{false};
    std::atomic<bool> done{false};
    std::string fail_why;
    int64_t written = 0;           // frames really written (writer)
};

struct Notice { std::string text; float ttl; bool error; };

struct G {
    VkDevice device = VK_NULL_HANDLE;
    VmaAllocator alloc = nullptr;
    int vendor = 0;
    Slot slots[kSlots];
    State state = State::Idle;
    std::unique_ptr<Session> cur;
    std::vector<std::unique_ptr<Session>> finishing;
    std::vector<Notice> notices;
    // the probe: ffmpeg's path and the encoder that works here
    std::thread probe;
    std::mutex pm;
    std::condition_variable pcv;
    bool probed = false;
    std::wstring ffmpeg;           // empty = not found
    std::string encoder;           // h264_nvenc / h264_amf / libx264
    bool inited = false;
    double game_ms_ema = 0.0;      // the game's frame time over the last ~100 frames (logged at a start: what recording is compared with)
} g;

void notice(const std::string& s, float ttl, bool error = false) {
    g.notices.push_back({ s, ttl, error });
    if (g.notices.size() > 4) g.notices.erase(g.notices.begin());
}

// ---------------------------------------------------------------- ffmpeg process

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), w.data(), n);
    return w;
}

bool file_ok(const std::wstring& p) {
    std::error_code ec;
    return !p.empty() && std::filesystem::exists(p, ec);
}

// Where ffmpeg is: VIBE_FFMPEG, next to vibe.exe, the game folder's tools/ffmpeg, PATH, the package manager's links.
std::wstring find_ffmpeg() {
    if (const char* e = std::getenv("VIBE_FFMPEG")) {      // VIBE_FFMPEG=<path to ffmpeg.exe>: the movie recorder's encoder program (else next to vibe.exe, tools/ffmpeg/, PATH)
        const std::wstring p = widen(e);
        if (file_ok(p)) return p;
    }
    wchar_t buf[MAX_PATH * 2] = {};
    if (GetModuleFileNameW(nullptr, buf, DWORD(std::size(buf)))) {
        const std::filesystem::path p = std::filesystem::path(buf).parent_path() / L"ffmpeg.exe";
        if (file_ok(p.wstring())) return p.wstring();
    }
    { const std::filesystem::path p = std::filesystem::current_path() / L"tools" / L"ffmpeg" / L"ffmpeg.exe";
      if (file_ok(p.wstring())) return p.wstring(); }
    if (SearchPathW(nullptr, L"ffmpeg.exe", nullptr, DWORD(std::size(buf)), buf, nullptr)) return buf;
    if (const char* la = std::getenv("LOCALAPPDATA")) {
        const std::filesystem::path p = std::filesystem::path(widen(la)) / L"Microsoft" / L"WinGet" / L"Links" / L"ffmpeg.exe";
        if (file_ok(p.wstring())) return p.wstring();
    }
    return {};
}

struct Proc { HANDLE proc = nullptr; HANDLE in = nullptr; };

// Starts `cmd` with no window; its stdin a pipe (when want_stdin), its stdout + stderr to `log_path` (or nowhere).
Proc spawn(const std::wstring& cmd, bool want_stdin, const std::wstring& log_path) {
    Proc p;
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if (want_stdin) {
        if (!CreatePipe(&rd, &wr, &sa, 8u << 20)) return p;
        SetHandleInformation(wr, HANDLE_FLAG_INHERIT, 0);      // (our end stays ours: ffmpeg sees the end of input when we close it)
    }
    HANDLE out = INVALID_HANDLE_VALUE;
    out = CreateFileW(log_path.empty() ? L"NUL" : log_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                      &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE nul_in = nullptr;
    if (!want_stdin) nul_in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{}; si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = want_stdin ? rd : nul_in;
    si.hStdOutput = out;
    si.hStdError = out;
    PROCESS_INFORMATION pi{};
    std::wstring line = cmd;
    const BOOL ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS,
                                   nullptr, nullptr, &si, &pi);
    if (rd) CloseHandle(rd);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (nul_in && nul_in != INVALID_HANDLE_VALUE) CloseHandle(nul_in);
    if (!ok) { if (wr) CloseHandle(wr); return p; }
    CloseHandle(pi.hThread);
    p.proc = pi.hProcess;
    p.in = wr;
    return p;
}

DWORD wait_exit(HANDLE proc, DWORD ms) {
    DWORD code = DWORD(-1);
    if (WaitForSingleObject(proc, ms) == WAIT_OBJECT_0) GetExitCodeProcess(proc, &code);
    else TerminateProcess(proc, 1);      // (only our own child, after it hung for `ms`)
    CloseHandle(proc);
    return code;
}

std::wstring wq(const std::wstring& s) { return L"\"" + s + L"\""; }

std::string encoder_args(const std::string& enc) {
    if (enc == "h264_nvenc") return "-c:v h264_nvenc -preset p4 -rc vbr -cq 20 -b:v 0";
    if (enc == "h264_amf")   return "-c:v h264_amf -usage transcoding -quality balanced -rc cqp -qp_i 20 -qp_p 22";
    return "-c:v libx264 -preset veryfast -crf 20";
}

// The GPU's encoder, if this ffmpeg has it and the driver opens it: a short encode of a test picture.
void run_probe() {
    std::wstring ff = find_ffmpeg();
    std::string enc = "libx264";
    if (!ff.empty()) {
        const char* hw = g.vendor == 1 ? "h264_nvenc" : g.vendor == 2 ? "h264_amf" : nullptr;
        if (const char* e = std::getenv("VIBE_REC_ENCODER")) hw = *e ? e : nullptr;      // VIBE_REC_ENCODER=<ffmpeg encoder>: the movie recorder tries this one first (empty: libx264 at once)
        if (hw) {
            const std::wstring cmd = wq(ff) + L" -hide_banner -loglevel error -f lavfi -i color=c=gray:s=320x240:r=30 -frames:v 4 " +
                                     widen(encoder_args(hw)) + L" -pix_fmt yuv420p -f null -";
            Proc p = spawn(cmd, false, L"");
            if (p.proc && wait_exit(p.proc, 15000) == 0) enc = hw;
        }
        log::infof("[rec] ffmpeg found; encoder %s", enc.c_str());
    } else {
        log::warnf("[rec] ffmpeg not found (VIBE_FFMPEG, next to vibe.exe, tools/ffmpeg/, PATH): F6 recording is not available");
    }
    std::lock_guard<std::mutex> lk(g.pm);
    g.ffmpeg = ff;
    g.encoder = enc;
    g.probed = true;
    g.pcv.notify_all();
}

// ---------------------------------------------------------------- HDR (A2B10G10R10 PQ / BT.2020) -> sRGB BGRA

void hdr_to_bgra(const uint32_t* src, uint8_t* dst, size_t n, float paper) {
    static float lut[1024];
    static float lut_paper = -1.0f;
    static uint8_t srgb[4096];
    static bool srgb_ok = false;
    if (lut_paper != paper) {
        lut_paper = paper;
        for (int i = 0; i < 1024; ++i) {
            const float p = std::pow(float(i) / 1023.0f, 1.0f / 78.84375f);
            const float nn = std::max(p - 0.8359375f, 0.0f) / (18.8515625f - 18.6875f * p);
            lut[i] = std::pow(nn, 1.0f / 0.1593017578125f) * 10000.0f / paper;
        }
    }
    if (!srgb_ok) {
        srgb_ok = true;
        for (int i = 0; i < 4096; ++i) {
            const float l = float(i) / 4095.0f;
            const float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
            srgb[i] = uint8_t(std::clamp(s * 255.0f + 0.5f, 0.0f, 255.0f));
        }
    }
    auto enc = [](float v) { return srgb[int(std::clamp(v, 0.0f, 1.0f) * 4095.0f + 0.5f)]; };
    for (size_t i = 0; i < n; ++i) {
        const uint32_t v = src[i];
        const float r0 = lut[v & 1023u], g0 = lut[(v >> 10) & 1023u], b0 = lut[(v >> 20) & 1023u];
        dst[i * 4 + 2] = enc( 1.6605f * r0 - 0.5876f * g0 - 0.0728f * b0);
        dst[i * 4 + 1] = enc(-0.1246f * r0 + 1.1329f * g0 - 0.0083f * b0);
        dst[i * 4 + 0] = enc(-0.0182f * r0 - 0.1006f * g0 + 1.1187f * b0);
        dst[i * 4 + 3] = 255;
    }
}

// ---------------------------------------------------------------- the writer thread

void writer(Session* s) {
    {   // the probe (started with the game) is normally long done
        std::unique_lock<std::mutex> lk(g.pm);
        g.pcv.wait(lk, [] { return g.probed; });
    }
    const std::filesystem::path log_path = std::filesystem::path("videos") / "ffmpeg.log";
    Proc p;
    if (!g.ffmpeg.empty()) {
        char args[512];
        std::snprintf(args, sizeof(args),
                      " -hide_banner -loglevel warning -y -f rawvideo -pix_fmt bgra -s %ux%u -framerate %d -i - "
                      "-vf crop=trunc(iw/2)*2:trunc(ih/2)*2 %s -pix_fmt yuv420p -movflags +faststart ",
                      s->w, s->h, s->fps, encoder_args(g.encoder).c_str());
        p = spawn(wq(g.ffmpeg) + widen(args) + wq(widen(s->path)), true, std::filesystem::absolute(log_path).wstring());
    }
    if (!p.proc) { s->fail_why = g.ffmpeg.empty() ? "ffmpeg not found" : "ffmpeg did not start"; s->failed = true; }
    std::vector<uint8_t> conv;
    for (;;) {
        Job j{};
        {
            std::unique_lock<std::mutex> lk(s->m);
            s->cv.wait(lk, [s] { return !s->q.empty() || s->closing; });
            if (s->q.empty()) break;          // (closing, and everything written)
            j = s->q.front(); s->q.pop_front();
        }
        if (!s->failed) {
            const uint8_t* px = static_cast<const uint8_t*>(j.slot->mapped);
            const size_t bytes = size_t(j.slot->w) * j.slot->h * 4;
            if (j.slot->hdr) {
                conv.resize(bytes);
                hdr_to_bgra(static_cast<const uint32_t*>(j.slot->mapped), conv.data(), size_t(j.slot->w) * j.slot->h, j.slot->paper);
                px = conv.data();
            }
            for (int64_t r = 0; r < j.repeats && !s->failed; ++r) {
                size_t at = 0;
                while (at < bytes) {
                    DWORD wrote = 0;
                    const DWORD chunk = DWORD(std::min<size_t>(bytes - at, size_t(64) << 20));
                    if (!WriteFile(p.in, px + at, chunk, &wrote, nullptr) || wrote == 0) {
                        s->fail_why = "ffmpeg stopped (videos/ffmpeg.log)"; s->failed = true; break;
                    }
                    at += wrote;
                }
                if (!s->failed) ++s->written;
            }
        }
        j.slot->owner = nullptr;
        j.slot->use.store(Slot::Free);
    }
    if (p.in) CloseHandle(p.in);              // end of input: ffmpeg finishes the file
    if (p.proc) {
        const DWORD code = wait_exit(p.proc, 120000);
        if (code != 0 && !s->failed) { s->fail_why = "ffmpeg failed (videos/ffmpeg.log)"; s->failed = true; }
    }
    s->done = true;
}

// ---------------------------------------------------------------- sessions (main thread)

void free_slots() {
    for (Slot& sl : g.slots) {
        if (sl.buf) vmaDestroyBuffer(g.alloc, sl.buf, sl.alloc);
        sl.buf = VK_NULL_HANDLE; sl.alloc = nullptr; sl.mapped = nullptr; sl.size = 0;
    }
}

bool ensure_slots(VkDeviceSize need) {
    for (Slot& sl : g.slots) {
        if (sl.size >= need) continue;
        if (sl.use.load() != Slot::Free) return false;
        if (sl.buf) vmaDestroyBuffer(g.alloc, sl.buf, sl.alloc);
        sl.buf = VK_NULL_HANDLE;
        VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bi.size = need;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VmaAllocationCreateInfo ai{};
        ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;   // (cached: the writer reads it fast)
        ai.usage = VMA_MEMORY_USAGE_AUTO;
        VmaAllocationInfo info{};
        if (vmaCreateBuffer(g.alloc, &bi, &ai, &sl.buf, &sl.alloc, &info) != VK_SUCCESS) {
            sl.buf = VK_NULL_HANDLE; sl.size = 0; return false;
        }
        sl.mapped = info.pMappedData;
        sl.size = need;
    }
    return true;
}

std::string new_path() {
    std::error_code ec;
    std::filesystem::create_directories("videos", ec);
    const std::time_t tt = std::time(nullptr);
    std::tm t{};
    localtime_s(&t, &tt);
    char buf[96];
    std::snprintf(buf, sizeof(buf), "videos/vibe_%04d-%02d-%02d_%02d-%02d-%02d.mp4",
                  t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    std::string p = buf;
    for (int k = 2; std::filesystem::exists(p, ec) && k < 100; ++k) {      // (two in the same second)
        p = std::string(buf, std::strlen(buf) - 4) + "_" + std::to_string(k) + ".mp4";
    }
    return p;
}

void send_close(Session* s) {
    if (s->close_sent) return;
    s->close_sent = true;
    { std::lock_guard<std::mutex> lk(s->m); s->closing = true; }
    s->cv.notify_all();
}

// Ends the current recording: the file is finished in the background ("Saved: ..." when it is).
void stop_current(const char* why) {
    if (!g.cur) return;
    Session* s = g.cur.get();
    s->clock.pause(now_s());
    s->stop_requested = true;
    const double secs = s->clock.at(now_s());
    log::infof("[rec] stop (%s): %.1f s, %lld pictures taken, %lld dropped (writer busy), %lld too early, %lld video frames; "
               "game frame %.2f ms avg / %.2f ms max while recording, recorder %.3f ms/frame on the main thread",
               why, secs, (long long)s->captured, (long long)s->dropped_busy, (long long)s->dropped_early, (long long)s->planned,
               s->game_frames ? s->game_ms_sum / double(s->game_frames) : 0.0, s->game_ms_max,
               s->game_frames ? s->rec_ms_sum / double(s->game_frames) : 0.0);
    if (s->pending_gpu == 0) send_close(s);
    g.finishing.push_back(std::move(g.cur));
    g.state = State::Idle;
    notice("Saving the video ...", 2.0f);
}

void start_new(int fps) {
    {
        std::lock_guard<std::mutex> lk(g.pm);
        if (g.probed && g.ffmpeg.empty()) {
            notice("Cannot record: ffmpeg.exe not found (put it next to vibe.exe)", 6.0f, true);
            return;
        }
    }
    auto s = std::make_unique<Session>();
    s->path = new_path();
    s->fps = clamp_fps(fps);
    s->clock.start(now_s());
    // (w / h: taken from the first picture - record_copy)
    g.cur = std::move(s);
    g.state = State::Recording;
    notice("Recording", 2.5f);
    log::infof("[rec] start %s at %d fps; game frame %.2f ms (average of the last ~100 frames, not recording)", g.cur->path.c_str(), g.cur->fps, g.game_ms_ema);
}

void hand_over(Slot& sl) {
    Session* s = sl.owner;
    --s->pending_gpu;
    const int64_t n = frames_due(sl.stamp, s->fps, s->planned);
    if (n <= 0 || s->failed) {
        ++s->dropped_early;
        sl.owner = nullptr;
        sl.use.store(Slot::Free);
    } else {
        s->planned += n;
        vmaInvalidateAllocation(g.alloc, sl.alloc, 0, VK_WHOLE_SIZE);
        sl.use.store(Slot::Writer);
        { std::lock_guard<std::mutex> lk(s->m); s->q.push_back({ &sl, n }); }
        s->cv.notify_one();
    }
    if (s->stop_requested && s->pending_gpu == 0) send_close(s);
}

// VIBE_TEST_REC="<frame>:f6,<frame>:f7,...": the recorder's keys pressed at those frames (scripted recording)
struct HookStep { uint64_t frame; bool f6; };
const std::vector<HookStep>& hook_steps() {
    static const std::vector<HookStep> v = [] {
        std::vector<HookStep> out;
        const char* e = std::getenv("VIBE_TEST_REC");      // VIBE_TEST_REC="<frame>:f6,<frame>:f7,...": the movie recorder's keys at those frames (F6 record / continue, F7 pause / save)
        for (const char* p = e; p && *p; ) {
            unsigned long long fr = 0; char k[8] = {};
            if (std::sscanf(p, "%llu:%7[^,]", &fr, k) == 2) out.push_back({ fr, k[1] == '6' });
            while (*p && *p != ',') ++p;
            if (*p == ',') ++p;
        }
        return out;
    }();
    return v;
}

}  // namespace

// ---------------------------------------------------------------- API

void init(VkDevice device, VmaAllocator allocator, int vendor) {
    if (g.inited) return;
    g.inited = true;
    g.device = device;
    g.alloc = allocator;
    g.vendor = vendor;
    g.probe = std::thread(run_probe);
}

bool active() { return g.state != State::Idle; }

void update(bool f6, bool f7, float frame_dt, int fps_setting, uint64_t frame_number) {
    if (!g.inited) return;
    for (const HookStep& h : hook_steps())
        if (h.frame == frame_number) { if (h.f6) f6 = true; else f7 = true; }
    const Act a = on_keys(g.state, f6, f7);
    const double t = now_s();
    switch (a) {
        case Act::Start: start_new(fps_setting); break;
        case Act::Pause:
            g.cur->clock.pause(t); g.state = State::Paused;
            log::infof("[rec] paused at %.2f s", g.cur->clock.at(t));
            break;
        case Act::Resume:
            g.cur->clock.resume(t); g.state = State::Recording;
            notice("Recording", 2.0f);
            log::infof("[rec] continued at %.2f s", g.cur->clock.at(t));
            break;
        case Act::Stop: stop_current("F7"); break;
        default: break;
    }
    if (g.state == State::Idle) g.game_ms_ema = g.game_ms_ema == 0.0 ? frame_dt * 1000.0 : g.game_ms_ema * 0.99 + double(frame_dt) * 10.0;
    if (g.cur && g.state == State::Recording) {
        g.cur->game_ms_sum += double(frame_dt) * 1000.0;
        g.cur->game_ms_max = std::max(g.cur->game_ms_max, double(frame_dt) * 1000.0);
        ++g.cur->game_frames;
        if (g.cur->failed) {
            notice(std::string("Recording stopped: ") + g.cur->fail_why, 6.0f, true);
            stop_current("failed");
        }
    }
    for (Notice& n : g.notices) n.ttl -= frame_dt;
    g.notices.erase(std::remove_if(g.notices.begin(), g.notices.end(), [](const Notice& n) { return n.ttl <= 0.0f; }), g.notices.end());
}

void record_copy(VkCommandBuffer cmd, VkImage image, VkExtent2D extent, bool hdr, float paper, uint64_t signal_value) {
    if (!g.cur || g.state != State::Recording) return;
    const auto t0 = clk::now();
    Session* s = g.cur.get();
    if (s->w == 0) { s->w = extent.width; s->h = extent.height; }
    if (s->w != extent.width || s->h != extent.height) {      // (the window changed size: this video ends here)
        notice("Window size changed: video saved", 4.0f);
        stop_current("size changed");
        return;
    }
    if (!s->th.joinable()) s->th = std::thread(writer, s);
    const VkDeviceSize need = VkDeviceSize(extent.width) * extent.height * 4;
    Slot* sl = nullptr;
    if (ensure_slots(need))
        for (Slot& c : g.slots) if (c.use.load() == Slot::Free && c.size >= need) { sl = &c; break; }
    if (!sl) { ++s->dropped_busy; s->rec_ms_sum += std::chrono::duration<double, std::milli>(clk::now() - t0).count(); return; }
    sl->use.store(Slot::Gpu);
    sl->owner = s;
    sl->value = signal_value;
    sl->stamp = s->clock.at(now_s());
    sl->w = extent.width; sl->h = extent.height;
    sl->hdr = hdr; sl->paper = std::max(80.0f, paper);
    ++s->pending_gpu;
    ++s->captured;

    vkinit::transition_image(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { extent.width, extent.height, 1 };
    vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sl->buf, 1, &region);
    vkinit::transition_image(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkMemoryBarrier2 hb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    hb.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    hb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    hb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    hb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo di{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    di.memoryBarrierCount = 1; di.pMemoryBarriers = &hb;
    vkCmdPipelineBarrier2(cmd, &di);
    s->rec_ms_sum += std::chrono::duration<double, std::milli>(clk::now() - t0).count();
}

void poll(VkDevice device, VkSemaphore timeline) {
    if (!g.inited) return;
    const auto t0 = clk::now();
    bool any = false;
    for (Slot& sl : g.slots) any |= sl.use.load() == Slot::Gpu;
    if (any) {
        uint64_t done = 0;
        vkGetSemaphoreCounterValue(device, timeline, &done);
        // in the order they were taken (the stamps must reach frames_due in order)
        Slot* order[kSlots]; int n = 0;
        for (Slot& sl : g.slots) if (sl.use.load() == Slot::Gpu && sl.value <= done) order[n++] = &sl;
        std::sort(order, order + n, [](Slot* a, Slot* b) { return a->value < b->value; });
        for (int i = 0; i < n; ++i) hand_over(*order[i]);
    }
    if (g.cur) g.cur->rec_ms_sum += std::chrono::duration<double, std::milli>(clk::now() - t0).count();
    // finished files
    for (auto it = g.finishing.begin(); it != g.finishing.end();) {
        Session* s = it->get();
        if (!s->done.load()) {
            if (!s->th.joinable() && s->pending_gpu == 0) { s->done = true; continue; }      // (stopped before its first picture)
            ++it; continue;
        }
        if (s->th.joinable()) s->th.join();
        if (s->written > 0 && !s->failed) {
            notice("Saved: " + s->path, 6.0f);
            log::infof("[rec] saved %s (%lld frames, %.1f s at %d fps)", std::filesystem::absolute(s->path).string().c_str(),
                       (long long)s->written, double(s->written) / s->fps, s->fps);
        } else if (s->failed) {
            notice("Video not saved: " + s->fail_why, 6.0f, true);
            log::warnf("[rec] %s not saved: %s", s->path.c_str(), s->fail_why.c_str());
        } else {
            notice("Video empty: nothing saved", 4.0f);
        }
        it = g.finishing.erase(it);
    }
}

void draw_hud() {
    if (!g.inited) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    const float sc = std::max(1.0f, ds.y / 1080.0f);
    ImFont* font = ImGui::GetFont();
    const float fs = 20.0f * sc;
    float y = 16.0f * sc;
    auto line = [&](const std::string& txt, ImU32 col, bool dot, bool dot_on) {
        const ImVec2 sz = font->CalcTextSizeA(fs, 1e9f, 0.0f, txt.c_str());
        const float dot_w = dot ? fs * 1.1f : 0.0f;
        const float x = ds.x - 16.0f * sc - sz.x - dot_w;
        dl->AddRectFilled(ImVec2(x - 8.0f * sc, y - 4.0f * sc), ImVec2(ds.x - 8.0f * sc, y + sz.y + 4.0f * sc), IM_COL32(0, 0, 0, 140), 6.0f * sc);
        if (dot && dot_on) dl->AddCircleFilled(ImVec2(x + fs * 0.4f, y + sz.y * 0.5f), fs * 0.32f, IM_COL32(230, 30, 30, 255));
        dl->AddText(font, fs, ImVec2(x + dot_w, y), col, txt.c_str());
        y += sz.y + 12.0f * sc;
    };
    if (g.cur) {
        const double t = g.cur->clock.at(now_s());
        char buf[96];
        const int secs = int(t);
        if (g.state == State::Recording) {
            std::snprintf(buf, sizeof(buf), "REC %02d:%02d", secs / 60, secs % 60);
            line(buf, IM_COL32(255, 255, 255, 255), true, std::fmod(now_s(), 1.0) < 0.6);
        } else {
            std::snprintf(buf, sizeof(buf), "Paused %02d:%02d  (F6 continue, F7 save)", secs / 60, secs % 60);
            line(buf, IM_COL32(255, 220, 120, 255), true, false);
        }
    }
    for (const Notice& n : g.notices) {
        const int a = int(255.0f * std::clamp(n.ttl / 0.5f, 0.0f, 1.0f));
        line(n.text, n.error ? IM_COL32(255, 120, 110, a) : IM_COL32(255, 255, 255, a), false, false);
    }
}

void shutdown() {
    if (!g.inited) return;
    if (g.cur) stop_current("game closed");
    // the device is idle: every copy is done
    for (Slot& sl : g.slots) if (sl.use.load() == Slot::Gpu && sl.owner) hand_over(sl);
    for (auto& s : g.finishing) {
        send_close(s.get());
        if (s->th.joinable()) s->th.join();
        if (s->written > 0 && !s->failed)
            log::infof("[rec] saved %s at exit (%lld frames)", s->path.c_str(), (long long)s->written);
    }
    g.finishing.clear();
    if (g.probe.joinable()) g.probe.join();
    free_slots();
    g.inited = false;
}

}  // namespace vibe::video_rec
