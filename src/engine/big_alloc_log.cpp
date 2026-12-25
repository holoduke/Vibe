// VIBE_LOG_BIG_ALLOC=<MB>: every allocation of at least that many megabytes made by the game's own
// code (its import table: malloc / HeapAlloc / VirtualAlloc - std::vector, new, Jolt, the libraries
// linked into the exe) is logged with the size and the calling functions. Allocations by DLLs (the GPU
// driver, the upscaler SDKs) are not seen - what RAM remains unexplained after these is theirs.
// VIBE_LOG_RAM_OWNERS=1: who HOLDS the heaps' memory. One allocation per 64 KB asked for on a thread is kept with its
// callers until it is freed (a sampling profiler's rule: a block of any size counts for the bytes it stands for);
// ram_owners_report(), called with the VIBE_LOG_VRAM report, lists the holders by what is still there.
// install_big_alloc_log() at start-up; nothing happens without the variables.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/log.h"

namespace vibe {
namespace {

size_t g_min_bytes = 0;
thread_local int t_depth = 0;
std::atomic<bool> g_sym{ false };
SRWLOCK g_sym_lock = SRWLOCK_INIT;

using MallocFn = void* (__cdecl*)(size_t);
using HeapAllocFn = LPVOID(WINAPI*)(HANDLE, DWORD, SIZE_T);
using VirtualAllocFn = LPVOID(WINAPI*)(LPVOID, SIZE_T, DWORD, DWORD);
MallocFn g_malloc = nullptr;
HeapAllocFn g_heap_alloc = nullptr;
VirtualAllocFn g_virtual_alloc = nullptr;

void report(const char* what, size_t bytes, const void* p) {
    if (t_depth > 0) return;
    ++t_depth;
    void* frames[14];
    const USHORT n = CaptureStackBackTrace(2, 14, frames, nullptr);
    char line[1400];
    int at = std::snprintf(line, sizeof(line), "[big-alloc] %s %.1f MB at %p:", what, double(bytes) / 1048576.0, p);
    AcquireSRWLockExclusive(&g_sym_lock);
    if (!g_sym.exchange(true)) {
        SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
        SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    }
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
    int shown = 0;
    for (USHORT i = 0; i < n && shown < 7 && at < int(sizeof(line)) - 140; ++i) {
        auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
        std::memset(buf, 0, sizeof(buf));
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 255;
        DWORD64 disp = 0;
        if (!SymFromAddr(GetCurrentProcess(), DWORD64(frames[i]), &disp, sym)) continue;
        const char* nm = sym->Name;
        // (the allocator's own frames say nothing)
        if (std::strstr(nm, "operator new") || std::strstr(nm, "malloc") || std::strstr(nm, "allocate") ||
            std::strstr(nm, "_Allocate") || std::strstr(nm, "std::") == nm) continue;
        at += std::snprintf(line + at, sizeof(line) - size_t(at), " <- %.110s", nm);
        ++shown;
    }
    ReleaseSRWLockExclusive(&g_sym_lock);
    log::info(line);
    --t_depth;
}

// ---- the holders (VIBE_LOG_RAM_OWNERS)
constexpr size_t kSampleBytes = 64 * 1024, kFilter = size_t(1) << 20;
constexpr int kHeldFrames = 12, kShards = 64;
struct Held { size_t bytes; USHORT n; void* frames[kHeldFrames]; };
struct Shard { SRWLOCK lock = SRWLOCK_INIT; std::unordered_map<void*, Held> held; };
struct Holders { Shard shard[kShards]; std::atomic<uint16_t> filter[kFilter]; };      // (filter: "nothing kept hashes here" without a lock)
Holders* g_holders = nullptr;
thread_local size_t t_until = kSampleBytes;
thread_local bool t_inside = false;
size_t ptr_hash(const void* p) { return size_t((uint64_t(uintptr_t(p)) >> 4) * 0x9E3779B97F4A7C15ull >> 20); }

void hold(void* p, size_t n) {
    if (!p || t_inside) return;
    if (n < t_until) { t_until -= n; return; }
    t_until = kSampleBytes;
    t_inside = true;
    Held h{ (std::max)(n, kSampleBytes), 0, {} };
    h.n = CaptureStackBackTrace(2, kHeldFrames, h.frames, nullptr);
    const size_t k = ptr_hash(p);
    Shard& s = g_holders->shard[k % kShards];
    AcquireSRWLockExclusive(&s.lock);
    if (s.held.insert_or_assign(p, h).second) g_holders->filter[k % kFilter].fetch_add(1);
    ReleaseSRWLockExclusive(&s.lock);
    t_inside = false;
}
void let_go(void* p) {
    if (!p || t_inside) return;
    const size_t k = ptr_hash(p);
    if (!g_holders->filter[k % kFilter].load(std::memory_order_relaxed)) return;
    t_inside = true;
    Shard& s = g_holders->shard[k % kShards];
    AcquireSRWLockExclusive(&s.lock);
    if (s.held.erase(p)) g_holders->filter[k % kFilter].fetch_sub(1);
    ReleaseSRWLockExclusive(&s.lock);
    t_inside = false;
}
using FreeFn = void(__cdecl*)(void*);
using ReallocFn = void*(__cdecl*)(void*, size_t);
using CallocFn = void*(__cdecl*)(size_t, size_t);
FreeFn g_free = nullptr;
ReallocFn g_realloc = nullptr;
CallocFn g_calloc = nullptr;
void __cdecl hook_free(void* p) { let_go(p); g_free(p); }
void* __cdecl hook_realloc(void* p, size_t n) { let_go(p); void* q = g_realloc(p, n); hold(q, n); return q; }
void* __cdecl hook_calloc(size_t a, size_t b) { void* q = g_calloc(a, b); hold(q, a * b); return q; }

void* __cdecl hook_malloc(size_t n) {
    void* p = g_malloc(n);
    if (n >= g_min_bytes) report("malloc", n, p);
    if (g_holders) hold(p, n);
    return p;
}
LPVOID WINAPI hook_heap_alloc(HANDLE h, DWORD f, SIZE_T n) {
    LPVOID p = g_heap_alloc(h, f, n);
    if (n >= g_min_bytes) report("HeapAlloc", n, p);
    return p;
}
LPVOID WINAPI hook_virtual_alloc(LPVOID a, SIZE_T n, DWORD type, DWORD prot) {
    LPVOID p = g_virtual_alloc(a, n, type, prot);
    if (n >= g_min_bytes && (type & MEM_COMMIT)) report("VirtualAlloc", n, p);
    return p;
}

// Points the exe's import of `name` at `hook`; the original into `orig`.
int patch_import(HMODULE mod, const char* name, void* hook, void** orig) {
    int patched = 0;
    auto* base = reinterpret_cast<unsigned char*>(mod);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    for (auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp) {
        if (!imp->OriginalFirstThunk) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->OriginalFirstThunk);
        auto* addrs = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++addrs) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<const char*>(ibn->Name), name) != 0) continue;
            DWORD old = 0;
            if (!VirtualProtect(&addrs->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) continue;
            if (!*orig) *orig = reinterpret_cast<void*>(addrs->u1.Function);
            addrs->u1.Function = reinterpret_cast<ULONG_PTR>(hook);
            VirtualProtect(&addrs->u1.Function, sizeof(void*), old, &old);
            ++patched;
        }
    }
    return patched;
}

