#pragma once

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace vibe::car_edge {

struct Sweep {
    glm::vec3 a0, b0, a1, b1;  // segment endpoints at the start and end of the microstep
};
struct Hit {
    float time = 2.f, r = 0.f, s = 0.f;
};

// Used only when the contact grid missed both cages and the swept boxes
// overlap. Each edge can rotate and shorten independently. The signed
// volume between the edges is cubic, so equal signs at the two ends of a
// step do not rule out a crossing. Split at the extrema before bisecting.
inline Hit first_crossing(const Sweep& a, const Sweep& b, float until = 1.f) {
    const glm::dvec3 e = glm::dvec3(a.b0) - glm::dvec3(a.a0);
    const glm::dvec3 f = glm::dvec3(b.b0) - glm::dvec3(b.a0);
    const glm::dvec3 d = glm::dvec3(b.a0) - glm::dvec3(a.a0);
    const glm::dvec3 de = glm::dvec3(a.b1) - glm::dvec3(a.a1) - e;
    const glm::dvec3 df = glm::dvec3(b.b1) - glm::dvec3(b.a1) - f;
    const glm::dvec3 dd = glm::dvec3(b.a1) - glm::dvec3(a.a1) - d;
    const auto g0 = glm::cross(e,f), g1 = glm::cross(de,f) + glm::cross(e,df), g2 = glm::cross(de,df);
    const double c0 = glm::dot(d,g0), c1 = glm::dot(dd,g0) + glm::dot(d,g1);
    const double c2 = glm::dot(dd,g1) + glm::dot(d,g2), c3 = glm::dot(dd,g2);
    const auto volume = [&](double t) { return ((c3*t + c2)*t + c1)*t + c0; };
    if (std::abs(c1) + std::abs(c2) + std::abs(c3) < 1.e-12) return {};

    const double end = std::min(1.f, until);
    double cut[4]{};
    int count = 1;
    const auto split = [&](double t) { if (t > 0 && t < end) cut[count++] = t; };
    const double disc = c2*c2 - 3*c3*c1;
    if (disc > 0) {
        const double q = -c2 - std::copysign(std::sqrt(disc), c2);
        if (c3 != 0) split(q / (3*c3));
        split(c1 / q);
        if (count == 3 && cut[1] > cut[2]) std::swap(cut[1],cut[2]);
    }
    cut[count++] = end;
    for (int i = 1; i < count; ++i) {
        double lo = cut[i-1], hi = cut[i];
        const double left = volume(lo), right = volume(hi);
        if (left * right > 0) continue;
        if (left == 0) hi = lo;
        else if (right == 0) lo = hi;
        else for (int j = 0; j < 24; ++j) {
            const double mid = .5*(lo+hi);
            if ((volume(mid) > 0) == (left > 0)) lo = mid;
            else hi = mid;
        }
        // An earlier root may intersect only the extensions of the
        // segments. Keep searching until both material coordinates fit.
        const double t = .5*(lo+hi);
        const auto x = e + de*t, y = f + df*t, z = d + dd*t, normal = glm::cross(x,y);
        const double den = glm::dot(normal,normal);
        if (den < 1.e-8) continue;
        const double r = glm::dot(glm::cross(z,y),normal) / den;
        const double s = glm::dot(glm::cross(z,x),normal) / den;
        if (r >= 0 && r <= 1 && s >= 0 && s <= 1) return {float(t),float(r),float(s)};
    }
    return {};
}

}  // namespace vibe::car_edge
