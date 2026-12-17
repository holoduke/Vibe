#include "engine/seg_pack.h"
#include "engine/release_data.h"

#include <meshoptimizer.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <memory>
#include <mutex>

namespace vibe::segpack {

namespace {
constexpr char kMagic[4] = { 'V', 'P', 'K', '1' };
void put(std::vector<uint8_t>& o, const void* p, size_t n) { const uint8_t* b = static_cast<const uint8_t*>(p); o.insert(o.end(), b, b + n); }
void put32(std::vector<uint8_t>& o, uint32_t x) { put(o, &x, 4); }
uint32_t rd32(const std::vector<uint8_t>& r, size_t at) { uint32_t x; std::memcpy(&x, r.data() + at, 4); return x; }
}  // namespace

bool pack(const std::vector<uint8_t>& raw, const std::vector<Segment>& segs, std::vector<uint8_t>& out) {
    out.clear();
    put(out, kMagic, 4);
    const uint64_t rs = raw.size();
    put(out, &rs, 8);
    put32(out, uint32_t(segs.size()));
    size_t at = 0;
    for (const Segment& s : segs) {
        if (s.offset != at || s.offset + s.bytes > raw.size()) return false;
        const uint8_t* src = raw.data() + s.offset;
        std::vector<uint8_t> enc;
        uint32_t count = 0;
        if (s.kind == Kind::Vertex) {
            if (s.stride == 0 || s.stride % 4 != 0 || s.stride > 256 || s.bytes % s.stride != 0) return false;
            count = uint32_t(s.bytes / s.stride);
            enc.resize(meshopt_encodeVertexBufferBound(count, s.stride));
            enc.resize(meshopt_encodeVertexBuffer(enc.data(), enc.size(), src, count, s.stride));
        } else if (s.kind == Kind::Index) {
            if (s.bytes % 4 != 0) return false;
            count = uint32_t(s.bytes / 4);
            std::vector<uint32_t> idx(count);
            std::memcpy(idx.data(), src, s.bytes);
            uint32_t mx = 0;
            for (uint32_t i : idx) mx = i > mx ? i : mx;
            enc.resize(meshopt_encodeIndexSequenceBound(count, size_t(mx) + 1));
            enc.resize(meshopt_encodeIndexSequence(enc.data(), enc.size(), idx.data(), count));
        } else {
            count = uint32_t(s.bytes);
            enc.assign(src, src + s.bytes);
        }
        if (count && enc.empty()) return false;
        const uint8_t k[4] = { uint8_t(s.kind), 0, 0, 0 };
        put(out, k, 4);
        put32(out, count);
        put32(out, s.stride);
        put32(out, uint32_t(enc.size()));
        put(out, enc.data(), enc.size());
        at += s.bytes;
    }
    return at == raw.size();
}

bool unpack(const uint8_t* data, size_t size, std::vector<uint8_t>& raw) {
    raw.clear();
    if (size < 16 || std::memcmp(data, kMagic, 4) != 0) return false;
    uint64_t rs = 0; uint32_t ns = 0;
    std::memcpy(&rs, data + 4, 8);
    std::memcpy(&ns, data + 12, 4);
    if (rs > (uint64_t(1) << 32)) return false;
    raw.reserve(size_t(rs));
    size_t at = 16;
    for (uint32_t i = 0; i < ns; ++i) {
        if (at + 16 > size) return false;
        uint32_t count, stride, eb;
        const Kind kind = Kind(data[at]);
        std::memcpy(&count, data + at + 4, 4);
        std::memcpy(&stride, data + at + 8, 4);
        std::memcpy(&eb, data + at + 12, 4);
        at += 16;
        if (at + eb > size) return false;
        const size_t base = raw.size();
        if (kind == Kind::Vertex) {
            if (stride == 0 || stride % 4 != 0 || stride > 256 || base + size_t(count) * stride > rs) return false;
            raw.resize(base + size_t(count) * stride);
            if (count && meshopt_decodeVertexBuffer(raw.data() + base, count, stride, data + at, eb) != 0) return false;
        } else if (kind == Kind::Index) {
            if (base + size_t(count) * 4 > rs) return false;
            raw.resize(base + size_t(count) * 4);
            if (count && meshopt_decodeIndexSequence(raw.data() + base, count, 4, data + at, eb) != 0) return false;
        } else if (kind == Kind::Raw) {
            if (eb != count || base + count > rs) return false;
            raw.insert(raw.end(), data + at, data + at + eb);
        } else {
            return false;
        }
        at += eb;
    }
    return raw.size() == rs && at == size;
}

std::string packed_path(const std::string& file) { return file + ".vpk"; }

bool read_whole(const std::string& path, std::vector<uint8_t>& out) {
    out.clear();
    FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    bool ok = _fseeki64(fp, 0, SEEK_END) == 0;
    const long long n = ok ? _ftelli64(fp) : -1;
    ok = ok && n >= 0 && n < (1ll << 32) && _fseeki64(fp, 0, SEEK_SET) == 0;
    if (ok) { out.resize(size_t(n)); ok = n == 0 || std::fread(out.data(), 1, out.size(), fp) == out.size(); }
    std::fclose(fp);
    if (!ok) out.clear();
    return ok;
}

namespace {
struct SkinRecord {
    uint64_t offset{};
    uint32_t size{}, raw{}, crc{};
    std::vector<uint8_t> rig;
};
struct CastIndex {
    std::string path;
    std::unordered_map<std::string, SkinRecord> records;
    explicit CastIndex(std::string file) : path(std::move(file)) {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in) return;
        const auto length = in.tellg();
        if (length < 20) return;
        in.seekg(0);
        char magic[4];
        uint32_t count, crc;
        uint64_t offset;
        if (!in.read(magic,4) || std::memcmp(magic,"VSI1",4) ||
            !in.read(reinterpret_cast<char*>(&count),4) || !in.read(reinterpret_cast<char*>(&offset),8) ||
            !in.read(reinterpret_cast<char*>(&crc),4) || count > 8192 || offset < 20 ||
            offset >= uint64_t(length) || uint64_t(length)-offset > (32u<<20)) return;
        std::vector<uint8_t> rows(uint64_t(length)-offset);
        in.seekg(offset);
        if (!in.read(reinterpret_cast<char*>(rows.data()),rows.size()) ||
            release_data::checksum(rows.data(), rows.size()) != crc) return;
        decltype(records) checked;
        size_t pos = 0;
        uint64_t next = 20;
        for (uint32_t i = 0; i < count; ++i) {
            if (rows.size()-pos < 24) return;
            uint16_t name, head;
            SkinRecord r;
            auto take = [&](auto& value) {
                std::memcpy(&value, rows.data()+pos, sizeof(value));
                pos += sizeof(value);
            };
            take(name); take(head); take(r.offset); take(r.size); take(r.raw); take(r.crc);
            if (!name || name > 255 || head < 16 || head > 15316 || rows.size()-pos < size_t(name)+head ||
                r.offset != next || r.size > offset-next || r.size > (128u<<20) || !r.size || r.raw > (128u<<20) || r.raw < 48) return;
            next += r.size;
            std::string key(reinterpret_cast<const char*>(rows.data()+pos),name);
            pos += name;
            r.rig.assign(rows.begin()+pos, rows.begin()+pos+head);
            pos += head;
            if (std::memcmp(r.rig.data(),"QCH1",4) || rd32(r.rig,4) > 255 ||
                16+60*rd32(r.rig,4) != head || !checked.emplace(key,std::move(r)).second) return;
        }
        if (pos == rows.size() && next == offset) records.swap(checked);
    }
};
const SkinRecord* lookup(const std::string& path, const CastIndex** owner = nullptr) {
    if (!path.ends_with(".qchar")) return nullptr;
    auto split = path.find_last_of("/\\");
    const auto name = path.substr(split+1);
    if (!name.starts_with("mh_") && !name.starts_with("people_")) return nullptr;
    const auto file = path.substr(0,split+1)+"cast.vsi";
    static std::mutex lock;
    static std::unordered_map<std::string,std::unique_ptr<CastIndex>> indices;
    std::lock_guard guard(lock);
    auto& idx = indices[file];
    if (!idx) idx = std::make_unique<CastIndex>(file);
    if (owner) *owner = idx.get();
    auto it = idx->records.find(name);
    return it == idx->records.end() ? nullptr : &it->second;
}
} // namespace

