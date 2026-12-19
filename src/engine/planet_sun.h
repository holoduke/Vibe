#pragma once

#include <cmath>
#include <glm/glm.hpp>

namespace vibe::solar {

// Home is 47 degrees north. Rotate the meridian and the spin axis
// together, once in planet space, before entering any observer's chart.
struct Frame {
    glm::dvec3 east, noon, pole;

    explicit Frame(double yaw_deg) {
        const double yaw = glm::radians(yaw_deg);
        const double lat = glm::radians(47.);
        const glm::dvec3 south(std::sin(yaw), 0., std::cos(yaw));
        const glm::dvec3 home(0., 1., 0.);
        east = {south.z, 0., -south.x};
        noon = home * std::cos(lat) + south * std::sin(lat);
        pole = home * std::sin(lat) - south * std::cos(lat);
    }

    glm::dvec3 direction(double hour_angle, double declination) const {
        const auto equator = noon * std::cos(hour_angle) - east * std::sin(hour_angle);
        return equator * std::cos(declination) + pole * std::sin(declination);
    }

    // Solar longitude changes the displayed time even with the simulation
    // clock paused. Longitude is undefined at a pole, so use home's there.
    int local_minute(double home_hours, const glm::dvec3& up) const {
        const double x = glm::dot(up, east), y = glm::dot(up, noon);
        const double angle = x*x + y*y < 1e-16 ? 0. : std::atan2(x,y);
        const double hours = home_hours + glm::degrees(angle) / 15.;
        return (int(std::lround(hours * 60.)) % 1440 + 1440) % 1440;
    }
};

inline glm::dvec3 manual_sun(double pitch_deg, double yaw_deg) {
    const double p = glm::radians(pitch_deg), a = glm::radians(yaw_deg);
    return {std::sin(a)*std::cos(p), std::sin(p), std::cos(a)*std::cos(p)};
}

} // namespace vibe::solar
