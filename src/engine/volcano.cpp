#include "engine/volcano.h"
#include "engine/resource.h"
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace vibe::volcano {
const std::vector<uint8_t>& textures() {
    // First read may come from physics or a worker. A missing field must
    // leave the original landscape intact on both sides.
    static const std::vector<uint8_t> data = [] {
        const auto src = res::read("asset:world/bruna.vgeo");
        std::vector<uint8_t> dst;
        if (src.ok) {
            dst.resize(field_bytes + tile * tile * 4);
            if (tinfl_decompress_mem_to_mem(dst.data(), dst.size(), src.bytes.data(), src.bytes.size(), 0) != dst.size())
                return std::vector<uint8_t>{};
        }
        return dst;
    }();
    return data;
}

const std::vector<glm::vec3>& route() {
    static const std::vector<glm::vec3> pass = [] {
        std::vector<glm::vec3> points;
        const auto src = res::read("asset:world/bruna.route");
        if (!src.ok || textures().empty()) return points;
        std::istringstream input{std::string(src.text())};
        glm::vec3 p;
        while (input >> p.x >> p.y >> p.z) points.push_back(p);
        return points;
    }();
    return pass;
}

Sample lookup(float px, float pz) {
    const float u = (px - left) / spacing, v = (pz - top) / spacing;
    if (!(u >= 0 && v >= 0 && u < side-1 && v < side-1)) return {};
    const auto& pixels = textures();
    if (pixels.empty()) return {};
    const int i = int(u), j = int(v);
    const auto* p = pixels.data() + 4*(j*side+i);
    const float a = u-i, b = v-j;
    auto read = [](const uint8_t* t) {
        return Sample{(256*t[0]+t[1])/32.f, t[2]/8.f, t[3]/255.f};
    };
    auto mix = [](Sample l, Sample r, float k) {
        return Sample{l.height + (r.height-l.height)*k, l.road + (r.road-l.road)*k,
                      l.weight + (r.weight-l.weight)*k};
    };
    Sample s = mix(mix(read(p), read(p+4), a), mix(read(p+side*4), read(p+side*4+4), a), b);
    if (s.road >= 31.8f) s.road = 1000000;
    return s;
}
} // namespace vibe::volcano
