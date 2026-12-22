// The movie recorder: engine/video_rec.h. docs/ARCHITECTURE.md "Movie recorder".
//
// Flow of one picture:
//   record_copy (render thread, in the frame's command buffer, after compose, before the UI): the recording clock
//     says how many video frames are due (video_rec_logic.h frames_due); none -> nothing is done this frame. Else a
//     free Slot gets the picture: swapchain -> a device-local scratch copy (BGRA / HDR) -> shaders/video_nv12.comp
//     writes NV12 (BT.709, limited range: 1.5 bytes a pixel) straight into the slot's host-visible buffer
//   poll (next frames): the timeline says the GPU is done -> the slot goes to the session's writer thread
//   writer thread: the NV12 bytes to ffmpeg's stdin, as many times as frames were due; the slot is free again.
//   ffmpeg encodes NV12 as it comes (NVENC / AMF take it as it is: no conversion on the CPU anywhere).
// No free slot (the writer or ffmpeg is behind): the picture is not taken - the next one is held longer instead.
// The frame never waits for the GPU or for ffmpeg.
//
// 2026-12-14 second round (agent "rec"): the first version piped BGRA (4 bytes a pixel, ~550 MB/s at 2178 x 1062
// x 60 with the repeats), ffmpeg converted every frame to YUV on the CPU, at below-normal priority, with 3 slots that
// were also spent on pictures that turned out "too early" - 23 % of the pictures were dropped on an RTX 4080.

#include "engine/video_rec.h"
#include "engine/video_rec_logic.h"
#include "engine/audio_queue.h"
#include "engine/log.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"
#include "engine/audio_tap.h"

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

#ifndef VIBE_SHADER_DIR
#define VIBE_SHADER_DIR "shaders"
#endif

