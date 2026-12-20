#pragma once
#include "engine/net/net_state.h"
#include "engine/globe.h"

namespace vibe::net {
// The wire always uses the home projection. Keep the receiver's chart
// out of interpolation history so shifting the origin never moves a peer.
inline void change_chart(PlayerState& s, const globe::Chart& chart, bool send) {
    if (chart.home) return;
    const globe::Chart home{};
    const auto& from=send ? chart : home;
    const auto& to=send ? home : chart;
    const double x=exact_x(s), z=exact_z(s);
    const auto origin=globe::to_planet(from,x,z);
    auto p=globe::to_chart(to,origin);
    // At the antipode there is no unique bearing. Keep it far away.
    if (glm::dot(to.F[1],origin)<-1.+1e-14) p=to.org+glm::dvec2(3.141592653589793*globe::kR,0);
    const auto rotation=glm::transpose(globe::frame_at(to,p.x,p.y))*globe::frame_at(from,x,z);
    auto turn=[&](float a) {
        auto d=rotation*glm::dvec3(std::sin(a),0,-std::cos(a));
        return float(std::atan2(d.x,-d.z));
    };
    if (s.seat & 0x80) {
        auto delta=rotation*glm::dvec3(s.seat_x-s.px,0,s.seat_z-s.pz);
        s.seat_x=float(p.x+delta.x); s.seat_z=float(p.y+delta.z);
        s.seat_yaw=turn(s.seat_yaw);
    }
    const auto v=rotation*glm::dvec3(s.vx,0,s.vz);
    s.vx=float(v.x); s.vz=float(v.z);
    s.yaw=turn(s.yaw); s.wish_yaw=turn(s.wish_yaw);
    set_horizontal(s,p.x,p.y);
    if (!send) s.fine_x=s.fine_z=0;
}
inline PlayerState local_position(PlayerState s) {
    change_chart(s,globe::current(),false);
    return s;
}
inline void chart_event(Event& e,bool send) {
    if (globe::current().home || (e.kind!=Event::Fire && e.kind!=Event::Hit)) return;
    PlayerState p;
    p.px=e.a[0]; p.pz=e.a[2]; p.vx=e.b[0]; p.vz=e.b[2];
    change_chart(p,globe::current(),send);
    e.a[0]=p.px; e.a[2]=p.pz; e.b[0]=p.vx; e.b[2]=p.vz;
}
} // namespace vibe::net
