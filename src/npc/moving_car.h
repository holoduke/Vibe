#pragma once
// Shared by the local live save and the LAN standby.
namespace vibe::npc {
template<class IO,class A> void moving_car(IO& io,A& a) {
    io(a.look,a.pos,a.yaw,a.speed,a.pose,a.hidden,a.gone,a.cs,a.s,a.dir,a.v_want,a.rear,a.steer,
       a.along,a.path_len,a.reverse,a.bay,a.stop,a.wait,a.decided,a.leaving,a.stuck,a.visit,
       a.driverless,a.abandoned,a.cls,a.accel,a.side,a.gap_t,a.patience,a.lat,a.lat_cmd,a.ov,
       a.ov_hole,a.ov_key,a.ov_lat,a.held,a.ov_cool,a.ov_t,a.siren,a.siren_t,a.yield,a.jam,
       a.call,a.call_s,a.call_t,a.call_hold,a.call_pos,a.call_rad,a.lights,
       a.call_route,a.call_node,a.route_home,a.call_off,a.route_look,a.route_held,a.call_slow,
       a.call_walks,a.call_walk,a.route_lat,a.route_lat_to,a.route_pass_t,a.route_back_m,
       a.depot,a.depot_t,a.depot_road,a.depot_call,a.depot_due,a.depot_cpos,a.depot_chold,a.depot_coff,
       a.bus_next,a.bus_at,a.bus_last,a.bus_wait,a.bus_dwell,a.bus_held,a.bus_push,
       a.b_bay,a.b_away,a.b_leave,a.b_st,a.b_f0,a.b_f1,a.knock,a.knock_w,a.knock_loose,
       a.crash_hold,a.shaken,a.leave);
    io.list(a.path,32768);
    io.list(a.legs,128,[&](auto& leg){ io.list(leg,32768); });
    io.list(a.legs_rev,128);
}
}
