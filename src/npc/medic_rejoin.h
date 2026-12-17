#pragma once
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>
#include <glm/glm.hpp>

namespace vibe::npc::medic_route {

// The manoeuvre planner drives the vehicle independently while the road
// cursor stands still. Rejoin locally, including when a detour was blocked
// or reversed. A later pass of the same road is never a shortcut.
inline std::vector<glm::vec3> resume(std::span<const glm::vec3> points, std::span<const float> distances,
                                     float cursor, glm::vec3 position, glm::vec2 heading) {
    if (points.size() < 2 || distances.size() != points.size()) return {position};
    const auto first = std::lower_bound(distances.begin(), distances.end(), cursor - 10.f);
    float best = 1.e9f, nearest = cursor;
    // The furthest manoeuvre goal is 55 metres ahead.
    for (size_t i = std::max<size_t>(1, first-distances.begin());
         i < points.size() && distances[i-1] <= cursor+60.f; ++i) {
        const auto a = points[i-1], v = points[i]-a;
        const float u = std::clamp(glm::dot(position-a,v) / std::max(glm::dot(v,v),.0001f),0.f,1.f);
        const auto delta = a + u*v - position;
        const float d2 = glm::dot(delta,delta);
        if (d2 < best) {
            best = d2;
            nearest = glm::mix(distances[i-1],distances[i],u);
        }
    }
    const float lead = std::clamp(2.f*std::sqrt(best),3.f,12.f);
    const auto next = std::lower_bound(first,distances.end(),nearest + lead);
    const size_t j = std::min(points.size()-1, size_t(next-distances.begin()));
    std::vector<glm::vec3> route;
    route.reserve(points.size()-j+2);
    route.push_back(position);
    const glm::vec3 forward(heading.x,0.f,heading.y);
    const float ahead = glm::dot(points[j]-position, forward);
    if (ahead > 2.f) route.push_back(position + forward * std::min(2.4f, .4f*ahead));
    route.insert(route.end(),points.begin()+j,points.end());
    return route;
}

} // namespace vibe::npc::medic_route
