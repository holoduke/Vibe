#include "engine/chunk_store.h"

#include "engine/log.h"

#include <meshoptimizer.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace vibe::chunks {
namespace {
constexpr uint32_t kMagic = 0x4b484356, kVersion = 1;      // (another layout, another cut into tiers: a new number)
struct Head { uint32_t magic, version; uint64_t sum; uint32_t chunks, tier_size; };
struct Record { uint32_t verts, idx, vbytes, ibytes, levels, level_idx, lbytes; uint32_t first[kMeshLods], count[kMeshLods]; float error[kMeshLods]; };

uint64_t mix(uint64_t h, const void* data, size_t bytes) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (; bytes >= 8; bytes -= 8, p += 8) { uint64_t v; std::memcpy(&v, p, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
    uint64_t v = bytes; std::memcpy(&v, p, bytes);
    h = (h ^ v ^ (uint64_t(bytes) << 56)) * 0x9E3779B97F4A7C15ull;
    return h ^ (h >> 32);
}
uint64_t sum_of(const std::vector<Source>& blocks) {
    uint64_t h = 0xCBF29CE484222325ull ^ (uint64_t(kVersion) << 40) ^ sizeof(Vertex);
    for (const Source& s : blocks) {
        const uint64_t n[3] = { s.vertex_count, s.index_count, s.lods ? uint64_t(s.lods->levels) + 1 : 0 };
        h = mix(h, n, sizeof n);
        if (!s.lods) continue;
        h = mix(h, s.verts, s.vertex_count * sizeof(Vertex));
        h = mix(h, s.idx, s.index_count * sizeof(uint32_t));
        h = mix(h, s.lods->indices.data(), s.lods->indices.size() * sizeof(uint32_t));
        h = mix(h, s.lods->error, sizeof s.lods->error);
    }
    return h;
}
std::vector<uint8_t> pack_idx(const std::vector<uint32_t>& idx, size_t verts) {
    std::vector<uint8_t> b(meshopt_encodeIndexBufferBound(idx.size(), verts));
    b.resize(meshopt_encodeIndexBuffer(b.data(), b.size(), idx.data(), idx.size()));
    return b;
}
void put(std::vector<uint8_t>& f, const void* p, size_t n) { const auto* b = static_cast<const uint8_t*>(p); f.insert(f.end(), b, b + n); }

bool load_table(const std::string& path, uint64_t sum, size_t n, Store& out) {
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
    Head h{};
    if (!f.read(reinterpret_cast<char*>(&h), sizeof h) || h.magic != kMagic || h.version != kVersion || h.sum != sum ||
        h.chunks != n || h.tier_size != sizeof(Chunk)) return false;
    std::vector<Chunk> c(n);
    if (n && !f.read(reinterpret_cast<char*>(c.data()), std::streamsize(n * sizeof(Chunk)))) return false;
    // (a file cut short - the disk was full: its last record must be there)
    for (const Chunk& k : c) if (k.tiers < 0 || k.tiers > kTiers || k.levels < 0 || k.levels > kMeshLods) return false;
    uint64_t end = 0;
    for (const Chunk& k : c) for (int t = 0; t < k.tiers && t < kTiers; ++t) end = std::max(end, k.tier[t].at + k.tier[t].bytes);
    std::error_code ec;
    if (std::filesystem::file_size(std::filesystem::u8path(path), ec) < end || ec) return false;
    out.path = path; out.chunks = std::move(c);
    return true;
}
}  // namespace

bool make_tier(const Source& s, int tier, Arrays& out, int* first) {
    out = Arrays{};
    if (first) *first = -1;
    if (tier <= 0) {
        out.verts.assign(s.verts, s.verts + s.vertex_count);
        out.idx.assign(s.idx, s.idx + s.index_count);
        if (s.lods) out.lods = *s.lods;
        return true;
    }
    if (!s.lods) return false;
    const size_t most = s.index_count >> (2 * tier);
    for (int k = 0; k < s.lods->levels; ++k)
        if (s.lods->count[k] && s.lods->count[k] <= most) {
            if (first) *first = k;
            if (tail_version(s.verts, s.vertex_count, s.index_count, *s.lods, k, out.verts, out.idx, out.lods)) return true;
        }
    return false;
}

Chunk plan(const Source& s, Arrays keep[kTiers]) {
    Chunk c;
    if (!s.lods || s.lods->levels <= 0 || s.index_count < kLeastTris * 3 || s.index_count % 3) return c;
    c.whole = uint32_t(s.index_count); c.levels = s.lods->levels;
    std::memcpy(c.count, s.lods->count, sizeof c.count); std::memcpy(c.error, s.lods->error, sizeof c.error);
    c.tier[0].verts = uint32_t(s.vertex_count); c.tier[0].idx = uint32_t(s.index_count);
    c.tiers = 1;
    Arrays a;
    for (int t = 1; t < kTiers; ++t) {
        int first = -1;
        if (!make_tier(s, t, a, &first) || a.verts.size() >= c.tier[t - 1].verts) break;
        c.tier[t].verts = uint32_t(a.verts.size()); c.tier[t].idx = uint32_t(a.idx.size()); c.tier[t].first = first;
        ++c.tiers;
        if (keep) keep[t] = std::move(a);
    }
    if (c.tiers < 2) c = Chunk{};
    return c;
}

bool open_or_make(const std::string& dir, const std::string& name, const std::vector<Source>& blocks, Store& out) {
    namespace fs = std::filesystem;
    out = Store{};
    const uint64_t sum = sum_of(blocks);
    char hex[24]; std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(sum));
    const std::string path = dir + "/" + name + "_" + hex + ".chunks";
    if (load_table(path, sum, blocks.size(), out)) return true;

