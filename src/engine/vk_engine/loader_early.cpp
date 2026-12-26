// The loading screen's own threads (engine/loader.h; docs/ARCHITECTURE.md "The loading screen").
//
// Start-up is one long row of steps on the main thread, many of them seconds long (the graphics
// device, the vegetation, the textures). Whatever the main thread draws stands still for that
// long. So the loading screen is painted by a thread that does nothing else: it reads the
// pictures and paints the window with plain GDI, about 60 times a second, from the moment the
// window exists until the game's first frame is about to be presented. GDI because it needs
// nothing of the graphics device: the picture is there before Vulkan is, and no queue or
// swapchain is shared with the thread that is busy loading. (Vulkan presents nothing during
// start-up; once it does, GDI is off. The last picture painted is handed to the Vulkan side -
// last_frame() - which fades it away over the game's first frames: the same pixels, no cut.)
//
// (2026-12-26, the owner was no longer sure of the drawn panels) What it shows: real pictures of the game, one at a time over
// the whole window (assets/loader/pictures, any number of .jpg), each slowly closing in or drifting and dissolving into the
// next (load_progress::slide_at); the wordmark small at the lower left, a thin bar, the stage's words, a tip.
// The picture is set again only as often as it is cheap (its cost is measured: at most 40 % of
// this thread's time); the strip with the bar and the words is painted every time.
// On other systems the pictures are only read, and the Vulkan loader draws (loader::paints() false).
//
// Kept apart from loader_screen.cpp because of <windows.h>.
#include "engine/loader.h"
#include "engine/first_run.h"
#include "engine/load_progress.h"
#include "engine/log.h"

#include <stb_image.h>      // declarations only - the implementation is in skybox.cpp's unit

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#define _fseeki64 fseeko
#define _ftelli64 ftello
#endif

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#include <mmsystem.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace vibe::loader {
namespace {

struct Picture { unsigned char* px = nullptr; int w = 0, h = 0; };

// A picture of the row, cut to the window's shape and a little larger than it (kRoom): what the moving cut is taken from.
struct Slide { int idx = -1, w = 0, h = 0; std::vector<uint32_t> px; };      // BGRA
constexpr float kRoom = 1.12f;

struct Early {
    std::thread       thread, reader;
    std::atomic<bool> stop{false};
    std::atomic<bool> read_done{false};
    std::atomic<bool> paints{false};
    std::atomic<double> first_paint{-1.0};
    std::atomic<int>  frames{0};
    std::atomic<double> longest_gap{0.0};
    std::atomic<double> slides_t0{-1.0};    // when the first picture began to move (-1: not yet; seconds since early_begin)
    std::atomic<int>  scene_updates{0};
    std::atomic<int>  shown{0}, failed{0};  // pictures that have been on; that could not be read
    Picture           pic[2];
    std::vector<std::string> files;         // the pictures, in this start's order (the first is pic[0])
    std::mutex        m;                    // over `ready`
    std::shared_ptr<Slide> ready[3];
    std::atomic<int>  win_w{0}, win_h{0};
    std::vector<uint32_t> last;             // the last picture painted (BGRA), for the fade
    int               last_w = 0, last_h = 0;
    void*             hwnd = nullptr;
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    bool              started = false, ended = false;
};
Early g_early;

double seconds_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_early.t0).count(); }

const char* const kRoots[] = { "assets/loader/", "../assets/loader/", "../../assets/loader/" };   // (the working directory is the project's root, or build/ in some set-ups)

Picture read_picture(const char* name) {
    Picture p;
    for (const char* r : kRoots) {
        const std::string path = std::string(r) + name;
        int n = 0;
        p.px = stbi_load(path.c_str(), &p.w, &p.h, &n, 4);
        if (p.px) return p;
    }
    p.w = p.h = 0;
    return p;
}

// The pictures there are, shuffled anew at every start (VIBE_LOADER_SEED=<n>: a fixed order).
void list_pictures() {
    std::error_code ec;
    for (const char* r : kRoots) {
        for (const auto& e : std::filesystem::directory_iterator(std::string(r) + "pictures", ec))
            if (e.path().extension() == ".jpg") g_early.files.push_back(e.path().string());
        if (!g_early.files.empty()) break;
    }
    std::sort(g_early.files.begin(), g_early.files.end());
    uint32_t seed = uint32_t(std::chrono::system_clock::now().time_since_epoch().count() / 1000);
    if (const char* e = std::getenv("VIBE_LOADER_SEED")) seed = uint32_t(std::strtoul(e, nullptr, 10));      // VIBE_LOADER_SEED=<n>: the pictures in a fixed order (else a new shuffle every start)
    load_progress::shuffle(g_early.files, seed);
}

#ifdef _WIN32
std::shared_ptr<Slide> ready_slide(int idx, int W, int H) {
    std::lock_guard<std::mutex> lk(g_early.m);
    for (const auto& s : g_early.ready) if (s && s->idx == idx && s->w == int(float(W) * kRoom) && s->h == int(float(H) * kRoom)) return s;
    return nullptr;
}

