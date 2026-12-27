// WHAT A LEVEL'S CODE ASKS OF THE GAME (docs/systems/places.md "The level", step 3): the city's code is a library of its own
// (levels/city, target vibe_city) that calls the engine's functions as the engine's own files do. This reads the city's object
// files, takes every name they do not define, and writes those the engine's libraries have into a .def file: the game's exe
// exports exactly these and nothing else. Nobody keeps a list by hand; a function the city no longer calls is no longer exported.
//
//   vibe_level_exports <out.def> <report.txt> --code <a.obj> .. --engine <a.lib> ..      (@file: a list, one name a line)
//   vibe_level_exports --stamp <out.h> <src folder>      a number of every header in there: engine/level_code.h stamp()
//
// What cannot be had this way is said, and the build stops:
//   - a VARIABLE of the engine (`extern int x;`): a library reaches one through a pointer only. Give it a function in the engine.
// And what works but is another thing than it looks is written in the report:
//   - a variable both have a copy of (an `inline` variable in a header, a `static` in an inline function): the city's is its own.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace {
std::string read(const std::string& path) { std::ifstream f(path, std::ios::binary); std::ostringstream s; s << f.rdbuf(); return s.str(); }
uint32_t u32(const char* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
uint16_t u16(const char* p) { uint16_t v; std::memcpy(&v, p, 2); return v; }
uint32_t be32(const char* p) { const auto* b = reinterpret_cast<const unsigned char*>(p); return uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3]; }

// A library's own index of the names its objects define (its first member).
bool lib_names(const std::string& path, std::unordered_set<std::string>& out) {
    const std::string d = read(path);
    if (d.size() < 8 + 60 || std::memcmp(d.data(), "!<arch>\n", 8) != 0) return false;
    const char* m = d.data() + 8;
    if (m[0] != '/' || m[1] != ' ') return false;
    const size_t size = size_t(std::strtoull(std::string(m + 48, 10).c_str(), nullptr, 10));
    const char* p = m + 60; const char* end = p + size;
    if (end > d.data() + d.size()) return false;
    const uint32_t n = be32(p);
    const char* s = p + 4 + size_t(n) * 4;
    for (uint32_t i = 0; i < n && s < end; ++i) { const size_t l = std::strlen(s); out.emplace(s, l); s += l + 1; }
    return true;
}

