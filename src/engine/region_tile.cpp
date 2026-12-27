#include "engine/region_tile.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace vibe::region {

namespace {
constexpr int kSteps = kTileN - 1;                         // 512
inline float sm(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
const int kEdgeDir[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };       // W, E, N, S
// A corner's two edges and its diagonal step: NW, NE, SW, SE.
const int kCornerEdge[4][2] = { { 0, 2 }, { 1, 2 }, { 0, 3 }, { 1, 3 } };
const int kCornerDir[4][2]  = { { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };

uint32_t fnv1a(const uint8_t* p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}
template <class T> void put(std::vector<uint8_t>& o, size_t at, T v) { std::memcpy(o.data() + at, &v, sizeof(T)); }
template <class T> T get(const uint8_t* d, size_t at) { T v; std::memcpy(&v, d + at, sizeof(T)); return v; }

bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const std::streamoff n = f.tellg();
    if (n < 0) return false;
    out.resize(size_t(n));
    f.seekg(0);
    if (n > 0) f.read(reinterpret_cast<char*>(out.data()), n);
    return bool(f);
}

// THE PUBLISHED SET IS READ WITHOUT A LOCK (2026-12-05, the "1.9 s stall in the player's pose"). It was a
// std::atomic<std::shared_ptr>: in this standard library that is a lock bit in the pointer - every load
// takes it to add a reference. Its readers are low-priority loaders and the far-shadow bake (hundreds of
// thousands of ground_delta calls each) AND the frame thread (the player's feet, the camera, physics).
// A low-priority reader preempted while it held the bit - on a machine whose cores are busy - left the
// frame thread waiting until Windows gave that thread time again: 0.1 - 1.9 s in `player body` (its feet
// ask the ground), the bake taking just as long beside it. Now a reader loads a plain pointer; a set
// that is replaced is kept alive for kRetireSeconds before it is let go (a call lasts microseconds;
// a thread starved that long is boosted by the scheduler long before). Writers: the main thread.
std::mutex g_active_m;                                     // (set_active / active() only - never ground_delta)
std::shared_ptr<const ActiveSet> g_active;                 // (the owner of the published set)
std::atomic<const ActiveSet*> g_active_raw{nullptr};       // (what ground_delta reads)
struct RetiredSet { std::shared_ptr<const ActiveSet> set; std::chrono::steady_clock::time_point at; };
std::vector<RetiredSet> g_retired;
constexpr double kRetireSeconds = 30.0;
std::atomic<int> g_active_count{0};
std::atomic<uint32_t> g_active_revision{0};

// Sample k (0..512) along edge e of a tile.
inline int16_t edge_at(const Tile& t, int e, int k) {
    switch (e) { case 0: return t.at(0, k); case 1: return t.at(kSteps, k); case 2: return t.at(k, 0); default: return t.at(k, kSteps); }
}
inline void edge_set(Tile& t, int e, int k, int16_t v) {
    switch (e) { case 0: t.at(0, k) = v; break; case 1: t.at(kSteps, k) = v; break; case 2: t.at(k, 0) = v; break; default: t.at(k, kSteps) = v; break; }
}
inline glm::dvec3 edge_point(sector::Id id, int e, double f) {
    switch (e) { case 0: return sector::point(id, 0.0, f); case 1: return sector::point(id, 1.0, f); case 2: return sector::point(id, f, 0.0); default: return sector::point(id, f, 1.0); }
}
}  // namespace

// ---- Reading ----

float edge_mask(float a, float b, uint32_t fade) {
    if ((fade & 0xFFu) == 0u) return 1.0f;
    const float w = kFade;
    float m = 1.0f;
    if (fade & kW) m *= sm(a / w);
    if (fade & kE) m *= sm((1.0f - a) / w);
    if (fade & kN) m *= sm(b / w);
    if (fade & kS) m *= sm((1.0f - b) / w);
    if (fade & kNW) m *= sm(std::sqrt(a * a + b * b) / w);
    if (fade & kNE) m *= sm(std::sqrt((1.0f - a) * (1.0f - a) + b * b) / w);
    if (fade & kSW) m *= sm(std::sqrt(a * a + (1.0f - b) * (1.0f - b)) / w);
    if (fade & kSE) m *= sm(std::sqrt((1.0f - a) * (1.0f - a) + (1.0f - b) * (1.0f - b)) / w);
    return m;
}

float sample(const Tile& t, uint32_t fade, float a, float b) { return sample_raw(t, a, b) * edge_mask(a, b, fade); }

float sample_raw(const Tile& t, float a, float b) {
    const float x = std::clamp(a, 0.0f, 1.0f) * float(kSteps), y = std::clamp(b, 0.0f, 1.0f) * float(kSteps);
    const int ix = std::min(int(x), kSteps - 1), iy = std::min(int(y), kSteps - 1);
    const float fx = x - float(ix), fy = y - float(iy);
    const int16_t* r0 = t.h.data() + size_t(iy) * kTileN + size_t(ix);
    const int16_t* r1 = r0 + kTileN;
    const float h0 = float(r0[0]) + (float(r0[1]) - float(r0[0])) * fx;
    const float h1 = float(r1[0]) + (float(r1[1]) - float(r1[0])) * fx;
    return (h0 + (h1 - h0) * fy) * t.unit_m;
}

void Tile::measure() {
    parts.fill(0);
    int a0 = kTileN, a1 = -1, b0 = kTileN, b1 = -1;
    std::array<std::array<int, 4>, 256> in;      // (the box of what each part holds; its samples 0 .. 31, the last part's 0 .. 32)
    in.fill({ kTileN, -1, kTileN, -1 });
    if (h.size() == size_t(kTileN) * kTileN)
        for (int ib = 0; ib < kTileN; ++ib) {
            const int16_t* row = h.data() + size_t(ib) * kTileN;
            int l = 0, e = kTileN - 1;
            while (l < kTileN && row[l] == 0) ++l;
            if (l == kTileN) continue;
            while (row[e] == 0) --e;
            a0 = std::min(a0, l); a1 = std::max(a1, e); b0 = std::min(b0, ib); b1 = ib;
            // (a sample is felt a step to every side: on a part's edge it belongs to both)
            uint32_t bits = 0;
            for (int p = l / 32; p < 16 && p * 32 <= e; ++p)
                for (int ia = p * 32; ia <= p * 32 + 32; ++ia) if (row[ia]) { bits |= 1u << p; break; }
            for (int p : { std::min(ib / 32, 15), std::max((ib - 1) / 32, 0) }) parts[size_t(p >> 1)] |= bits << ((p & 1) * 16);
            for (int p = std::min(l / 32, 15); p < 16 && p * 32 <= e; ++p) {
                int from = p * 32, to = p == 15 ? kTileN - 1 : from + 31;
                while (from <= to && row[from] == 0) ++from;
                if (from > to) continue;
                while (row[to] == 0) --to;
                std::array<int, 4>& q = in[size_t(std::min(ib / 32, 15) * 16 + p)];
                q = { std::min(q[0], from), std::max(q[1], to), std::min(q[2], ib), ib };
            }
        }
    box = { a0, a1, b0, b1 };
    // Parts that touch are one piece.
    pieces.clear();
    std::array<bool, 256> done{};
    for (int p = 0; p < 256; ++p) {
        if (done[size_t(p)] || in[size_t(p)][1] < 0) continue;
        std::array<int, 4> one = in[size_t(p)];
        std::vector<int> open{ p };
        done[size_t(p)] = true;
        while (!open.empty()) {
            const int o = open.back(); open.pop_back();
            const std::array<int, 4>& q = in[size_t(o)];
            one = { std::min(one[0], q[0]), std::max(one[1], q[1]), std::min(one[2], q[2]), std::max(one[3], q[3]) };
            for (int j = std::max((o >> 4) - 1, 0); j <= std::min((o >> 4) + 1, 15); ++j)
                for (int i = std::max((o & 15) - 1, 0); i <= std::min((o & 15) + 1, 15); ++i)
                    if (const size_t n = size_t(j * 16 + i); !done[n] && in[n][1] >= 0) { done[n] = true; open.push_back(int(n)); }
        }
        pieces.push_back(one);
    }
    if (pieces.size() > kPieces) pieces.assign(1, box);
    measured = true;
}

std::vector<std::array<int, 4>> differs(const Tile& a, const Tile& b) {
    if (a.unit_m != b.unit_m || a.h.size() != b.h.size()) return { { 0, kTileN - 1, 0, kTileN - 1 } };
    Tile d(b.id);
    for (size_t i = 0; i < d.h.size(); ++i) d.h[i] = a.h[i] != b.h[i];
    d.measure();
    return d.pieces;
}

std::vector<std::array<int, 4>> along_edges(const Tile& t, uint32_t bits) {
    constexpr int w = int(kFade * float(kSteps)) + 1, e = kSteps - w;
    struct Band { uint32_t bit; std::array<int, 4> at; };
    static constexpr Band bands[] = { { kW, { 0, w, 0, kSteps } }, { kE, { e, kSteps, 0, kSteps } }, { kN, { 0, kSteps, 0, w } }, { kS, { 0, kSteps, e, kSteps } },
                                      { kNW, { 0, w, 0, w } }, { kNE, { e, kSteps, 0, w } }, { kSW, { 0, w, e, kSteps } }, { kSE, { e, kSteps, e, kSteps } } };
    std::vector<std::array<int, 4>> out;
    for (const Band& b : bands) {
        if (!(bits & b.bit)) continue;
        for (const std::array<int, 4>& p : t.pieces) {
            const std::array<int, 4> q{ std::max(p[0], b.at[0]), std::min(p[1], b.at[1]), std::max(p[2], b.at[2]), std::min(p[3], b.at[3]) };
            if (q[0] <= q[1] && q[2] <= q[3]) out.push_back(q);
        }
    }
    return out;
}

uint32_t level_edges(const Tile& t) {
    if (t.h.size() != size_t(kTileN) * kTileN) return 0;
    uint32_t bits = kW | kE | kN | kS;
    for (int k = 0; k < kTileN; ++k) {
        if (t.at(0, k) != 0) bits &= ~uint32_t(kW);
        if (t.at(kSteps, k) != 0) bits &= ~uint32_t(kE);
        if (t.at(k, 0) != 0) bits &= ~uint32_t(kN);
        if (t.at(k, kSteps) != 0) bits &= ~uint32_t(kS);
    }
    if (t.at(0, 0) == 0) bits |= kNW;
    if (t.at(kSteps, 0) == 0) bits |= kNE;
    if (t.at(0, kSteps) == 0) bits |= kSW;
    if (t.at(kSteps, kSteps) == 0) bits |= kSE;
    return bits;
}

int16_t to_sample(float metres, float unit_m) {
    return int16_t(std::clamp(std::lround(double(metres) / double(unit_m)), -32767l, 32767l));
}

// ---- Files ----

namespace {
// The plane through the three samples before this one; the first row and column have fewer.
inline int32_t foreseen(const int16_t* h, int x, int y) {
    const int16_t* p = h + size_t(y) * kTileN + size_t(x);
    if (x && y) return int32_t(p[-1]) + p[-kTileN] - p[-kTileN - 1];
    return x ? p[-1] : y ? p[-kTileN] : 0;
}
inline void put7(std::vector<uint8_t>& o, uint32_t v) { while (v >= 128) { o.push_back(uint8_t(v | 128)); v >>= 7; } o.push_back(uint8_t(v)); }
inline bool get7(const uint8_t*& p, const uint8_t* e, uint32_t& v) {
    v = 0;
    for (int s = 0; s < 35 && p < e; s += 7) { const uint8_t b = *p++; v |= uint32_t(b & 127) << s; if (!(b & 128)) return true; }
    return false;
}
void pack(const std::vector<int16_t>& h, std::vector<uint8_t>& o) {
    uint32_t run = 0;
    const auto flush = [&] { if (run) { o.push_back(0); put7(o, run - 1); run = 0; } };
    for (int y = 0; y < kTileN; ++y) for (int x = 0; x < kTileN; ++x) {
        const int32_t d = int32_t(h[size_t(y) * kTileN + size_t(x)]) - foreseen(h.data(), x, y);
        if (!d) { ++run; continue; }
        flush();
        put7(o, (uint32_t(d) << 1) ^ uint32_t(d >> 31));
    }
    flush();
}
// (what comes from somebody's server: never read past its end, never more samples than a tile has)
bool unpack(const uint8_t* p, const uint8_t* e, std::vector<int16_t>& h) {
    uint32_t run = 0;
    for (int y = 0; y < kTileN; ++y) for (int x = 0; x < kTileN; ++x) {
        int32_t d = 0;
        if (run) --run;
        else {
            uint32_t v;
            if (!get7(p, e, v)) return false;
            if (!v) { if (!get7(p, e, run)) return false; }
            else d = int32_t(v >> 1) ^ -int32_t(v & 1);
        }
        h[size_t(y) * kTileN + size_t(x)] = int16_t(std::clamp<int64_t>(int64_t(foreseen(h.data(), x, y)) + d, -32767, 32767));
    }
    return run == 0 && p == e;
}
}  // namespace

std::vector<uint8_t> encode(const Tile& t, bool packed) {
    const size_t n = size_t(kTileN) * kTileN;
    if (packed && t.h.size() == n) {
        std::vector<uint8_t> o = encode(Tile{});      // (the head)
        o.resize(32);
        put<uint64_t>(o, 8, t.id.v);
        put<float>(o, 16, t.unit_m);
        o[20] = t.joined;
        o[21] = 1;
        pack(t.h, o);
        put<uint32_t>(o, 24, uint32_t(o.size() - 32));
        put<uint32_t>(o, 28, fnv1a(o.data() + 32, o.size() - 32));
        return o;
    }
    std::vector<uint8_t> o(32 + n * 2, 0);
    std::memcpy(o.data(), "VHT1", 4);
    put<uint16_t>(o, 4, 1);
    put<uint16_t>(o, 6, uint16_t(kTileN));
    put<uint64_t>(o, 8, t.id.v);
    put<float>(o, 16, t.unit_m);
    o[20] = t.joined;
    o[21] = 0;
    put<uint32_t>(o, 24, uint32_t(n * 2));
    if (t.h.size() == n) std::memcpy(o.data() + 32, t.h.data(), n * 2);
    put<uint32_t>(o, 28, fnv1a(o.data() + 32, n * 2));
    return o;
}

bool decode(const uint8_t* d, size_t size, Tile& out) {
    const size_t n = size_t(kTileN) * kTileN;
    if (size < 32 || std::memcmp(d, "VHT1", 4) != 0) return false;
    if (get<uint16_t>(d, 4) != 1 || get<uint16_t>(d, 6) != kTileN) return false;
    const int comp = d[21];
    if (comp > 1) return false;                             // (a compression this build does not know)
    if (size != 32 + size_t(get<uint32_t>(d, 24)) || (comp == 0 && size != 32 + n * 2)) return false;
    if (get<uint32_t>(d, 28) != fnv1a(d + 32, size - 32)) return false;
    Tile t;
    t.id.v = get<uint64_t>(d, 8);
    t.unit_m = get<float>(d, 16);
    t.joined = d[20];
    if (!t.id.valid() || level_index(t.id.level()) < 0 || !(t.unit_m > 0.0f) || t.unit_m > 4.0f) return false;
    t.h.resize(n);
    if (comp == 1) { if (!unpack(d + 32, d + size, t.h)) return false; }
    else std::memcpy(t.h.data(), d + 32, n * 2);
    for (int16_t& v : t.h) if (v == INT16_MIN) v = -32767;  // (a signed-normalised texture has no -32768)
    out = std::move(t);
    return true;
}

std::string Store::tile_file(sector::Id tile)    { return "h_" + sector::name(tile) + ".vht"; }
std::string Store::index_file(sector::Id sector) { return "idx_" + sector::name(sector) + ".txt"; }

// ---- A place's own ground ----

bool tile_of_file(std::string_view file, sector::Id& id) {
    if (const size_t s = file.find_last_of('/'); s != std::string_view::npos) file.remove_prefix(s + 1);
    if (file.size() < 7 || file.substr(0, 2) != "h_" || file.substr(file.size() - 4) != ".vht") return false;
    return sector::parse(std::string(file.substr(2, file.size() - 6)), id) && level_index(id.level()) >= 0;
}

void keep_within(Tile& t, const glm::dvec3& G, double reach) {
    if (reach > 1e9 || t.h.size() != size_t(kTileN) * kTileN) return;
    const double full = reach * 0.9;
    if (globe::ground_distance(sector::centre(t.id), G) + sector::radius_m(t.id) < full) return;
    constexpr int kG = 64, kB = kSteps / kG;                // (the distance on a coarse grid: a line between its points is exact enough)
    std::vector<float> m(size_t(kG + 1) * (kG + 1));
    for (int j = 0; j <= kG; ++j) for (int i = 0; i <= kG; ++i)
        m[size_t(j) * (kG + 1) + size_t(i)] = float(globe::ground_distance(sector::point(t.id, double(i) / kG, double(j) / kG), G));
    for (int y = 0; y < kTileN; ++y) for (int x = 0; x < kTileN; ++x) {
        int16_t& v = t.at(x, y);
        if (!v) continue;
        const int i = std::min(x / kB, kG - 1), j = std::min(y / kB, kG - 1);
        const float fx = float(x - i * kB) / kB, fy = float(y - j * kB) / kB;
        const float* a = &m[size_t(j) * (kG + 1) + size_t(i)];
        const float d = (a[0] * (1 - fx) + a[1] * fx) * (1 - fy) + (a[kG + 1] * (1 - fx) + a[kG + 2] * fx) * fy;
        if (d > float(full)) v = int16_t(std::lround(float(v) * (1.0f - sm((d - float(full)) / float(reach - full)))));
    }
}

void add_tile(Tile& to, const Tile& t) {
    if (to.h.size() != t.h.size()) return;
    // (it goes on over an edge where both do, or one does and the other has nothing there)
    const uint32_t a = to.joined | level_edges(to), b = t.joined | level_edges(t);
    to.joined = uint8_t(a & b & (to.joined | t.joined));
    for (size_t i = 0; i < to.h.size(); ++i) if (t.h[i]) to.h[i] = to_sample(float(to.h[i]) * to.unit_m + float(t.h[i]) * t.unit_m, to.unit_m);
}

bool Store::parse_index(const std::string& text, std::vector<sector::Id>& tiles) {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream ls(line);
        std::string kind, what;
        if (!(ls >> kind >> what) || kind != "tile") continue;
        sector::Id id;
        if (!sector::parse(what, id) || level_index(id.level()) < 0) continue;
        if (std::find(tiles.begin(), tiles.end(), id) == tiles.end()) tiles.push_back(id);
    }
    return true;
}

