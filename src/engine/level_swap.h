#pragma once
// ANOTHER WORLD UNDER THE SAME PROGRAM (docs/systems/places.md "The level", step 4): the level - the city, or the planet without it,
// or any other folder in levels/ - changed from the menu (LOCATION, the last rows) while the game is open.
//
// The land under a level is worked out when the game starts: its roads cut into it, what grows beside them, the ways its people and cars
// go, its own library (engine/level_code.h). So the game puts everything away as on Quit and starts again in the other one: a loading
// screen, and nothing of it costs a frame while playing. Sectors are another matter: they come and go while the game runs
// (docs/systems/hosting-a-sector.md).
//
// EVERY LEVEL HAS ITS OWN SAVES. The settings file is one for all; what in it is of the player - where he stands, his car, health, money -
// is the level's he was in (`level = <name>`): it is laid aside in <settings>.<level>.place when another one starts and taken up again
// on the way back. The town's people and the cars are files of their own (save_path).
//
// The first part is pure (text in, text out): tests/test_level_swap.cpp, tag [level_swap].
#include <string>
#include <string_view>
#include <vector>

namespace vibe::level_swap {

inline constexpr const char* kCity = "city";

// The name of the level in `dir`: levels/city -> city; none -> none; "" or the game's own -> city.
inline std::string name_of(std::string_view dir) {
    while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\')) dir.remove_suffix(1);
    const size_t at = dir.find_last_of("/\\");
    if (at != std::string_view::npos) dir.remove_prefix(at + 1);
    std::string n;
    for (char c : dir) n += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ? c : c >= 'A' && c <= 'Z' ? char(c + 32) : '_';
    return n.empty() ? kCity : n;
}

// Is this line of the settings file the player's place in his level?
inline bool of_the_player(std::string_view line) {
    for (const char* k : { "player_pos_x", "player_pos_y", "player_pos_z", "player_yaw", "player_pitch", "resume_v1" }) {
        const std::string_view key(k);
        if (line.size() > key.size() && line.substr(0, key.size()) == key && (line[key.size()] == ' ' || line[key.size()] == '=')) return true;
    }
    return false;
}

struct Settled {
    std::string cfg;          // the settings file for the level that starts
    std::string aside;        // what the other level gets kept (<settings>.<from>.place)
    std::string from;         // that level's name; "" = nothing to do, the file is this level's already
    bool        first = false;      // nobody has been in this level: the same spot of the planet, on whatever ground it has there
};
// `place`: what was laid aside for this level before ("" = nothing).
inline Settled settle(std::string_view cfg, std::string_view level, std::string_view place) {
    Settled r;
    std::string was = kCity;
    std::vector<std::string_view> rest;
    for (size_t a = 0; a < cfg.size();) {
        size_t e = cfg.find('\n', a);
        if (e == std::string_view::npos) e = cfg.size();
        std::string_view l = cfg.substr(a, e - a);
        a = e + 1;
        if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
        if (l.rfind("level = ", 0) == 0) { was = name_of(l.substr(8)); continue; }
        if (of_the_player(l)) { r.aside.append(l).push_back('\n'); continue; }
        rest.push_back(l);
    }
    if (was == level) { r.cfg = std::string(cfg); r.aside.clear(); return r; }
    r.from = was;
    for (std::string_view l : rest) r.cfg.append(l).push_back('\n');
    r.first = place.empty();
    if (!r.first) r.cfg.append(place);
    else for (size_t a = 0; a < r.aside.size();) {
        const size_t e = r.aside.find('\n', a);
        const std::string_view l = std::string_view(r.aside).substr(a, e - a);
        a = e + 1;
        if (l.rfind("resume_v1", 0) == 0) continue;                                            // (the car stays where it is)
        if (l.rfind("player_pos_y", 0) == 0) r.cfg.append("player_pos_y = -100\n");           // (under the ground: he is lifted onto it, game_loop.cpp)
        else r.cfg.append(l).push_back('\n');
    }
    if (r.cfg.empty() || r.cfg.back() != '\n') r.cfg.push_back('\n');
    r.cfg.append("level = ").append(level).push_back('\n');
    return r;
}

// ---- the game's side (level_swap.cpp) ----
struct Level { std::string dir, title; };      // dir: levels/<name>, or none
std::vector<Level> others();                   // what one can go to from here: the other folders of levels/, and the planet alone
std::string current();                         // the name of the level being played (`level = ` in the settings file)
std::string save_path(const char* settings, const char* suffix);      // vibe_settings.cfg + .town, of this level: vibe_settings.cfg.none.town
void settle_saves(const char* settings);       // before anything of the settings file is read (main)
void ask(const std::string& dir);              // main() does it once the game has been put away
bool start();                                  // starts the game again in the level that was asked for; false: nobody asked
}  // namespace vibe::level_swap
