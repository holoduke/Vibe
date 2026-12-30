#pragma once
// ONE WAY IN FOR THE WORLD'S FILES (2026-12-07, the engine round; docs/ARCHITECTURE.md "The engine round").
//
// A world that is too large to ship whole has its hand-made content fetched: a place's model, its colliders, its
// people, its ground. Every such read goes through this layer, by NAME (a URI), never by a path that assumes where
// the file lies:
//
//   asset:<path>      a file shipped with the game: assets/<path> (from the project root, ../ for a tool run from
//                     the build folder, or the source tree a test was built from)
//   cache:<path>      a file the game made or was given: cache/<path>
//   pkg:<id>/<path>   a file of a mounted PLACE PACKAGE (engine/place_package.h): its folder, wherever it is
//   pkg:<name>_kit/<path>   a file of a kit places are built of: assets/kits/<name>/<path> (no package, nothing to mount)
//   file:<path>       a path as it is (a test's temporary folder, a modder's folder)
//   <anything else>   taken as a path, as before (old call sites keep working)
//
// Reading is synchronous (read) or on a worker (read_async: a jobs::Background job, the frame never waits). A file
// that is not there is ASKED FOR once: a fetcher set with set_fetch (a server client - nothing in the engine does
// networking) is told the URI and puts the file where resolve looks (normally cache:, see place_package.h); the
// caller asks again later (packages are found at start-up - one that arrives later is the open step in
// ARCHITECTURE.md "The engine round"). Integrity: fnv1a64 (FNV-1a,
// 64 bits) is the checksum the package manifests carry.
// No engine types: tests/test_place_package.cpp.

#include <cstdint>
#include <functional>
#include <future>
#include <string>
#include <string_view>
#include <vector>

namespace vibe::res {

struct Blob {
    bool ok = false;
    std::string path;                   // where it was read from (empty: nowhere)
    std::string error;                  // why not
    std::vector<uint8_t> bytes;
    std::string_view text() const { return { reinterpret_cast<const char*>(bytes.data()), bytes.size() }; }
};

// The local path a URI stands for, if the file is there; "" if not (and the fetcher, if any, has been asked once).
std::string resolve(std::string_view uri);
// The local path a URI stands for whether or not the file is there (for writing, and for messages).
std::string where(std::string_view uri);
bool exists(std::string_view uri);

Blob read(std::string_view uri);
std::future<Blob> read_async(std::string uri);

// pkg:<id>/... -> root (a folder). Mounting an id again moves it; unmount forgets it.
void mount(const std::string& id, const std::string& root);
void unmount(const std::string& id);
std::string mounted(const std::string& id);         // its root ("" if not mounted)

// A file that is wanted and not there: `uri` as asked for. Called once per URI and run (again after forget_asked).
using Fetch = std::function<void(const std::string& uri)>;
void set_fetch(Fetch f);
void forget_asked();

// How a worker's read runs: the engine wraps it in a jobs::Background (engine/jobs.h "STREAMING") - this library does not
// link the engine's threads (the stand-alone server reads through it too). Unset: as it is.
void set_worker_wrap(std::function<void(const std::function<void()>&)> wrap);

// The roots behind asset: and cache: (tests point them at a temporary folder; "" = the defaults).
void set_root(std::string_view scheme, const std::string& dir);

// THE LEVEL (2026-12-27, the owner: "can we put all our city in a separate location, so we can load it"). Everything of the hand-made city is
// found under one root, levels/city: its data (world/), its places (places/), its story (story/) and what else only it uses. Its level.txt says which
// folders it brings (`has world places story church ...`); the rest of asset: is the game's. set_level: "" = the game's own, "none" = there is no level,
// the planet alone; else another folder. Said by world_sources.txt (`level <folder>`) or VIBE_LEVEL before anything is read.
// A file of it is asked for by its old name - `asset:world/home.places`, `assets/places/tower/x.png` - and where() says where it is.
inline constexpr const char* kLevel = "levels/city";
void set_level(const std::string& dir);
std::string level_root();
bool no_level();

uint64_t fnv1a64(const void* data, size_t n);
std::string hex64(uint64_t v);
bool parse_hex64(std::string_view s, uint64_t& v);

}  // namespace vibe::res
