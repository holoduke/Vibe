// Code hot reload: see code_hot.h. A thread watches and compiles, `Linker` loads the object files into this process.
#include "engine/code_hot.h"

#include "engine/level_code.h"
#include "engine/log.h"

#ifdef VIBE_CODE_HOT

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vibe::hot {
namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

std::string slurp(const fs::path& p) { std::ifstream f(p, std::ios::binary); std::ostringstream s; s << f.rdbuf(); return s.str(); }
std::string lower(std::string s) { for (char& c : s) c = c == '/' ? '\\' : char(std::tolower(uint8_t(c))); return s; }

// ---------------------------------------------------------------------------------------------------------------------------------
// What the running exe has, by the linker's names (vibe.map: static names too, each with its object file). The level's own library
// (engine/level_code.h; city.map) is a second one: what it does not have itself is the exe's.
struct Exe {
    uint8_t* base = nullptr;
    const Exe* game = nullptr;                                   // of a library: the exe it runs in
    uint32_t tls = 0;                                            // where the thread_local block's first image is
    std::unordered_map<std::string, uint8_t*> all, own;          // name; name + '|' + object file
    std::unordered_map<std::string, std::vector<uint8_t*>> newer;      // the versions reloads brought (own key): patched again by the next
    std::unordered_map<std::string, uint8_t*> added;             // what reloads added (functions, variables)

    bool read(const fs::path& map, HMODULE of = GetModuleHandleW(nullptr)) {
        base = reinterpret_cast<uint8_t*>(of);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        if (const auto& t = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS]; t.Size)       // (the linker puts .tls inside .rdata: its place is in the directory)
            tls = uint32_t(reinterpret_cast<const IMAGE_TLS_DIRECTORY64*>(base + t.VirtualAddress)->StartAddressOfRawData - uint64_t(base));
        std::ifstream f(map, std::ios::binary); if (!f) return false;
        std::string l; uint64_t pref = 0; char stamp[32]{};
        std::snprintf(stamp, sizeof stamp, "%08lx", nt->FileHeader.TimeDateStamp);
        bool same = false;
        while (std::getline(f, l)) {
            if (!pref) { if (l.find("Timestamp is " + std::string(stamp)) != std::string::npos) same = true;
                const size_t p = l.find("Preferred load address is "); if (p != std::string::npos) pref = std::strtoull(l.c_str() + p + 26, nullptr, 16); continue; }
            if (l.size() < 30 || l[0] != ' ' || l[5] != ':') continue;
            size_t a = 15; while (a < l.size() && l[a] == ' ') ++a; const size_t b = l.find(' ', a); if (b == std::string::npos) continue;
            char* end = nullptr; const uint64_t va = std::strtoull(l.c_str() + b, &end, 16); if (va < pref) continue;
            size_t o = l.find_last_not_of(" \r\n"); const size_t c = l.find_last_of(" :", o); if (o == std::string::npos || c == std::string::npos) continue;
            const std::string name = l.substr(a, b - a); uint8_t* at = base + (va - pref);
            all.emplace(name, at); own.emplace(name + "|" + l.substr(c + 1, o - c), at);
        }
        return same && !all.empty();
    }
    uint8_t* find(const std::string& n, const std::string& obj, bool is_static) const {
        if (auto i = added.find(n + "|" + obj); i != added.end()) return i->second;
        if (auto i = own.find(n + "|" + obj); i != own.end()) return i->second;
        if (is_static) return nullptr;
        if (auto i = added.find(n); i != added.end()) return i->second;
        if (auto i = all.find(n); i != all.end()) return i->second;
        return nullptr;
    }
};

// ---------------------------------------------------------------------------------------------------------------------------------
struct Sym { std::string name; uint32_t value = 0; int32_t sec = 0; uint16_t type = 0; uint8_t cls = 0; uint32_t weak = 0; uint8_t* at = nullptr; bool aux = false; };
struct Obj { std::string file, data; std::vector<IMAGE_SECTION_HEADER> secs; std::vector<Sym> syms; std::vector<uint8_t*> at; std::vector<uint8_t> select; std::string built; };      // (built: the object of the last build)
struct Patch { uint8_t* from; uint8_t* to; };
struct Ready { Exe* of = nullptr; std::vector<Patch> patches; std::string what; std::vector<std::pair<std::string, uint8_t*>> newer, added; double ms = 0; size_t count = 0; };

struct Linker {
    Exe& exe; std::vector<Obj>& objs; std::string why; Ready out;

    bool fail(const std::string& s) { why = s; return false; }

