// ONE WAY IN FOR THE WORLD'S FILES: resource.h says what and why.
#include "engine/resource.h"

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <vector>

namespace vibe::res {
namespace {

std::mutex g_mx;
std::map<std::string, std::string> g_mounts;        // package id -> its folder
std::set<std::string> g_asked;
Fetch g_fetch;
std::function<void(const std::function<void()>&)> g_wrap;
std::string g_asset_root, g_cache_root;
std::string g_level;                                    // the level as it was said ("" = the game's own, "none", a folder)
std::string g_level_dir;                                // ... its folder ("" = it lies in assets/)
std::vector<std::string> g_level_has;                   // the folders it brings (level.txt), by their name under asset:
bool g_level_read = false;
std::atomic<bool> g_none{false};                        // ("none": asked in every frame)

bool is_file(const std::string& p) {
    std::error_code ec;
    return !p.empty() && std::filesystem::is_regular_file(std::filesystem::u8path(p), ec);
}

// asset: the first root under which the file is (the project root, ../ from the build folder, the source tree).
std::string asset_path(std::string_view rel, bool must_exist) {
    std::string root;
    { std::lock_guard<std::mutex> lk(g_mx); root = g_asset_root; }
    if (!root.empty()) return root + "/" + std::string(rel);
    const std::string r(rel);
    const char* roots[] = { "assets/", "../assets/",
#ifdef VIBE_ASSET_ROOT
                            VIBE_ASSET_ROOT "/assets/",
#endif
                          };
    if (must_exist)
        for (const char* p : roots) if (is_file(std::string(p) + r)) return std::string(p) + r;
    return std::string("assets/") + r;
}

// The level is looked up once, at the first file asked for. (g_mx held)
void level_read() {
    if (g_level_read) return;
    g_level_read = true; g_level_dir.clear(); g_level_has.clear();
    const auto take = [](const std::string& dir) {
        std::ifstream f(std::filesystem::u8path(dir + "/level.txt"));
        if (!f) return false;
        g_level_dir = dir;
        for (std::string line; std::getline(f, line);) {
            std::istringstream l(line.substr(0, line.find('#')));
            std::string w;
            if (l >> w && w == "has") while (l >> w) g_level_has.push_back(w);
        }
        return true;
    };
    if (g_level == "none") g_level_dir = "no-level";
    else if (!g_level.empty()) { if (!take(g_level)) g_level_dir = g_level; }
    else if (g_asset_root.empty())
        for (const char* p : { "", "../",
#ifdef VIBE_ASSET_ROOT
                               VIBE_ASSET_ROOT "/",
#endif
                             }) if (take(std::string(p) + kLevel)) break;
    if (!g_level_dir.empty() && g_level_has.empty()) g_level_has = { "world", "places", "story" };
}

// A SHIPPED PLACE'S FILE BY ITS OWN PATH ("asset:places/<id>/x", "assets/places/<id>/x"): when a newer copy of that place is mounted from
// elsewhere (the cache, worlds/, world_sources.txt), that copy's file. Until 2026-12-25 only pkg: did this: a newer copy brought its
// walls and not its people.
std::string newer_copy(std::string_view rest) {      // "<id>/x"
    const size_t slash = rest.find('/');
    if (slash == std::string_view::npos) return {};
    std::string root;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        if (const auto it = g_mounts.find(std::string(rest.substr(0, slash))); it != g_mounts.end()) root = it->second;
        level_read();
        if (root.empty() || root.find((g_level_dir.empty() ? std::string("assets") : g_level_dir) + "/places/") != std::string::npos) return {};
    }
    const std::string p = root + "/" + std::string(rest.substr(slash + 1));
    return is_file(p) ? p : std::string();
}

// A file of the level (resource.h THE LEVEL), by its name under asset: or assets/, when the level is not the one in assets/: its path. "" = none of that.
std::string level_file(std::string_view uri) {
    for (std::string_view own : { std::string_view("asset:"), std::string_view("assets/") }) {
        if (uri.substr(0, own.size()) != own) continue;
        const std::string_view rel = uri.substr(own.size());
        const std::string_view top = rel.substr(0, rel.find('/'));
        std::lock_guard<std::mutex> lk(g_mx);
        level_read();
        for (const std::string& d : g_level_has) if (d == top) return g_level_dir + "/" + std::string(rel);
        return {};
    }
    return {};
}

std::string local(std::string_view uri, bool must_exist) {
    const auto starts = [&](std::string_view p) { return uri.substr(0, p.size()) == p; };
    for (std::string_view own : { std::string_view("asset:places/"), std::string_view("assets/places/") })
        if (starts(own)) if (std::string n = newer_copy(uri.substr(own.size())); !n.empty()) return n;
    if (std::string l = level_file(uri); !l.empty()) return l;
    if (starts("asset:")) return asset_path(uri.substr(6), must_exist);
    if (starts("cache:")) {
        std::lock_guard<std::mutex> lk(g_mx);
        return (g_cache_root.empty() ? std::string("cache") : g_cache_root) + "/" + std::string(uri.substr(6));
    }
    if (starts("file:")) return std::string(uri.substr(5));
    if (starts("pkg:")) {
        const std::string_view rest = uri.substr(4);
        const size_t slash = rest.find('/');
        if (slash == std::string_view::npos) return {};
        const std::string id(rest.substr(0, slash)), in = std::string(rest.substr(slash));
        {
            std::lock_guard<std::mutex> lk(g_mx);
            if (const auto it = g_mounts.find(id); it != g_mounts.end()) return it->second + in;
        }
        // (a kit of the game's own, that places are built of: `pkg:neo_kit/x` is assets/kits/neo/x, mounted by nobody)
        if (id.size() > 4 && id.compare(id.size() - 4, 4, "_kit") == 0) return asset_path("kits/" + id.substr(0, id.size() - 4) + in, must_exist);
        return {};
    }
    return std::string(uri);
}

void ask(std::string_view uri) {
    Fetch f;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        if (!g_fetch || !g_asked.insert(std::string(uri)).second) return;
        f = g_fetch;
    }
    f(std::string(uri));
}

}  // namespace