// Reads the pictures as they are wanted - the one that is on and the next - and brings each to the window's size.
void reader_loop() {
    const int n = int(g_early.files.size());
    std::vector<char> bad(size_t(n), 0);
    while (!g_early.stop.load(std::memory_order_acquire)) {
        const int W = g_early.win_w.load(), H = g_early.win_h.load();
        const double t0 = g_early.slides_t0.load();
        const load_progress::SlideNow now = load_progress::slide_at(t0 < 0.0 ? 0.0 : seconds_now() - t0, n);
        bool did = false;
        for (int k = 0; k < 2 && W > 15 && H > 15; ++k) {
            const int idx = k ? (now.a + 1) % n : now.a;
            if (bad[size_t(idx)] || ready_slide(idx, W, H)) continue;
            Picture p;
            const bool own = !(idx == 0 && g_early.pic[0].px);      // (the first is read already)
            if (own) { int c = 0; p.px = stbi_load(g_early.files[size_t(idx)].c_str(), &p.w, &p.h, &c, 4); } else p = g_early.pic[0];
            if (!p.px) { bad[size_t(idx)] = 1; g_early.failed.fetch_add(1); log::warnf("[loader] %s could not be read", g_early.files[size_t(idx)].c_str()); continue; }
            auto s = std::make_shared<Slide>();
            s->idx = idx; s->w = int(float(W) * kRoom); s->h = int(float(H) * kRoom);
            s->px.resize(size_t(s->w) * size_t(s->h));
            const load_progress::Cover c = load_progress::cover_fit(float(p.w), float(p.h), float(W), float(H));
            const float sx = (c.u1 - c.u0) * float(p.w) / float(s->w), sy = (c.v1 - c.v0) * float(p.h) / float(s->h);
            const float x0 = c.u0 * float(p.w), y0 = c.v0 * float(p.h);
            // (each pixel the mean of the box of the picture it covers, its ends by their share)
            std::vector<float> acc;
            for (int y = 0; y < s->h; ++y) {
                const float fy0 = y0 + float(y) * sy, fy1 = fy0 + std::max(sy, 1.0f);
                const int iy0 = int(fy0), iy1 = std::min(int(std::ceil(fy1)), p.h);
                uint32_t* dst = s->px.data() + size_t(y) * size_t(s->w);
                for (int x = 0; x < s->w; ++x) {
                    const float fx0 = x0 + float(x) * sx, fx1 = fx0 + std::max(sx, 1.0f);
                    const int ix0 = int(fx0), ix1 = std::min(int(std::ceil(fx1)), p.w);
                    float r = 0, g = 0, b = 0, w = 0;
                    for (int j = iy0; j < iy1; ++j) {
                        const float wy = std::min(float(j + 1), fy1) - std::max(float(j), fy0);
                        const unsigned char* q = p.px + (size_t(j) * size_t(p.w) + size_t(ix0)) * 4;
                        for (int i = ix0; i < ix1; ++i, q += 4) {
                            const float k2 = wy * (std::min(float(i + 1), fx1) - std::max(float(i), fx0));
                            r += k2 * float(q[0]); g += k2 * float(q[1]); b += k2 * float(q[2]); w += k2;
                        }
                    }
                    w = 1.0f / std::max(w, 1e-6f);
                    dst[x] = 0xFF000000u | (uint32_t(r * w + 0.5f) << 16) | (uint32_t(g * w + 0.5f) << 8) | uint32_t(b * w + 0.5f);
                }
                if ((y & 63) == 0 && g_early.stop.load(std::memory_order_acquire)) break;
            }
            if (own) stbi_image_free(p.px);
            if (g_early.stop.load(std::memory_order_acquire)) return;
            std::lock_guard<std::mutex> lk(g_early.m);
            // (the place of one that is neither on nor next)
            int at = 0;
            for (int i = 0; i < 3; ++i) if (!g_early.ready[i] || (g_early.ready[i]->idx != now.a && g_early.ready[i]->idx != (now.a + 1) % n) || g_early.ready[i]->idx == idx) at = i;
            g_early.ready[at] = std::move(s);
            did = true;
        }
        if (!did) std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
}

struct Layout {
    int margin, bar_w, bar_h, bar_y, fs, fs_small, line_y;
    Layout(int W, int H) {
        margin = int(std::max(40.0f, float(W) / 18.0f));
        bar_w = W - 2 * margin;
        bar_h = int(std::max(3.0f, float(H) / 270.0f));
        bar_y = H - int(std::max(64.0f, float(H) / 9.0f));
        fs = int(std::clamp(float(H) / 36.0f, 15.0f, 44.0f));
        fs_small = int(float(fs) * 0.80f);
        line_y = bar_y - fs - int(std::max(10.0f, float(fs) * 0.45f));
    }
};

// The first picture as it stands, the foot's dark and the wordmark at the window's size. Made again when the size changes.
struct Screen {
    int W = 0, H = 0;
    std::vector<uint32_t> raw;                // the first picture cut to the window (BGRA)
    std::vector<uint32_t> still;              // ... darker toward the foot, the wordmark on it
    std::vector<uint16_t> grade;              // per row: how much toward the foot's dark (0 .. 256)
    int lx = 0, ly = 0, lw = 0, lh = 0;       // the wordmark's place
    std::vector<uint32_t> logo;               // premultiplied BGR + alpha in the top byte
};

inline uint32_t grade_px(uint32_t d, uint32_t a) {
    const uint32_t r = (((d >> 16) & 255) * (256 - a) + 6 * a) >> 8;
    const uint32_t g = (((d >> 8) & 255) * (256 - a) + 7 * a) >> 8;
    const uint32_t b = ((d & 255) * (256 - a) + 10 * a) >> 8;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}
inline uint32_t logo_over(uint32_t d, uint32_t s) {
    const uint32_t a = s >> 24;
    if (!a) return d;
    const uint32_t r = std::min(255u, ((s >> 16) & 255) + ((d >> 16) & 255) * (255 - a) / 255);
    const uint32_t g = std::min(255u, ((s >> 8) & 255) + ((d >> 8) & 255) * (255 - a) / 255);
    const uint32_t b = std::min(255u, (s & 255) + (d & 255) * (255 - a) / 255);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void make_screen(Screen& S, int W, int H, bool first_start) {
    S.W = W; S.H = H;
    const Picture& bg = g_early.pic[0];
    const Picture& logo = g_early.pic[1];
    S.raw.assign(size_t(W) * size_t(H), 0xFF0C0D12u);
    load_progress::Cover c{ 0.0f, 0.0f, 1.0f, 1.0f };
    if (bg.px) {
        c = load_progress::cover_fit(float(bg.w), float(bg.h), float(W), float(H));
        // (the picture is larger than most windows: each pixel is the mean of the block it covers)
        const float step_x = (c.u1 - c.u0) * float(bg.w) / float(W), step_y = (c.v1 - c.v0) * float(bg.h) / float(H);
        const int nx = std::clamp(int(step_x + 0.5f), 1, 4), ny = std::clamp(int(step_y + 0.5f), 1, 4);
        for (int y = 0; y < H; ++y) {
            const int sy0 = int((c.v0 * float(bg.h)) + float(y) * step_y);
            uint32_t* dst = S.raw.data() + size_t(y) * size_t(W);
            for (int x = 0; x < W; ++x) {
                const int sx0 = int((c.u0 * float(bg.w)) + float(x) * step_x);
                uint32_t r = 0, g = 0, b = 0;
                for (int j = 0; j < ny; ++j) {
                    const unsigned char* row = bg.px + size_t(std::min(sy0 + j, bg.h - 1)) * size_t(bg.w) * 4;
                    for (int i = 0; i < nx; ++i) {
                        const unsigned char* s = row + size_t(std::min(sx0 + i, bg.w - 1)) * 4;
                        r += s[0]; g += s[1]; b += s[2];
                    }
                }
                const uint32_t n = uint32_t(nx * ny);
                dst[x] = 0xFF000000u | ((r / n) << 16) | ((g / n) << 8) | (b / n);
            }
        }
    }
    // darker toward the foot, so the words read on any picture (0 at half the height, 84 % at the foot, eased)
    S.grade.assign(size_t(H), 0);
    const int g0 = int(float(H) * 0.50f);
    for (int y = g0; y < H; ++y) S.grade[size_t(y)] = uint16_t(0.84f * 256.0f * load_progress::smoothstep01(float(y - g0) / float(std::max(H - g0, 1))));
    // the title (wordmark + chapter line), at the window's scale: small, at the lower left, as draw_loading() places it
    S.logo.clear(); S.lw = S.lh = 0;
    if (logo.px) {
        const Layout L(W, H);
        const float asp = float(logo.w) / float(logo.h);
        S.lw = int(std::max(64.0f, std::min(float(W) * 0.27f, float(H) * 0.22f * asp)));
        S.lh = std::max(1, int(float(S.lw) / asp));
        const int room = first_start ? int(float(L.fs_small) * 1.9f) : int(float(L.fs) * 0.5f);
        S.lx = L.margin - S.lw / 24; S.ly = L.line_y - room - S.lh;
        S.logo.assign(size_t(S.lw) * size_t(S.lh), 0);
        const int nx = std::clamp(logo.w / S.lw, 1, 4), ny = std::clamp(logo.h / S.lh, 1, 4);
        for (int y = 0; y < S.lh; ++y) {
            const int sy0 = y * logo.h / S.lh;
            for (int x = 0; x < S.lw; ++x) {
                const int sx0 = x * logo.w / S.lw;
                uint32_t r = 0, g = 0, b = 0, a = 0;
                for (int j = 0; j < ny; ++j)
                    for (int i = 0; i < nx; ++i) {
                        const unsigned char* s = logo.px + (size_t(std::min(sy0 + j, logo.h - 1)) * size_t(logo.w) + size_t(std::min(sx0 + i, logo.w - 1))) * 4;
                        r += s[0] * s[3]; g += s[1] * s[3]; b += s[2] * s[3]; a += s[3];
                    }
                const uint32_t n = uint32_t(nx * ny) * 255u;
                S.logo[size_t(y) * size_t(S.lw) + size_t(x)] = ((a / uint32_t(nx * ny)) << 24) | ((r / n) << 16) | ((g / n) << 8) | (b / n);
            }
        }
    }
    // the still: the finish over the raw picture
    S.still = S.raw;
    for (int y = 0; y < H; ++y) {
        uint32_t* row = S.still.data() + size_t(y) * size_t(W);
        const uint32_t a = S.grade[size_t(y)];
        if (a) for (int x = 0; x < W; ++x) row[x] = grade_px(row[x], a);
        if (y >= S.ly && y < S.ly + S.lh)
            for (int x = std::max(S.lx, 0); x < std::min(S.lx + S.lw, W); ++x)
                row[x] = logo_over(row[x], S.logo[size_t(y - S.ly) * size_t(S.lw) + size_t(x - S.lx)]);
    }
}

// The picture(s) of this moment into the scene's rows y0 .. y1: the moving cut of a (and of b over it by mix), the foot's dark,
// the wordmark. Bilinear in 16.16 steps with 5 bits of weight: a move of a fraction of a pixel is a move, not a jump.
struct Cut { const Slide* s = nullptr; int32_t x0 = 0, y0 = 0, step = 0; };
Cut cut_of(const Slide& s, int W, int H, const load_progress::SlideMove& m) {
    // (zoom 1: the whole picture; kRoom: one of its pixels a pixel of the window)
    const float k = kRoom / m.zoom, room_x = float(s.w) - float(W) * k, room_y = float(s.h) - float(H) * k;
    Cut c; c.s = &s;
    c.step = int32_t(k * 65536.0f);
    c.x0 = int32_t(std::clamp(room_x * (0.5f + 0.5f * m.x), 0.0f, std::max(room_x, 0.0f)) * 65536.0f);
    c.y0 = int32_t(std::clamp(room_y * (0.5f + 0.5f * m.y), 0.0f, std::max(room_y, 0.0f)) * 65536.0f);
    return c;
}
void slide_rows(const Screen& S, const Cut& A, const Cut& B, uint32_t mix, uint32_t* scene, int y0, int y1) {
    const auto lerp2 = [](uint32_t a, uint32_t b, uint32_t w) {      // (w of 32; two channels at a time)
        const uint32_t rb = ((a & 0xFF00FFu) * (32 - w) + (b & 0xFF00FFu) * w + 0x100010u) >> 5 & 0xFF00FFu;
        const uint32_t g = ((a & 0x00FF00u) * (32 - w) + (b & 0x00FF00u) * w + 0x001000u) >> 5 & 0x00FF00u;
        return rb | g;
    };
    const auto row_of = [&](const Cut& c, int y, const uint32_t*& r0, const uint32_t*& r1, uint32_t& wy) {
        const int64_t v = int64_t(c.y0) + int64_t(c.step) * y;
        const int iy = std::clamp(int(v >> 16), 0, c.s->h - 1);
        r0 = c.s->px.data() + size_t(iy) * size_t(c.s->w); r1 = iy + 1 < c.s->h ? r0 + c.s->w : r0;
        wy = uint32_t(v & 0xFFFF) >> 11;
    };
    for (int y = y0; y < y1; ++y) {
        uint32_t* dst = scene + size_t(y) * size_t(S.W);
        const uint32_t *a0, *a1, *b0 = nullptr, *b1 = nullptr; uint32_t wa, wb = 0;
        row_of(A, y, a0, a1, wa);
        if (mix) row_of(B, y, b0, b1, wb);
        const uint32_t dark = S.grade[size_t(y)];
        int64_t ua = A.x0, ub = B.x0;
        for (int x = 0; x < S.W; ++x) {
            const int ia = std::min(int(ua >> 16), A.s->w - 2); const uint32_t xa = uint32_t(ua & 0xFFFF) >> 11;
            uint32_t p = lerp2(lerp2(a0[ia], a0[ia + 1], xa), lerp2(a1[ia], a1[ia + 1], xa), wa);
            ua += A.step;
            if (mix) {
                const int ib = std::min(int(ub >> 16), B.s->w - 2); const uint32_t xb = uint32_t(ub & 0xFFFF) >> 11;
                const uint32_t q = lerp2(lerp2(b0[ib], b0[ib + 1], xb), lerp2(b1[ib], b1[ib + 1], xb), wb);
                const uint32_t rb = ((p & 0xFF00FFu) * (256 - mix) + (q & 0xFF00FFu) * mix) >> 8 & 0xFF00FFu;
                p = rb | (((p & 0x00FF00u) >> 8) * (256 - mix) + ((q & 0x00FF00u) >> 8) * mix & 0x00FF00u);
                ub += B.step;
            }
            dst[x] = dark ? grade_px(p, dark) : 0xFF000000u | p;
        }
        if (y >= S.ly && y < S.ly + S.lh)
            for (int x = std::max(S.lx, 0); x < std::min(S.lx + S.lw, S.W); ++x)
                dst[x] = logo_over(dst[x], S.logo[size_t(y - S.ly) * size_t(S.lw) + size_t(x - S.lx)]);
    }
}
// t: seconds since the first picture began to move. false: nothing is ready (the scene keeps what it shows).
bool set_slides(const Screen& S, uint32_t* scene, double t) {
    static int last_on = -1;
    const int n = int(g_early.files.size());
    if (n == 0) return false;
    const load_progress::SlideNow now = load_progress::slide_at(t, n);
    const std::shared_ptr<Slide> a = ready_slide(now.a, S.W, S.H), b = now.mix > 0.0f ? ready_slide(now.b, S.W, S.H) : nullptr;
    if (!a) return false;
    if (now.a != last_on) { last_on = now.a; g_early.shown.fetch_add(1); if (std::getenv("VIBE_LOG_LOADER")) log::infof("[loader] picture %s", g_early.files[size_t(now.a)].c_str()); }      // VIBE_LOG_LOADER=1: a log line for every picture that comes on
    const Cut A = cut_of(*a, S.W, S.H, now.move_a), B = b ? cut_of(*b, S.W, S.H, now.move_b) : Cut{};
    const uint32_t mix = b ? uint32_t(now.mix * 256.0f) : 0u;
    // A large window: the rows are shared out over a few threads (the painting must stay cheap).
    const int threads = S.W * S.H >= 1280 * 720 ? 4 : 1;
    auto run = [&](int part) { slide_rows(S, A, B, mix, scene, S.H * part / threads, S.H * (part + 1) / threads); };
    if (threads == 1) { run(0); return true; }
    std::thread th[3];
    for (int i = 0; i < 3; ++i) th[i] = std::thread(run, i + 1);
    run(0);
    for (std::thread& x : th) x.join();
    return true;
}

struct Canvas {
    HDC dc = nullptr; HBITMAP bmp = nullptr; HGDIOBJ old = nullptr; uint32_t* bits = nullptr; int w = 0, h = 0;
    void make(HDC like, int W, int H) {
        drop();
        dc = CreateCompatibleDC(like);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        void* p = nullptr;
        bmp = CreateDIBSection(like, &bi, DIB_RGB_COLORS, &p, nullptr, 0);
        bits = static_cast<uint32_t*>(p);
        if (dc && bmp) old = SelectObject(dc, bmp);
        w = W; h = H;
    }
    bool ok() const { return dc && bmp && bits; }
    void drop() {
        if (dc && old) SelectObject(dc, old);
        if (bmp) DeleteObject(bmp);
        if (dc) DeleteDC(dc);
        dc = nullptr; bmp = nullptr; old = nullptr; bits = nullptr; w = h = 0;
    }
};

// Rasterize the two lines only when their size changes. The card and loader
// can both show the same badge before a graphics device is available.
struct RatingBadge {
    Canvas tile;
    ~RatingBadge() { tile.drop(); }
    void draw(HDC dc, int W, int H) {
        const auto box = load_progress::rating_box(W, H);
        const int u = box.unit;
        if (!u) return;
        if (!tile.ok() || tile.w != box.w) {
            tile.make(dc, box.w, box.h);
            if (!tile.ok()) return;
            RECT r{0, 0, box.w, box.h};
            SetDCBrushColor(tile.dc, RGB(15, 18, 24));
            FillRect(tile.dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            SetBkMode(tile.dc, TRANSPARENT);
            auto line = [&](const char* label, int size, int weight, int top, int bottom, COLORREF ink) {
                HFONT f = CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                      CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Bahnschrift");
                HGDIOBJ old = SelectObject(tile.dc, f);
                SetTextColor(tile.dc, ink);
                RECT row{0, top, box.w, bottom};
                DrawTextA(tile.dc, label, -1, &row, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(tile.dc, old);
                DeleteObject(f);
            };
            line(load_progress::rating_caption, u, FW_NORMAL, 0, 2*u, RGB(238, 238, 242));
            line(load_progress::rating_target, 2*u, FW_BOLD, 3*u/2, 9*u/2, RGB(255, 168, 70));
        }
        BitBlt(dc, box.x, box.y, box.w, box.h, tile.dc, 0, 0, SRCCOPY);
    }
};

// The studio card plays on the loading thread, so Vulkan pipeline creation
// cannot stall the sound or Space handling. The normal loader follows it.
void studio_card(HWND hwnd, RatingBadge& rating) {
    if (!first_run::title || !hwnd) return;
    std::ifstream file("assets/loader/haasnoot.bin", std::ios::binary);
    char magic[4];
    uint32_t rate=0, count=0, bytes=0;
    auto word = [&](uint32_t& v) { return bool(file.read(reinterpret_cast<char*>(&v),4)); };
    if (!file.read(magic,4) || std::memcmp(magic,"GHS1",4) ||
        !word(rate) || rate!=24 || !word(count) || count!=132 ||
        !word(bytes) || bytes<44 || bytes>2000000) return;
    std::vector<char> score(bytes);
    if (!file.read(score.data(),bytes) || std::memcmp(score.data(),"RIFF",4)) return;
    std::vector<std::streampos> offsets(count);
    std::vector<uint32_t> lengths(count);
    for (uint32_t i=0;i<count;++i) {
        if (!word(lengths[i]) || !lengths[i] || lengths[i]>4000000) return;
        offsets[i]=file.tellg();
        if (!file.seekg(lengths[i],std::ios::cur)) return;
    }
    const char* skip_at = std::getenv("VIBE_TEST_CARD_SKIP");
    std::vector<unsigned char> data;
    const bool sound = !std::getenv("VIBE_NO_JINGLE") && !std::getenv("VIBE_TEST_HIDE") &&
        PlaySoundA(score.data(),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
    const double start=seconds_now();
    uint32_t last=count;
    int shown=0;
    bool skipped=false;
    while (!g_early.stop.load(std::memory_order_acquire)) {
        const double elapsed=seconds_now()-start;
        if ((GetForegroundWindow()==hwnd && (GetAsyncKeyState(VK_SPACE)&0x8000)) ||
            (skip_at && elapsed>=std::atof(skip_at))) { skipped=true; break; }
        const auto frame=uint32_t(elapsed*rate);
        if (frame>=count) break;
        if (frame==last) { Sleep(4); continue; }
        last=frame;
        data.resize(lengths[frame]);
        if (!file.seekg(offsets[frame]) || !file.read(reinterpret_cast<char*>(data.data()),lengths[frame])) break;
        int w=0,h=0,n=0;
        if (!stbi_info_from_memory(data.data(),int(data.size()),&w,&h,&n) || w!=1536 || h!=640) break;
        auto* px=stbi_load_from_memory(data.data(),int(data.size()),&w,&h,&n,4);
        if (!px) break;
        for (int j=0;j<w*h*4;j+=4) std::swap(px[j],px[j+2]);
        RECT rc{};
        if (GetClientRect(hwnd,&rc) && rc.right>0 && rc.bottom>0) {
            if (HDC dc=GetDC(hwnd)) {
                const int W=rc.right,H=rc.bottom;
                const int dw=std::min(W,H*w/h),dh=std::min(H,W*h/w);
                const int x=(W-dw)/2,y=(H-dh)/2;
                BITMAPINFO bi{};
                bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
                bi.bmiHeader.biWidth=w; bi.bmiHeader.biHeight=-h;
                bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32;
                if (y>0) { PatBlt(dc,0,0,W,y,BLACKNESS); PatBlt(dc,0,y+dh,W,H-y-dh,BLACKNESS); }
                if (x>0) { PatBlt(dc,0,0,x,H,BLACKNESS); PatBlt(dc,x+dw,0,W-x-dw,H,BLACKNESS); }
                SetStretchBltMode(dc,HALFTONE);
                SetBrushOrgEx(dc,0,0,nullptr);
                StretchDIBits(dc,x,y,dw,dh,0,0,w,h,px,&bi,DIB_RGB_COLORS,SRCCOPY);
                rating.draw(dc, W, H);
                if (elapsed>.6 && elapsed<4.96) {
                    const char hint[]="SPACE   /   SKIP";
                    SetTextColor(dc,RGB(156,159,165)); SetBkMode(dc,TRANSPARENT);
                    auto old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
                    SetTextAlign(dc,TA_RIGHT|TA_BOTTOM);
                    TextOutA(dc,W-24,H-18,hint,int(sizeof(hint)-1));
                    SelectObject(dc,old);
                }
                ReleaseDC(hwnd,dc);
                ++shown;
            }
        }
        stbi_image_free(px);
    }
    if (sound) PlaySoundA(nullptr,nullptr,0);
    log::infof("[studio] Gillis Haasnoot %s at %.2f s, %d frames shown",skipped?"skipped":"ended",seconds_now()-start,shown);
}

void paint_loop(RatingBadge& rating) {
    HWND hwnd = static_cast<HWND>(g_early.hwnd);
    Screen S;
    Canvas scene, back;                    // the picture; what goes to the window
    bool scene_first = false;
    HFONT font = nullptr, font_small = nullptr;
    int font_px = 0;
    double last_paint = -1.0, last_full = -1.0, last_scene = -1.0, scene_cost = 0.0;
    while (!g_early.stop.load(std::memory_order_acquire)) {
        RECT rc{};
        if (!hwnd || !GetClientRect(hwnd, &rc)) break;
        const int W = rc.right - rc.left, H = rc.bottom - rc.top;
        if (W < 16 || H < 16) { Sleep(30); continue; }
        const Shown sh = shown_now();
        HDC dc = GetDC(hwnd);
        if (!dc) break;
        bool full = false;
        if (W != scene.w || H != scene.h || sh.first_start != scene_first) {
            if (W != scene.w || H != scene.h) { scene.make(dc, W, H); back.make(dc, W, H); }
            if (scene.ok()) {
                make_screen(S, W, H, sh.first_start);
                std::memcpy(scene.bits, S.still.data(), S.still.size() * 4);
            }
            scene_first = sh.first_start;
            g_early.win_w.store(W); g_early.win_h.store(H);
            last_scene = -1.0;
            full = true;
        }
        double t = seconds_now();
        if (t - last_full > 0.5) full = true;
        if (scene.ok() && back.ok()) {
            // The pictures: the first one stands as make_screen drew it until its larger copy is ready, and moves from there.
            if (g_early.slides_t0.load() < 0.0 && !g_early.files.empty() && ready_slide(0, W, H)) g_early.slides_t0.store(t);
            if (const double st0 = g_early.slides_t0.load(); st0 >= 0.0 && t - last_scene >= std::max(1.0 / 61.0, scene_cost * 2.5)) {
                const double c0 = seconds_now();
                if (set_slides(S, scene.bits, t - st0)) {
                    full = true;
                    g_early.scene_updates.fetch_add(1);
                }
                scene_cost = scene_cost * 0.8 + (seconds_now() - c0) * 0.2;
                last_scene = t;
            }
            // The final fade takes the upper part of this canvas, including the badge.
            if (full) rating.draw(scene.dc, W, H);
            const Layout L(W, H);
            if (!font || font_px != L.fs) {
                if (font) DeleteObject(font);
                if (font_small) DeleteObject(font_small);
                font_px = L.fs;
                font = CreateFontW(-L.fs, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Bahnschrift");
                font_small = CreateFontW(-L.fs_small, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                         CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Bahnschrift");
            }
            // The strip that always changes: from above the first-start note to the foot.
            const int strip_y = std::clamp(L.line_y - L.fs_small * 2, 0, H - 1);
            const int y_from = full ? 0 : strip_y;
            BitBlt(back.dc, 0, y_from, W, H - y_from, scene.dc, 0, y_from, SRCCOPY);
            auto fill = [&](int x, int y, int w, int h, COLORREF c) {
                if (w <= 0 || h <= 0) return;
                RECT r{ x, y, x + w, y + h };
                HBRUSH b = CreateSolidBrush(c);
                FillRect(back.dc, &r, b);
                DeleteObject(b);
            };
            auto text = [&](HFONT f, int x, int y, COLORREF c, const char* s, bool shadow, bool right) {
                wchar_t w[256];
                const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, w, 256) - 1;
                if (n <= 0) return 0;
                HGDIOBJ of = SelectObject(back.dc, f);
                SIZE sz{};
                GetTextExtentPoint32W(back.dc, w, n, &sz);
                if (right) x -= sz.cx;
                SetBkMode(back.dc, TRANSPARENT);
                if (shadow) {
                    const int o = std::max(1, int(float(font_px) * 0.07f));
                    SetTextColor(back.dc, RGB(0, 0, 0));
                    TextOutW(back.dc, x + o, y + o, w, n);
                }
                SetTextColor(back.dc, c);
                TextOutW(back.dc, x, y, w, n);
                SelectObject(back.dc, of);
                return int(sz.cx);
            };
            if (sh.first_start)
                text(font_small, L.margin, L.line_y - int(float(L.fs_small) * 1.45f), RGB(255, 214, 150),
                     "First start: the game prepares its shaders for your graphics card. This happens only once.", true, false);
            text(font, L.margin, L.line_y, RGB(238, 238, 242), sh.words.c_str(), true, false);
            // the bar
            fill(L.margin - 1, L.bar_y - 1, L.bar_w + 2, L.bar_h + 2, RGB(0, 0, 0));
            fill(L.margin, L.bar_y, L.bar_w, L.bar_h, RGB(52, 56, 64));
            if (sh.known) {
                char pct[16];
                std::snprintf(pct, sizeof(pct), "%d%%", int(std::clamp(sh.progress, 0.0f, 1.0f) * 100.0f + 0.5f));
                text(font, L.margin + L.bar_w, L.line_y, RGB(255, 168, 70), pct, true, true);
                const int fill_w = std::max(int(float(L.bar_w) * std::clamp(sh.progress, 0.0f, 1.0f)), L.bar_h);
                fill(L.margin, L.bar_y, fill_w, L.bar_h, RGB(255, 146, 44));
                // (a light that runs along the fill: it lives while the number stands still)
                const double ph = std::fmod(t * 0.45, 1.0);
                const int half = L.fs;
                const int cx = L.margin + int(double(fill_w + 4 * half) * ph) - 2 * half;
                const int a0 = std::max(L.margin, cx - half), a1 = std::min(L.margin + fill_w, cx + half);
                fill(a0, L.bar_y, a1 - a0, L.bar_h, RGB(255, 196, 120));
                const int b0 = std::max(L.margin, cx - half / 3), b1 = std::min(L.margin + fill_w, cx + half / 3);
                fill(b0, L.bar_y, b1 - b0, L.bar_h, RGB(255, 228, 176));
            } else {
                // how far along is not known: a light on the track
                const double ph = std::fmod(t * 0.55, 1.0);
                const int seg = L.bar_w / 6;
                const int sx = L.margin + int(double(L.bar_w + seg) * ph) - seg;
                const int x0 = std::max(sx, L.margin), x1 = std::min(sx + seg, L.margin + L.bar_w);
                fill(x0, L.bar_y, x1 - x0, L.bar_h, RGB(255, 146, 44));
            }
            // the tip under the bar, faded by mixing toward the dark ground it stands on
            if (sh.tip && sh.tip[0]) {
                const float ta = sh.tip_alpha;
                auto mix = [ta](int r, int g, int b) {
                    return RGB(int(14.0f + (float(r) - 14.0f) * ta), int(15.0f + (float(g) - 15.0f) * ta), int(19.0f + (float(b) - 19.0f) * ta));
                };
                const int ty = L.bar_y + L.bar_h + int(std::max(8.0f, float(L.fs) * 0.42f));
                const int lw = text(font_small, L.margin, ty, mix(40, 196, 200), "TIP", false, false);
                text(font_small, L.margin + lw + int(float(L.fs_small) * 0.7f), ty, mix(200, 204, 212), sh.tip, false, false);
            }
            BitBlt(dc, 0, y_from, W, H - y_from, back.dc, 0, y_from, SRCCOPY);
            // VIBE_LOADER_SEQ=<prefix>: every painted picture to <prefix>.NNNNN.ppm, its time (s) on a line of <prefix>.txt (trailer captures)
            if (static const char* seq = std::getenv("VIBE_LOADER_SEQ"); seq && back.ok()) {
                static int seq_n = 0;
                GdiFlush();
                char fn[512];
                std::snprintf(fn, sizeof(fn), "%s.%05d.ppm", seq, seq_n++);
                if (std::FILE* f = std::fopen(fn, "wb")) {
                    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
                    std::vector<unsigned char> row(size_t(W) * 3);
                    for (int y = 0; y < H; ++y) {
                        const uint32_t* src = back.bits + size_t(y) * size_t(W);
                        for (int x = 0; x < W; ++x) { row[size_t(x) * 3] = (unsigned char)((src[x] >> 16) & 255); row[size_t(x) * 3 + 1] = (unsigned char)((src[x] >> 8) & 255); row[size_t(x) * 3 + 2] = (unsigned char)(src[x] & 255); }
                        std::fwrite(row.data(), 1, row.size(), f);
                    }
                    std::fclose(f);
                }
                std::snprintf(fn, sizeof(fn), "%s.txt", seq);
                if (std::FILE* f = std::fopen(fn, "a")) { std::fprintf(f, "%.4f\n", t); std::fclose(f); }
            }
            const double done = seconds_now();
            if (g_early.first_paint.load() < 0.0) g_early.first_paint.store(done);
            if (last_paint >= 0.0 && done - last_paint > g_early.longest_gap.load()) g_early.longest_gap.store(done - last_paint);
            last_paint = done;
            if (full) last_full = done;
            g_early.frames.fetch_add(1);
        }
        ReleaseDC(hwnd, dc);
        // About 60 a second, in step with the desktop's own redraw (a display may run at 180: the
        // short wait first keeps this thread from painting that often - the cores are for loading).
        Sleep(9);
        if (FAILED(DwmFlush())) Sleep(6);
    }
    // What the window shows now goes to the Vulkan side for the fade (the strip of `back` is
    // always current; above it `back` may be a few frames behind `scene`: take the scene there).
    if (scene.ok() && back.ok()) {
        const Layout L(scene.w, scene.h);
        const int strip_y = std::clamp(L.line_y - L.fs_small * 2, 0, scene.h - 1);
        GdiFlush();
        g_early.last.assign(scene.bits, scene.bits + size_t(scene.w) * size_t(scene.h));
        std::memcpy(g_early.last.data() + size_t(strip_y) * size_t(scene.w), back.bits + size_t(strip_y) * size_t(scene.w),
                    size_t(scene.h - strip_y) * size_t(scene.w) * 4);
        g_early.last_w = scene.w; g_early.last_h = scene.h;
    }
    if (font) DeleteObject(font);
    if (font_small) DeleteObject(font_small);
    scene.drop(); back.drop();
}
#endif

void thread_body() {
    list_pictures();
    if (!g_early.files.empty()) { int n = 0; Picture& p = g_early.pic[0]; p.px = stbi_load(g_early.files[0].c_str(), &p.w, &p.h, &n, 4); }
    else log::warnf("[loader] no pictures in assets/loader/pictures: the loading screen stays dark");
    g_early.pic[1] = read_picture("splash_logo.png");
#ifdef _WIN32
    if (g_early.paints.load()) {
        // The first picture is painted at once; the others are read behind it. VIBE_LOADER_STILL=1: only the first, standing still.
        if (!std::getenv("VIBE_LOADER_STILL") && !g_early.files.empty()) g_early.reader = std::thread(reader_loop);
        g_early.read_done.store(true, std::memory_order_release);
        RatingBadge rating;
        studio_card(static_cast<HWND>(g_early.hwnd), rating);
        paint_loop(rating);
        if (g_early.reader.joinable()) g_early.reader.join();
        return;
    }
#endif
    g_early.read_done.store(true, std::memory_order_release);
}

}  // namespace

void early_begin(void* native_window) {
    if (g_early.started) return;
    g_early.started = true;
    g_early.hwnd = native_window;
    g_early.t0 = std::chrono::steady_clock::now();
#ifdef _WIN32
    // VIBE_LOADER_VULKAN=1: this thread only reads the pictures; the loading screen is drawn with
    // Vulkan from the main thread, between its steps (the way of every other system).
    g_early.paints.store(native_window != nullptr && !std::getenv("VIBE_LOADER_VULKAN"));
    // The main thread reads its messages only between two steps of start-up, and some steps take
    // seconds: Windows must not put its "not responding" ghost over the window meanwhile.
    if (g_early.paints.load()) DisableProcessWindowsGhosting();
#endif
    g_early.thread = std::thread(thread_body);
}

void early_end() {
    if (!g_early.started || g_early.ended) return;
    g_early.ended = true;
    g_early.stop.store(true, std::memory_order_release);
    if (g_early.thread.joinable()) g_early.thread.join();
}

bool paints() { return g_early.paints.load() && !g_early.ended; }
double anim_seconds() { return seconds_now(); }

const unsigned char* art_pixels(int which, int& w, int& h) {
    w = h = 0;
    if (!g_early.started || which < 0 || which > 1) return nullptr;
    // (the pictures are read first thing on the thread and not changed after; in the painting
    //  case this is asked only once the thread is over)
    while (!g_early.ended && !g_early.read_done.load(std::memory_order_acquire)) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    w = g_early.pic[which].w; h = g_early.pic[which].h;
    return g_early.pic[which].px;
}

const uint32_t* last_frame(int& w, int& h) {
    w = g_early.last_w; h = g_early.last_h;
    return g_early.ended && !g_early.last.empty() ? g_early.last.data() : nullptr;
}

void art_free() {
    if (!g_early.started) return;
    early_end();
    for (Picture& p : g_early.pic) { if (p.px) stbi_image_free(p.px); p = Picture{}; }
    for (auto& r : g_early.ready) r.reset();
    std::vector<uint32_t>().swap(g_early.last);
    g_early.last_w = g_early.last_h = 0;
}

void paint_stats(PaintStats& s) {
    s.first_paint_s = g_early.first_paint.load();
    s.frames = g_early.frames.load();
    s.longest_gap_s = g_early.longest_gap.load();
    s.pictures = int(g_early.files.size());
    s.moves_from_s = g_early.slides_t0.load();
    s.moves = g_early.scene_updates.load();
    s.shown = g_early.shown.load();
    s.failed = g_early.failed.load();
}

}  // namespace vibe::loader