    bool parse(Obj& o) {
        const uint8_t* d = reinterpret_cast<const uint8_t*>(o.data.data()); if (o.data.size() < 64) return fail("no object file");
        uint32_t nsec, nsym, psym; size_t psec; const bool big = d[0] == 0 && d[1] == 0 && d[2] == 0xFF && d[3] == 0xFF;
        if (big) { const auto* h = reinterpret_cast<const ANON_OBJECT_HEADER_BIGOBJ*>(d); nsec = h->NumberOfSections; nsym = h->NumberOfSymbols; psym = h->PointerToSymbolTable; psec = sizeof *h; }
        else { const auto* h = reinterpret_cast<const IMAGE_FILE_HEADER*>(d); nsec = h->NumberOfSections; nsym = h->NumberOfSymbols; psym = h->PointerToSymbolTable; psec = sizeof *h; }
        o.secs.resize(nsec); std::memcpy(o.secs.data(), d + psec, nsec * sizeof(IMAGE_SECTION_HEADER));
        const size_t rec = big ? sizeof(IMAGE_SYMBOL_EX) : sizeof(IMAGE_SYMBOL); const char* str = reinterpret_cast<const char*>(d + psym + nsym * rec);
        o.syms.resize(nsym); o.select.assign(nsec, 0); o.at.assign(nsec, nullptr);
        for (uint32_t i = 0; i < nsym; ++i) {
            const uint8_t* r = d + psym + i * rec; Sym& s = o.syms[i]; uint32_t off[2]; std::memcpy(off, r, 8);
            if (off[0]) s.name.assign(reinterpret_cast<const char*>(r), strnlen(reinterpret_cast<const char*>(r), 8)); else s.name = str + off[1];
            std::memcpy(&s.value, r + 8, 4); int aux;
            if (big) { std::memcpy(&s.sec, r + 12, 4); std::memcpy(&s.type, r + 16, 2); s.cls = r[18]; aux = r[19]; }
            else { int16_t n; std::memcpy(&n, r + 12, 2); s.sec = n; std::memcpy(&s.type, r + 14, 2); s.cls = r[16]; aux = r[17]; }
            if (aux && s.cls == IMAGE_SYM_CLASS_WEAK_EXTERNAL) std::memcpy(&s.weak, r + rec, 4);
            if (aux && s.cls == IMAGE_SYM_CLASS_STATIC && s.value == 0 && s.sec > 0 && s.type == 0) { const uint8_t sel = r[rec + 14]; if (sel) o.select[s.sec - 1] = sel; s.aux = true; }
            for (int k = 0; k < aux; ++k) o.syms[++i].aux = true;
        }
        return true;
    }
    static bool wanted(const IMAGE_SECTION_HEADER& s) {
        if (s.Characteristics & (IMAGE_SCN_LNK_REMOVE | IMAGE_SCN_LNK_INFO)) return false;
        for (const char* n : { ".debug", ".drectve", ".chks64", ".voltbl", ".tls", ".CRT", ".llvm" }) if (!std::strncmp(reinterpret_cast<const char*>(s.Name), n, std::strlen(n))) return false;
        return s.SizeOfRawData || s.Misc.VirtualSize;
    }
    // Memory below the exe (what is addressed "from the image's start" must lie above it) and near enough for a 32-bit jump.
    static uint8_t* near_exe(uint8_t* base, size_t size) {
        const uint64_t gran = 65536, top = uint64_t(base), low = top > 0x70000000ull ? top - 0x70000000ull : gran;
        for (uint64_t a = (top - size) & ~(gran - 1); a > low;) {
            MEMORY_BASIC_INFORMATION m{}; if (!VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof m)) return nullptr;
            const uint64_t mb = uint64_t(m.BaseAddress), me = mb + m.RegionSize;
            if (m.State == MEM_FREE && me >= a + size) if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return static_cast<uint8_t*>(p);
            const uint64_t next = m.State == MEM_FREE ? std::min(a - gran, (me - size) & ~(gran - 1)) : (uint64_t(m.AllocationBase ? m.AllocationBase : m.BaseAddress) - size) & ~(gran - 1);
            a = next < a ? next : a - gran;
        }
        return nullptr;
    }

    bool run() {
        size_t size = 4096, npdata = 0;
        auto align = [](const IMAGE_SECTION_HEADER& s) { const uint32_t a = (s.Characteristics >> 20) & 15; return size_t(1) << (a ? a - 1 : 4); };
        for (Obj& o : objs) { if (!parse(o)) return false; for (auto& s : o.secs) if (wanted(s)) size += std::max(s.SizeOfRawData, s.Misc.VirtualSize) + align(s); size += o.syms.size() * 16; }
        uint8_t* mem = near_exe(exe.base, size); if (!mem) return fail("no room beside the exe");
        uint8_t* p = mem;
        auto place = [&](Obj& o, size_t i) { auto& s = o.secs[i]; const size_t a = align(s); p = reinterpret_cast<uint8_t*>((uint64_t(p) + a - 1) & ~(uint64_t(a) - 1)); o.at[i] = p;
            if (s.PointerToRawData && !(s.Characteristics & IMAGE_SCN_CNT_UNINITIALIZED_DATA)) std::memcpy(p, o.data.data() + s.PointerToRawData, s.SizeOfRawData); p += std::max(s.SizeOfRawData, s.Misc.VirtualSize); };
        auto is_pdata = [](const IMAGE_SECTION_HEADER& s) { return !std::strncmp(reinterpret_cast<const char*>(s.Name), ".pdata", 6); };
        uint8_t* pdata = p; for (Obj& o : objs) for (size_t i = 0; i < o.secs.size(); ++i) if (is_pdata(o.secs[i]) && wanted(o.secs[i])) { place(o, i); npdata += o.secs[i].SizeOfRawData / sizeof(RUNTIME_FUNCTION); }
        for (Obj& o : objs) for (size_t i = 0; i < o.secs.size(); ++i) if (!is_pdata(o.secs[i]) && wanted(o.secs[i])) place(o, i);

        // the names these files define
        std::unordered_map<std::string, uint8_t*> fresh; std::unordered_set<std::string> made_at_start;
        for (Obj& o : objs) for (Sym& s : o.syms) {
            if (s.aux && s.name.empty()) continue;
            if (s.sec <= 0) continue; const auto& sc = o.secs[s.sec - 1]; const bool st = s.cls != IMAGE_SYM_CLASS_EXTERNAL;
            if (!o.at[s.sec - 1]) continue;
            s.at = o.at[s.sec - 1] + s.value; if (s.aux) continue;                      // (a section's own name)
            const bool code = (sc.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0, write = (sc.Characteristics & IMAGE_SCN_MEM_WRITE) != 0;
            uint8_t* old = exe.find(s.name, o.file, st);
            if (!old && exe.game && !st && write && !code) old = exe.game->find(s.name, o.file, false);      // (an inline variable of a header that the library takes from the exe)
            if (write && !code) { if (old) s.at = old; else { out.added.push_back({ s.name + "|" + o.file, s.at }); if (!st) out.added.push_back({ s.name, s.at }); made_at_start.insert(s.name); } }
            else if (code && s.cls != IMAGE_SYM_CLASS_LABEL && s.value == 0) {
                const uint8_t sel = o.select[s.sec - 1]; const bool own_fn = st || sel == 0 || sel == IMAGE_COMDAT_SELECT_NODUPLICATES;
                if (own_fn && s.name.rfind("??__", 0) != 0) {
                    if (old) out.patches.push_back({ old, s.at });
                    if (auto n = exe.newer.find(s.name + "|" + o.file); n != exe.newer.end()) for (uint8_t* v : n->second) if (v != old) out.patches.push_back({ v, s.at });
                    out.newer.push_back({ s.name + "|" + o.file, s.at });
                }
                if (!old) { out.added.push_back({ s.name + "|" + o.file, s.at }); if (!st) out.added.push_back({ s.name, s.at }); }
            }
            if (!st) fresh.emplace(s.name, s.at);
        }
        // a new variable that is made by code before main(): that code would have to run now, in a thread, in who knows what order
        for (Obj& o : objs) for (Sym& s : o.syms) if (s.name.rfind("??__E", 0) == 0 && s.sec > 0 && !exe.find(s.name, o.file, true) && !exe.find(s.name, o.file, false) && !(exe.game && exe.game->find(s.name, o.file, false)))
            return fail("a new variable that is made at the start (" + s.name.substr(5, 60) + ")");
        // a variable whose size changed does not fit the running game's
        for (Obj& o : objs) { if (o.built.empty()) continue; Obj b{ o.file, o.built }; if (!parse(b)) { why.clear(); continue; } std::unordered_map<std::string, uint32_t> was;
            auto bytes = [](const Obj& x, const Sym& s) { const auto& c = x.secs[s.sec - 1]; return std::max(c.SizeOfRawData, c.Misc.VirtualSize); };
            auto var = [](const Obj& x, const Sym& s) { return s.sec > 0 && !s.aux && s.value == 0 && (x.secs[s.sec - 1].Characteristics & IMAGE_SCN_MEM_WRITE) && !(x.secs[s.sec - 1].Characteristics & IMAGE_SCN_MEM_EXECUTE); };
            for (const Sym& s : b.syms) if (var(b, s)) was.emplace(s.name, bytes(b, s));
            for (const Sym& s : o.syms) if (var(o, s)) if (auto w = was.find(s.name); w != was.end() && w->second != bytes(o, s) && exe.find(s.name, o.file, s.cls != IMAGE_SYM_CLASS_EXTERNAL)) return fail("a variable has another size (" + s.name.substr(0, 60) + ")"); }
        // names from elsewhere
        for (Obj& o : objs) for (size_t k = 0; k < o.syms.size(); ++k) { Sym& s = o.syms[k];
            if (s.at || s.sec != 0 || s.name.empty() || s.aux) continue;
            if (s.name == "__ImageBase") { s.at = mem; continue; }
            if (auto f = fresh.find(s.name); f != fresh.end()) { s.at = f->second; continue; }
            if ((s.at = exe.find(s.name, o.file, false))) continue;
            if (s.cls == IMAGE_SYM_CLASS_WEAK_EXTERNAL && s.weak < o.syms.size()) { const Sym& w = o.syms[s.weak]; if ((s.at = w.at ? w.at : exe.find(w.name, o.file, false))) continue; }
            const auto jump_to = [&](const void* t) { p = reinterpret_cast<uint8_t*>((uint64_t(p) + 15) & ~15ull); const uint8_t j[6] = { 0xFF, 0x25, 0, 0, 0, 0 }; std::memcpy(p, j, 6); std::memcpy(p + 6, &t, 8); s.at = p; p += 14; };
            if (exe.game && s.type == 0x20) if (const uint8_t* t = exe.game->find(s.name, o.file, false)) { if (p + 32 > mem + size) return fail("no room"); jump_to(t); continue; }      // (a function of the game, called from its level: too far for a plain call)
            if (s.value) { p = reinterpret_cast<uint8_t*>((uint64_t(p) + 15) & ~15ull); if (p + s.value + 16 > mem + size) return fail("no room for " + s.name); s.at = p; p += s.value; continue; }
            const bool imp = s.name.rfind("__imp_", 0) == 0; const std::string fn = imp ? s.name.substr(6) : s.name; void* dll = nullptr;      // (a function of a DLL the exe has loaded)
            HMODULE mods[512]; DWORD got = 0; using Enum = BOOL(WINAPI*)(HANDLE, HMODULE*, DWORD, LPDWORD);
            static const Enum en = reinterpret_cast<Enum>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32EnumProcessModules")));
            if (en && en(GetCurrentProcess(), mods, sizeof mods, &got)) for (DWORD m = 0; m < got / sizeof(HMODULE) && m < 512 && !dll; ++m) dll = reinterpret_cast<void*>(GetProcAddress(mods[m], fn.c_str()));
            if (dll) { p = reinterpret_cast<uint8_t*>((uint64_t(p) + 15) & ~15ull); if (p + 32 > mem + size) return fail("no room");
                if (imp) { std::memcpy(p, &dll, 8); s.at = p; p += 8; } else jump_to(dll); continue; }
        }
        for (Obj& o : objs) for (size_t i = 0; i < o.secs.size(); ++i) {
            if (!o.at[i]) continue; const auto& s = o.secs[i]; const auto* r = reinterpret_cast<const IMAGE_RELOCATION*>(o.data.data() + s.PointerToRelocations); uint32_t n = s.NumberOfRelocations;
            if (s.Characteristics & IMAGE_SCN_LNK_NRELOC_OVFL) { IMAGE_RELOCATION f; std::memcpy(&f, r, sizeof f); n = f.RelocCount - 1; r = reinterpret_cast<const IMAGE_RELOCATION*>(reinterpret_cast<const uint8_t*>(r) + 10); }
            for (uint32_t k = 0; k < n; ++k) {
                IMAGE_RELOCATION q; std::memcpy(&q, reinterpret_cast<const uint8_t*>(r) + k * 10, 10); uint8_t* at = o.at[i] + q.VirtualAddress; const Sym& y = o.syms[q.SymbolTableIndex];
                if (q.Type == IMAGE_REL_AMD64_SECREL) {       // thread_local: its place in the exe's own block
                    uint8_t* e = exe.find(y.name, o.file, y.cls != IMAGE_SYM_CLASS_EXTERNAL); if (!e || !exe.tls) return fail("a new thread_local (" + y.name.substr(0, 60) + ")");
                    int32_t v; std::memcpy(&v, at, 4); v += int32_t(e - (exe.base + exe.tls)); std::memcpy(at, &v, 4); continue; }
                if (!y.at) return fail("the game does not have " + y.name.substr(0, 90));
                if (q.Type == IMAGE_REL_AMD64_ADDR64) { int64_t v; std::memcpy(&v, at, 8); v += int64_t(y.at); std::memcpy(at, &v, 8); }
                else if (q.Type == IMAGE_REL_AMD64_ADDR32NB) { int32_t v; std::memcpy(&v, at, 4); const int64_t t = (y.at - mem) + int64_t(v); if (t < 0 || t > 0x7FFFFFFF) return fail("too far"); v = int32_t(t); std::memcpy(at, &v, 4); }
                else if (q.Type >= IMAGE_REL_AMD64_REL32 && q.Type <= IMAGE_REL_AMD64_REL32_5) { int32_t v; std::memcpy(&v, at, 4);
                    const int64_t t = int64_t(y.at) + v - (int64_t(at) + 4 + (q.Type - IMAGE_REL_AMD64_REL32));
                    if (t != int32_t(t) && exe.game && (!std::memcmp(s.Name, ".text$di", 8) || !std::memcmp(s.Name, ".text$yd", 8))) continue;      // (makes or clears away a variable of the game's: never called from here)
                    if (t != int32_t(t)) return fail("too far: " + y.name.substr(0, 60)); v = int32_t(t); std::memcpy(at, &v, 4); }
                else if (q.Type != IMAGE_REL_AMD64_ABSOLUTE) return fail("a relocation of kind " + std::to_string(q.Type));
            }
        }
        auto* rf = reinterpret_cast<RUNTIME_FUNCTION*>((uint64_t(pdata) + 3) & ~3ull);
        std::sort(rf, rf + npdata, [](const RUNTIME_FUNCTION& a, const RUNTIME_FUNCTION& b) { return a.BeginAddress < b.BeginAddress; });
        if (npdata) RtlAddFunctionTable(rf, DWORD(npdata), DWORD64(mem));
        FlushInstructionCache(GetCurrentProcess(), mem, size);
        if (out.patches.empty()) return fail("no function of it is in the running game");
        return true;
    }
};

