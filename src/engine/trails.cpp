// trails.cpp - home's walking trails: the file, read once (engine/trails.h).
#include "engine/trails.h"
#include "engine/camps.h"
#include "engine/log.h"
#include "engine/resource.h"

#include <cstdlib>

namespace vibe::trails {
namespace { std::vector<uint32_t> g_words; }

const Net& home() {
    static const Net net = [] {
        Net n;
        if (std::getenv("VIBE_NO_TRAILS") || res::no_level()) return n;      // VIBE_NO_TRAILS=1: no walking trails
        const res::Blob b = res::read(kFile);
        if (!n.load(b.bytes)) log::warnf("[trails] %s: %s - no walking trails", kFile, b.bytes.empty() ? "not found" : "not a trail network");
        if (!n.w.empty()) {
            g_words = std::move(n.w);
            n.w.assign(g_words.begin(), g_words.begin() + g_words[10]);
        }
        return n;
    }();
    return net;
}

const std::vector<Over>& home_overs() {
    static const std::vector<Over> all = home().w.empty() ? std::vector<Over>{} : overs(std::string(res::read("assets/world/home.trailthings").text()));
    return all;
}

std::vector<uint32_t> take_words() {
    home();
    return std::exchange(g_words, {});
}
}  // namespace vibe::trails

namespace vibe::camps {
const std::vector<Camp>& home() {
    static const std::vector<Camp> all = trails::home().w.empty() ? std::vector<Camp>{} : read(std::string(res::read("assets/world/home.trailthings").text()));
    return all;
}
}  // namespace vibe::camps
