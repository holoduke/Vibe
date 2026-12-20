#include "engine/net/handoff.h"
#include "game/live_archive.h"
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>
#include <algorithm>
#include <string>

namespace vibe::net {
namespace {
using Bytes=Handoff::Bytes;
void put(Bytes& v,uint32_t x) {
    auto offset=v.size();v.resize(offset+4);
    std::memcpy(v.data()+offset,&x,4);
}
uint32_t key(const uint8_t* p) {
    uint64_t k;
    std::memcpy(&k,p,8);
    return uint32_t((k*11400714819323198485ull)>>46);
}
}
// Traffic paths dominate the state. They rarely change and can shift in
// the archive when an earlier driver changes route. Find runs by content.
Bytes Handoff::encode(const Bytes& data,const Bytes& previous) {
    if(data.empty() || data.size()>limit) return {};
    Bytes patch;
    constexpr size_t run=64;
    std::vector<uint32_t> index;
    if(previous.size()>=run) {
        index.resize(1<<18);
        for(size_t i=0;i+run<=previous.size();i+=run)
            index[key(previous.data()+i)]=uint32_t(i+1);
    }
    auto literal=[&](size_t a,size_t b) {
        if(b>a) {
            put(patch,uint32_t(b-a));
            patch.insert(patch.end(),data.begin()+a,data.begin()+b);
        }
    };
    size_t start=0;
    for(size_t i=0;!index.empty() && i+run<=data.size();) {
        auto slot=index[key(data.data()+i)];
        if(!slot || std::memcmp(data.data()+i,previous.data()+slot-1,run)) {++i;continue;}
        size_t from=slot-1, len=run;
        while(i+len+run<=data.size() && from+len+run<=previous.size() &&
              !std::memcmp(data.data()+i+len,previous.data()+from+len,run)) len+=run;
        literal(start,i);
        put(patch,uint32_t(len)|0x80000000u); put(patch,uint32_t(from));
        start=i+=len;
    }
    literal(start,data.size());
    if(patch.size()+12>=limit) return {};
    Bytes out;
    put(out,uint32_t(data.size()));put(out,uint32_t(patch.size()));
    put(out,live::hash({reinterpret_cast<const char*>(data.data()),data.size()}));
    out.resize(12+mz_compressBound(uint32_t(patch.size())));
    mz_ulong n=mz_ulong(out.size()-12);
    if(mz_compress2(out.data()+12,&n,patch.data(),mz_ulong(patch.size()),1)!=MZ_OK || n+12>limit) return {};
    out.resize(12+n);
    return out;
}
Bytes Handoff::decode(const Bytes& data,const Bytes& previous) {
    try {
        live::Reader header({reinterpret_cast<const char*>(data.data()),data.size()});
        uint32_t size=0,length=0,hash=0;
        header(size,length,hash);
        live::check(size && size<=limit && length && length<=limit);
        std::string patch(length,'\0');
        mz_ulong n=length;
        if(mz_uncompress(reinterpret_cast<uint8_t*>(patch.data()),&n,data.data()+12,mz_ulong(data.size()-12))!=MZ_OK || n!=length) return {};
        live::Reader reader(patch);
        Bytes out;
        out.reserve(size);
        while(!reader.input.empty()) {
            uint32_t cmd=0;
            reader(cmd);
            const size_t count=cmd&0x7fffffffu;
            live::check(count && count<=size-out.size());
            if(cmd>>31) {
                uint32_t off=0;reader(off);
                live::check(off<=previous.size() && count<=previous.size()-off);
                out.insert(out.end(),previous.begin()+off,previous.begin()+off+count);
            } else {
                live::check(count<=reader.input.size());
                out.insert(out.end(),reader.input.begin(),reader.input.begin()+count);
                reader.input.remove_prefix(count);
            }
        }
        live::check(out.size()==size && hash==live::hash({reinterpret_cast<const char*>(out.data()),out.size()}));
        return out;
    } catch(const std::exception&) {return {};}
}
}
