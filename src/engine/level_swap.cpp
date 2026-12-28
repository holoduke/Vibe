// Changing the level: engine/level_swap.h says how.
#include "engine/level_swap.h"

#include "engine/crash_handler.h"
#include "engine/log.h"
#include "engine/resource.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace vibe::level_swap {
namespace {
namespace fs = std::filesystem;
std::string g_asked;

std::string slurp(const fs::path& p) { std::ifstream f(p, std::ios::binary); std::ostringstream s; s << f.rdbuf(); return s.str(); }
bool put(const std::string& path, const std::string& text) {      // (beside it first: never half a settings file)
    const std::string tmp = path + ".tmp";
    { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); f << text; f.close(); if (!f) return false; }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    return !ec;
}
std::string title_of(const fs::path& dir) {      // (level.txt: `title The city`)
    std::istringstream in(slurp(dir / "level.txt"));
    for (std::string l; std::getline(in, l);) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (l.rfind("title ", 0) == 0) return l.substr(6);
    }
    return dir.filename().string();
}
} // namespace

std::string current() { return res::no_level() ? std::string("none") : name_of(res::level_root()); }

std::vector<Level> others() {
    std::vector<Level> out;
    std::error_code ec;
    for (fs::directory_iterator it("levels", ec), end; !ec && it != end; it.increment(ec))
        if (fs::exists(it->path() / "level.txt", ec) && name_of(it->path().filename().string()) != current())
            out.push_back({ "levels/" + it->path().filename().string(), title_of(it->path()) });
    std::sort(out.begin(), out.end(), [](const Level& a, const Level& b) { return a.title < b.title; });
    if (!res::no_level()) out.push_back({ "none", "The planet alone" });
    return out;
}

std::string save_path(const char* settings, const char* suffix) {
    const std::string l = current();
    return std::string(settings) + (l == kCity ? std::string() : "." + l) + suffix;
}

void settle_saves(const char* settings) {
    std::error_code ec;
    if (!fs::exists(settings, ec)) return;
    const std::string level = current(), cfg = slurp(settings);
    const Settled r = settle(cfg, level, slurp(std::string(settings) + "." + level + ".place"));
    if (r.from.empty()) return;
    // (first what is laid aside, then the file it was in: a stop in between loses nothing)
    if (!put(std::string(settings) + "." + r.from + ".place", r.aside) || !put(settings, r.cfg)) { log::errorf("[level] %s could not be written: the player starts where he stood in %s", settings, r.from.c_str()); return; }
    log::infof("[level] the player comes from %s: %s", r.from.c_str(), r.first ? "the same spot of the planet" : "where he was in this one");
}

void ask(const std::string& dir) { g_asked = dir; log::infof("[level] asked for: %s", dir.c_str()); }

bool start() {
    if (g_asked.empty()) return false;
#ifdef _WIN32
    _putenv_s("VIBE_LEVEL", g_asked.c_str());
    _putenv_s("VIBE_TEST_MENU", "");      // (a test's: done)
#else
    setenv("VIBE_LEVEL", g_asked.c_str(), 1);
#endif
    log::infof("[level] starting again in %s", g_asked.c_str());
    return crash::start_copy(std::getenv("VIBE_TEST_HOLD") != nullptr);
}
} // namespace vibe::level_swap