// ---------------------------------------------------------------------------------------------------------------------------------
Exe g_exe, g_level; std::string g_level_code;      // (the level's library, and where its sources are: "levels\\city\\code\\"; empty: none)
Exe& image_of(const std::string& src) { return !g_level_code.empty() && src.rfind(g_level_code, 0) == 0 ? g_level : g_exe; }
fs::path g_root, g_build; std::thread g_thread; std::atomic<bool> g_quit{ false }, g_have{ false }; std::atomic<int> g_swaps{ 0 };
std::mutex g_ready_mutex; std::vector<Ready> g_ready;
std::unordered_map<std::string, std::string> g_obj_of;       // source (lower case, from the root) -> its object in the build folder
std::unordered_map<std::string, std::string> g_rest;         // header -> header_rest, .cpp / .inl -> struct_layouts: as the running game was compiled
std::unordered_set<std::string> g_other;                     // headers that are not as they were: what includes one cannot be taken in
std::string rest_of(const std::string& p) { const std::string t = slurp(g_root / p); return p.ends_with(".h") ? header_rest(t) : struct_layouts(t); }
struct Job { PROCESS_INFORMATION pi{}; std::string src, obj, out; };

std::string run(const std::string& cmd, const fs::path& to, Job* later) {
    SECURITY_ATTRIBUTES sa{ sizeof sa, nullptr, TRUE }; HANDLE h = CreateFileW(to.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    STARTUPINFOA si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = h; PROCESS_INFORMATION pi{}; std::string c = cmd;
    const BOOL ok = CreateProcessA(nullptr, c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, g_build.string().c_str(), &si, &pi); CloseHandle(h);
    if (!ok) return "";
    CloseHandle(pi.hThread); if (later) { later->pi = pi; return "started"; }
    WaitForSingleObject(pi.hProcess, 60000); CloseHandle(pi.hProcess); return slurp(to);
}

struct Watch { std::unordered_map<std::string, uint64_t> seen;
    std::vector<std::string> changed() {
        std::vector<std::string> out; std::error_code ec; const size_t skip = g_root.string().size() + 1;
        for (const std::string& dir : { std::string("src"), g_level_code }) if (!dir.empty()) for (fs::recursive_directory_iterator it(g_root / dir, ec), end; it != end && !ec; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue; const std::string x = it->path().extension().string(); if (x != ".cpp" && x != ".h" && x != ".inl") continue;
            const uint64_t t = uint64_t(it->last_write_time(ec).time_since_epoch().count()); const std::string p = lower(it->path().string().substr(skip)); auto [i, fresh] = seen.emplace(p, t);
            if (!fresh && i->second != t) { i->second = t; out.push_back(p); } }
        return out; } };

void reload(const std::vector<std::string>& files) {
    const auto t0 = Clock::now(); std::vector<std::string> cpps; std::string what;
    auto add = [&](const std::string& s) { if (g_obj_of.count(s) && std::find(cpps.begin(), cpps.end(), s) == cpps.end()) cpps.push_back(s); };
    std::vector<std::pair<std::string, std::string>> rests; const std::string bdir = "\"" + g_build.string() + "\"";
    for (const auto& f : files) {
        what += (what.empty() ? "" : ", ") + f.substr(f.find_last_of('\\') + 1);
        if (rest_of(f) != g_rest[f]) { if (f.ends_with(".h")) g_other.insert(f);
            notice(what + (f.ends_with(".h") ? ": more than functions changed in a header - this needs a build" : ": a struct in it holds something else now - this needs a build"), true); return; }
        g_other.erase(f);
        if (f.ends_with(".cpp")) { if (!g_obj_of.count(f)) log::infof("[hot] %s is not part of this build: nothing to do", f.c_str()); add(f); continue; }
        if (f.ends_with(".h")) { log::infof("[hot] %s: only functions changed, counts for the next .cpp that is saved", f.c_str()); continue; }
        // an .inl: who includes it (Ninja's own list)
        std::istringstream deps(run("ninja.exe -C " + bdir + " -t deps", g_build / "hot_deps.txt", nullptr)); std::string l, unit; const std::string want = "\\" + f;
        while (std::getline(deps, l)) { if (!l.empty() && l[0] != ' ') { unit = l.substr(0, l.find(':')); continue; } while (!l.empty() && l.back() == '\r') l.pop_back();
            if (lower(l).ends_with(want)) for (const auto& [s, o] : g_obj_of) if (lower(o) == lower(unit)) add(s); }
        fs::remove(g_build / "hot_deps.txt");
    }
    if (cpps.empty()) return;
    if (cpps.size() > 24) { notice(what + ": " + std::to_string(cpps.size()) + " files include it - this needs a build", true); return; }
    log::infof("[hot] compiling %zu file(s) for %s", cpps.size(), what.c_str());
    std::vector<Job> jobs(cpps.size()); std::string bad; static int serial = 0; ++serial;
    for (size_t i = 0; i < cpps.size(); ++i) {
        Job& j = jobs[i]; j.src = cpps[i]; const std::string tag = "hot_" + std::to_string(GetCurrentProcessId()) + "_" + std::to_string(serial) + "_" + std::to_string(i); j.obj = tag + ".obj"; j.out = tag + ".txt";
        std::string cmd = run("ninja.exe -C " + bdir + " -t commands -s \"" + g_obj_of[j.src] + "\"", g_build / j.out, nullptr);
        while (!cmd.empty() && (cmd.back() == '\n' || cmd.back() == '\r')) cmd.pop_back(); if (const size_t n = cmd.rfind('\n'); n != std::string::npos) cmd = cmd.substr(n + 1);
        const size_t fo = cmd.find("/Fo"); if (fo == std::string::npos) { bad = "no compile command for " + j.src; break; }
        cmd.replace(fo, cmd.find(' ', fo) - fo, "/Fo" + j.obj); if (run(cmd, g_build / j.out, &j) != "started") { bad = "the compiler did not start"; break; }
    }
    std::vector<Obj> objs_of[2];      // (of the game, of its level)
    for (Job& j : jobs) { if (!j.pi.hProcess) continue; WaitForSingleObject(j.pi.hProcess, 300000); DWORD rc = 1; GetExitCodeProcess(j.pi.hProcess, &rc); CloseHandle(j.pi.hProcess);
        if (rc) { std::istringstream s(slurp(g_build / j.out)); std::string l; int n = 0; while (std::getline(s, l) && n < 4) if (const size_t e = l.find("error C"); e != std::string::npos) { while (!l.empty() && l.back() == '\r') l.pop_back(); const size_t p = l.rfind('\\', e); bad += (bad.empty() ? "" : "\n") + l.substr(p == std::string::npos ? 0 : p + 1); ++n; } if (bad.empty()) bad = "the compiler failed on " + j.src; }
        else if (!g_other.empty()) { std::istringstream s(slurp(g_build / j.out)); std::string l; while (std::getline(s, l) && bad.empty()) { while (!l.empty() && l.back() == '\r') l.pop_back(); l = lower(l); for (const auto& h : g_other) if (l.ends_with("\\" + h)) bad = "it includes " + h.substr(h.find_last_of('\\') + 1) + ", which holds something else now - this needs a build"; } }
        if (!rc && bad.empty()) objs_of[&image_of(j.src) == &g_level].push_back({ g_obj_of[j.src].substr(g_obj_of[j.src].find_last_of('\\') + 1), slurp(g_build / j.obj), {}, {}, {}, {}, slurp(g_build / g_obj_of[j.src]) }); }
    std::error_code ec; for (Job& j : jobs) { fs::remove(g_build / j.obj, ec); fs::remove(g_build / j.out, ec); }
    if (!bad.empty()) { notice(what + ": " + bad, true); return; }
    std::lock_guard<std::mutex> lk(g_ready_mutex);
    if (!g_ready.empty()) for (Ready& r : g_ready) { for (auto& a : r.added) r.of->added.emplace(a); for (auto& n : r.newer) r.of->newer[n.first].push_back(n.second); r.added.clear(); r.newer.clear(); }
    std::vector<Ready> done;
    for (int k = 0; k < 2; ++k) {
        if (objs_of[k].empty()) continue;
        Exe& of = k ? g_level : g_exe; Linker ln{ of, objs_of[k] }; if (!ln.run()) { notice(what + ": " + ln.why + " - this needs a build", true); return; }
        ln.out.of = &of; ln.out.what = what; ln.out.count = ln.out.newer.size(); ln.out.ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); done.push_back(std::move(ln.out));
    }
    for (Ready& r : done) g_ready.push_back(std::move(r));
    g_have.store(true);
}