bool Store::load_index(sector::Id sector, std::vector<sector::Id>& tiles) const {
    bool any = false;
    {   // (the session's tiles are listed as if an index named them)
        std::lock_guard<std::mutex> lk(session->m);
        for (const auto& kv : session->tiles) {
            const sector::Id id = kv.second.id;
            if (sector::ancestor(id, kIndexLevel) != sector) continue;
            if (std::find(tiles.begin(), tiles.end(), id) == tiles.end()) tiles.push_back(id);
            any = true;
        }
    }
    if (guests) for (const Guest& g : *guests) for (const auto& [id, file] : g.tiles) {
        if (sector::ancestor(id, kIndexLevel) != sector) continue;
        if (std::find(tiles.begin(), tiles.end(), id) == tiles.end()) tiles.push_back(id);
        any = true;
    }
    for (const std::string* dir : { &local_dir, &cache_dir }) {
        std::ifstream f(*dir + "/" + index_file(sector));
        if (!f) continue;
        std::stringstream ss;
        ss << f.rdbuf();
        parse_index(ss.str(), tiles);
        any = true;
    }
    return any;
}

bool Store::load_tile(sector::Id tile, Tile& out) const {
    {   // (the session's copy first: the stored ground with this run's holes in it)
        std::lock_guard<std::mutex> lk(session->m);
        const auto it = session->tiles.find(tile.v);
        if (it != session->tiles.end()) { out = it->second; return true; }
    }
    std::vector<uint8_t> bytes;
    // (the cache first: a tile edited or fetched again stands in for the shipped one)
    const auto read = [&](const std::string& path, Tile& t) { return read_file(path, bytes) && decode(bytes.data(), bytes.size(), t) && t.id == tile; };
    if (read(cache_dir + "/" + tile_file(tile), out)) return true;
    bool have = read(local_dir + "/" + tile_file(tile), out);
    if (guests) for (const Guest& g : *guests) for (const auto& [id, file] : g.tiles) {
        Tile t;
        if (id != tile || !read(g.dir + "/" + file, t)) continue;
        keep_within(t, g.G, g.reach);
        if (have) add_tile(out, t); else { out = std::move(t); have = true; }
    }
    return have;
}