std::string where(std::string_view uri) { return local(uri, false); }

std::string resolve(std::string_view uri) {
    const std::string p = local(uri, true);
    if (is_file(p)) return p;
    ask(uri);
    return {};
}

bool exists(std::string_view uri) { return is_file(local(uri, true)); }

Blob read(std::string_view uri) {
    Blob b;
    b.path = resolve(uri);
    if (b.path.empty()) { b.error = std::string(uri) + ": not there"; return b; }
    std::ifstream f(std::filesystem::u8path(b.path), std::ios::binary);
    if (!f) { b.error = b.path + ": cannot be opened"; return b; }
    f.seekg(0, std::ios::end);
    const std::streamoff n = f.tellg();
    f.seekg(0, std::ios::beg);
    b.bytes.resize(size_t(n > 0 ? n : 0));
    if (n > 0 && !f.read(reinterpret_cast<char*>(b.bytes.data()), n)) { b.bytes.clear(); b.error = b.path + ": read failed"; return b; }
    b.ok = true;
    return b;
}

std::future<Blob> read_async(std::string uri) {
    std::function<void(const std::function<void()>&)> wrap;
    { std::lock_guard<std::mutex> lk(g_mx); wrap = g_wrap; }
    return std::async(std::launch::async, [uri = std::move(uri), wrap]() {
        Blob b;
        if (wrap) wrap([&] { b = read(uri); }); else b = read(uri);
        return b;
    });
}

void mount(const std::string& id, const std::string& root) { std::lock_guard<std::mutex> lk(g_mx); g_mounts[id] = root; }
void unmount(const std::string& id) { std::lock_guard<std::mutex> lk(g_mx); g_mounts.erase(id); }
std::string mounted(const std::string& id) {
    std::lock_guard<std::mutex> lk(g_mx);
    const auto it = g_mounts.find(id);
    return it == g_mounts.end() ? std::string() : it->second;
}

void set_fetch(Fetch f) { std::lock_guard<std::mutex> lk(g_mx); g_fetch = std::move(f); }
void forget_asked() { std::lock_guard<std::mutex> lk(g_mx); g_asked.clear(); }
void set_worker_wrap(std::function<void(const std::function<void()>&)> wrap) { std::lock_guard<std::mutex> lk(g_mx); g_wrap = std::move(wrap); }

void set_root(std::string_view scheme, const std::string& dir) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (scheme == "asset") { g_asset_root = dir; g_level_read = false; }
    else if (scheme == "cache") g_cache_root = dir;
}

void set_level(const std::string& dir) {
    std::lock_guard<std::mutex> lk(g_mx);
    g_level = dir; g_level_read = false;
    g_none.store(dir == "none", std::memory_order_release);
}
std::string level_root() { std::lock_guard<std::mutex> lk(g_mx); level_read(); return g_level_dir.empty() ? std::string("assets") : g_level_dir; }
bool no_level() { return g_none.load(std::memory_order_acquire); }

uint64_t fnv1a64(const void* data, size_t n) {
    uint64_t h = 14695981039346656037ull;      // (FNV-1a 64: the offset basis, the prime 2^40 + 435)
    const unsigned char* p = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

std::string hex64(uint64_t v) {
    char t[20];
    std::snprintf(t, sizeof(t), "%016llx", static_cast<unsigned long long>(v));
    return t;
}

bool parse_hex64(std::string_view s, uint64_t& v) {
    if (s.empty() || s.size() > 16) return false;
    v = 0;
    for (char c : s) {
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = (v << 4) | uint64_t(d);
    }
    return true;
}

}  // namespace vibe::res