namespace vibe::video_rec {
namespace {

using clk = std::chrono::steady_clock;
double now_s() {
    static const clk::time_point t0 = clk::now();
    return std::chrono::duration<double>(clk::now() - t0).count();
}

constexpr int kSlots = 6;   // pictures in flight: converted by the GPU, waiting, or being written (~0.1 s at 60 fps)

struct Session;

struct Slot {
    VkBuffer buf = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    void* mapped = nullptr;
    VkDeviceAddress addr = 0;
    VkDeviceSize size = 0;
    enum Use { Free, Gpu, Writer };
    std::atomic<int> use{Free};
    uint64_t value = 0;      // timeline value the conversion is done at
    int64_t repeats = 0;     // video frames this picture fills
    size_t bytes = 0;        // NV12 bytes
    Session* owner = nullptr;
};

struct Job { Slot* slot; int64_t repeats; };

struct Session {
    std::string path;              // videos/vibe_....mp4 (relative to the game folder)
    uint32_t w = 0, h = 0;         // the swapchain's size
    uint32_t ow = 0, oh = 0;       // the video's (w to a multiple of 4, h to a multiple of 2)
    int fps = 60;
    std::string encoder;
    Clock clock;
    int64_t planned = 0;           // video frames given to pictures (main thread)
    int pending_gpu = 0;           // slots converting, not yet handed over
    bool stop_requested = false;
    bool close_sent = false;
    // statistics
    int64_t captured = 0, dropped_busy = 0, dropped_early = 0;
    int64_t win_due = 0, win_busy = 0; double win_from = 0.0;     // the last few seconds, for the on-screen warning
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
    double write_ms_max = 0.0;     // the slowest write of one picture (writer)
    // sound (the game's mix: audio_tap.h)
    bool audio = false;
    uint32_t audio_id = 0;
    int a_rate = 0, a_ch = 0;
    std::wstring pipe_name;
    HANDLE pipe = INVALID_HANDLE_VALUE;
    std::thread feeder;
    int64_t a_out = 0;             // samples sent to ffmpeg (feeder), silence included
    int64_t a_tail = 0;            // silence added at the end (feeder)
    // Published by the capture thread at stop. The feeder can finish even
    // while ffmpeg is still draining the last few pictures.
    std::atomic<int64_t> final_frames{-1};
    // Only raised on game exit, never for a normal F7 save.
    std::atomic<bool> finish_early{false}, cancel_io{false};
    bool mux_pending = false;
};

// ---------------------------------------------------------------- the sound: audio thread -> ring -> feeder -> ffmpeg
// One ring for all recordings (one records at a time): the audio thread is its only writer, the session's feeder its
// only reader. The audio thread never waits: a full ring drops the block (counted); the alignment pads it later.
AudioQueue<1024,1024> g_ring;       // ~10 s of 48 kHz stereo in 10 ms blocks
std::atomic<double> g_aud_origin{-1.0};     // one snapshot, so pause cannot mix two different clock readings
std::atomic<uint32_t> g_aud_gen{0};         // discard late callbacks from a previous recording
std::atomic<uint32_t> g_aud_rate{0}, g_aud_ch{0};             // the mix's format (seen by the tap)
std::atomic<int64_t> g_aud_dropped{0};      // samples lost to a full ring

void mix_tap(const float* in, uint32_t frames, uint32_t ch, uint32_t rate) {     // (audio thread)
    g_aud_rate.store(rate, std::memory_order_relaxed);
    g_aud_ch.store(ch, std::memory_order_relaxed);
    const uint32_t gnow = g_aud_gen.load(std::memory_order_acquire);
    const double origin = g_aud_origin.load(std::memory_order_acquire);
    if (origin < 0.0) return;
    const double t = now_s() - origin;
    if (!g_ring.push(in,frames,ch,rate,t,gnow)) g_aud_dropped.fetch_add(frames,std::memory_order_relaxed);
}

struct Notice { std::string text; float ttl; bool error; };

struct G {
    VkDevice device = VK_NULL_HANDLE;
    VmaAllocator alloc = nullptr;
    int vendor = 0;
    Slot slots[kSlots];
    // the scratch copy of the swapchain picture (device-local; one: every use is in the graphics queue's order)
    VkBuffer scratch = VK_NULL_HANDLE;
    VmaAllocation scratch_alloc = nullptr;
    VkDeviceAddress scratch_addr = 0;
    VkDeviceSize scratch_size = 0;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
    bool pipe_failed = false;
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
    std::string encoder;           // h264_nvenc / h264_amf / libx264 / ...
    bool inited = false;
    double game_ms_ema = 0.0;      // the game's frame time over the last ~100 frames (logged at a start: what recording is compared with)
    double init_t = 0.0;
} g;

void notice(const std::string& s, float ttl, bool error = false) {
    for (Notice& n : g.notices) if (n.text == s) { n.ttl = ttl; n.error = error; return; }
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
        if (!CreatePipe(&rd, &wr, &sa, 16u << 20)) return p;
        SetHandleInformation(wr, HANDLE_FLAG_INHERIT, 0);      // (our end stays ours: ffmpeg sees the end of input when we close it)
    }
    HANDLE out = CreateFileW(log_path.empty() ? L"NUL" : log_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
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
    // (normal priority: below normal, the first version's ffmpeg lost the CPU to the game's own threads)
    const BOOL ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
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
    if (enc == "h264_nvenc") return "-c:v h264_nvenc -preset p4 -rc vbr -cq 23 -b:v 0 -maxrate 60M -bufsize 120M";
    if (enc == "hevc_nvenc") return "-c:v hevc_nvenc -preset p4 -rc vbr -cq 25 -b:v 0 -maxrate 40M -bufsize 80M -tag:v hvc1";
    if (enc == "av1_nvenc")  return "-c:v av1_nvenc -preset p4 -rc vbr -cq 30 -b:v 0";
    if (enc == "h264_amf")   return "-c:v h264_amf -usage transcoding -quality balanced -rc cqp -qp_i 21 -qp_p 23";
    if (enc == "hevc_amf")   return "-c:v hevc_amf -usage transcoding -quality balanced -rc cqp -qp_i 23 -qp_p 25 -tag:v hvc1";
    if (enc == "libx264")    return "-c:v libx264 -preset veryfast -crf 20";
    return "-c:v " + enc;
}
bool is_gpu_encoder(const std::string& e) { return e.find("nvenc") != std::string::npos || e.find("amf") != std::string::npos || e.find("qsv") != std::string::npos; }

// The GPU's encoder, if this ffmpeg has it and the driver opens it: a short NV12 encode of a test picture.
void run_probe() {
    std::wstring ff = find_ffmpeg();
    std::string enc = "libx264";
    if (!ff.empty()) {
        const char* hw = g.vendor == 1 ? "h264_nvenc" : g.vendor == 2 ? "h264_amf" : nullptr;
        if (const char* e = std::getenv("VIBE_REC_ENCODER")) hw = *e ? e : nullptr;      // VIBE_REC_ENCODER=<ffmpeg encoder>: the movie recorder tries this one first (h264_nvenc, hevc_nvenc, av1_nvenc, h264_amf, ...; empty: libx264 at once)
        if (hw) {
            const std::wstring cmd = wq(ff) + L" -hide_banner -loglevel error -f lavfi -i color=c=gray:s=640x360:r=30 -frames:v 4 -pix_fmt nv12 " +
                                     widen(encoder_args(hw)) + L" -f null -";
            Proc p = spawn(cmd, false, L"");
            const DWORD code = p.proc ? wait_exit(p.proc, 15000) : DWORD(-1);
            if (code == 0) enc = hw;
            else log::warnf("[rec] the GPU encoder %s did not open here (ffmpeg exit %ld): libx264 on the CPU instead", hw, long(code));
        }
        log::infof("[rec] ffmpeg found; encoder %s (%s)", enc.c_str(), is_gpu_encoder(enc) ? "GPU" : "CPU");
    } else {
        log::warnf("[rec] ffmpeg not found (VIBE_FFMPEG, next to vibe.exe, tools/ffmpeg/, PATH): F6 recording is not available");
    }
    std::lock_guard<std::mutex> lk(g.pm);
    g.ffmpeg = ff;
    g.encoder = enc;
    g.probed = true;
    g.pcv.notify_all();
}

// ---------------------------------------------------------------- the writer thread

// The sound's feeder: the ring -> ffmpeg's second input (a named pipe), never in the audio thread's way. At the end the
// sound is padded with silence to the video's length.
void feeder(Session* s) {
    const BOOL conn = ConnectNamedPipe(s->pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED;
    const std::vector<float> silence(size_t(4096)*s->a_ch,0.f);
    bool ok = conn != FALSE;
    auto put = [&](const float* data, size_t floats) {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(data);
        const size_t bytes = floats * sizeof(float);
        size_t at = 0;
        while (ok && at < bytes && !s->cancel_io.load()) {
            DWORD wrote = 0;
            if (!WriteFile(s->pipe, b + at, DWORD(bytes - at), &wrote, nullptr) || wrote == 0) { ok = false; break; }
            at += wrote;
        }
    };
    auto pad = [&](int64_t left) {
        while (left>0 && ok && !s->finish_early.load()) {
            const auto k=std::min<int64_t>(left,4096);
            put(silence.data(),size_t(k)*s->a_ch);
            if (ok) s->a_out+=k;
            left-=k;
        }
    };
    while (ok && !s->finish_early.load()) {
        const auto final = s->final_frames.load(std::memory_order_acquire);
        if (const auto* b=g_ring.front()) {
            if (b->session==s->audio_id && b->channels==uint32_t(s->a_ch) && b->rate==uint32_t(s->a_rate)) {
                const auto fix=audio_align(b->time,b->frames,s->a_rate,s->a_out);
                pad(fix.pad);
                const auto frames=b->frames-fix.skip;
                put(b->samples.data()+size_t(fix.skip)*b->channels,size_t(frames)*b->channels);
                if (ok) s->a_out+=frames;
            }
            g_ring.pop();
            continue;
        }
        if (final >= 0) {
            s->a_tail = audio_tail(final, s->fps, s->a_rate, s->a_out);
            break;
        }
        Sleep(3);
    }
    pad(s->a_tail);
    if (ok && !s->cancel_io.load()) FlushFileBuffers(s->pipe);
    // (no DisconnectNamedPipe: it ends the pipe as an error for ffmpeg - "Error during demuxing"; closing it is its end of input)
    CloseHandle(s->pipe);
    s->pipe = INVALID_HANDLE_VALUE;
}

void writer(Session* s) {
    {   // the probe (started with the game) is normally long done
        std::unique_lock<std::mutex> lk(g.pm);
        g.pcv.wait(lk, [] { return g.probed; });
    }
    s->encoder = g.encoder;
    std::error_code ec;
    std::filesystem::create_directories("videos", ec);
    const std::filesystem::path log_path = std::filesystem::absolute(std::filesystem::path("videos") / "ffmpeg.log", ec);
    Proc p;
    if (!g.ffmpeg.empty()) {
        // the sound's input: a named pipe ffmpeg opens as its second input (made before ffmpeg starts)
        if (s->audio) {
            static std::atomic<int> n_pipe{0};
            s->pipe_name = L"\\\\.\\pipe\\vibe_rec_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(++n_pipe);
            s->pipe = CreateNamedPipeW(s->pipe_name.c_str(), PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1,
                                       1u << 20, 0, 0, nullptr);
            if (s->pipe == INVALID_HANDLE_VALUE) log::warnf("[rec] no sound: the pipe for it could not be made");
        }
        char a_in[256] = "", a_out[96] = "";
        if (s->pipe != INVALID_HANDLE_VALUE) {
            // Both inputs are live and fully specified. Probing a second of
            // sound here can fill every readback slot before encoding starts.
            std::snprintf(a_in, sizeof(a_in), "-probesize 32 -analyzeduration 1 -f f32le -ar %d -ac %d -i %s ", s->a_rate, s->a_ch,
                          std::string(s->pipe_name.begin(), s->pipe_name.end()).c_str());
            // Audio can be ahead when shutdown cuts a slow encode short.
            std::snprintf(a_out, sizeof(a_out), "-map 0:v -map 1:a -c:a aac -b:a 192k -shortest ");
        }
        char args[1200];
        std::snprintf(args, sizeof(args),
                      " -hide_banner -nostats -loglevel info -y -probesize 32 -analyzeduration 1 "
                      "-f rawvideo -pix_fmt nv12 -color_range tv -colorspace bt709 "
                      "-s %ux%u -framerate %d -i - %s%s%s -color_range tv -colorspace bt709 -color_primaries bt709 -color_trc bt709 "
                      "-movflags +faststart ",
                      s->ow, s->oh, s->fps, a_in, a_out, encoder_args(s->encoder).c_str());
        const std::wstring cmd = wq(g.ffmpeg) + widen(args) + wq(widen(s->path));
        p = spawn(cmd, true, log_path.wstring());
        char snd[96] = ", no sound";
        if (s->pipe != INVALID_HANDLE_VALUE) std::snprintf(snd, sizeof(snd), ", sound AAC 192k at %d Hz x %d", s->a_rate, s->a_ch);
        log::infof("[rec] ffmpeg started: encoder %s (%s), NV12 %ux%u at %d fps%s -> %s (its messages: videos/ffmpeg.log)",
                   s->encoder.c_str(), is_gpu_encoder(s->encoder) ? "GPU" : "CPU", s->ow, s->oh, s->fps, snd, s->path.c_str());
    }
    if (!p.proc) { s->fail_why = g.ffmpeg.empty() ? "ffmpeg not found" : "ffmpeg did not start"; s->failed = true; }
    if (s->pipe != INVALID_HANDLE_VALUE) {
        if (p.proc) s->feeder = std::thread(feeder, s);
        else { CloseHandle(s->pipe); s->pipe = INVALID_HANDLE_VALUE; }
    }
    for (;;) {
        Job j{};
        {
            std::unique_lock<std::mutex> lk(s->m);
            s->cv.wait(lk, [s] { return !s->q.empty() || s->closing; });
            if (s->q.empty()) break;          // (closing, and everything written)
            j = s->q.front(); s->q.pop_front();
        }
        if (!s->failed) {
            const auto t0 = clk::now();
            const uint8_t* px = static_cast<const uint8_t*>(j.slot->mapped);
            const size_t bytes = j.slot->bytes;
            for (int64_t r = 0; r < j.repeats && !s->failed && !s->finish_early.load(); ++r) {
                size_t at = 0;
                while (at < bytes) {
                    DWORD wrote = 0;
                    const DWORD chunk = DWORD(std::min<size_t>(bytes - at, size_t(64) << 20));
                    if (s->cancel_io.load() || !WriteFile(p.in, px + at, chunk, &wrote, nullptr) || wrote == 0) {
                        s->fail_why = "ffmpeg stopped (videos/ffmpeg.log)"; s->failed = true; break;
                    }
                    at += wrote;
                }
                if (!s->failed) ++s->written;
            }
            s->write_ms_max = std::max(s->write_ms_max, std::chrono::duration<double, std::milli>(clk::now() - t0).count());
        }
        j.slot->owner = nullptr;
        j.slot->use.store(Slot::Free);
    }
    if (p.in) CloseHandle(p.in);              // end of input: ffmpeg finishes the file
    if (s->feeder.joinable()) {               // the sound to its end (the pictures' length), then its end of input too
        while (WaitForSingleObject(s->feeder.native_handle(),50)==WAIT_TIMEOUT) {
            // Includes an encoder that exited before opening the audio pipe.
            if (s->cancel_io.load() || WaitForSingleObject(p.proc,0)==WAIT_OBJECT_0)
                CancelSynchronousIo(s->feeder.native_handle());
        }
        s->feeder.join();
        log::infof("[rec] sound: %.2f s sent (%.3f s of silence added at the end), %lld samples lost to a full buffer",
                   double(s->a_out) / s->a_rate, double(s->a_tail) / s->a_rate, (long long)g_aud_dropped.load());
    }
    if (p.proc) {
        const auto until=clk::now()+std::chrono::seconds(120);
        while (WaitForSingleObject(p.proc,100)==WAIT_TIMEOUT && clk::now()<until && !s->cancel_io.load()) {}
        if (s->cancel_io.load() && WaitForSingleObject(p.proc,0)==WAIT_TIMEOUT) {
            // Both inputs are closed. ffmpeg can finish writing the MP4 index
            // independently, even if the game is already gone.
            CloseHandle(p.proc);
            s->mux_pending=true;
        } else {
            const DWORD code = wait_exit(p.proc,0);
            if (code != 0 && !s->failed) { s->fail_why = "ffmpeg failed (videos/ffmpeg.log)"; s->failed = true; }
        }
    }
    s->done = true;
}

// ---------------------------------------------------------------- GPU side (main thread)

VkDeviceAddress addr_of(VkBuffer b) {
    VkBufferDeviceAddressInfo ai{ VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO };
    ai.buffer = b;
    return vkGetBufferDeviceAddress(g.device, &ai);
}

bool make_buffer(VkDeviceSize size, bool host, VkBuffer& buf, VmaAllocation& al, void** mapped) {
    VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bi.size = size;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo ai{};
    ai.usage = host ? VMA_MEMORY_USAGE_AUTO_PREFER_HOST : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (host) ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    if (vmaCreateBuffer(g.alloc, &bi, &ai, &buf, &al, &info) != VK_SUCCESS) { buf = VK_NULL_HANDLE; al = nullptr; return false; }
    if (mapped) *mapped = info.pMappedData;
    return true;
}

void free_buffers() {
    for (Slot& sl : g.slots) {
        if (sl.buf) vmaDestroyBuffer(g.alloc, sl.buf, sl.alloc);
        sl.buf = VK_NULL_HANDLE; sl.alloc = nullptr; sl.mapped = nullptr; sl.size = 0;
    }
    if (g.scratch) vmaDestroyBuffer(g.alloc, g.scratch, g.scratch_alloc);
    g.scratch = VK_NULL_HANDLE; g.scratch_size = 0;
    if (g.pipe) vkDestroyPipeline(g.device, g.pipe, nullptr);
    if (g.layout) vkDestroyPipelineLayout(g.device, g.layout, nullptr);
    g.pipe = VK_NULL_HANDLE; g.layout = VK_NULL_HANDLE;
}

struct ConvPC { uint64_t src, dst; uint32_t src_w, out_w, out_h, hdr; float paper; };

bool ensure_pipeline() {
    if (g.pipe) return true;
    if (g.pipe_failed) return false;
    VkShaderModule m = vkpipe::load_shader_module(g.device, std::string(VIBE_SHADER_DIR) + "/video_nv12.comp.spv");
    if (!m) { g.pipe_failed = true; log::errorf("[rec] shaders/video_nv12.comp.spv missing"); return false; }
    VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ConvPC) };
    VkPipelineLayoutCreateInfo li{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    li.pushConstantRangeCount = 1; li.pPushConstantRanges = &pr;
    vkCreatePipelineLayout(g.device, &li, nullptr, &g.layout);
    VkComputePipelineCreateInfo ci{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
    ci.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main", nullptr };
    ci.layout = g.layout;
    const VkResult r = vkCreateComputePipelines(g.device, VK_NULL_HANDLE, 1, &ci, nullptr, &g.pipe);
    vkDestroyShaderModule(g.device, m, nullptr);
    if (r != VK_SUCCESS) { g.pipe = VK_NULL_HANDLE; g.pipe_failed = true; log::errorf("[rec] the NV12 pipeline failed (%d)", int(r)); return false; }
    return true;
}

bool ensure_buffers(VkDeviceSize scratch_need, VkDeviceSize slot_need) {
    if (g.scratch_size < scratch_need) {
        for (const Slot& sl : g.slots) if (sl.use.load() == Slot::Gpu) return false;   // (a frame in flight may still read the old one)
        if (g.scratch) vmaDestroyBuffer(g.alloc, g.scratch, g.scratch_alloc);      // (only between recordings or at a size change: nothing uses it then)
        g.scratch = VK_NULL_HANDLE; g.scratch_size = 0;
        if (!make_buffer(scratch_need, false, g.scratch, g.scratch_alloc, nullptr)) return false;
        g.scratch_size = scratch_need;
        g.scratch_addr = addr_of(g.scratch);
    }
    for (Slot& sl : g.slots) {
        if (sl.size >= slot_need || sl.use.load() != Slot::Free) continue;
        if (sl.buf) vmaDestroyBuffer(g.alloc, sl.buf, sl.alloc);
        sl.buf = VK_NULL_HANDLE; sl.size = 0;
        if (!make_buffer(slot_need, true, sl.buf, sl.alloc, &sl.mapped)) return false;
        sl.size = slot_need;
        sl.addr = addr_of(sl.buf);
    }
    return true;
}

// ---------------------------------------------------------------- sessions (main thread)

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
    if (s->audio) g_aud_origin.store(s->clock.audio_origin(), std::memory_order_release);
    s->final_frames.store(s->planned, std::memory_order_release);
    // The writer may still be starting, or waiting for the encoder probe.
    std::string encoder;
    { std::lock_guard<std::mutex> lk(g.pm); encoder = g.probed ? g.encoder : "probing"; }
    const double secs = s->clock.at(now_s());
    const int64_t wanted = s->captured + s->dropped_busy;      // (pictures for which video frames were due)
    log::infof("[rec] stop (%s): %.1f s, encoder %s; %lld pictures taken, %lld DROPPED (%.2f %%: no free buffer - writer or ffmpeg behind), "
               "%lld skipped (game faster than the video: normal), %lld video frames; game frame %.2f ms avg / %.2f ms max while recording, "
               "recorder %.3f ms/frame on the main thread",
               why, secs, encoder.c_str(), (long long)s->captured, (long long)s->dropped_busy,
               wanted ? 100.0 * double(s->dropped_busy) / double(wanted) : 0.0, (long long)s->dropped_early, (long long)s->planned,
               s->game_frames ? s->game_ms_sum / double(s->game_frames) : 0.0, s->game_ms_max,
               s->game_frames ? s->rec_ms_sum / double(s->game_frames) : 0.0);
    if (s->pending_gpu == 0) send_close(s);
    g.finishing.push_back(std::move(g.cur));
    g.state = State::Idle;
    notice("Saving the video ...", 2.0f);
}

void start_new(int fps, bool want_audio) {
    // One session owns the audio ring and ffmpeg log from the first capture
    // through finalization, including the time before the feeder starts.
    if (!g.finishing.empty()) { notice("Still saving the last video ...", 2.0f); return; }
    {
        std::lock_guard<std::mutex> lk(g.pm);
        if (g.probed && g.ffmpeg.empty()) {
            notice("Cannot record: ffmpeg.exe not found (put it next to vibe.exe)", 6.0f, true);
            return;
        }
    }
    if (!ensure_pipeline()) { notice("Cannot record: the video shader is missing", 6.0f, true); return; }
    auto s = std::make_unique<Session>();
    s->path = new_path();
    s->fps = clamp_fps(fps);
    s->clock.start(now_s());
    s->win_from = now_s();
    s->a_rate = int(g_aud_rate.load()); s->a_ch = int(g_aud_ch.load());
    s->audio = want_audio && s->a_rate > 0 && s->a_ch > 0;      // (no sound device: a silent video)
    if (s->audio) {
        g_ring.clear();
        g_aud_dropped.store(0);
        s->audio_id=g_aud_gen.fetch_add(1,std::memory_order_acq_rel)+1;
        g_aud_origin.store(s->clock.audio_origin(), std::memory_order_release);
    }
    // (w / h: taken from the first picture - record_copy)
    g.cur = std::move(s);
    g.state = State::Recording;
    notice("Recording", 2.5f);
    log::infof("[rec] start %s at %d fps; game frame %.2f ms (average of the last ~100 frames, not recording)", g.cur->path.c_str(), g.cur->fps, g.game_ms_ema);
}

void hand_over(Slot& sl) {
    Session* s = sl.owner;
    --s->pending_gpu;
    if (s->failed) {
        sl.owner = nullptr;
        sl.use.store(Slot::Free);
    } else {
        vmaInvalidateAllocation(g.alloc, sl.alloc, 0, VK_WHOLE_SIZE);
        sl.use.store(Slot::Writer);
        { std::lock_guard<std::mutex> lk(s->m); s->q.push_back({ &sl, sl.repeats }); }
        s->cv.notify_one();
    }
    if (s->stop_requested && s->pending_gpu == 0) send_close(s);
}

// Recycling can put an older picture in a higher-numbered slot. Preserve
// capture order on both the regular poll and the final device-idle drain.
void drain_ready(uint64_t done) {
    Slot* order[kSlots];
    int n = 0;
    for (Slot& sl : g.slots)
        if (sl.use.load() == Slot::Gpu && sl.value <= done) order[n++] = &sl;
    std::sort(order,order+n,[](const Slot* a,const Slot* b) { return a->value < b->value; });
    for (int i=0;i<n;++i) hand_over(*order[i]);
}

// VIBE_TEST_REC="<when>:f6,<when>:f7,...": the recorder's keys pressed then; <when> a frame number, or seconds since
// the first frame with an "s" (e.g. "40s:f6,100s:f7,101s:f7")
struct HookStep { double at; bool secs; bool f6; bool fired; };
std::vector<HookStep>& hook_steps() {
    static std::vector<HookStep> v = [] {
        std::vector<HookStep> out;
        const char* e = std::getenv("VIBE_TEST_REC");      // VIBE_TEST_REC="<frame>:f6,<seconds>s:f7,...": the movie recorder's keys at those frames / seconds after the first frame (F6 record / continue, F7 pause / save)
        for (const char* p = e; p && *p; ) {
            double at = 0.0; char* end = nullptr;
            at = std::strtod(p, &end);
            if (end && end != p) {
                const bool secs = *end == 's';
                const char* k = std::strchr(end, ':');
                if (k && (k[1] == 'f' || k[1] == 'F')) out.push_back({ at, secs, k[2] == '6', false });
            }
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
    g.init_t = now_s();
    g.probe = std::thread(run_probe);
    audio_set_mix_tap(mix_tap);        // (the game's mix, for the sound of the videos)
}

bool active() { return g.state != State::Idle; }

void update(bool f6, bool f7, float frame_dt, int fps_setting, uint64_t frame_number, bool audio) {
    if (!g.inited) return;
    for (HookStep& h : hook_steps()) {
        if (h.fired) continue;
        const bool now = h.secs ? now_s() - g.init_t >= h.at : double(frame_number) >= h.at;
        if (now) { h.fired = true; if (h.f6) f6 = true; else f7 = true; break; }      // (one a frame)
    }
    const Act a = on_keys(g.state, f6, f7);
    const double t = now_s();
    switch (a) {
        case Act::Start: start_new(fps_setting, audio); break;
        case Act::Pause:
            g.cur->clock.pause(t); g.state = State::Paused;
            if (g.cur->audio) g_aud_origin.store(g.cur->clock.audio_origin(), std::memory_order_release);
            log::infof("[rec] paused at %.2f s", g.cur->clock.at(t));
            break;
        case Act::Resume:
            g.cur->clock.resume(t); g.state = State::Recording;
            if (g.cur->audio) g_aud_origin.store(g.cur->clock.audio_origin(), std::memory_order_release);
            notice("Recording", 2.0f);
            log::infof("[rec] continued at %.2f s", g.cur->clock.at(t));
            break;
        case Act::Stop: stop_current("F7"); break;
        default: break;
    }
    if (g.state == State::Idle) g.game_ms_ema = g.game_ms_ema == 0.0 ? frame_dt * 1000.0 : g.game_ms_ema * 0.99 + double(frame_dt) * 10.0;
    if (g.cur && g.state == State::Recording) {
        Session* s = g.cur.get();
        s->game_ms_sum += double(frame_dt) * 1000.0;
        s->game_ms_max = std::max(s->game_ms_max, double(frame_dt) * 1000.0);
        ++s->game_frames;
        // more than 3 % of the pictures dropped over the last 3 s: say so on screen (and in the log)
        if (t - s->win_from >= 3.0) {
            if (s->win_due >= 30 && s->win_busy * 100 > s->win_due * 3) {
                char buf[128];
                std::snprintf(buf, sizeof(buf), "Recording can't keep up: %d%% of the frames dropped", int(100 * s->win_busy / s->win_due));
                notice(buf, 3.5f, true);
                log::warnf("[rec] %s (last 3 s)", buf);
            }
            s->win_due = s->win_busy = 0; s->win_from = t;
        }
        if (s->failed) {
            notice(std::string("Recording stopped: ") + s->fail_why, 6.0f, true);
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
    auto spent = [&] { s->rec_ms_sum += std::chrono::duration<double, std::milli>(clk::now() - t0).count(); };
    if (s->w == 0) {
        s->w = extent.width; s->h = extent.height;
        s->ow = extent.width & ~3u; s->oh = extent.height & ~1u;
    }
    if (s->w != extent.width || s->h != extent.height) {      // (the window changed size: this video ends here)
        notice("Window size changed: video saved", 4.0f);
        stop_current("size changed");
        return;
    }
    if (s->ow < 16 || s->oh < 16) return;
    // Frames due by now? None: the game is ahead of the video - this picture is not needed (no copy, no buffer).
    const int64_t due = frames_due(s->clock.at(now_s()), s->fps, s->planned);
    if (due <= 0) { ++s->dropped_early; spent(); return; }
    ++s->win_due;
    if (!s->th.joinable()) s->th = std::thread(writer, s);
    const size_t nv12 = size_t(s->ow) * s->oh * 3 / 2;
    Slot* sl = nullptr;
    if (ensure_buffers(VkDeviceSize(extent.width) * extent.height * 4, nv12))
        for (Slot& c : g.slots) if (c.use.load() == Slot::Free && c.size >= nv12) { sl = &c; break; }
    // No free buffer: dropped; the frames stay due and the next picture fills them (held, evenly from then on).
    if (!sl) { ++s->dropped_busy; ++s->win_busy; spent(); return; }
    s->planned += due;
    sl->use.store(Slot::Gpu);
    sl->owner = s;
    sl->value = signal_value;
    sl->repeats = due;
    sl->bytes = nv12;
    ++s->pending_gpu;
    ++s->captured;

    // swapchain -> scratch (after the last conversion has read the scratch)
    VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    mb.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    VkDependencyInfo di{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &di);
    vkinit::transition_image(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { extent.width, extent.height, 1 };
    vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, g.scratch, 1, &region);
    vkinit::transition_image(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    // scratch -> NV12 in the slot
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
    vkCmdPipelineBarrier2(cmd, &di);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g.pipe);
    const ConvPC pc{ g.scratch_addr, sl->addr, extent.width, s->ow, s->oh, hdr ? 1u : 0u, std::max(80.0f, paper) };
    vkCmdPushConstants(cmd, g.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, (s->ow / 4 + 7) / 8, (s->oh / 2 + 7) / 8, 1);
    // the NV12 bytes -> the host (after the timeline says the frame is done)
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    mb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    vkCmdPipelineBarrier2(cmd, &di);
    spent();
}

void poll(VkDevice device, VkSemaphore timeline) {
    if (!g.inited) return;
    const auto t0 = clk::now();
    bool any = false;
    for (Slot& sl : g.slots) any |= sl.use.load() == Slot::Gpu;
    if (any) {
        uint64_t done = 0;
        vkGetSemaphoreCounterValue(device, timeline, &done);
        drain_ready(done);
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
            log::infof("[rec] saved %s (%lld frames, %.1f s at %d fps, encoder %s; slowest write of one picture %.1f ms)",
                       std::filesystem::absolute(s->path).string().c_str(), (long long)s->written, double(s->written) / s->fps, s->fps,
                       s->encoder.c_str(), s->write_ms_max);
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
    // the device is idle: every conversion is done
    drain_ready(UINT64_MAX);
    for (auto& s : g.finishing) {
        send_close(s.get());
        if (!s->th.joinable()) continue;
        // Leave time for the rest of shutdown before the game's 45 s
        // watchdog. First finish the current whole picture. Only interrupt
        // an outstanding pipe operation if that still doesn't make progress.
        const HANDLE writer_handle=s->th.native_handle();
        if (WaitForSingleObject(writer_handle,10000)==WAIT_TIMEOUT) {
            s->finish_early=true;
            log::warnf("[rec] slow encoder at exit, finishing %s with the frames already sent",s->path.c_str());
            if (WaitForSingleObject(writer_handle,2000)==WAIT_TIMEOUT) {
                s->cancel_io=true;
                while (WaitForSingleObject(writer_handle,50)==WAIT_TIMEOUT)
                    CancelSynchronousIo(writer_handle);
            }
        }
        s->th.join();
        if (s->mux_pending)
            log::warnf("[rec] ffmpeg still finalizing %s outside the game (%lld frames sent)",s->path.c_str(),(long long)s->written);
        else if (s->failed)
            log::warnf("[rec] recording error at exit: %s",s->fail_why.c_str());
        else if (s->written > 0)
            log::infof("[rec] saved %s at exit (%lld frames)", s->path.c_str(), (long long)s->written);
    }
    g.finishing.clear();
    audio_set_mix_tap(nullptr);
    if (g.probe.joinable()) g.probe.join();
    free_buffers();
    g.inited = false;
}

}  // namespace vibe::video_rec
