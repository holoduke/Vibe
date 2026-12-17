#pragma once
#include "game/live_archive.h"

namespace vibe::live {
// Ambulances, road crews and quarry lorries use different driving models
// but share the same polyline and speed profile.
template<class IO,class Vehicle> void drive(IO& io,Vehicle& c) {
    auto route=[&](auto& leg) {
        io(leg.reverse,leg.at);
        io.list(leg.p,65536);
        io.list(leg.s,65536);
        io.list(leg.vlim,65536);
        if constexpr(requires { leg.nar; }) io.list(leg.nar,65536);
        check(leg.p.size()==leg.s.size() && leg.p.size()==leg.vlim.size() &&
              std::is_sorted(leg.s.begin(),leg.s.end()));
    };
    io(c.pos,c.yaw,c.speed,c.lat,c.lat_to,c.lat_slope,c.axle,c.axle_ok,c.held);
    check(glm::length(c.pos)<1000000 && std::abs(c.speed)<250);
    route(c.drv);
    io.list(c.next,128,route);
}
}