struct Names { std::set<std::string> wanted, has, own_vars; };
// An object file: the names it wants, the ones it defines, and the variables among those that any file may hold a copy of.
bool obj_names(const std::string& path, Names& out) {
    const std::string d = read(path);
    if (d.size() < 64) return false;
    const char* p = d.data();
    const bool big = u16(p) == 0 && u16(p + 2) == 0xFFFF;
    const uint32_t nsec = big ? u32(p + 44) : u16(p + 2), psym = big ? u32(p + 48) : u32(p + 8), nsym = big ? u32(p + 52) : u32(p + 12);
    const size_t head = big ? 56 : 20 + size_t(u16(p + 16)), rec = big ? 20 : 18;
    if (size_t(psym) + size_t(nsym) * rec > d.size() || nsec == 0) return false;
    const char* str = p + psym + size_t(nsym) * rec;
    for (uint32_t i = 0; i < nsym; ++i) {
        const char* r = p + psym + size_t(i) * rec;
        const std::string name = u32(r) ? std::string(r, strnlen(r, 8)) : std::string(str + u32(r + 4));
        const uint32_t value = u32(r + 8);
        const int32_t sec = big ? int32_t(u32(r + 12)) : int32_t(int16_t(u16(r + 12)));
        const uint8_t cls = uint8_t(r[big ? 18 : 16]), aux = uint8_t(r[big ? 19 : 17]);
        if (cls == 2 && sec == 0 && value == 0) out.wanted.insert(name);
        else if (cls == 2 && sec == 0) out.has.insert(name);                      // (a common variable: its size is its value)
        else if (cls == 105) out.wanted.insert(name);                             // (weak: the engine's own, when it has one)
        else if (cls == 2 && sec > 0) {
            out.has.insert(name);
            const char* sh = p + head + size_t(sec - 1) * 40;
            const uint32_t ch = u32(sh + 36);
            if ((ch & 0x80000000u) && !(ch & 0x20000000u) && (ch & 0x1000u)) out.own_vars.insert(name);      // (written to, no code, one of many copies)
        }
        i += aux;
    }
    return true;
}
bool is_variable(const std::string& n) {      // (by its decorated name: ?x@ns@@3.. a variable of a namespace, @@2.. / @@0.. / @@1.. a class's static one)
    if (n.empty() || n[0] != '?' || n.rfind("??", 0) == 0) return false;
    const size_t at = n.find("@@");
    return at != std::string::npos && at + 2 < n.size() && n[at + 2] >= '0' && n[at + 2] <= '5';
}
// Every header's name and bytes (line ends left out: a checkout may have either).
int stamp(const std::string& out, const std::string& src) {
    std::vector<std::string> files;
    for (const auto& e : std::filesystem::recursive_directory_iterator(src)) {
        const std::string x = e.path().extension().string();
        if (e.is_regular_file() && (x == ".h" || x == ".hpp" || x == ".inl")) files.push_back(std::filesystem::relative(e.path(), src).generic_string());
    }
    std::sort(files.begin(), files.end());
    uint64_t h = 1469598103934665603ull;
    const auto eat = [&](const std::string& s) { for (const char c : s) if (c != '\r') { h ^= uint8_t(c); h *= 1099511628211ull; } };
    for (const std::string& f : files) { eat(f); eat(read(src + "/" + f)); }
    char line[160]; std::snprintf(line, sizeof line, "// written by tools/dev/level_exports.cpp from %zu headers\n#define VIBE_ENGINE_STAMP 0x%016llxull\n", files.size(), static_cast<unsigned long long>(h));
    if (read(out) != line) { std::ofstream f(out, std::ios::binary); f << line; }
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string(argv[1]) == "--stamp") return stamp(argv[2], argv[3]);
    if (argc < 4) { std::fprintf(stderr, "usage: vibe_level_exports <out.def> <report.txt> --code <a.obj> .. --engine <a.lib> ..\n"); return 2; }
    std::vector<std::string> args;
    for (int i = 3; i < argc; ++i) {      // (@file: a list, one name a line - a command line has an end)
        if (argv[i][0] != '@') { args.push_back(argv[i]); continue; }
        std::istringstream l(read(argv[i] + 1));
        for (std::string s; std::getline(l, s);) { while (!s.empty() && (s.back() == '\r' || s.back() == ' ')) s.pop_back(); if (!s.empty()) args.push_back(s); }
    }
    Names city; std::unordered_set<std::string> engine;
    bool code = true; int objects = 0, libs = 0;
    for (const std::string& a : args) {
        if (a == "--code") { code = true; continue; }
        if (a == "--engine") { code = false; continue; }
        if (code ? !obj_names(a, city) : !lib_names(a, engine)) { std::fprintf(stderr, "vibe_level_exports: %s could not be read\n", a.c_str()); return 1; }
        ++(code ? objects : libs);
    }
    std::vector<std::string> out, vars;
    for (const std::string& n : city.wanted) {
        if (city.has.count(n) || !engine.count(n)) continue;      // (its own, or the C++ library's / a system library's: the linker finds those itself)
        (is_variable(n) ? vars : out).push_back(n);
    }
    std::ostringstream def;
    def << "; written by tools/dev/level_exports.cpp from what the level's code asks for - not by hand\nEXPORTS\n";
    for (const std::string& n : out) def << "    " << n << "\n";
    std::ostringstream rep;
    rep << objects << " object files of the level, " << libs << " libraries of the engine: " << out.size() << " functions exported\n";
    rep << "\nvariables the level's code has a copy of its own of (inline variables, statics of inline functions):\n";
    for (const std::string& n : city.own_vars) if (n.rfind("??_R", 0) != 0 && n.find("@std@@") == std::string::npos && engine.count(n)) rep << "    " << n << "\n";
    if (!vars.empty()) {
        rep << "\nVARIABLES OF THE ENGINE THAT THE LEVEL'S CODE USES (give each a function in the engine):\n";
        for (const std::string& n : vars) rep << "    " << n << "\n";
    }
    { std::ofstream f(argv[2], std::ios::binary); f << rep.str(); }
    if (!vars.empty()) { std::fprintf(stderr, "%s", rep.str().c_str()); return 1; }
    if (const std::string s = def.str(); read(argv[1]) != s) { std::ofstream f(argv[1], std::ios::binary); f << s; }      // (unchanged: the exe is not linked again)
    std::printf("the level's code: %zu functions of the engine\n", out.size());
    return 0;
}