void watch() {
    Watch w; w.changed();
    const auto made = [](HMODULE m) { std::error_code ec; wchar_t f[MAX_PATH]; GetModuleFileNameW(m, f, MAX_PATH); return uint64_t(fs::last_write_time(f, ec).time_since_epoch().count()); };
    const uint64_t built = made(nullptr), level_built = g_level.base ? made(reinterpret_cast<HMODULE>(g_level.base)) : built;
    for (const auto& [p, t] : w.seen) { g_rest[p] = rest_of(p); if (t > (&image_of(p) == &g_level ? level_built : built)) { log::warnf("[hot] %s was saved after the game was built: build once first", p.c_str()); if (p.ends_with(".h")) { g_rest[p] = "?"; g_other.insert(p); } } }
    log::infof("[hot] code: %zu source files watched, %zu names of the running game known", w.seen.size(), g_exe.all.size());
    while (!g_quit.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(300)); std::vector<std::string> c = w.changed(); if (c.empty()) continue;
        std::this_thread::sleep_for(std::chrono::milliseconds(200)); for (auto& more : w.changed()) if (std::find(c.begin(), c.end(), more) == c.end()) c.push_back(more);      // (an editor that writes in two goes)
        reload(c);
    }
}
} // namespace

void code_start() {
    if (!std::getenv("VIBE_HOT") || g_thread.joinable()) return;
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); fs::path map = exe; map.replace_extension(".map"); g_build = fs::path(exe).parent_path(); g_root = g_build.parent_path();
    std::ifstream nj(g_build / "build.ninja"); if (!nj) { log::infof("[hot] code: no build folder beside the exe, only shaders are reloaded"); return; }
    if (!g_exe.read(map)) { log::warnf("[hot] code: %s is missing or of another build, only shaders are reloaded", map.string().c_str()); return; }
    if (void* lib = level_code::module()) {      // (the level's own library: levels/city/code, build_<x>/levels/city/city.dll and .map)
        wchar_t f[MAX_PATH]; GetModuleFileNameW(static_cast<HMODULE>(lib), f, MAX_PATH); fs::path at = f; at.replace_extension(".map");
        if (g_level.read(at, static_cast<HMODULE>(lib))) { g_level.game = &g_exe; g_level_code = "levels\\" + lower(at.parent_path().filename().string()) + "\\code\\"; }
        else log::warnf("[hot] code: %s is missing or of another build, the level's own code is not reloaded", at.string().c_str());
    }
    // "build CMakeFiles\vibe_engine.dir\src\...\x.cpp.obj: CXX_COMPILER... C$:\...\x.cpp | ..." of the libraries the game is made of
    std::string l; while (std::getline(nj, l)) { if (l.rfind("build CMakeFiles\\vibe", 0) != 0) continue; const size_t d = l.find(".dir\\"), e = l.find(".cpp.obj:"); if (d == std::string::npos || e == std::string::npos) continue;
        const std::string lib = l.substr(17, d - 17); if (lib != "vibe" && lib != "vibe_core" && lib != "vibe_anim" && lib != "vibe_engine" && lib != "vibe_engine_cold" && lib != "vibe_nav" && lib != "vibe_server_core" && lib != "vibe_city_code") continue;
        const std::string src = l.substr(d + 5, e + 4 - d - 5); if (src.rfind("src\\", 0) == 0 || (!g_level_code.empty() && lower(src).rfind(g_level_code, 0) == 0)) g_obj_of.emplace(lower(src), l.substr(6, e + 8 - 6)); }
    // the compiler's environment, as build.ps1 keeps it
    if (const char* la = std::getenv("LOCALAPPDATA")) { fs::path best; fs::file_time_type bt{}; std::error_code ec;
        for (const auto& f : fs::directory_iterator(fs::path(la) / "vibe_build_cache", ec)) { const std::string n = f.path().filename().string(); if (n.rfind("vcvars64_", 0) == 0 && (best.empty() || f.last_write_time(ec) > bt)) { best = f.path(); bt = f.last_write_time(ec); } }
        std::ifstream f(best); while (std::getline(f, l)) { while (!l.empty() && l.back() == '\r') l.pop_back(); const size_t q = l.find('=', 1); if (q == std::string::npos) continue; const std::string k = l.substr(0, q);
            if (!_stricmp(k.c_str(), "INCLUDE") || !_stricmp(k.c_str(), "LIB") || !_stricmp(k.c_str(), "LIBPATH") || !_stricmp(k.c_str(), "PATH")) SetEnvironmentVariableA(k.c_str(), l.substr(q + 1).c_str()); } }
    g_thread = std::thread(watch);
}

