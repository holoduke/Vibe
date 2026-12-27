#pragma once
// WHERE THE WORLD'S PARTS COME FROM (2026-12-25; the owner: "we want to load parts of the world from external source. with data files").
//
// A part of the world is a PLACE PACKAGE (engine/place_package.h): a folder with a place.pkg. The game looks for them in
//   1. levels/city/places           its own
//   2. the cache               what a remote has sent before
//   3. worlds/                 beside the game: a folder dropped in there is in the world at the next start, nothing to set
//   4. world_sources.txt       beside the game, one statement a line ('#' a comment):
//          folder <path>       another folder of packages (or one package); a relative path goes from the game's folder
//          remote <url>        packages fetched when the player comes near (engine/place_fetch.h): file:///<folder>,
//                              http://host:port/path or https://host/path. One; the first counts
//          register <address>  a register of sectors (engine/sector_register.h): who made what where, and at which address it is kept.
//                              A folder with a root.sectors, or the URL of one. As many as wanted; a later one wins
//          villages off        the planet's own villages (engine/settlements.h) stay away
//          without <id>        this place is left out
//          level <folder>      the hand-made level - the city: its data, places and story - lies in that folder (world/, places/, story/ in it);
//                              `level none`: there is no level, the planet alone. VIBE_LEVEL says the same for one run (engine/resource.h)
//   5. the environment         VIBE_PLACE_PACKAGES, VIBE_PLACE_REMOTE (tests; the remote there wins over the file's)
// Of one id the highest version counts, and of equal versions the later in this list.
// A line that is not understood is reported and skipped: a typing error never costs the rest of the world.
//
// Pure (text in, lists out): tests/test_world_sources.cpp, tag [sources].

#include <string>
#include <string_view>
#include <vector>

namespace vibe::world_sources {

inline constexpr const char* kFile   = "world_sources.txt";
inline constexpr const char* kFolder = "worlds";

struct Sources {
    std::vector<std::string> folders;
    std::string              remote;
    std::vector<std::string> without;
    std::vector<std::string> registers;
    std::string              level;         // "" = the game's own (levels/city), "none", or a folder
    bool                     villages = true;
    std::vector<std::string> problems;      // "line 3: ..."
    bool leaves_out(std::string_view id) const {
        for (const std::string& w : without) if (w == id) return true;
        return false;
    }
};

inline Sources parse(std::string_view text) {
    Sources s;
    if (text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);      // (a text editor's byte order mark)
    const auto trim = [](std::string_view v) {
        const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r'; };
        while (!v.empty() && blank(v.front())) v.remove_prefix(1);
        while (!v.empty() && blank(v.back())) v.remove_suffix(1);
        return v;
    };
    int no = 0;
    while (!text.empty()) {
        const size_t nl = text.find('\n');
        std::string_view l = trim(text.substr(0, nl));
        text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
        ++no;
        if (l.empty() || l.front() == '#') continue;
        const auto bad = [&](const std::string& why) { s.problems.push_back("line " + std::to_string(no) + ": " + why); };
        const size_t sp = l.find_first_of(" \t");
        const std::string key(l.substr(0, sp));
        std::string_view v = sp == std::string_view::npos ? std::string_view() : trim(l.substr(sp));
        if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
        if (key != "folder" && key != "remote" && key != "without" && key != "register" && key != "villages" && key != "level") { bad("'" + key + "' is not folder, remote, register, villages or without"); continue; }
        if (v.empty()) { bad(key + " says nothing after it"); continue; }
        std::string val(v);
        if (key == "without") { s.without.push_back(val); continue; }
        if (key == "villages") { if (val == "on" || val == "off") s.villages = val == "on"; else bad("villages on, or villages off"); continue; }
        if (key == "register") {
            const bool net = val.find("://") != std::string::npos;
            if (net && val.rfind("file://", 0) != 0 && val.rfind("http://", 0) != 0 && val.rfind("https://", 0) != 0) { bad("a register is a folder, or starts with file://, http:// or https://"); continue; }
            if (!net) for (char& c : val) if (c == '\\') c = '/';
            while (val.size() > 1 && val.back() == '/') val.pop_back();
            s.registers.push_back(val);
            continue;
        }
        if (key == "level") {
            if (!s.level.empty()) { bad("a second level - only the first is used"); continue; }
            for (char& c : val) if (c == '\\') c = '/';
            while (val.size() > 1 && val.back() == '/') val.pop_back();
            s.level = val;
            continue;
        }
        if (key == "folder") {
            for (char& c : val) if (c == '\\') c = '/';
            while (val.size() > 1 && val.back() == '/') val.pop_back();
            s.folders.push_back(val);
            continue;
        }
        if (val.rfind("file://", 0) != 0 && val.rfind("http://", 0) != 0 && val.rfind("https://", 0) != 0) { bad("a remote starts with file://, http:// or https://"); continue; }
        if (!s.remote.empty()) { bad("a second remote - only the first is used"); continue; }
        while (val.back() == '/') val.pop_back();
        s.remote = val;
    }
    return s;
}

// This run's: the file read once (world_sources.cpp), worlds/ put in front of its folders when it is there.
const Sources& get();

}  // namespace vibe::world_sources