bool skin_prefix(const std::string& path, std::vector<uint8_t>& out) {
    if (const auto* record = lookup(path)) { out = record->rig; return true; }
    std::ifstream in(path,std::ios::binary | std::ios::ate);
    if (!in) return false;
    const auto length = in.tellg();
    in.seekg(0);
    out.resize(16);
    if (!in.read(reinterpret_cast<char*>(out.data()),16) || std::memcmp(out.data(),"QCH1",4)) return false;
    const auto n = rd32(out,4);
    if (!n || n > 255 || length < 16) return false;
    out.resize(16+60*n);
    if (out.size()+40ull*rd32(out,8)+4ull*rd32(out,12) > uint64_t(length)) return false;
    return bool(in.read(reinterpret_cast<char*>(out.data()+16),out.size()-16));
}

bool read_file_or_packed(const std::string& path, std::vector<uint8_t>& out) {
    const CastIndex* owner = nullptr;
    if (const auto* record = lookup(path,&owner)) {
        // Each worker seeks independently. Retain two handles across reads.
        static thread_local std::unordered_map<std::string,std::ifstream> handles;
        auto& f = handles[owner->path];
        if (!f.is_open()) f.open(owner->path, std::ios::binary);
        f.clear(); f.seekg(record->offset);
        std::vector<uint8_t> data(record->size), pk(record->raw);
        return f.read(reinterpret_cast<char*>(data.data()), data.size()) &&
               release_data::inflate(data.data(), data.size(), pk.data(), pk.size()) &&
               release_data::checksum(pk.data(), pk.size()) == record->crc &&
               unpack(pk.data(), pk.size(), out) && out.size() >= record->rig.size() &&
               std::memcmp(out.data(), record->rig.data(), record->rig.size()) == 0;
    }
    if (read_whole(path, out)) {
        if (release_data::expand(path, out)) return true;
        out.clear();
        return false;
    }
    std::vector<uint8_t> pk;
    return read_whole(packed_path(path), pk) && release_data::expand(packed_path(path), pk) && unpack(pk.data(), pk.size(), out);
}