void code_tick() {
    if (!g_have.load(std::memory_order_relaxed)) return;
    std::vector<Ready> take; { std::lock_guard<std::mutex> lk(g_ready_mutex); take.swap(g_ready); g_have.store(false);
        for (Ready& r : take) { for (auto& a : r.added) r.of->added.emplace(a); for (auto& n : r.newer) r.of->newer[n.first].push_back(n.second); } }
    for (Ready& r : take) {
        // (every other thread stands still, and none of them in the bytes that change; nothing here may ask for memory: one of them may hold the heap)
        static HANDLE held[1024]; int n = 0; bool ok = false; DWORD old;
        for (const Patch& p : r.patches) VirtualProtect(p.from, 5, PAGE_EXECUTE_READWRITE, &old);
        for (int tries = 0; tries < 50 && !ok; ++tries) {
            n = 0; ok = true; HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 te{}; te.dwSize = sizeof te;
            for (BOOL b = Thread32First(snap, &te); b && n < 1024; b = Thread32Next(snap, &te)) if (te.th32OwnerProcessID == GetCurrentProcessId() && te.th32ThreadID != GetCurrentThreadId())
                if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID)) held[n++] = h;
            CloseHandle(snap);
            for (int i = 0; i < n; ++i) SuspendThread(held[i]);
            for (int i = 0; i < n && ok; ++i) { alignas(16) CONTEXT c; c.ContextFlags = CONTEXT_CONTROL; if (!GetThreadContext(held[i], &c)) continue;
                for (const Patch& p : r.patches) if (c.Rip > DWORD64(p.from) && c.Rip < DWORD64(p.from) + 5) { ok = false; break; } }
            if (ok) for (const Patch& p : r.patches) { const int32_t d = int32_t(p.to - (p.from + 5)); p.from[0] = 0xE9; std::memcpy(p.from + 1, &d, 4); }
            for (int i = 0; i < n; ++i) { ResumeThread(held[i]); CloseHandle(held[i]); }
            if (!ok) Sleep(1);
        }
        FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
        if (!ok) { notice(r.what + ": the game would not stand still, save it again", true); continue; }
        ++g_swaps; char t[256]; std::snprintf(t, sizeof t, "%s: %zu functions swapped in, %.1f s after saving", r.what.c_str(), r.count, r.ms / 1000.0); notice(t, false);
    }
}

void code_stop() { g_quit.store(true); if (g_thread.joinable()) g_thread.join(); }
int  code_swaps() { return g_swaps.load(); }

} // namespace vibe::hot

#else
namespace vibe::hot { void code_start() {} void code_tick() {} void code_stop() {} int code_swaps() { return 0; } }
#endif