bool Store::upgrade_cache() const {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string mark = cache_dir + "/cache_version.txt";
    int have = 0;
    { std::ifstream f(mark); if (f) f >> have; }
    if (have >= kCacheVersion) return false;
    bool moved = false;
    if (fs::exists(cache_dir, ec) && !fs::is_empty(cache_dir, ec)) {
        const std::string aside = cache_dir + ".before_v" + std::to_string(kCacheVersion);
        fs::remove_all(aside, ec);
        ec.clear();
        fs::rename(cache_dir, aside, ec);
        moved = !ec;
    }
    fs::create_directories(cache_dir, ec);
    std::ofstream(mark, std::ios::trunc) << kCacheVersion << "\n";
    return moved;
}

bool Store::has_tile(sector::Id tile) const {
    {
        std::lock_guard<std::mutex> lk(session->m);
        if (session->tiles.count(tile.v)) return true;
    }
    if (guests) for (const Guest& g : *guests) for (const auto& q : g.tiles) if (q.first == tile) return true;
    std::error_code ec;
    return std::filesystem::exists(cache_dir + "/" + tile_file(tile), ec) || std::filesystem::exists(local_dir + "/" + tile_file(tile), ec);
}

bool Store::save_tile(const Tile& t, bool local, bool for_session) const {
    if (!t.id.valid() || t.h.size() != size_t(kTileN) * kTileN) return false;
    // (a tile that has a session copy is the session's from then on: whatever is saved over it - a brush
    //  stroke on ground with a bomb's hole in it - would carry the hole into the folder)
    if (!for_session) {
        std::lock_guard<std::mutex> lk(session->m);
        for_session = session->tiles.count(t.id.v) != 0;
    }
    if (for_session) {
        {
            std::lock_guard<std::mutex> lk(session->m);
            session->tiles[t.id.v] = t;
        }
        if (t.id.level() == kTileLevel) update_coarse(t, local, true);
        return true;
    }
    const std::string& dir = local ? local_dir : cache_dir;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    {
        const std::vector<uint8_t> bytes = encode(t, packed);
        // (written beside it and renamed: a reader never sees half a file)
        const std::string path = dir + "/" + tile_file(t.id), tmp = path + ".tmp";
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        f.close();
        if (!f) return false;
        std::filesystem::rename(tmp, path, ec);
        if (ec) { std::filesystem::remove(path, ec); std::filesystem::rename(tmp, path, ec); }
        if (ec) return false;
    }
    const std::string ipath = dir + "/" + index_file(sector::ancestor(t.id, kIndexLevel));
    std::vector<sector::Id> listed;
    {
        std::ifstream f(ipath);
        if (f) { std::stringstream ss; ss << f.rdbuf(); parse_index(ss.str(), listed); }
    }
    if (std::find(listed.begin(), listed.end(), t.id) == listed.end()) {
        std::ofstream f(ipath, std::ios::app);
        if (!f) return false;
        f << "tile " << sector::name(t.id) << "\n";
    }
    if (t.id.level() == kTileLevel) update_coarse(t, local);
    return true;
}

