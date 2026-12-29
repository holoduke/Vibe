// Loading a level's own code: engine/level_code.h.
#include "engine/level_code.h"
#include "engine/log.h"
#include "engine/resource.h"
#include "engine/systems.h"
#include "engine_stamp.h"      // (written by the build: tools/dev/level_exports.cpp --stamp)
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#ifdef __APPLE__
namespace vibe::level_code { extern int (*mac_city_code)(uint64_t); }      // (src/platform/macos/city_entry.cpp)
#endif

namespace vibe::level_code {
uint64_t stamp() { return VIBE_ENGINE_STAMP; }

namespace {
void* g_module = nullptr;
std::string file_of(const std::string& level) {      // (level.txt: `code <file>`)
    std::ifstream f(level + "/level.txt");
    for (std::string l; std::getline(f, l);) { std::istringstream in(l); std::string key, name; if (in >> key >> name && key == "code") return name; }
    return {};
}
} // namespace

void* module() { return g_module; }

bool load() {
    const std::string level = res::level_root();
    if (level.empty()) return false;
    const std::string name = file_of(level);
    if (name.empty()) return false;
    if (name.find_first_of("/\\:") != std::string::npos) { log::errorf("[level] %s: `code %s` must be a file of the level's own folder", level.c_str(), name.c_str()); return false; }
#ifdef _WIN32
    wchar_t exe[MAX_PATH] = {}; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    // (beside the exe - a build folder has its own - or, in a release, with the level's data: levels/ stands beside the exe's folder)
    std::error_code ec;
    const std::filesystem::path here = std::filesystem::path(exe).parent_path(), own = std::filesystem::path("levels") / std::filesystem::path(level).filename() / name;
    std::filesystem::path file = here / own;      // (never where a setting points to: compiled code comes with the game or not at all)
    if (!std::filesystem::exists(file, ec)) file = here.parent_path() / own;
    if (!std::filesystem::exists(file, ec)) { log::errorf("[level] %s is missing: %s runs without its own code", file.string().c_str(), level.c_str()); return false; }
    const size_t before = systems::kinds().size();
    const HMODULE lib = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
    if (!lib) { log::errorf("[level] %s does not load (error %lu): is it of another build?", file.string().c_str(), GetLastError()); systems::kinds().resize(before); return false; }
    using Enter = int (*)(uint64_t);
    const Enter enter = reinterpret_cast<Enter>(reinterpret_cast<void*>(GetProcAddress(lib, "vibe_level_code")));
    const int parts = enter ? enter(stamp()) : 0;
    if (parts <= 0) {      // (nothing of it may stay: the systems it told of while loading are its own)
        log::errorf("[level] %s is of another build than this game: build both", file.string().c_str());
        systems::kinds().resize(before); FreeLibrary(lib); return false;
    }
    g_module = lib;
    log::infof("[level] %s: %d parts of the game are the level's own code", file.string().c_str(), parts);
    return true;
#elif defined(__APPLE__)      // (macOS: the city's code is linked into the game itself, tools/cmake/macos_targets.cmake)
    const auto enter = name == "city.dll" ? mac_city_code : nullptr;
    const int parts = enter ? enter(stamp()) : 0;
    if (parts <= 0) { log::errorf("[level] %s: its own code is not in this game", name.c_str()); return false; }
    log::infof("[level] %s: %d parts of the game are the level's own code", name.c_str(), parts);
    return true;
#else
    log::errorf("[level] a level's own code (%s) is not loaded on this system yet", name.c_str());
    return false;
#endif
}
} // namespace vibe::level_code
