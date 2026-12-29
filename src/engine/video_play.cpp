// A film read frame by frame: video_play.h.
#include "engine/video_play.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wrl/client.h>

namespace vibe::video_play {

Layout::Layout(int w, int h) {
    for (int p = 0; p < 2; ++p) {
        int lw = p ? w / 2 : w, lh = p ? h / 2 : h;
        for (;;) {
            plane[p].push_back({ bytes, lw, lh });
            bytes += (size_t(lw) * lh * (p ? 2 : 1) + 15) & ~size_t(15);      // (a copy's offset is a multiple of 4)
            if (lw == 1 && lh == 1) break;
            lw = std::max(lw / 2, 1); lh = std::max(lh / 2, 1);
        }
    }
}

void fill_levels(const Layout& l, uint8_t* frame) {
    for (int p = 0; p < 2; ++p) {
        const int c = p ? 2 : 1;
        for (size_t k = 1; k < l.plane[p].size(); ++k) {
            const auto &a = l.plane[p][k - 1], &b = l.plane[p][k];
            for (int y = 0; y < b.h; ++y) {
                const uint8_t* r0 = frame + a.at + size_t(std::min(2 * y, a.h - 1)) * a.w * c;
                const uint8_t* r1 = frame + a.at + size_t(std::min(2 * y + 1, a.h - 1)) * a.w * c;
                uint8_t* d = frame + b.at + size_t(y) * b.w * c;
                if (a.w == 1) { for (int j = 0; j < c; ++j) d[j] = uint8_t((r0[j] + r1[j] + 1) >> 1); continue; }
                if (c == 1) for (int x = 0; x < b.w; ++x) d[x] = uint8_t((r0[2 * x] + r0[2 * x + 1] + r1[2 * x] + r1[2 * x + 1] + 2) >> 2);
                else for (int x = 0; x < 2 * b.w; ++x) { const int q = 4 * (x >> 1) + (x & 1); d[x] = uint8_t((r0[q] + r0[q + 2] + r1[q] + r1[q + 2] + 2) >> 2); }
            }
        }
    }
}

Mean mean_of(const Layout& l, const uint8_t* frame) {
    // (over a small level, not the last one: the mean of the light, not the light of the mean)
    size_t k = 0;
    while (k + 1 < l.plane[1].size() && l.plane[1][k].w * l.plane[1][k].h > 700) ++k;
    const auto &c = l.plane[1][k], &y = l.plane[0][std::min(k + 1, l.plane[0].size() - 1)];
    double s[3] = {};
    const auto lin = [](float v) { return std::pow(std::clamp(v, 0.0f, 1.0f), 2.2f); };
    for (int j = 0; j < c.h; ++j)
        for (int i = 0; i < c.w; ++i) {
            const float Y = (float(frame[y.at + size_t(std::min(j, y.h - 1)) * y.w + std::min(i, y.w - 1)]) - 16.0f) / 219.0f;
            const uint8_t* q = frame + c.at + (size_t(j) * c.w + i) * 2;
            const float u = (float(q[0]) - 128.0f) / 224.0f, v = (float(q[1]) - 128.0f) / 224.0f;
            s[0] += lin(Y + 1.5748f * v); s[1] += lin(Y - 0.1873f * u - 0.4681f * v); s[2] += lin(Y + 1.8556f * u);
        }
    const double n = double(c.w) * c.h;
    return { float(s[0] / n), float(s[1] / n), float(s[2] / n) };
}

using Microsoft::WRL::ComPtr;
namespace {
// Media Foundation, taken at run time: a Windows without it (an "N" edition) starts the game all the same, its screens draw something else.
struct Mf {
    decltype(&::MFStartup) startup = nullptr;
    decltype(&::MFCreateAttributes) attributes = nullptr;
    decltype(&::MFCreateMediaType) media_type = nullptr;
    decltype(&::MFCreateSourceReaderFromURL) reader = nullptr;
    bool ok = false;
};
const Mf& mf() {
    static const Mf m = [] {
        Mf q;
        const HMODULE a = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), b = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!a || !b) return q;
        const auto get = [](HMODULE h, const char* n, auto& f) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(reinterpret_cast<void*>(GetProcAddress(h, n))); return f != nullptr; };
        if (get(a, "MFStartup", q.startup) && get(a, "MFCreateAttributes", q.attributes) && get(a, "MFCreateMediaType", q.media_type) && get(b, "MFCreateSourceReaderFromURL", q.reader))
            q.ok = SUCCEEDED(q.startup(MF_VERSION, MFSTARTUP_LITE));
        return q;
    }();
    return m;
}
constexpr DWORD kVideo = DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
}  // namespace

struct Reader::Impl {
    ComPtr<IMFSourceReader> reader;
    int coded_h = 0, x0 = 0, y0 = 0;      // (the decoder's picture may be larger than the film's: whole blocks of 16)
    bool com = false;
};

Reader::~Reader() {
    if (!m_) return;
    const bool com = m_->com;
    m_.reset();
    if (com) CoUninitialize();
}