// The coarser copies. A sample of a copy is the mean of the fine samples it stands for, taken
// AFTER the fine tile's own edge mask as its file states it (it fades where it is not joined):
// the copy holds what the fine tile shows when all its neighbours are loaded.
std::vector<sector::Id> Store::update_coarse(const Tile& fine, bool local, bool for_session) const {
    std::vector<sector::Id> written;
    if (fine.id.level() != kTileLevel || fine.h.size() != size_t(kTileN) * kTileN) return written;
    const uint32_t fade = (~uint32_t(fine.joined)) & 0xFFu & ~level_edges(fine);
    for (int k = 1; k < kLevels; ++k) {
        const sector::Id cid = sector::ancestor(fine.id, level_of(k));
        if (!cid.valid()) continue;
        Tile c;
        if (!load_tile(cid, c)) c = Tile(cid);
        const int n = 1 << (kLevelStep * k);                // fine tiles a side of the copy's sector
        const int block = kSteps / n;                       // the copy's steps this tile covers
        const int oi = int(fine.id.i() - (cid.i() << (kLevelStep * k))), oj = int(fine.id.j() - (cid.j() << (kLevelStep * k)));
        for (int bj = 0; bj <= block; ++bj)
            for (int bi = 0; bi <= block; ++bi) {
                double sum = 0.0;
                int cnt = 0;
                for (int dj = -n / 2; dj <= n / 2; ++dj)
                    for (int di = -n / 2; di <= n / 2; ++di) {
                        const int ia = bi * n + di, ib = bj * n + dj;
                        if (ia < 0 || ib < 0 || ia > kSteps || ib > kSteps) continue;
                        sum += double(fine.at(ia, ib)) * double(fine.unit_m) * double(edge_mask(float(ia) / float(kSteps), float(ib) / float(kSteps), fade));
                        ++cnt;
                    }
                c.at(oi * block + bi, oj * block + bj) = to_sample(float(sum / double(std::max(cnt, 1))), c.unit_m);
            }
        // joined to the copies round it whose edges agree (and theirs to it)
        c.joined = 0;
        sector::Id nb[8];
        const int nn = sector::neighbours(cid, nb);
        std::vector<Tile> round;
        for (int q = 0; q < nn; ++q) {
            Tile o;
            if (edge_toward(cid, nb[q]) < 0 || !load_tile(nb[q], o)) continue;
            const uint8_t was = o.joined;
            join_tiles(c, o);
            if (o.joined != was) round.push_back(std::move(o));
        }
        const auto has = [&](sector::Id q) { return q == cid || has_tile(q); };
        join_corners(c, has);
        for (Tile& o : round) { join_corners(o, has); save_tile(o, local, for_session); }
        if (save_tile(c, local, for_session)) written.push_back(cid);
    }
    return written;
}

