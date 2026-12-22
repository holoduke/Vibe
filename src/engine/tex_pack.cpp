#include "engine/tex_pack.h"

#include <algorithm>
#include "engine/release_data.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace vibe::texpack {

size_t mip_bytes(uint32_t w, uint32_t h, uint32_t level, uint32_t format) {
    uint32_t mw = w >> level, mh = h >> level;
    if (mw < 1) mw = 1;
    if (mh < 1) mh = 1;
    if (format == kFormatR8 || format == kFormatGreyAlpha)
        return (size_t(mw)*mh*(format == kFormatR8 ? 1 : 2) + 3) & ~size_t(3);
    if (format == kFormatRGBA8) return size_t(mw) * size_t(mh) * 4;
    if (format == kFormatBC1 || format == kFormatBC4) return size_t((mw + 3) / 4) * size_t((mh + 3) / 4) * 8;
    return size_t((mw + 3) / 4) * size_t((mh + 3) / 4) * 16;
}

size_t mip_offset(uint32_t w, uint32_t h, uint32_t level, uint32_t format) {
    size_t o = 0;
    for (uint32_t m = 0; m < level; ++m) o += mip_bytes(w, h, m, format);
    return o;
}

uint32_t full_mip_count(uint32_t w, uint32_t h) {
    uint32_t m = 1, d = w > h ? w : h;
    while (d > 1) { d >>= 1; ++m; }
    return m;
}

static bool header_ok(const Header& h) {
    return (std::memcmp(h.magic, "VTX1", 4) == 0 || std::memcmp(h.magic, "VTX2", 4) == 0) &&
           h.format >= kFormatBC7 && h.format <= kFormatGreyAlpha &&
           (h.format <= kFormatBC5 || !(h.flags & kFlagSrgbMips)) && h.width >= 1 && h.height >= 1 &&
           h.width <= 16384 && h.height <= 16384 && h.mips >= 1 && h.mips <= full_mip_count(h.width, h.height);
}

uint32_t grey_format(const uint8_t* src, size_t count) {
    if (!src || !count) return kFormatRGBA8;
    bool opaque = true;
    for (size_t i=0; i<count; ++i, src+=4) {
        if (src[0]!=src[1] || src[0]!=src[2]) return kFormatRGBA8;
        opaque &= src[3]==255;
    }
    return opaque ? kFormatR8 : kFormatGreyAlpha;
}

bool compact_channels(Image& img) {
    if (img.format != kFormatRGBA8 || (img.flags & kFlagSrgbMips) || img.data.empty() ||
        !img.mips || img.mips > full_mip_count(img.width, img.height) ||
        img.data.size() != mip_offset(img.width,img.height,img.mips,img.format)) return false;
    const auto& src = img.data;
    const auto format = grey_format(src.data(),src.size()/4);
    if (format==kFormatRGBA8) return false;
    const bool opaque = format==kFormatR8;
    std::vector<uint8_t> dst(mip_offset(img.width,img.height,img.mips,format));
    size_t i=0, j=0;
    for (uint32_t m=0; m<img.mips; ++m) {
        const size_t end = i + mip_bytes(img.width,img.height,m,img.format);
        for (; i<end; i+=4) {
            dst[j++] = src[i];
            if (!opaque) dst[j++] = src[i+3];
        }
        j = (j+3) & ~size_t(3);
    }
    img.data.swap(dst);
    img.format = format;
    return true;
}

bool read_tail(FILE* fp, const Header& h, uint32_t first, void* dst, size_t bytes) {
    if (!fp || !dst || !header_ok(h) || first>=h.mips) return false;
    const size_t at = mip_offset(h.width,h.height,first,h.format);
    if (bytes != mip_offset(h.width,h.height,h.mips,h.format)-at) return false;
    if (h.magic[3]=='1')
        return _fseeki64(fp, static_cast<long long>(sizeof(h)+at), SEEK_SET)==0 &&
               std::fread(dst,1,bytes,fp)==bytes;
    // VTX2 uses independent pages so a distant surface never inflates finer mips.
    constexpr size_t page = 262144;
    struct Tile { uint32_t length, crc; };
    size_t count = 0, skip = 0;
    for (uint32_t m=0; m<h.mips; ++m) {
        count += (mip_bytes(h.width,h.height,m,h.format)+page-1)/page;
        if (m<first) skip=count;
    }
    std::vector<Tile> table(count);
    if (std::fread(table.data(),sizeof(Tile),count,fp)!=count) return false;
    size_t offset = sizeof(h)+count*sizeof(Tile);
    for (size_t i=0; i<skip; ++i) {
        if (!table[i].length || table[i].length>page) return false;
        offset += table[i].length;
    }
    if (_fseeki64(fp,static_cast<long long>(offset),SEEK_SET)!=0) return false;
    auto* out = static_cast<uint8_t*>(dst);
    // A mapped upload allocation may be write-combined. Decode and verify in
    // normal CPU memory so inflate back-references never read from the GPU bus.
    std::vector<uint8_t> tmp, decoded(std::min(page, bytes));
    for (uint32_t m=first; m<h.mips; ++m) {
        size_t left = mip_bytes(h.width,h.height,m,h.format);
        while (left) {
            const size_t n = std::min(left,page);
            const auto t = table[skip++];
            if (!t.length || t.length>n) return false;
            if (t.length==n) {
                if (std::fread(decoded.data(),1,n,fp)!=n) return false;
            } else {
                tmp.resize(t.length);
                if (std::fread(tmp.data(),1,t.length,fp)!=t.length ||
                    !release_data::inflate(tmp.data(),t.length,decoded.data(),n)) return false;
            }
            if (release_data::checksum(decoded.data(),n)!=t.crc) return false;
            std::memcpy(out,decoded.data(),n);
            out += n;
            left -= n;
        }
    }
    return std::fgetc(fp)==EOF && !std::ferror(fp);
}