namespace {
bool shape(IMFSourceReader* r, int& w, int& h, int& coded_h, int& x0, int& y0, double& fps) {
    ComPtr<IMFMediaType> t;
    if (FAILED(r->GetCurrentMediaType(kVideo, &t))) return false;
    UINT32 cw = 0, ch = 0, num = 0, den = 0;
    if (FAILED(MFGetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, &cw, &ch)) || !cw || !ch) return false;
    w = int(cw); h = int(ch); coded_h = int(ch); x0 = y0 = 0;
    MFVideoArea a{}; UINT32 got = 0;
    if (SUCCEEDED(t->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, reinterpret_cast<UINT8*>(&a), sizeof(a), &got)) && got == sizeof(a) && a.Area.cx > 0 && a.Area.cy > 0) {
        w = int(a.Area.cx); h = int(a.Area.cy); x0 = int(a.OffsetX.value) & ~1; y0 = int(a.OffsetY.value) & ~1;
    }
    if (SUCCEEDED(MFGetAttributeRatio(t.Get(), MF_MT_FRAME_RATE, &num, &den)) && num && den) fps = double(num) / double(den);
    return true;
}
}  // namespace

std::unique_ptr<Reader> Reader::open(const std::string& path, std::string* err) {
    const auto fail = [&](const char* why) -> std::unique_ptr<Reader> { if (err) *err = path + ": " + why; return nullptr; };
    if (!mf().ok) return fail("this Windows has no Media Foundation");
    std::unique_ptr<Reader> R(new Reader);
    R->m_ = std::make_unique<Impl>();
    R->m_->com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wide(size_t(std::max(n, 1)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide.data(), n);
    ComPtr<IMFAttributes> a;
    if (FAILED(mf().attributes(&a, 1))) return fail("no attributes");
    a->SetUINT32(MF_SOURCE_READER_DISABLE_DXVA, TRUE);      // (on the processor: the picture has to come back to it anyway)
    if (FAILED(mf().reader(wide.c_str(), a.Get(), &R->m_->reader))) return fail("cannot be opened");
    IMFSourceReader* r = R->m_->reader.Get();
    r->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    if (FAILED(r->SetStreamSelection(kVideo, TRUE))) return fail("has no picture");
    ComPtr<IMFMediaType> t;
    if (FAILED(mf().media_type(&t))) return fail("no media type");
    t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    if (FAILED(r->SetCurrentMediaType(kVideo, nullptr, t.Get()))) return fail("cannot be decoded here");
    if (!shape(r, R->w_, R->h_, R->m_->coded_h, R->m_->x0, R->m_->y0, R->fps_)) return fail("does not say how large it is");
    R->w_ &= ~1; R->h_ &= ~1;
    if (R->w_ < 16 || R->h_ < 16 || R->w_ > kMostSide || R->h_ > kMostSide) return fail("is too large (2048 a side at most)");
    R->fps_ = std::clamp(R->fps_, 1.0, 60.0);
    R->layout_ = Layout(R->w_, R->h_);
    return R;
}

bool Reader::next(uint8_t* frame) {
    IMFSourceReader* r = m_->reader.Get();
    for (int tries = 0, ends = 0; tries < 64; ++tries) {
        DWORD flags = 0;
        ComPtr<IMFSample> s;
        if (FAILED(r->ReadSample(kVideo, 0, nullptr, &flags, nullptr, &s)) || (flags & MF_SOURCE_READERF_ERROR)) return false;
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
            int w = 0, h = 0; double f = fps_;
            if (!shape(r, w, h, m_->coded_h, m_->x0, m_->y0, f) || (w & ~1) != w_ || (h & ~1) != h_) return false;
        }
        if (s) {
            ComPtr<IMFMediaBuffer> b;
            ComPtr<IMF2DBuffer> b2;
            if (FAILED(s->ConvertToContiguousBuffer(&b))) return false;
            BYTE* p = nullptr; LONG pitch = 0; DWORD len = 0;
            const bool two = SUCCEEDED(b.As(&b2)) && SUCCEEDED(b2->Lock2D(&p, &pitch));
            if (!two) { if (FAILED(b->Lock(&p, nullptr, &len))) return false; pitch = LONG((w_ + 15) & ~15); }
            const bool fits = pitch >= m_->x0 + w_ && (two || size_t(len) >= size_t(pitch) * m_->coded_h * 3 / 2);
            if (fits) {
                const auto &Y = layout_.plane[0][0], &C = layout_.plane[1][0];
                const BYTE* y = p + size_t(m_->y0) * pitch + m_->x0;
                const BYTE* c = p + size_t(m_->coded_h + m_->y0 / 2) * pitch + m_->x0;
                for (int j = 0; j < Y.h; ++j) std::memcpy(frame + Y.at + size_t(j) * Y.w, y + size_t(j) * pitch, size_t(Y.w));
                for (int j = 0; j < C.h; ++j) std::memcpy(frame + C.at + size_t(j) * C.w * 2, c + size_t(j) * pitch, size_t(C.w) * 2);
            }
            if (two) b2->Unlock2D(); else b->Unlock();
            if (!fits) return false;
            fill_levels(layout_, frame);
            return true;
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            if (++ends > 1) return false;      // (a film without a frame)
            PROPVARIANT v; PropVariantInit(&v); v.vt = VT_I8; v.hVal.QuadPart = 0;
            if (FAILED(r->SetCurrentPosition(GUID_NULL, v))) return false;
            ++rounds_;
        }
    }
    return false;
}

}  // namespace vibe::video_play