// ---- The loaded tiles ----

int ActiveSet::find(sector::Id tile) const {
    for (int s = 0; s < kSlots; ++s) if (slot[s].tile && slot[s].tile->id == tile) return s;
    return -1;
}

int edge_toward(sector::Id from, sector::Id to) {
    for (int e = 0; e < 4; ++e) if (sector::neighbour(from, kEdgeDir[e][0], kEdgeDir[e][1]) == to) return e;
    return -1;
}

void ActiveSet::update_fades() {
    // An edge continues when the tile across it is loaded and both declare the edge joined.
    const auto edge_ok = [&](sector::Id a, sector::Id b) {
        const int sa = find(a), sb = find(b);
        if (sa < 0 || sb < 0) return false;
        const int ea = edge_toward(a, b), eb = edge_toward(b, a);
        return ea >= 0 && eb >= 0 && (slot[sa].tile->joined & (1u << ea)) && (slot[sb].tile->joined & (1u << eb));
    };
    count = 0;
    for (int s = 0; s < kSlots; ++s) {
        if (!slot[s].tile) continue;
        ++count;
        const Tile& t = *slot[s].tile;
        uint32_t fade = 0;
        const uint32_t level = level_edges(t);              // (an edge with nothing on it has nothing to fade)
        sector::Id nb[4];
        for (int e = 0; e < 4; ++e) {
            nb[e] = sector::neighbour(t.id, kEdgeDir[e][0], kEdgeDir[e][1]);
            if (!(level & (1u << e)) && (!nb[e].valid() || !edge_ok(t.id, nb[e]))) fade |= 1u << e;
        }
        // A corner where both edges continue: it continues too only when all four tiles round
        // the point are loaded, joined edge to edge all the way round, and say so. Otherwise
        // the tile fades toward the point (a corner whose edge already fades needs nothing more).
        for (int c = 0; c < 4; ++c) {
            const int e0 = kCornerEdge[c][0], e1 = kCornerEdge[c][1];
            if (fade & ((1u << e0) | (1u << e1))) continue;
            if (level & (16u << c)) continue;
            const sector::Id dg = sector::neighbour(t.id, kCornerDir[c][0], kCornerDir[c][1]);
            const bool ok = (t.joined & (16u << c)) && dg.valid() && edge_ok(nb[e0], dg) && edge_ok(nb[e1], dg);
            if (!ok) fade |= 16u << c;
        }
        slot[s].fade = fade;
    }
}

