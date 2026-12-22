#pragma once
#include "game/live_archive.h"
#include "engine/car_damage.h"
#include "engine/car_crashfx.h"
#include "engine/car_engine.h"

namespace vibe::live {
// A traffic car can stay out of the model pool across several checkpoints.
// Only its length-delimited damage record needs the extra elapsed time.
// Older records start directly with the cage data and have zero parked age.
inline constexpr std::string_view parked_header = "VIBEPARK1";
inline void save_parked_time(std::string& damage, double seconds) {
    if (seconds <= 0 || damage.empty()) return;
    Writer header;
    header.bytes = parked_header;
    header(seconds);
    damage.insert(0, header.bytes);
}
inline double take_parked_time(std::string& damage) {
    if (!damage.starts_with(parked_header)) return 0;
    Reader header(std::string_view(damage).substr(parked_header.size()));
    double seconds = 0;
    header(seconds);
    check(seconds >= 0 && !header.input.empty());
    damage.erase(0, damage.size() - header.input.size());
    return seconds;
}

// Unlike a network update the file keeps floating-point detail, including
// the plastic rest lengths. Bindings and triangle indices belong to the asset.
inline uint32_t topology(const car_damage::Cage& cage) {
    Writer out;
    out(cage.stations);
    out.list(cage.rest,1024);
    for (const auto& beam:cage.beams) out(beam.a,beam.b,beam.rest0);
    return hash(out.bytes);
}
template<class IO,class S> void damage_fields(IO& io,S& s) {
    using namespace car_damage;
    auto model=topology(s.cage);
    const auto expected=model;
    io(model);
    check(model==expected);
    for (auto& p:s.cage.pos) io(p);
    for (auto& b:s.cage.beams) {
        io(b.rest);
        check(b.rest>=0 && b.rest<100);
    }
    io.list(s.marks,kMaxMarks,[&](auto& m){
        io(m.p,m.dir,m.r,m.scratch,m.dent,m.seed,m.shortening);
        check(m.r>0 && m.r<100 && glm::length(m.p)<100);
    });
    auto flat=s.packed_flat();
    io(s.jammed,s.hp,s.lost,s.windows,s.win_hp,s.wheel_hp,s.hub_bend,s.arm_peak,s.gen,
       flat,s.burn,s.exploded,s.cell.lo,s.cell.hi,s.cell.valid,s.cell.occ_x,s.cell.occ_y0,s.cell.occ_y1);
    if constexpr(IO::reading) s.unpack_flat(flat);
    for (auto& a:s.align) io(a.toe,a.camber);
    io.list(s.given,16384);
    io.list(s.given_beam,65536);
    io(s.crack,s.crack_uv,s.crack_seed,s.fire,s.fire_age,s.fire_total,s.tumble);
    check(s.fire<=crashfx::kFireOut && s.fire_age>=-600 && s.fire_age<86400);
    for (size_t i=0;i<s.cage.pos.size();++i)
        check(glm::distance(s.cage.pos[i],s.cage.rest[i])<10.f);
}
template<class IO,class Car> void car_fields(IO& io,Car& car) {
    damage_fields(io,car.st);
    auto& g=car.running_gear;
    if constexpr(IO::reading) g={};
    io(car.engine,car.exhaust_leak,car.fire_decided,car.fire_check_t,car.since_blast,
       g.leak,g.coolant,g.heat,g.mounts,g.shaft,g.oil,g.oil_leak,g.gearbox);
    // Each vehicle has its own length-delimited record. Old records
    // stop after the gearbox and use the fresh wheel defaults.
    if constexpr(IO::reading) if (io.input.empty()) {
        for (auto& h:car.st.history) h={};
        car.st.impressions={};
        return;
    }
    // Keep version 1 for cars with only the original wheel fields.
    // Version 2 also preserves heat and where each skid cut the tread.
    uint8_t version=1;
    if constexpr(!IO::reading) for (const auto& h:car.st.history)
        if (h.detailed() || h.disc!=24) version=2;
    // Only cars with lasting damage outside the original fields need
    // the extended driveline record. Keep the older layouts otherwise.
    if constexpr(!IO::reading)
        if (g.bearing>0 || g.coupling>0 || g.differential[0]>0 || g.differential[1]>0) version=3;
    io(version);
    check(version>=1 && version<=3);
    for (auto& h:car.st.history) {
        if constexpr(IO::reading) h={};
        io(h.tread,h.wear,h.pressure,h.fluid,h.lower,h.upper,h.rod,h.strut,h.track_shift,h.failures);
        if (version>=2) io(h.inner,h.outer,h.carcass,h.disc,h.spot.phase,h.spot.peak,h.spot.mm);
        check(h.valid());
    }
    for (auto& r:car.st.impressions) io(r.node,r.mm);
    check(car_lattice::valid(car.st.impressions));
    if (version==3) {
        io(g.bearing,g.coupling,g.differential);
        for (float v:{g.bearing,g.coupling,g.differential[0],g.differential[1]})
            check(v>=0.f && v<=1.f);
    }
}
inline void age_fire(car_damage::State& s,double seconds) {
    if (s.fire==crashfx::kNoFire || seconds<=0) return;
    s.fire_age=std::min(s.fire_age+float(seconds),crashfx::fire_end(s.fire_total)+crashfx::kSmokeAfter);
    s.fire=uint8_t(crashfx::fire_look(s.fire_age,s.fire_total).stage);
}
inline void advance_heat(car_damage::State& s,const car_damage::Pieces& parts,float& since_blast,double seconds) {
    if (seconds<=0) return;
    if (s.exploded) since_blast+=float(seconds);
    else if (s.burn>=crashfx::kFuelIgnition) {
        const float until=(1.f-s.burn)/crashfx::kTankBurnRate;
        if (seconds>=until) {
            car_damage::explode(s,parts);
            since_blast=std::max(0.f,float(seconds)-until);
        } else s.burn+=crashfx::kTankBurnRate*float(seconds);
    }
    age_fire(s,seconds);
}
} // namespace vibe::live