bool write(const std::string& path, const Image& img) {
    if (img.mips < 1 || img.data.size() != mip_offset(img.width, img.height, img.mips, img.format)) return false;
    Header h{};
    std::memcpy(h.magic, "VTX1", 4);
    h.width = img.width; h.height = img.height; h.mips = img.mips; h.format = img.format; h.flags = img.flags;
    h.src_size = img.src_size; h.src_time = img.src_time; h.cook = img.cook;
    if (!header_ok(h)) return false;
    // (written whole under another name, then renamed: a tool stopped mid-write leaves no half file)
    const std::string tmp = path + ".tmp";
    FILE* fp = std::fopen(tmp.c_str(), "wb");
    if (!fp) return false;
    bool ok = std::fwrite(&h, sizeof(h), 1, fp) == 1 && std::fwrite(img.data.data(), 1, img.data.size(), fp) == img.data.size();
    ok = (std::fclose(fp) == 0) && ok;
    std::error_code ec;
    if (ok) { std::filesystem::remove(path, ec); std::filesystem::rename(tmp, path, ec); ok = !ec; }
    else std::filesystem::remove(tmp, ec);
    return ok;
}

bool read_header(const std::string& path, Header& out) {
    FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    const bool ok = std::fread(&out, sizeof(out), 1, fp) == 1 && header_ok(out);
    std::fclose(fp);
    return ok;
}

uint32_t first_mip(const Header& h, uint32_t max_dim) {
    uint32_t skip = 0;
    if (max_dim)
        while (skip + 1 < h.mips && (std::max(h.width, h.height) >> skip) > max_dim) ++skip;
    return skip;
}

bool read(const std::string& path, Image& out, uint32_t max_dim) {
    FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    Header h{};
    bool ok = std::fread(&h, sizeof(h), 1, fp) == 1 && header_ok(h);
    if (ok) {
        const uint32_t skip = first_mip(h, max_dim);
        const size_t at = mip_offset(h.width, h.height, skip, h.format);
        const size_t total = mip_offset(h.width, h.height, h.mips, h.format);
        out.width = std::max(1u, h.width >> skip);
        out.height = std::max(1u, h.height >> skip);
        out.mips = h.mips - skip;
        out.format = h.format; out.flags = h.flags; out.src_size = h.src_size; out.src_time = h.src_time; out.cook = h.cook;
        out.data.resize(total - at);
        ok = mip_offset(out.width, out.height, out.mips, out.format) == out.data.size() &&
             read_tail(fp,h,skip,out.data.data(),out.data.size());
    }
    std::fclose(fp);
    if (!ok) out = Image{};
    return ok;
}

std::string packed_path(const std::string& source) { return source + ".vtex"; }

bool source_key(const std::string& source, uint64_t& size, int64_t& time) {
    std::error_code ec;
    const auto sz = std::filesystem::file_size(source, ec);
    if (ec) return false;
    const auto tm = std::filesystem::last_write_time(source, ec);
    if (ec) return false;
    size = uint64_t(sz);
    time = int64_t(tm.time_since_epoch().count());
    return true;
}

std::string usable_packed(const std::string& source, Header* selected) {
    static const bool off = std::getenv("VIBE_NO_VTEX") != nullptr;
    if (off) return {};
    const std::string p = packed_path(source);
    Header h{};
    if (!read_header(p, h)) return {};
    uint64_t size = 0; int64_t time = 0;
    if (source_key(source, size, time) &&
        (h.src_size != size || h.src_time != time || h.cook < kCookVersion)) return {};
    if (selected) *selected = h;
    return p;  // A release can contain just the packed file.
}

void promote_next(const std::string& source) {
    const std::string p = packed_path(source), n = packed_path(source + ".next");
    std::error_code ec;
    if (!std::filesystem::exists(n, ec)) return;
    Header h{};
    uint64_t size = 0; int64_t time = 0;
    // (made from another version of the source, or not whole: away with it)
    if (!read_header(n, h) || !source_key(source, size, time) || h.src_size != size || h.src_time != time) { std::filesystem::remove(n, ec); return; }
    std::filesystem::remove(p, ec);
    std::filesystem::rename(n, p, ec);
}

std::string stale_packed(const std::string& source, Header* selected) {
    static const bool off = std::getenv("VIBE_NO_VTEX") != nullptr;
    if (off) return {};
    const std::string p = packed_path(source);
    Header h{};
    uint64_t size = 0; int64_t time = 0;
    if (!read_header(p, h) || !source_key(source, size, time)) return {};
    if (h.src_size != size || h.src_time != time || h.cook >= kCookVersion) return {};
    if (selected) *selected = h;
    return p;
}

bool source_or_packed_exists(const std::string& source) {
    std::error_code ec;
    return std::filesystem::exists(source, ec) || std::filesystem::exists(packed_path(source), ec);
}

}  // namespace vibe::texpack
