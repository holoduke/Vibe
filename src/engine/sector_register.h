#pragma once
// THE SECTOR REGISTER (2026-12-27; docs/systems/places.md "Sectors"; the owner: "a central register for sectors. engine knows from the
// register the url / location of the sector and can call for certain things like low lod", "so theoretically people can host
// their own sector").
//
// Who made what, where on the planet, and at which address it is kept. A TREE of small text files, of which only the branch
// the player is in is read: a million places cost what the few round the player cost.
//
//   vibe-sectors 1
//   branch  <sector> [<address>]                  the register goes on in another file, for that sector: `<sector>.sectors` beside
//                                                 this one, or beside nothing at all: a file at the address given - somebody else's
//   place   <sector> <id> <version> <address> [reach <m>] [high <m>] [name "<words>"]      (name "-": part of another place, not one to travel to)
//                                                 a place package (engine/place_package.h) stands in that sector; its folder is at the
//                                                 address (`mill` / `../x/mill`: from this file's own folder; a path; file://, http://
//                                                 with its port, https://). `reach`: how far off its stand-in is asked for (6000)
//                                                 `high`: it hangs that many metres over the sea (a satellite)
//   road    <sector> <id> <version> <address>    a piece of a road between two places (engine/sector_link.h; `vibe_sectors link` writes
//                                                 them): a package like a place's, but it settles nothing - what else stands in the sector stays
//   village <sector> [kind oasis|coast|farm|mountain] [houses <n>] [name "<words>"]
//                                                 the world's own village there, to these wishes (engine/settlements.h)
//   empty   <sector>                              nothing: leave this land alone
//   overview <file>                               how this file's own places look from far away (engine/sector_card.h; `vibe_sectors overview`
//                                                 makes it): one small answer for all of them, asked for long before anybody comes near one
//
// A <sector> is an address of the planet's grid, `2-9-263-255` (engine/sector.h: face, level, i, j); `vibe_sectors where` prints
// the one of a spot. The first file of a register is `root.sectors`.
//
// WHO MAY SAY WHAT. A file speaks for its own sector and for nothing outside it: a line about another part of the planet is
// left out (and named in the log). So handing somebody a branch hands him that ground and no more. Later sources win over
// earlier ones, and a line of a deeper file over one above it.
//
// around() is a worker's call - it may wait for a server. It keeps what it read (kNodesMost files, the ones used longest ago
// go first), asks a file again after kFresh, and when a server is silent works on with the copy on disk.
// No engine types: tests/test_sector_register.cpp.

#include "engine/sector.h"
#include "engine/settlements.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <list>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vibe::sector_register {

constexpr int    kFormat = 1;
constexpr int    kDepthMost = 8;                 // files under files
constexpr size_t kNodesMost = 256, kLinesMost = 20000, kBytesMost = 2u << 20;
constexpr double kFresh = 900.0;                 // seconds a file read from a server counts as today's
constexpr float  kReach = 6000.0f, kReachMost = 12000.0f;

struct Entry {
    enum What : uint8_t { Place, Village, Empty, Road };
    What        what = Place;
    sector::Id  sector;
    std::string id;                              // of the package
    int         version = 0;
    std::string from;                            // its folder: a local path, or a URL
    float       reach = kReach;
    float       high = 0.0f;                     // it hangs so many metres over the sea (a satellite): asked for by who is up there, not from the ground; 0: it stands on the land
    std::string name;
    settlements::Wish wish;
    bool        package() const { return what == Place || what == Road; }
    bool        hosted() const { return from.find("://") != std::string::npos; }
};
struct Branch { sector::Id sector; std::string file; };      // (the address of the file itself)
struct Node {
    std::vector<Entry>  entries;
    std::vector<Branch> branches;
    std::string         overview;                // the address of its file of cards; empty: none
    std::vector<std::string> problems;           // "line 3: .."
};
// A file's text; `file`: its own address (relative ones start from its folder), `within`: the sector it may speak for (none: all).
bool parse(std::string_view text, const std::string& file, sector::Id within, Node& out, std::string* error = nullptr);
// `rel` as written in a file at `file`, made whole. "" when it is no address a register may give.
std::string join(const std::string& file, const std::string& rel);

// A register file's cards: where they are, and for which places it may speak.
struct Overview { std::string address; std::vector<Entry> places; };

class Register {
public:
    // Reads a file at an address: true and its text; false: `gone` true when there is no such file (not a failure).
    using Read = std::function<bool(const std::string& address, std::string& text, bool& gone, std::string* error)>;
    explicit Register(Read read) : read_(std::move(read)) {}
    void add_source(const std::string& folder);  // its root.sectors is the top of a register
    // Everything said about sectors with a point within `radius` metres of G. `now`: seconds on any steady clock.
    // `far_out`: the overviews of the files met on the way, each with its own places within the radius.
    void around(const glm::dvec3& G, double radius, double now, std::vector<Entry>& out, std::vector<Overview>* far_out = nullptr);
    size_t held() const { return nodes_.size(); }
    size_t reads() const { return reads_; }
    std::vector<std::string> take_log() { std::vector<std::string> l; l.swap(log_); return l; }

private:
    struct Held { Node node; double at = 0.0, retry = 0.0; int tries = 0; bool have = false, gone = false; uint64_t used = 0; };
    void walk(const std::string& file, sector::Id within, int depth, const glm::dvec3& G, double radius, double now, std::vector<Entry>& out, std::vector<Overview>* far_out);
    Read read_;
    std::vector<std::string> sources_;
    std::unordered_map<std::string, Held> nodes_;
    std::vector<std::string> log_;
    uint64_t tick_ = 0;
    size_t   reads_ = 0;
};

// The register's reader the game uses: a local path, or a URL through engine/place_fetch.h with a copy kept in cache:sectors.
bool read_address(const std::string& address, std::string& text, bool& gone, std::string* error);
// A file of cards the same way (`text`: its bytes).
bool read_overview(const std::string& address, std::string& bytes, bool& gone, std::string* error);

// What stands in a sector, of all that around() said: a place or `empty` settles it; a wish shapes the village; nothing: nullptr.
const Entry* of_sector(const std::vector<Entry>& all, sector::Id cell);

}  // namespace vibe::sector_register
