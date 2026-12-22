#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// The live world is optional. Only named fields cross the save boundary.
// Do not persist pointers, render handles, Jolt IDs, padding or jobs.
namespace vibe::live {
inline constexpr uint32_t limit=32u*1024*1024;
inline void check(bool valid,std::source_location where=std::source_location::current()) {
    if (!valid) throw std::runtime_error(std::string(where.file_name())+" line "+std::to_string(where.line()));
}
inline uint32_t hash(std::string_view data) {
    uint32_t h=2166136261u;
    for (unsigned char c:data) h=(h^c)*16777619u;
    return h;
}
template<bool Read> struct Archive {
    static constexpr bool reading=Read;
    std::string bytes;
    std::string_view input;
    explicit Archive(std::string_view s={}) : input(s) { check(s.size()<=limit); }
    template<class T> void scalar(T& v) {
        static_assert(std::is_arithmetic_v<T> && !std::is_same_v<std::remove_cv_t<T>,bool>);
        if constexpr(Read) {
            check(input.size()>=sizeof(v));
            std::memcpy(&v,input.data(),sizeof(v));
            input.remove_prefix(sizeof(v));
        } else {
            check(bytes.size()<=limit-sizeof(v));
            bytes.append(reinterpret_cast<const char*>(&v),sizeof(v));
        }
        if constexpr(std::is_floating_point_v<T>) check(std::isfinite(v) && std::abs(v)<=1.e15);
    }
    template<class T> void field(T& v) {
        using U=std::remove_cv_t<T>;
        if constexpr(std::is_same_v<U,bool>) {
            uint8_t b=v ? 1:0;
            scalar(b);
            check(b<=1);
            if constexpr(Read) v=b!=0;
        } else if constexpr(std::is_enum_v<U>) {
            auto k=static_cast<std::underlying_type_t<U>>(v);
            scalar(k);
            if constexpr(Read) v=static_cast<U>(k);
        } else if constexpr(std::is_arithmetic_v<U>) scalar(v);
        else if constexpr(std::is_array_v<U>) { for (auto& x:v) field(x); }
        else if constexpr(std::is_same_v<U,std::string>) {
            auto n=count(v.size(),limit);
            if constexpr(Read) {
                check(input.size()>=n);
                v.assign(input.data(),n);
                input.remove_prefix(n);
            } else {
                check(bytes.size()+n<=limit);
                bytes+=v;
            }
        } else {
            // GLM vectors, rotation quaternions and column-major matrices.
            for (int i=0;i<v.length();++i) field(v[i]);
        }
    }
    template<class... Ts> void operator()(Ts&... parts) { (field(parts),...); }
    uint32_t count(size_t current,size_t cap) {
        check(current<=cap);
        auto n=uint32_t(current);
        scalar(n);
        check(n<=cap);
        return n;
    }
    template<class V,class F> void list(V& v,size_t cap,F visit) {
        const auto n=count(v.size(),cap);
        if constexpr(Read) {
            check(n<=input.size());
            v.resize(n);
        }
        for (auto& item:v) visit(item);
    }
    template<class V> void list(V& v,size_t cap) { list(v,cap,[&](auto& x){field(x);}); }
    void end() const { check(input.empty()); }
};
using Writer=Archive<false>;
using Reader=Archive<true>;

inline int64_t now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
struct Elapsed {
    double seconds=0, minutes=0;
};
inline Elapsed elapsed(int64_t saved,int64_t current,bool running,float day_length) {
    if (saved<=0 || current<=saved || !running || !std::isfinite(day_length) || day_length<=.01f) return {};
    const double seconds=double(current-saved)*.001;
    // Bound a bad clock jump without ever replaying elapsed frames.
    return {std::min(seconds,31536000.),std::min(525600.,seconds*24./day_length)};
}
inline float hours(float start,double minutes) {
    return float(std::fmod(start+minutes/60.+24.,24.));
}
struct Snapshot {
    int64_t stamp=0;
    float hour=0;
    std::string traffic, cars, bodies, medic, quarry, works;
    bool valid_clock() const { return stamp>0 && hour>=0 && hour<=24; }
    template<class IO> void fields(IO& io) { io(stamp,hour,traffic,cars,bodies,medic,quarry,works); }
    std::string encode() {
        Writer w;
        fields(w);
        auto crc=hash(w.bytes);
        w(crc);
        return "VIBELIVE1"+w.bytes;
    }
    bool decode(std::string_view data) {
        if (!data.starts_with("VIBELIVE1") || data.size()<13 || data.size()>limit) return false;
        try {
            data.remove_prefix(9);
            uint32_t expected=0;
            Reader tail(data.substr(data.size()-4));
            tail(expected);
            data.remove_suffix(4);
            check(expected==hash(data));
            Reader in(data);
            Snapshot s;
            s.fields(in);
            in.end();
            check(s.valid_clock());
            *this=std::move(s);
            return true;
        } catch (...) { return false; }
    }
    bool load(const std::string& path) {
        std::ifstream in(path,std::ios::binary|std::ios::ate);
        if (!in || in.tellg()<13 || in.tellg()>limit) return false;
        std::string data(size_t(in.tellg()),'\0');
        in.seekg(0);
        return bool(in.read(data.data(),std::streamsize(data.size()))) && decode(data);
    }
    bool save(const std::string& path,bool recovered=false) {
        if (!valid_clock()) return false;
        const auto data=encode();
        check(data.size()<=limit);
        std::ofstream out(path+".tmp",std::ios::binary|std::ios::trunc);
        out.write(data.data(),std::streamsize(data.size()));
        out.close();
        if (!out) return false;
        namespace fs=std::filesystem;
        std::error_code ec;
        if (!recovered && fs::exists(path,ec)) {
            fs::copy_file(path,path+".bak.tmp",fs::copy_options::overwrite_existing,ec);
            if (ec) return false;
            fs::rename(path+".bak.tmp",path+".bak",ec);
        }
        if (ec) return false;
        fs::rename(path+".tmp",path,ec);
        return !ec;
    }
};
} // namespace vibe::live