// (per level: its window's first sector, from the fine window's)
static void place_levels(Window& w) {
    for (int k = 0; k < kLevels; ++k) {
        Window::Level& L = w.lvl[k];
        const int sh = kLevelStep * k;
        const int64_t mid = w.map.base_i + kWin / 2, mjd = w.map.base_j + kWin / 2;      // the camera's fine sector
        L.base_i = (mid >> sh) - kWin / 2;
        L.base_j = (mjd >> sh) - kWin / 2;
        L.inv = 1.0 / double(int64_t(1) << sh);
        L.off = glm::dvec2(double(w.map.base_i) * L.inv - double(L.base_i), double(w.map.base_j) * L.inv - double(L.base_j));
    }
}

void ActiveSet::place_windows(const globe::Chart& chart, uint32_t serial, const glm::dvec2& cam) {
    chart_serial = serial;
    const glm::dvec3 G = globe::to_planet(chart, cam.x, cam.y);
    // (whole metres: the anchor is then the same number in the shader's floats)
    const glm::dvec2 anchor = glm::round(cam);
    const sector::Id c0 = sector::cell_at(G, kTileLevel);
    win[0].on = true;
    win[0].map = sector::chart_map(chart, anchor, c0.face(), kTileLevel, int64_t(c0.i()) - kWin / 2, int64_t(c0.j()) - kWin / 2);
    place_levels(win[0]);
    win[1].on = false;
    for (int s = 0; s < kSlots; ++s) {
        if (!slot[s].tile || slot[s].tile->id.face() == c0.face()) continue;
        // Another face within reach: its window round where the camera would be in that
        // face's coordinates (carried on past its edge).
        const int f = slot[s].tile->id.face();
        const glm::dvec2 ab = sector::face_ab(f, G) * double(uint64_t(1) << kTileLevel);
        win[1].on = true;
        win[1].map = sector::chart_map(chart, anchor, f, kTileLevel, int64_t(std::floor(ab.x)) - kWin / 2, int64_t(std::floor(ab.y)) - kWin / 2);
        place_levels(win[1]);
        break;
    }
    update_windows(chart);
}

bool ActiveSet::windows_fit(uint32_t serial, const glm::dvec2& cam) const {
    if (serial != chart_serial || !win[0].on) return false;
    if (glm::distance(cam, win[0].map.anchor) > 1500.0) return false;
    const glm::dvec2 cc = win[0].map.eval(cam);
    if (cc.x < 5.0 || cc.y < 5.0 || cc.x >= 11.0 || cc.y >= 11.0) return false;
    for (int s = 0; s < kSlots; ++s) {
        if (!slot[s].tile) continue;
        const int k = level_index(slot[s].tile->id.level());
        bool in = false;
        for (const Window& w : win) {
            if (!w.on || k < 0 || w.map.face != slot[s].tile->id.face()) continue;
            const int64_t ri = int64_t(slot[s].tile->id.i()) - w.lvl[k].base_i, rj = int64_t(slot[s].tile->id.j()) - w.lvl[k].base_j;
            in = in || (ri >= 0 && rj >= 0 && ri < kWin && rj < kWin);
        }
        if (!in) return false;
    }
    return true;
}

void ActiveSet::update_windows(const globe::Chart& chart) {
    for (Window& w : win) {
        for (Window::Level& L : w.lvl) std::memset(L.slot, 0, sizeof(L.slot));
        if (!w.on) continue;
        const double cells = double(uint64_t(1) << w.map.level);
        // (the face, in the map's cells: a point outside it belongs to another face's window)
        w.lo = glm::dvec2(-double(w.map.base_i), -double(w.map.base_j));
        w.hi = glm::dvec2(cells - double(w.map.base_i), cells - double(w.map.base_j));
        for (int k = 0; k < kLevels; ++k) {
            Window::Level& L = w.lvl[k];
            const double lc = double(uint64_t(1) << level_of(k));
            L.lo = glm::dvec2(std::max(0.0, -double(L.base_i)), std::max(0.0, -double(L.base_j)));
            L.hi = glm::dvec2(std::min(double(kWin), lc - double(L.base_i)), std::min(double(kWin), lc - double(L.base_j)));
        }
        for (int s = 0; s < kSlots; ++s) {
            if (!slot[s].tile || slot[s].tile->id.face() != w.map.face) continue;
            const int k = level_index(slot[s].tile->id.level());
            if (k < 0) continue;
            const int64_t ri = int64_t(slot[s].tile->id.i()) - w.lvl[k].base_i, rj = int64_t(slot[s].tile->id.j()) - w.lvl[k].base_j;
            if (ri < 0 || rj < 0 || ri >= kWin || rj >= kWin) continue;
            w.lvl[k].slot[rj * kWin + ri] = uint8_t(s + 1);
        }
    }
    std::vector<std::pair<glm::dvec2, double>> discs;
    glm::dvec2 all_lo(1e30), all_hi(-1e30);
    for (int s = 0; s < kSlots; ++s) {
        if (!slot[s].tile) continue;
        const std::array<int, 4> r = slot[s].tile->reach();
        if (r[2] < r[0]) continue;
        glm::dvec2 lo(1e30), hi(-1e30);
        for (int q = 0; q < 4; ++q) {
            const glm::dvec2 p = globe::to_chart(chart, sector::point(slot[s].tile->id, double(r[(q & 1) ? 2 : 0]) / double(kSteps), double(r[(q & 2) ? 3 : 1]) / double(kSteps)));
            lo = glm::min(lo, p); hi = glm::max(hi, p);
        }
        const double rad = 0.5 * glm::length(hi - lo);
        discs.emplace_back(0.5 * (lo + hi), rad * 1.01 + 4.0);      // (a wide tile's sides are bent a little in the chart)
        all_lo = glm::min(all_lo, lo); all_hi = glm::max(all_hi, hi);
    }
    bound_c = discs.empty() ? glm::dvec2(0.0) : 0.5 * (all_lo + all_hi);
    bound_r = 0.0;
    for (const auto& d : discs) bound_r = std::max(bound_r, glm::length(d.first - bound_c) + d.second);
}

