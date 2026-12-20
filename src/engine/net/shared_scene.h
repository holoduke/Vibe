#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace vibe::net {
// Independent of the player aircraft channel. A complete list retires
// missing flights even after a lost landing or departure update.
struct AmbientFlight {
    uint32_t id{};
    glm::vec3 pos{}, forward{}, up{};
    float speed{}, scale{}, gear{};
    int8_t phase=-1;
    uint8_t base{}, pad[2]{};
};
struct AirTraffic {
    uint32_t stamp{}, seed{}, count{};
    AmbientFlight flights[20]{};
    size_t bytes() const { return offsetof(AirTraffic,flights)+count*sizeof(AmbientFlight); }
    bool valid(size_t n) const {
        if (!seed || count>20 || bytes()!=n) return false;
        for (unsigned i=0;i<count;++i) {
            const auto& f=flights[i];
            if (!f.id || !(glm::length(f.pos)<2e6f && std::abs(f.speed)<5000 &&
                f.scale>0 && f.scale<50 && f.gear>=0 && f.gear<=1 &&
                std::abs(glm::length(f.forward)-1)<.1f && std::abs(glm::length(f.up)-1)<.1f &&
                std::abs(glm::dot(f.up,f.forward))<.2f)) return false;
        }
        return true;
    }
};
struct Moorings {
    struct Hull {
        glm::vec3 pos{}, velocity{}, spin{};
        glm::quat rotation{1,0,0,0};
        glm::vec3 rope[2][13]{};
    };
    uint32_t stamp{};
    Hull hulls[2]{};
    bool valid() const {
        for (const auto& h:hulls) {
            if (!(glm::length(h.pos)<10000 && glm::length(h.velocity)<200 &&
                glm::length(h.spin)<100 && std::abs(glm::length(h.rotation)-1)<.01f)) return false;
            for (const auto& line:h.rope) for (const auto& p:line)
                if (!(glm::length(p)<100.f)) return false;
        }
        return true;
    }
};
static_assert(std::is_trivially_copyable_v<AirTraffic> && sizeof(AirTraffic)<1200);
static_assert(std::is_trivially_copyable_v<Moorings> && sizeof(Moorings)<1200);
inline float scene_age(double now, uint32_t stamp) {
    return float(int32_t(uint32_t(now)-stamp))*.001f;
}
} // namespace vibe::net
