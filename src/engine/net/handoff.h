#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include <future>
#include <chrono>
#include <utility>

namespace vibe::net {
// Ordered reliable pages, each smaller than the existing join limit. Keep the
// last complete image if the host goes away partway through the next one.
struct Handoff {
    struct Header { uint32_t generation, offset, total; };
    static constexpr size_t limit=32*1024*1024, page=8000;
    using Bytes=std::vector<uint8_t>;
    static Bytes encode(const Bytes& data,const Bytes& previous);
    static Bytes decode(const Bytes& data,const Bytes& previous);
    uint32_t generation=0, expected=0;
    double received=-1.e9;
    std::vector<uint8_t> staging, complete;
    // Each delta depends on the preceding complete image. Wait only when
    // promotion or another complete delta actually needs the result.
    std::future<std::pair<Bytes,bool>> decoding;
    double pending_time=0;
    bool finish(bool wait) {
        if(!decoding.valid()) return true;
        if(!wait && decoding.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return true;
        auto [bytes,ok]=decoding.get();
        complete=std::move(bytes);
        if(ok) received=pending_time;
        return ok;
    }
    bool append(const uint8_t* src,size_t len,double now,bool background=false) {
        if(len<=sizeof(Header) || len>sizeof(Header)+page) return false;
        Header h;
        std::memcpy(&h,src,sizeof(h));
        len-=sizeof(h);
        if(!h.generation || h.total>limit || h.offset>=h.total || len>h.total-h.offset) return false;
        if(!h.offset) {generation=h.generation;expected=h.total;staging.clear();}
        if(generation!=h.generation || expected!=h.total || staging.size()!=h.offset) return false;
        staging.insert(staging.end(),src+sizeof(h),src+sizeof(h)+len);
        if(staging.size()==expected) {
            generation=0;
            finish(true);
            if(background) {
                pending_time=now;
                decoding=std::async(std::launch::async,[patch=std::move(staging),base=std::move(complete)]() mutable {
                    auto next=decode(patch,base);
                    const bool ok=!next.empty();
                    return std::make_pair(ok?std::move(next):std::move(base),ok);
                });
            } else {
                auto next=decode(staging,complete);
                staging.clear();
                if(next.empty()) return false;
                complete.swap(next); received=now;
            }
        }
        return true;
    }
};
}