// (shaders/region_tiles.glsl region_delta: the same steps in the same order - keep in step)
float ActiveSet::delta_series(double x, double z) const {
    const glm::dvec2 p(x, z);
    const glm::dvec2 bd = p - bound_c;
    if (glm::dot(bd, bd) > bound_r * bound_r) return 0.0f;
    for (const Window& w : win) {
        if (!w.on) continue;
        const glm::dvec2 cc = w.map.eval(p);
        if (cc.x < w.lo.x || cc.y < w.lo.y || cc.x >= w.hi.x || cc.y >= w.hi.y) continue;
        // the coarsest copy first; each finer tile over it by its edge mask
        float d = 0.0f;
        for (int k = kLevels - 1; k >= 0; --k) {
            const Window::Level& L = w.lvl[k];
            const glm::dvec2 lc = cc * L.inv + L.off;
            if (lc.x < L.lo.x || lc.y < L.lo.y || lc.x >= L.hi.x || lc.y >= L.hi.y) continue;
            const int ci = int(lc.x), cj = int(lc.y);
            const int s = L.slot[cj * kWin + ci];
            if (s == 0) continue;
            const float a = float(lc.x - double(ci)), b = float(lc.y - double(cj));
            const Tile& t = *slot[s - 1].tile;
            const std::array<int, 4> r = t.reach();
            const float x = a * float(kSteps), y = b * float(kSteps);
            const bool in = x >= float(r[0]) && y >= float(r[1]) && x <= float(r[2]) && y <= float(r[3]);      // (outside its box: nothing, and no sample read)
            if (!in && d == 0.0f) continue;
            d += ((in ? sample_raw(t, a, b) : 0.0f) - d) * edge_mask(a, b, slot[s - 1].fade);
        }
        return d;
    }
    return 0.0f;
}

float ActiveSet::delta_exact(const globe::Chart& chart, double x, double z) const {
    float d = 0.0f;
    for (int k = kLevels - 1; k >= 0; --k) {
        glm::dvec2 fr;
        const sector::Id id = sector::from_chart(chart, x, z, level_of(k), &fr);
        const int s = find(id);
        if (s < 0) continue;
        d += (sample_raw(*slot[s].tile, float(fr.x), float(fr.y)) - d) * edge_mask(float(fr.x), float(fr.y), slot[s].fade);
    }
    return d;
}

std::shared_ptr<const ActiveSet> active() { std::lock_guard<std::mutex> lk(g_active_m); return g_active; }
void set_active(std::shared_ptr<const ActiveSet> s) {
    const int n = s ? s->count : 0;
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lk(g_active_m);
    g_retired.erase(std::remove_if(g_retired.begin(), g_retired.end(), [&](const RetiredSet& r) {
        return std::chrono::duration<double>(now - r.at).count() > kRetireSeconds; }), g_retired.end());
    if (g_active) g_retired.push_back({ std::move(g_active), now });
    g_active = std::move(s);
    g_active_raw.store(g_active.get(), std::memory_order_release);
    g_active_count.store(n, std::memory_order_release);
    g_active_revision.fetch_add(1, std::memory_order_release);
}
uint32_t active_revision() { return g_active_revision.load(std::memory_order_acquire); }
size_t retired_sets() { std::lock_guard<std::mutex> lk(g_active_m); return g_retired.size(); }

float ground_delta(float x, float z) {
    if (g_active_count.load(std::memory_order_relaxed) == 0) return 0.0f;
    const ActiveSet* s = g_active_raw.load(std::memory_order_acquire);      // (no lock, no reference: see g_active_raw)
    if (!s || s->count == 0) return 0.0f;
    // (a caller between a change of chart and the set made for it: the exact way)
    if (s->chart_serial != globe::chart_serial()) return s->delta_exact(globe::current(), double(x), double(z));
    return s->delta_series(double(x), double(z));
}

void fill_gpu(const ActiveSet& s, GpuTable& o) {
    std::memset(&o, 0, sizeof(o));
    o.head[0] = float(s.count); o.head[1] = float(s.bound_c.x); o.head[2] = float(s.bound_c.y); o.head[3] = float(s.bound_r);
    for (int k = 0; k < 2; ++k) {
        const Window& w = s.win[k];
        GpuTable::Win& g = o.win[k];
        g.lim[0] = 1.0f; g.lim[1] = 1.0f; g.lim[2] = 0.0f; g.lim[3] = 0.0f;
        if (!w.on || s.count == 0) continue;
        g.c_anchor[0] = float(w.map.c.x); g.c_anchor[1] = float(w.map.c.y);
        g.c_anchor[2] = float(w.map.anchor.x); g.c_anchor[3] = float(w.map.anchor.y);
        g.A[0] = float(w.map.A[0][0]); g.A[1] = float(w.map.A[1][0]); g.A[2] = float(w.map.A[0][1]); g.A[3] = float(w.map.A[1][1]);
        g.Hi[0] = float(w.map.Hi.x); g.Hi[1] = float(w.map.Hi.y); g.Hi[2] = float(w.map.Hi.z);
        g.Hj[0] = float(w.map.Hj.x); g.Hj[1] = float(w.map.Hj.y); g.Hj[2] = float(w.map.Hj.z);
        g.lim[0] = float(w.lo.x); g.lim[1] = float(w.lo.y); g.lim[2] = float(w.hi.x); g.lim[3] = float(w.hi.y);
        for (int l = 0; l < kLevels; ++l) {
            const Window::Level& L = w.lvl[l];
            g.off[l][0] = float(L.off.x); g.off[l][1] = float(L.off.y); g.off[l][2] = float(L.inv);
            g.llim[l][0] = float(L.lo.x); g.llim[l][1] = float(L.lo.y); g.llim[l][2] = float(L.hi.x); g.llim[l][3] = float(L.hi.y);
            for (int c = 0; c < kWin * kWin; ++c)
                o.map[k][l][c >> 4][(c >> 2) & 3] |= uint32_t(L.slot[c]) << ((c & 3) * 8);
        }
    }
    for (int i = 0; i < kSlots; ++i) {
        if (!s.slot[i].tile) continue;
        o.slot[i][0] = s.slot[i].tile->unit_m;
        o.slot[i][1] = float(s.slot[i].fade);
        // Its parts that hold something, and those in which a finer loaded tile does: a point in none of them has no stored ground, and the
        // shader is done with it at the coarsest copy.
        std::array<uint32_t, 8> parts = s.slot[i].tile->parts;
        const sector::Id me = s.slot[i].tile->id;
        for (int f = 0; f < kSlots; ++f) {
            if (!s.slot[f].tile || s.slot[f].tile->id.level() <= me.level() || !sector::contains(me, s.slot[f].tile->id)) continue;
            const sector::Id in = s.slot[f].tile->id;
            const int down = in.level() - me.level();
            const int oa = int(in.i() - (uint64_t(me.i()) << down)), ob = int(in.j() - (uint64_t(me.j()) << down));
            for (int p = 0; p < 256; ++p)
                if ((s.slot[f].tile->parts[size_t(p >> 5)] >> (p & 31)) & 1u) {
                    const int a = (oa * 16 + (p & 15)) >> down, b = (ob * 16 + (p >> 4)) >> down;
                    parts[size_t(b >> 1)] |= 1u << ((b & 1) * 16 + a);
                }
        }
        for (int k = 0; k < 8; ++k) o.occ[2 * i + (k >> 2)][k & 3] = parts[size_t(k)];
    }
}