    std::vector<Chunk> table(blocks.size());
    std::vector<uint8_t> body;
    const uint64_t base = sizeof(Head) + table.size() * sizeof(Chunk);
    Arrays a;
    for (size_t i = 0; i < blocks.size(); ++i) {
        const Source& s = blocks[i];
        if (!s.lods || s.index_count < kLeastTris * 3 || s.index_count % 3) continue;
        Chunk& c = table[i];
        for (int t = 0; t < kTiers; ++t) {
            int first = -1;
            if (!make_tier(s, t, a, &first)) break;
            if (t > 0 && a.verts.size() >= c.tier[t - 1].verts) break;
            Record r{};
            r.verts = uint32_t(a.verts.size()); r.idx = uint32_t(a.idx.size());
            r.levels = uint32_t(a.lods.levels); r.level_idx = uint32_t(a.lods.indices.size());
            std::memcpy(r.first, a.lods.first, sizeof r.first); std::memcpy(r.count, a.lods.count, sizeof r.count); std::memcpy(r.error, a.lods.error, sizeof r.error);
            std::vector<uint8_t> vb(meshopt_encodeVertexBufferBound(a.verts.size(), sizeof(Vertex)));
            vb.resize(meshopt_encodeVertexBuffer(vb.data(), vb.size(), a.verts.data(), a.verts.size(), sizeof(Vertex)));
            const auto ib = pack_idx(a.idx, a.verts.size());
            const auto lb = a.lods.indices.empty() ? std::vector<uint8_t>{} : pack_idx(a.lods.indices, a.verts.size());
            r.vbytes = uint32_t(vb.size()); r.ibytes = uint32_t(ib.size()); r.lbytes = uint32_t(lb.size());
            Tier& T = c.tier[t];
            T.at = base + body.size(); T.verts = r.verts; T.idx = r.idx; T.first = first;
            put(body, &r, sizeof r); put(body, vb.data(), vb.size()); put(body, ib.data(), ib.size()); put(body, lb.data(), lb.size());
            T.bytes = uint32_t(base + body.size() - T.at);
            c.tiers = t + 1;
        }
        c.whole = uint32_t(s.index_count); c.levels = s.lods->levels;
        std::memcpy(c.count, s.lods->count, sizeof c.count); std::memcpy(c.error, s.lods->error, sizeof c.error);
        if (c.tiers == 1) c = Chunk{};      // (nothing coarser: whole always, from the model itself)
    }
    std::error_code ec;
    fs::create_directories(fs::u8path(dir), ec);
    static std::atomic<unsigned> serial{0};
    const std::string tmp = path + ".tmp" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" + std::to_string(serial++);      // (two games may make it at once)
    {
        std::ofstream f(fs::u8path(tmp), std::ios::binary);
        const Head h{ kMagic, kVersion, sum, uint32_t(table.size()), uint32_t(sizeof(Chunk)) };
        f.write(reinterpret_cast<const char*>(&h), sizeof h);
        f.write(reinterpret_cast<const char*>(table.data()), std::streamsize(table.size() * sizeof(Chunk)));
        f.write(reinterpret_cast<const char*>(body.data()), std::streamsize(body.size()));
        if (!f) { f.close(); fs::remove(fs::u8path(tmp), ec); log::warnf("[chunks] %s: not written", path.c_str()); return false; }
    }
    fs::rename(fs::u8path(tmp), fs::u8path(path), ec);
    if (ec) { std::error_code e2; fs::remove(fs::u8path(tmp), e2); }      // (another maker's is there and open: the same file)
    // the model's file before this one
    std::error_code ed;
    for (const auto& e : fs::directory_iterator(fs::u8path(dir), ed)) {
        const std::string n = e.path().filename().string();
        if (n.size() == name.size() + 1 + 16 + 7 && n.compare(0, name.size() + 1, name + "_") == 0 && n.compare(name.size() + 1, 16, hex) != 0 &&
            n.compare(n.size() - 7, 7, ".chunks") == 0) { std::error_code er; fs::remove(e.path(), er); }
    }
    return load_table(path, sum, blocks.size(), out);
}

