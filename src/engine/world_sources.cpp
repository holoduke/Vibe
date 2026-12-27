// WHERE THE WORLD'S PARTS COME FROM: engine/world_sources.h says what and why.
#include "engine/world_sources.h"
#include "engine/log.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace vibe::world_sources {

const Sources& get() {
    static const Sources s = [] {
        Sources r;
        if (const char* e = std::getenv("VIBE_WORLD_SOURCES"); e && *e == '0') return r;      // VIBE_WORLD_SOURCES=0: without worlds/ and world_sources.txt (the unit tests: tools/dev/test.sh)
        if (std::ifstream f(kFile, std::ios::binary); f) {
            const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            r = parse(text);
            for (const std::string& p : r.problems) log::warnf("[sources] %s, %s", kFile, p.c_str());
        }
        std::error_code ec;
        for (const std::string& d : r.folders)
            if (!std::filesystem::is_directory(std::filesystem::u8path(d), ec)) log::warnf("[sources] %s: the folder %s is not there", kFile, d.c_str());
        if (std::filesystem::is_directory(kFolder, ec)) r.folders.insert(r.folders.begin(), kFolder);
        for (const std::string& d : r.folders) log::infof("[sources] places from %s", d.c_str());
        if (!r.remote.empty()) log::infof("[sources] places from the remote %s", r.remote.c_str());
        for (const std::string& d : r.registers) log::infof("[sources] sectors from the register %s", d.c_str());
        return r;
    }();
    return s;
}

}  // namespace vibe::world_sources
