#pragma once
// Local frame shared by the projected impact, the GPU store and the FX fallback.
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::bullet_mark {

// Same order as impact_sparks::Mat, followed by surface variants. See bullet_mark.glsl.
enum Surface : uint8_t { Soil, Stone, Metal, Wood, Glass, Plastic, Asphalt, Sand, Paint, Blast };

constexpr int kLook = 32; // first impact look in decal_looks.glsl
struct Frame {
    glm::vec3 pos{}, x{}, y{}, z{};    // half axes in metres, y points out
    float seed = 0;
    Surface surface = Stone;

    int look() const { return surface == Blast ? 8 : kLook + surface; }
    Frame transformed(const glm::mat4& m) const {
        return {glm::vec3(m * glm::vec4(pos, 1)), glm::mat3(m)*x, glm::mat3(m)*y, glm::mat3(m)*z, seed, surface};
    }
};

inline Frame make(glm::vec3 p, glm::vec3 normal, glm::vec3 incoming, Surface surface, float scale, float seed) {
    const glm::vec3 n = glm::dot(normal, normal) > 1e-8f ? glm::normalize(normal) : glm::vec3(0,1,0);
    const glm::vec3 d = glm::dot(incoming, incoming) > 1e-8f ? glm::normalize(incoming) : -n;
    const glm::vec3 tangent = d - n*glm::dot(d,n);
    const float skew = glm::clamp(glm::dot(tangent,tangent), 0.f, 1.f);
    const glm::vec3 x = skew > .001f ? glm::normalize(tangent) :
        glm::normalize(glm::cross(std::abs(n.y) < .95f ? glm::vec3(0,1,0) : glm::vec3(1,0,0), n));
    const bool soft = surface == Soil || surface == Sand;
    const bool sheet = surface == Metal || surface == Paint || surface == Plastic;
    const float radius = (soft ? .155f : sheet ? .069f : .115f) * (.89f + .22f*seed) * scale;
    const float depth = soft ? .16f : surface == Paint ? .047f : sheet ? .052f : .095f;
    // A grazing shot tears further in its direction of travel. Cap it near tangency.
    return {p, x * (radius * (1.f + .9f*skew*skew)), n*depth, glm::cross(n,x)*radius, seed, surface};
}

// A panel trace is a finite segment. The winding of a mirrored door may be reversed.
inline bool triangle(glm::vec3 origin, glm::vec3 step, glm::vec3 a, glm::vec3 b, glm::vec3 c,
                     float& closest, glm::vec3& normal) {
    const glm::vec3 ab = b-a, ac = c-a, p = glm::cross(step,ac);
    const float det = glm::dot(ab,p);
    if (std::abs(det) < 1e-9f) return false;
    const glm::vec3 s = origin-a;
    const float u = glm::dot(s,p)/det;
    if (u < 0.f || u > 1.f) return false;
    const glm::vec3 q = glm::cross(s,ab);
    const float v = glm::dot(step,q)/det;
    if (v < 0.f || u+v > 1.f) return false;
    const float t = glm::dot(ac,q)/det;
    if (!(t > 0.f && t <= 1.f && t < closest)) return false;
    closest = t;
    normal = glm::normalize(glm::cross(ab,ac)) * (det < 0.f ? -1.f : 1.f);
    return true;
}
} // namespace vibe::bullet_mark