bool Store::read(int chunk, int tier, Arrays& out) const {
    out = Arrays{};
    if (path.empty() || chunk < 0 || size_t(chunk) >= chunks.size() || tier < 0 || tier >= chunks[size_t(chunk)].tiers) return false;
    const Tier& T = chunks[size_t(chunk)].tier[tier];
    std::vector<uint8_t> b(T.bytes);
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
    if (b.size() < sizeof(Record) || !f.seekg(std::streamoff(T.at)) || !f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()))) return false;
    Record r; std::memcpy(&r, b.data(), sizeof r);
    if (r.verts != T.verts || r.idx != T.idx || r.levels > uint32_t(kMeshLods) || sizeof r + size_t(r.vbytes) + r.ibytes + r.lbytes != b.size()) return false;
    const uint8_t* p = b.data() + sizeof r;
    out.verts.resize(r.verts); out.idx.resize(r.idx); out.lods.indices.resize(r.level_idx);
    if (meshopt_decodeVertexBuffer(out.verts.data(), r.verts, sizeof(Vertex), p, r.vbytes) != 0) return false;
    if (meshopt_decodeIndexBuffer(out.idx.data(), r.idx, sizeof(uint32_t), p + r.vbytes, r.ibytes) != 0) return false;
    if (r.level_idx && meshopt_decodeIndexBuffer(out.lods.indices.data(), r.level_idx, sizeof(uint32_t), p + r.vbytes + r.ibytes, r.lbytes) != 0) return false;
    out.lods.levels = int(r.levels);
    std::memcpy(out.lods.first, r.first, sizeof r.first); std::memcpy(out.lods.count, r.count, sizeof r.count); std::memcpy(out.lods.error, r.error, sizeof r.error);
    // (a damaged file must not send the card beyond its buffers)
    uint32_t top = 0;
    for (uint32_t i : out.idx) top = std::max(top, i);
    for (uint32_t i : out.lods.indices) top = std::max(top, i);
    for (int k = 0; k < out.lods.levels; ++k) if (uint64_t(r.first[k]) + r.count[k] > r.level_idx) return false;
    return top < r.verts;
}

int wanted(const Chunk& c, int have, int at_fetch, int at_drop) {
    const auto coarsest = [&](int level) { int t = 0; for (int k = 1; k < c.tiers; ++k) if (c.tier[k].first <= level) t = k; return t; };
    const int need = coarsest(at_fetch);
    if (have < 0 || need < have) return need;           // finer (or the first)
    return std::max(have, coarsest(at_drop));           // coarser only when that is clearly enough
}

}  // namespace vibe::chunks