// The calling functions of the code that called this, as one log line "[stack] <tag>: <- a <- b ..."
// (the validation layer's errors: helpers.cpp debug_callback - the layer calls back on the thread that
// made the bad Vulkan call, so this names the code path behind the error).
void log_call_stack_impl(const char* tag) {
    void* frames[24];
    const USHORT n = CaptureStackBackTrace(1, 24, frames, nullptr);
    char line[2000];
    int at = std::snprintf(line, sizeof(line), "[stack] %.80s:", tag);
    AcquireSRWLockExclusive(&g_sym_lock);
    if (!g_sym.exchange(true)) {
        SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
        SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    }
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
    int shown = 0;
    for (USHORT i = 0; i < n && shown < 12 && at < int(sizeof(line)) - 140; ++i) {
        auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
        std::memset(buf, 0, sizeof(buf));
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 255;
        DWORD64 disp = 0;
        if (!SymFromAddr(GetCurrentProcess(), DWORD64(frames[i]), &disp, sym)) continue;
        at += std::snprintf(line + at, sizeof(line) - size_t(at), " <- %.110s", sym->Name);
        ++shown;
    }
    ReleaseSRWLockExclusive(&g_sym_lock);
    log::info(line);
}

}  // namespace

// Called once at start-up (VulkanEngine::init) after the log is open.
void log_call_stack(const char* tag) { log_call_stack_impl(tag); }