bool file_or_packed_exists(const std::string& path) {
    std::error_code ec;
    return lookup(path) || std::filesystem::exists(path, ec) || std::filesystem::exists(packed_path(path), ec);
}

bool split_qchar(const std::vector<uint8_t>& raw, std::vector<Segment>& segs) {
    segs.clear();
    if (raw.size() < 16 || std::memcmp(raw.data(), "QCH1", 4) != 0) return false;
    const size_t nb = rd32(raw, 4), nv = rd32(raw, 8), ni = rd32(raw, 12);
    const size_t head = 16 + nb * 60, vb = nv * 40, ib = ni * 4;
    if (nb > 255 || head + vb + ib > raw.size()) return false;
    segs.push_back({ Kind::Raw, 0, head, 0 });
    segs.push_back({ Kind::Vertex, head, vb, 40 });
    segs.push_back({ Kind::Index, head + vb, ib, 0 });
    if (raw.size() > head + vb + ib) segs.push_back({ Kind::Raw, head + vb + ib, raw.size() - (head + vb + ib), 0 });
    return true;
}

bool split_rockf(const std::vector<uint8_t>& raw, std::vector<Segment>& segs) {
    segs.clear();
    if (raw.size() < 8 || std::memcmp(raw.data(), "RKF2", 4) != 0) return false;
    const uint32_t count = rd32(raw, 4);
    if (count >= 64) return false;
    size_t at = 8, raw_from = 0;
    auto flush_raw = [&](size_t to) { if (to > raw_from) segs.push_back({ Kind::Raw, raw_from, to - raw_from, 0 }); };
    for (uint32_t p = 0; p < count; ++p) {
        if (at + 28 > raw.size()) return false;
        const uint32_t levels = rd32(raw, at + 24);
        at += 28;
        if (levels > 16) return false;
        for (uint32_t l = 0; l < levels; ++l) {
            if (at + 32 > raw.size()) return false;
            const size_t nv = rd32(raw, at), ni = rd32(raw, at + 4);
            at += 32;                                      // (nv, ni, the bounds' six floats)
            if (at + nv * 32 + ni * 4 > raw.size()) return false;
            flush_raw(at);
            segs.push_back({ Kind::Vertex, at, nv * 32, 32 });
            segs.push_back({ Kind::Index, at + nv * 32, ni * 4, 0 });
            at += nv * 32 + ni * 4;
            raw_from = at;
        }
        if (at + 28 > raw.size()) return false;
        const size_t cells = size_t(rd32(raw, at + 16)) * rd32(raw, at + 20) * rd32(raw, at + 24);
        at += 28 + cells;                                  // (the grid: origin, cell, counts, the solid bytes)
        if (at > raw.size()) return false;
    }
    flush_raw(raw.size());
    return true;
}

}  // namespace vibe::segpack