float shape_profile(Shape s, double dist, double radius, double height) {
    if (dist >= radius) return 0.0f;
    const auto sstep = [](double a, double b, double x) { const double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); };
    if (s == Shape::Mesa) return float(height * (1.0 - sstep(0.55 * radius, radius, dist)));
    // A crater: a bowl `height` deep with a rim 35 % as high at 0.6 of the radius, falling away outside.
    const double r0 = 0.6 * radius;
    if (dist < r0) { const double t = dist / r0; return float(-height + 1.35 * height * t * t); }
    return float(0.35 * height * (1.0 - sstep(r0, radius, dist)));
}

bool join_tiles(Tile& a, Tile& b) {
    const int ea = edge_toward(a.id, b.id), eb = edge_toward(b.id, a.id);
    if (ea < 0 || eb < 0) return false;
    // (which way the neighbour's samples run along the shared edge: the same way on one face)
    const glm::dvec3 a0 = edge_point(a.id, ea, 0.0);
    const bool same = glm::distance(a0, edge_point(b.id, eb, 0.0)) < glm::distance(a0, edge_point(b.id, eb, 1.0));
    const float tol = 1.01f * std::max(a.unit_m, b.unit_m);
    for (int k = 0; k <= kSteps; ++k) {
        const float ha = float(edge_at(a, ea, k)) * a.unit_m, hb = float(edge_at(b, eb, same ? k : kSteps - k)) * b.unit_m;
        if (std::abs(ha - hb) > tol) return false;
    }
    bool changed = false;
    if (a.unit_m == b.unit_m)
        for (int k = 0; k <= kSteps; ++k) {
            const int kb = same ? k : kSteps - k;
            if (edge_at(b, eb, kb) != edge_at(a, ea, k)) { edge_set(b, eb, kb, edge_at(a, ea, k)); changed = true; }
        }
    const uint8_t ja = uint8_t(a.joined | (1u << ea)), jb = uint8_t(b.joined | (1u << eb));
    changed = changed || ja != a.joined || jb != b.joined;
    a.joined = ja; b.joined = jb;
    return changed;
}

void join_corners(Tile& t, const std::function<bool(sector::Id)>& has) {
    for (int c = 0; c < 4; ++c) {
        const uint32_t both = (1u << kCornerEdge[c][0]) | (1u << kCornerEdge[c][1]);
        const sector::Id dg = sector::neighbour(t.id, kCornerDir[c][0], kCornerDir[c][1]);
        if ((t.joined & both) == both && dg.valid() && has(dg)) t.joined |= uint8_t(16u << c);
        else t.joined &= uint8_t(~(16u << c));
    }
}

std::vector<sector::Id> stamp(const Store& store, const glm::dvec3& G, Shape shape, double radius, double height, bool local, std::vector<Tile>* made, bool for_session) {
    std::vector<sector::Id> cells, written;
    sector::cover(G, radius, kTileLevel, cells);
    std::vector<Tile> tiles;
    for (sector::Id id : cells) {
        Tile t;
        const bool had = store.load_tile(id, t);
        if (!had) t = Tile(id);
        bool touched = false;
        for (int ib = 0; ib < kTileN; ++ib)
            for (int ia = 0; ia < kTileN; ++ia) {
                // (the chord: the arc to well under a millimetre at these distances, and exact near zero)
                const double d = globe::kR * glm::distance(G, sector::point(id, double(ia) / kSteps, double(ib) / kSteps));
                if (d >= radius) continue;
                t.at(ia, ib) = to_sample(float(t.at(ia, ib)) * t.unit_m + shape_profile(shape, d, radius, height), t.unit_m);
                touched = true;
            }
        if (touched) tiles.push_back(std::move(t));
    }
    for (size_t i = 0; i < tiles.size(); ++i)
        for (size_t j = i + 1; j < tiles.size(); ++j) join_tiles(tiles[i], tiles[j]);
    const auto has = [&](sector::Id id) {
        for (const Tile& t : tiles) if (t.id == id) return true;
        return store.has_tile(id);
    };
    for (Tile& t : tiles) {
        join_corners(t, has);
        if (store.save_tile(t, local, for_session)) written.push_back(t.id);
    }
    if (made) for (Tile& t : tiles) if (std::find(written.begin(), written.end(), t.id) != written.end()) made->push_back(std::move(t));
    return written;
}

}  // namespace vibe::region