// The game's own functions at the top of a captured stack, as "a <- b <- c" (the video memory report,
// mem_log.cpp: who made a buffer or an image). The allocator's and the trackers' own frames are left out.
std::string stack_owner(void* const* frames, int n, int want) {
    std::string out;
    AcquireSRWLockExclusive(&g_sym_lock);
    if (!g_sym.exchange(true)) {
        SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
        SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    }
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
    int shown = 0;
    for (int i = 0; i < n && shown < want; ++i) {
        auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
        std::memset(buf, 0, sizeof(buf));
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 255;
        DWORD64 disp = 0;
        if (!SymFromAddr(GetCurrentProcess(), DWORD64(frames[i]), &disp, sym)) continue;
        const char* nm = sym->Name;
        if (std::strncmp(nm, "Vma", 3) == 0 || std::strncmp(nm, "vma", 3) == 0 || std::strstr(nm, "track_create") ||
            std::strstr(nm, "gm_create") || std::strstr(nm, "operator new") || std::strstr(nm, "hook_") || std::strstr(nm, "std::") == nm) continue;
        if (shown) out += " <- ";
        out.append(nm, (std::min)(std::strlen(nm), size_t(70)));
        ++shown;
    }
    ReleaseSRWLockExclusive(&g_sym_lock);
    return out;
}

// Who holds the heaps' memory now, the most first.
void ram_owners_report() {
    if (!g_holders) return;
    t_inside = true;
    struct Sum { double bytes = 0.0; int blocks = 0; const Held* h = nullptr; };
    std::vector<std::unique_ptr<Held>> keep;
    std::unordered_map<uint64_t, Sum> by_stack;
    for (Shard& s : g_holders->shard) {
        AcquireSRWLockExclusive(&s.lock);
        for (const auto& [p, h] : s.held) {
            uint64_t k = h.n;
            for (USHORT i = 0; i < h.n; ++i) k = (k ^ uint64_t(uintptr_t(h.frames[i]))) * 1099511628211ull;
            Sum& t = by_stack[k];
            if (!t.h) { keep.push_back(std::make_unique<Held>(h)); t.h = keep.back().get(); }
            t.bytes += double(h.bytes);
            ++t.blocks;
        }
        ReleaseSRWLockExclusive(&s.lock);
    }
    std::unordered_map<std::string, Sum> by_name;
    double total = 0.0;
    for (const auto& [k, t] : by_stack) {
        Sum& n = by_name[stack_owner(t.h->frames, t.h->n, 3)];
        n.bytes += t.bytes; n.blocks += t.blocks; total += t.bytes;
    }
    std::vector<std::pair<std::string, Sum>> v(by_name.begin(), by_name.end());
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second.bytes > b.second.bytes; });
    log::infof("[ram-owners] %.0f MB held by the game's own allocations (one kept per 64 KB asked for)", total / 1048576.0);
    for (size_t i = 0; i < v.size() && i < 70; ++i)
        log::infof("[ram-owners]   %6.1f MB  %5d kept  %s", v[i].second.bytes / 1048576.0, v[i].second.blocks, v[i].first.c_str());
    t_inside = false;
}

void install_big_alloc_log() {
        const char* e = std::getenv("VIBE_LOG_BIG_ALLOC");
        const bool owners = std::getenv("VIBE_LOG_RAM_OWNERS") != nullptr;
        if (!e && !owners) return;
        g_min_bytes = e ? size_t((std::max)(1.0, std::atof(e)) * 1048576.0) : ~size_t(0);
        HMODULE exe = GetModuleHandleW(nullptr);
        if (owners) {
            g_holders = new Holders{};
            patch_import(exe, "free", reinterpret_cast<void*>(&hook_free), reinterpret_cast<void**>(&g_free));
            patch_import(exe, "realloc", reinterpret_cast<void*>(&hook_realloc), reinterpret_cast<void**>(&g_realloc));
            patch_import(exe, "calloc", reinterpret_cast<void*>(&hook_calloc), reinterpret_cast<void**>(&g_calloc));
        }
        const int a = patch_import(exe, "malloc", reinterpret_cast<void*>(&hook_malloc), reinterpret_cast<void**>(&g_malloc));
        const int b = patch_import(exe, "HeapAlloc", reinterpret_cast<void*>(&hook_heap_alloc), reinterpret_cast<void**>(&g_heap_alloc));
        const int c = patch_import(exe, "VirtualAlloc", reinterpret_cast<void*>(&hook_virtual_alloc), reinterpret_cast<void**>(&g_virtual_alloc));
        log::infof("[big-alloc] allocations of %.0f MB and more are logged (imports hooked: malloc %d, HeapAlloc %d, VirtualAlloc %d)", double(g_min_bytes) / 1048576.0, a, b, c);
}
}  // namespace vibe
#endif
