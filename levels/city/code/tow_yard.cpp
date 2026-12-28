// THE TOW YARD - its behaviour (2026-12-09; the owner: "cars that stand in the middle of the highway (or another road
// lane) for a long time get towed away. Make a tow centre ... Towed cars are taken there and parked ... the player can
// fetch their car from it"). The place itself is a package: levels/city/places/tow_yard (tools/towyard/make_towyard.pl) - a
// fenced gravel yard with a sign, by the road works depot's access road, beside the depot whose recovery trucks do the
// towing (npc/works.h Tow; people/works_world.cpp). Its sidecar's `towbay` lines are the bays (read here).
//
//   tow_yard_scan       the authority, every second (works_tick): every players' car that nobody sits in, standing in a
//                       lane of a road with every player more than 150 m away, has a clock (npc/tow_rule.h
//                       tow_left_clock); after two minutes it is REPORTED to the recovery trucks as a wreck (its id:
//                       kPlayersWreck + its number) - a truck drives out, backs up to it, winches it onto its bed.
//                       A player who comes back within 150 m before the winch has it: the job is called off.
//   tow_yard_winched    the winch has it (Works::Event::WreckTaken). A PLAYERS' CAR is parked in the first free bay of
//                       the yard there and then (the truck carries a stand-in of its kind home: the car itself is
//                       never in two places that matter - out of the lane at once, in the yard before the truck is back)
//                       and "YOUR CAR WAS TOWED TO THE TOW YARD" is shown. An NPC CAR's record (kind, look, paint) is kept.
//   tow_yard_feed       the recovery trucks back in at Westvale Auto Salvage with NPC wrecks. They roll each
//                       one off the bed into a free receiving lane. The press consumes it on WreckSet. No driveable
//                       car number is allocated. The impound remains available for players even when both lanes fill.
// Levels without the salvage yard or its access road retain the original behaviour. NPC cars become driveable in
// spare impound bays on WreckSet, return to the depot, or offscreen clearance. Two bays stay free for players.
// Hooks: VIBE_TEST_TOW=<frame>[,<m>] (a players' car is put in a lane that far from the player - the test),
//        VIBE_TOW_LEFT=<seconds> (a players' car is towed after that long instead of 120 s - tests),
//        VIBE_TOW_AWAY=<metres> (the players must be that far from it instead of 150 m - tests).
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/town_work.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "tow_yard_city.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/car_traffic.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/highway.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "engine/place_package.h"
#include "engine/resource.h"
#include "engine/salvage_yard.h"
#include "engine/world_places.h"
#include "npc/car_kinds.h"
#include "npc/npc.h"
#include "npc/tow_rule.h"
#include "npc/works.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace vibe {

void hud_notice(const char* text, float seconds);      // (ui/ui_gamehud.cpp)

namespace {
constexpr uint32_t kPlayersWreck = npc::Works::kPlayersWreck;         // a wreck id that is a players' car (+ its number); NPC wrecks are their view + 1
constexpr const char* kId = "tow_yard";
const glm::vec3 kAtFallback(1524.0f, 53.3f, 2054.0f);   // (tow_yard.places `at`: used only when the level has no such place)

struct Yard {
    bool tried = false, ok = false;
    glm::vec3 base{0.0f};
    std::vector<glm::vec4> bays;        // where a towed car stands (world), and its yaw (forward = (sin yaw, -cos yaw))
    glm::vec4 gate{0.0f};               // where one stands when every bay is taken
    glm::vec4 truck{0.0f};              // where the yard's own recovery truck is parked (the sidecar's `towtruck`; all 0: none)
    std::vector<float> left;            // per players' car: the clock of tow_left_clock
    struct Kept { uint32_t wreck = 0; net::NpcCarTaken t; };
    std::vector<Kept> kept;             // NPC cars on a truck's bed, on their way to the yard
    std::vector<Kept> noted;            // NPC wrecks the trucks know of, as they stood when reported (tow_yard_note): one that goes unseen is stood in a bay
    std::vector<net::NpcCarTaken> unseen;   // ... those gone unseen, waiting until nobody is near the yard to see them put there
};
Yard& yard() { static Yard y; return y; }

bool salvage_open() {
    return places::home().find(salvage::place) && highway::road_line(salvage::road) >= 0;
}

float env_f(const char* name, float fallback) { const char* s = std::getenv(name); return s ? float(std::atof(s)) : fallback; }
}  // namespace

// (the yard's bays from its sidecar, once: the place's `at` from the level, the lines `towbay x y z yaw` from it)
static bool yard_load() {
    Yard& Y = yard();
    if (Y.tried) return Y.ok;
    Y.tried = true;
    if (!places::home().find(kId)) { log::infof("[tow] the level has no place %s - towed cars go for scrap as before", kId); return false; }
    Y.base = places::home().origin(kId, kAtFallback);
    place_package::records();      // (the packages are mounted: pkg:tow_yard/)
    const res::Blob blob = res::read("pkg:tow_yard/tow_yard.col");
    if (!blob.ok) { log::warnf("[tow] the package tow_yard has no tow_yard.col (perl tools/towyard/make_towyard.pl) - no bays"); return false; }
    const std::string_view t = blob.text();
    for (size_t a = 0; a < t.size();) {
        size_t e = t.find('\n', a);
        if (e == std::string_view::npos) e = t.size();
        const std::string ln(t.substr(a, e - a));
        a = e + 1;
        glm::vec3 p; float yaw = 0.0f;
        if (std::sscanf(ln.c_str(), "towbay %f %f %f %f", &p.x, &p.y, &p.z, &yaw) == 4) Y.bays.push_back(glm::vec4(Y.base + p, yaw));
        else if (std::sscanf(ln.c_str(), "towgate %f %f %f %f", &p.x, &p.y, &p.z, &yaw) == 4) Y.gate = glm::vec4(Y.base + p, yaw);
        else if (std::sscanf(ln.c_str(), "towtruck %f %f %f %f", &p.x, &p.y, &p.z, &yaw) == 4) Y.truck = glm::vec4(Y.base + p, yaw);
    }
    Y.ok = !Y.bays.empty();
    log::infof("[tow] the tow yard at (%.0f, %.0f): %zu bays", double(Y.base.x), double(Y.base.z), Y.bays.size());
    return Y.ok;
}

// THE YARD'S OWN RECOVERY TRUCK (2026-12-10; the owner: "the yard is completely empty ... a tow truck parked there"): where
// it is parked - the sidecar's `towtruck x y z yaw` (forward = (sin yaw, -cos yaw)). A players' car made by init_jeep
// (jeep.cpp), with its deck drawn by works_world.cpp; false: the level or the package has no such place.
bool TowYardCity::tow_yard_truck_spot(glm::vec3& pos, float& yaw) {
    if (!yard_load() || yard().truck == glm::vec4(0.0f)) return false;
    pos = glm::vec3(yard().truck); yaw = yard().truck.w;
    return true;
}

// WHERE A TOWED CAR IS STOOD (the 2026-12-10 review; NO GHOSTING). A bay counted as taken only with a car's middle
// within 2 m of its own: a car left 3 m off in the aisle, or a player standing in the bay, was not seen, and with every
// bay taken each further car was put on the gate's one place, the second into the first. Now a place is free when its
// outline touches nothing (npc/tow_rule.h tow_spot_free): every players' car as it stands this moment, every player
// on foot, and whatever else the one space of all vehicles holds there (`space_free`: a recovery truck, NPC people).
// yard_spot: a bay's number, kYardGate (the gate's place, a players' car only), or kYardFull - nowhere: the car is
// not reported, and one whose place was taken while the truck was on its way stays where it is.
constexpr int kYardGate = -1, kYardFull = -2;
// That players' car is due now (its driver was arrested and taken away - people/custody_world.cpp): if it stands in a lane with
// nobody near, the next scan reports it to the recovery trucks instead of two minutes later; anywhere else its clock starts anew.
void TowYardCity::tow_yard_hurry(size_t car) {
    Yard& Y = yard();
    if (Y.left.size() <= car) Y.left.resize(car + 1, 0.0f);
    Y.left[car] = std::max(Y.left[car], npc::kTowLeft - 4.0f);
}

using SpaceFree = std::function<bool(glm::vec3 pos, float yaw)>;
template <class C> static void yard_there(const std::vector<C*>& cars, const std::vector<glm::vec3>& feet, std::vector<npc::VBox>& out, glm::vec3 at = yard().base) {
    const glm::vec2 base(at.x, at.z);
    for (const C* c : cars) {
        if (!c->posed) continue;
        float hx, z0, z1; c->body_box(hx, z0, z1);
        const glm::vec3 m(c->st.body * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f));
        if (!std::isfinite(m.x + m.z) || glm::distance(glm::vec2(m.x, m.z), base) > 80.0f) continue;
        const glm::vec3 f = -glm::vec3(c->st.body[2]);
        out.push_back(npc::vs_box(1u, m, std::atan2(f.x, -f.z), 0.5f * (z1 - z0), hx));
    }
    for (const glm::vec3& p : feet)
        if (glm::distance(glm::vec2(p.x, p.z), base) <= 80.0f) out.push_back(npc::vs_box(2u, p, 0.0f, 0.35f, 0.35f));
}
static int yard_spot(const std::vector<npc::VBox>& there, bool players_car, const SpaceFree& space_free) {
    Yard& Y = yard();
    const auto free_at = [&](const glm::vec4& at) { return npc::tow_spot_free(glm::vec3(at), at.w, there) && (!space_free || space_free(glm::vec3(at), at.w)); };
    std::vector<bool> taken(Y.bays.size(), false);
    for (size_t b = 0; b < Y.bays.size(); ++b) taken[b] = !free_at(Y.bays[b]);
    const int b = npc::tow_yard_bay(taken, players_car);
    if (b >= 0) return b;
    return players_car && Y.gate != glm::vec4(0.0f) && free_at(Y.gate) ? kYardGate : kYardFull;
}

// An NPC car made a players' car at a place of the yard (the same record and event as a car taken from the traffic).
bool TowYardCity::yard_make(net::NpcCarTaken t, glm::vec4 at, const char* what) {
    // (room for the players to take cars from the traffic: a car of the yard never takes the last eight numbers)
    if (!net::yard_has_room(eng.jeep_all_.size())) { log::infof("[tow] %s: no car number left for the tow yard - scrapped", what); return false; }
    t.car = uint8_t(eng.jeep_all_.size()); t.taker = 0;
    // (the wreck's view number is minutes old: another NPC car has it now - on every client that car vanished for 3 s
    //  (npc_gone_) and could lose its model to this one. A car of the yard was nobody's view: net::kNoTakeView.)
    t.agent = uint16_t(net::kNoTakeView);
    t.p[0] = at.x; t.p[1] = at.y; t.p[2] = at.z; t.yaw = -at.w;
    if (!eng.sys<CarSeatsSys>().npc_car_make(t)) { log::warnf("[tow] %s: the car for the tow yard could not be made", what); return false; }
    if (eng.net_) eng.net_->send_event(net::pack_taken(t));
    log::infof("[tow] %s is parked in the tow yard at (%.1f, %.1f) - a players' car now", what, double(at.x), double(at.z));
    return true;
}

// Refresh the destination and free lanes each second. Works reserves the lane
// for the trip and checks availability again before lowering the bed.
void TowYardCity::tow_yard_feed(npc::Works& M) {
    const bool scrap = salvage_open();
    if (!scrap && !yard_load()) return;
    Yard& Y = yard();
    const auto base = scrap ? places::home().origin(salvage::place) : Y.base;
    std::vector<glm::vec3> feet(1, eng.player_.position);
    if (eng.mp_) for (const MpAvatar& a : eng.mp_->avatars) if (a.id && a.present) feet.push_back(glm::vec3(a.st.px, a.st.py, a.st.pz));
    std::vector<npc::VBox> there;
    yard_there(eng.jeep_all_, feet, there, base);
    const auto free_at = [&](const glm::vec4& b) {
        return npc::tow_spot_free(glm::vec3(b), b.w, there) &&
               eng.sys<TownWorkSys>().vspace_free(glm::vec3(b), b.w, npc::kTowSpotHl, npc::kTowSpotHw);
    };
    std::vector<glm::vec4> out;
    if (scrap) {
        const salvage::Layout site(base);
        M.set_tow_yard(site.top, site.gate, site.stand);
        for (const auto& b : site.bays) if (free_at(b)) out.push_back(b);
    } else {
        const glm::vec3 stand = base + glm::vec3(9.f, .05f, -8.5f);
        M.set_tow_yard(base + glm::vec3(9,0,-28), base + glm::vec3(9.f,.05f,-12.f), stand);
        std::vector<bool> taken;
        for (const auto& b : Y.bays) taken.push_back(!free_at(b));
        for (int b : npc::tow_yard_bays(taken)) out.push_back(Y.bays[size_t(b)]);
        std::stable_sort(out.begin(), out.end(), [&](const auto& a, const auto& b) { return std::abs(a.x - stand.x) < std::abs(b.x - stand.x); });
    }
    M.set_tow_bays(out);
}
// Where to stand to watch the yard's gate and its bays (VIBE_WORKS_CAM); false: no yard.
bool TowYardCity::tow_yard_view(glm::vec3& eye, glm::vec3& at) {
    if (salvage_open()) {
        const auto base = places::home().origin(salvage::place);
        eye = base + glm::vec3(-38, 4, 8);
        at = base + glm::vec3(-28, 1, 0);
        return true;
    }
    if (!yard_load()) return false;
    eye = yard().base + glm::vec3(-7.0f, 3.2f, 1.0f); at = yard().base + glm::vec3(9.0f, 0.5f, -2.5f);
    return true;
}
// An NPC wreck the trucks were told of, as it stands (its record: kind, look, paint) - kept while it is reported.
void TowYardCity::tow_yard_note(uint32_t wreck, int view) {
    Yard& Y = yard();
    if (salvage_open() || wreck >= kPlayersWreck || view < 0 || size_t(view) >= eng.npc_views_.size()) return;
    Yard::Kept k; k.wreck = wreck;
    eng.sys<CarSeatsSys>().npc_taken_record(view, k.t);
    k.t.paint &= uint8_t(~net::kTakenPolice);
    Y.noted.erase(std::remove_if(Y.noted.begin(), Y.noted.end(), [&](const Yard::Kept& o) { return o.wreck == wreck; }), Y.noted.end());
    Y.noted.push_back(k);
    if (Y.noted.size() > 32) Y.noted.erase(Y.noted.begin());
}
// It went by other means. `unseen`: taken off the road far from every player - it will stand in the yard.
void TowYardCity::tow_yard_forget(uint32_t wreck, bool unseen) {
    Yard& Y = yard();
    const auto it = std::find_if(Y.noted.begin(), Y.noted.end(), [&](const Yard::Kept& k) { return k.wreck == wreck; });
    if (it == Y.noted.end()) return;
    if (unseen && Y.ok && Y.unseen.size() < 8) { Y.unseen.push_back(it->t); log::infof("[tow] wreck %u went unseen, far from everybody: it will stand in the tow yard", wreck); }
    Y.noted.erase(it);
}
// The last live representation of the wreck was the load on the bed.
void TowYardCity::tow_yard_set(uint32_t wreck, glm::vec3 pos, float yaw) {
    if (salvage_open()) {
        log::infof("[salvage] Westvale received wreck %u at (%.1f, %.1f)", wreck, double(pos.x), double(pos.z));
        return;
    }
    Yard& Y = yard();
    const auto it = std::find_if(Y.kept.begin(), Y.kept.end(), [&](const Yard::Kept& k) { return k.wreck == wreck; });
    if (it == Y.kept.end()) return;
    const net::NpcCarTaken t = it->t;
    Y.kept.erase(it);
    char what[48]; std::snprintf(what, sizeof(what), "wreck %u, set down by the truck,", wreck);
    yard_make(t, glm::vec4(pos, yaw), what);
}
// (a wreck on the winch that had left the NPC world already - a player took it that second: its record is not a car to deliver)
void TowYardCity::tow_yard_drop(uint32_t wreck) {
    Yard& Y = yard();
    Y.kept.erase(std::remove_if(Y.kept.begin(), Y.kept.end(), [&](const Yard::Kept& o) { return o.wreck == wreck; }), Y.kept.end());
}

void TowYardCity::tow_yard_scan(float dt, npc::Works& M, std::vector<uint32_t>& reported) {
    if (!yard_load() || eng.jeep_all_.empty()) return;
    Yard& Y = yard();
    static const float left_after = env_f("VIBE_TOW_LEFT", npc::kTowLeft);      // VIBE_TOW_LEFT=<s>: a players' car left in a lane is towed after that long (default 120 s; tests)
    static const float away = env_f("VIBE_TOW_AWAY", npc::kTowAway);            // VIBE_TOW_AWAY=<m>: ... with every player that far from it (default 150 m; tests)
    // VIBE_TEST_TOW=<frame>[,<metres>]: at that frame the players' car nearest the player that nobody drives is put in a lane of the road nearest to a point that far (70 m) from him - tests with VIBE_TOW_LEFT / VIBE_TOW_AWAY
    if (static const char* tt = std::getenv("VIBE_TEST_TOW"); tt) {      // VIBE_TEST_TOW=<frame>[,<metres>]: a players' car is put in a road lane that far from the player (the tow's test)
        static bool done = false;
        int at = 600; float far_m = 70.0f;
        std::sscanf(tt, "%d,%f", &at, &far_m);
        if (!done && int(eng.frame_number_) >= at) {
            done = true;
            const glm::vec3 me = eng.player_.position;
            int best = -1; float bd = 1e9f;
            for (size_t i = 0; i < eng.jeep_all_.size(); ++i) {
                const JeepState& J = *eng.jeep_all_[i];
                if (!J.posed || J.driving || J.net_driven || eng.jeep_ride_ == int(i)) continue;
                const float dd = glm::distance(glm::vec3(J.st.body[3]), me);
                if (dd < bd) { bd = dd; best = int(i); }
            }
            glm::vec3 put(0.0f); float pd = 1e9f, gx = 0.0f, gz = 0.0f;
            for (int x = -60; x <= 60; ++x)
                for (int z = -60; z <= 60; ++z) {
                    const float px = me.x + float(x) * 2.0f, pz = me.z + float(z) * 2.0f;
                    float d = 0.0f, h = 0.0f, s = 0.0f;
                    if (!highway::nearest(px, pz, 24.0f, d, h, s) || std::abs(std::abs(d) - 1.9f) > 0.4f) continue;
                    const float off = std::abs(glm::distance(glm::vec2(px, pz), glm::vec2(me.x, me.z)) - far_m);
                    if (off < pd) { pd = off; put = glm::vec3(px, h, pz); }
                }
            if (best >= 0 && pd < 20.0f) {
                float d0 = 0.0f, d1 = 0.0f, d2 = 0.0f, h = 0.0f, s = 0.0f;
                highway::nearest(put.x, put.z, 24.0f, d0, h, s); highway::nearest(put.x + 0.5f, put.z, 24.0f, d1, h, s); highway::nearest(put.x, put.z + 0.5f, 24.0f, d2, h, s);
                gx = d1 - d0; gz = d2 - d0;
                const float heading = std::atan2(gz, gx);      // (along the road: across the gradient of the distance; forward = (sin, -cos))
                JeepState& J = *eng.jeep_all_[size_t(best)];
                if (&J == eng.jeep_ && J.spawned && eng.physics_) {
                    if (J.patch_busy && J.patch_job.valid()) J.patch_job.wait();
                    J.patch_busy = false;
                    eng.physics_->vehicle_remove();
                    J.spawned = false;
                }
                eng.sys<CarGroundSys>().car_settle(J, put, -heading);
                log::infof("[tow] test: players' car %d (%s) put in a lane at (%.1f, %.1f, %.1f), %.0f m from the player", best, J.dir.c_str(), double(put.x), double(put.y), double(put.z), double(glm::distance(put, me)));
            } else log::warnf("[tow] test: no car (%d) or no lane near %.0f m (%.1f off)", best, double(far_m), double(pd));
        }
    }
    std::vector<glm::vec3> players(1, eng.player_.position);
    if (eng.mp_) for (const MpAvatar& a : eng.mp_->avatars) if (a.id && a.present) players.push_back(glm::vec3(a.st.px, a.st.py, a.st.pz));
    const SpaceFree space_free = [this](glm::vec3 pos, float yaw) { return eng.sys<TownWorkSys>().vspace_free(pos, yaw, npc::kTowSpotHl, npc::kTowSpotHw); };
    // (wrecks that went unseen far from everybody: one a second into a bay, while nobody is near enough to see it appear)
    if (!Y.unseen.empty()) {
        float near_yard = 1e9f;
        for (const glm::vec3& q : players) near_yard = std::min(near_yard, glm::distance(glm::vec2(q.x, q.z), glm::vec2(Y.base.x, Y.base.z)));
        if (npc::tow_yard_unseen(near_yard)) {
            const net::NpcCarTaken t = Y.unseen.front();
            Y.unseen.erase(Y.unseen.begin());
            std::vector<npc::VBox> there; yard_there(eng.jeep_all_, players, there);
            const int b = yard_spot(there, false, space_free);
            if (b >= 0) yard_make(t, Y.bays[size_t(b)], "a wreck that went unseen");
            else { log::infof("[tow] a wreck that went unseen: no bay free in the tow yard for an NPC car - scrapped"); Y.unseen.clear(); }
        }
    }
    // yard_make can append a recovered car to jeep_all_ during this scan.
    // Give it a fresh timer before visiting the fleet, keeping existing timers.
    const size_t car_count = npc::prepare_tow_clocks(Y.left,eng.jeep_all_.size());
    int spot = 1;                          // (looked for once a scan, when a car is due: yard_spot)
    for (size_t i = 0; i < car_count; ++i) {
        const JeepState& J = *eng.jeep_all_[i];
        if (!J.posed) { Y.left[i] = 0.0f; continue; }
        const glm::vec3 p(J.st.body[3]);
        float nearest = 1e9f;
        for (const glm::vec3& q : players) nearest = std::min(nearest, glm::distance(glm::vec2(p.x, p.z), glm::vec2(q.x, q.z)));
        // (in a lane: within the asphalt of a road line, short of its edge strip - not on the verge, not in a car park)
        float d = 0.0f, h = 0.0f, s = 0.0f; int line = -1;
        const bool in_lane = highway::nearest(p.x, p.z, 24.0f, d, h, s, line) && line >= 0 && std::abs(d) < highway::kPaved - 1.0f / std::max(highway::line_width(line), 0.1f);      // (d: signed, in the road's own measure - metres / its width)
        const bool occupied = J.driving || (J.net_owner && J.net_driven) || eng.jeep_ride_ == int(i);
        const float speed = glm::length(glm::vec2(J.st.velocity.x, J.st.velocity.z));
        // (the clock in the scan's steps; scaled so that VIBE_TOW_LEFT counts as the rule's two minutes)
        Y.left[i] = npc::tow_left_clock(Y.left[i], dt * npc::kTowLeft / std::max(left_after, 1.0f), in_lane, occupied, speed, nearest * npc::kTowAway / std::max(away, 1.0f));
        if (!npc::tow_left_due(Y.left[i])) continue;
        const glm::vec3 f = -glm::vec3(J.st.body[2]);
        const float yaw = std::atan2(f.x, -f.z);
        const int model = eng.sys<CarSeatsSys>().car_wire_kind(J);
        int k = npc::car_wire_kind(model);
        if (k < 0 || k >= npc::kCarKinds) k = npc::kSaloon;
        const uint8_t seed = uint8_t(i * 37u + 11u);
        const uint8_t look = model >= 0 && npc::car_wire_kind(model)==k ? npc::car_model_look(model,seed) : npc::car_look(k,seed);
        float hl = 2.3f;
        for (int w = 0; w < 4; ++w) hl = std::max(hl, std::abs(J.wheel_pos[w].z) + J.wheel_radius + 0.5f);
        float off = 1e9f;
        if (M.roads().nearest(p, &off) < 0 || off > 12.0f) continue;      // (no truck comes by there)
        const uint32_t id = kPlayersWreck + uint32_t(i);
        const bool known = std::find(reported.begin(), reported.end(), id) != reported.end();
        if (spot == 1) { std::vector<npc::VBox> there; yard_there(eng.jeep_all_, players, there); spot = Y.ok ? yard_spot(there, true, space_free) : 0; }
        if (spot == kYardFull) continue;                                   // (nowhere to stand it: it waits in its lane)
        if (const uint32_t job = M.report_wreck(id, p, yaw, hl, 1.0f, look)) {
            reported.push_back(id);
            if (!known && Y.left[i] < npc::kTowLeft + 1.5f) log::infof("[tow] players' car %zu (%s) left in a lane at (%.0f, %.0f), the nearest player %.0f m away: tow job %u", i, J.dir.c_str(), double(p.x), double(p.z), double(nearest), job);
        }
    }
}


bool TowYardCity::tow_yard_winched(uint32_t wreck, int view) {
    Yard& Y = yard();
    if (wreck >= kPlayersWreck) {
        const size_t i = size_t(wreck - kPlayersWreck);
        if (i >= eng.jeep_all_.size() || !Y.ok) return true;
        JeepState& J = *eng.jeep_all_[i];
        std::vector<glm::vec3> feet(1, eng.player_.position);
        if (eng.mp_) for (const MpAvatar& a : eng.mp_->avatars) if (a.id && a.present) feet.push_back(glm::vec3(a.st.px, a.st.py, a.st.pz));
        std::vector<npc::VBox> there;
        yard_there(eng.jeep_all_, feet, there);
        const int b = yard_spot(there, true, [this](glm::vec3 pos, float yaw) { return eng.sys<TownWorkSys>().vspace_free(pos, yaw, npc::kTowSpotHl, npc::kTowSpotHw); });
        if (b == kYardFull) {      // (its place was taken while the truck was on its way: it is stood into nothing - it stays, and is reported again later)
            if (i < Y.left.size()) Y.left[i] = 0.0f;
            log::infof("[tow] players' car %zu (%s): no place free in the tow yard any more - it stays where it is", i, J.dir.c_str());
            return true;
        }
        const glm::vec4 at = b >= 0 ? Y.bays[size_t(b)] : Y.gate;
        // (the simulated car is let go by the physics first: it stands where it is put, and is made again when somebody gets in)
        if (&J == eng.jeep_ && J.spawned && eng.physics_) {
            if (J.patch_busy && J.patch_job.valid()) J.patch_job.wait();
            J.patch_busy = false;
            eng.physics_->vehicle_remove();
            J.spawned = false;
        }
        eng.sys<CarGroundSys>().car_settle(J, glm::vec3(at), -at.w);      // (car_settle turns the other way: a car's yaw is -heading)
        // (EVERY MACHINE: the car is this machine's now, as a struck car is - cars_collide's take_over. A car a client drove
        //  last was still that client's: its next state put it back in the lane here and it was towed again, for ever; a
        //  car nobody had driven moved on the host alone.)
        J.net_mine = true; J.net_owner = 0; J.net_driven = false; J.net_send = 0.0f;
        if (eng.cars_x_) { CarTrafficState::Shove& S = eng.cars_x_->shove[&J]; S = CarTrafficState::Shove(); S.claim = 1.5f; }
        if (i < Y.left.size()) Y.left[i] = 0.0f;
        hud_notice("YOUR CAR WAS TOWED TO THE TOW YARD", 5.0f);
        log::infof("[tow] players' car %zu (%s) is on the recovery truck: parked in the tow yard, %s at (%.1f, %.1f)", i, J.dir.c_str(), b >= 0 ? "bay" : "the gate (every bay taken)", double(at.x), double(at.z));
        return true;
    }
    // The truck carries its own copy of the wreck's appearance. Only the
    // impound needs the takeover record to recreate a driveable car later.
    if (salvage_open()) return false;
    // an NPC car: its record, before it leaves its system (the model it is shown with says its kind)
    if (view >= 0 && size_t(view) < eng.npc_views_.size()) {
        Yard::Kept k; k.wreck = wreck;
        eng.sys<CarSeatsSys>().npc_taken_record(view, k.t);
        k.t.paint &= uint8_t(~net::kTakenPolice);      // (never a police car: they are not towed by the rule; a struck one is scrapped as a car of any paint)
        Y.kept.erase(std::remove_if(Y.kept.begin(), Y.kept.end(), [&](const Yard::Kept& o) { return o.wreck == wreck; }), Y.kept.end());      // (an old record under this number - its truck never came home - is not the car delivered now)
        Y.kept.push_back(k);
        if (Y.kept.size() > 8) Y.kept.erase(Y.kept.begin());
    }
    return false;
}

void TowYardCity::tow_yard_delivered(uint32_t wreck) {
    Yard& Y = yard();
    if (wreck >= kPlayersWreck) return;                 // (parked at the winch already)
    const auto it = std::find_if(Y.kept.begin(), Y.kept.end(), [&](const Yard::Kept& k) { return k.wreck == wreck; });
    if (it == Y.kept.end()) return;
    net::NpcCarTaken t = it->t;
    Y.kept.erase(it);
    if (!Y.ok) return;
    std::vector<glm::vec3> feet(1, eng.player_.position);
    if (eng.mp_) for (const MpAvatar& a : eng.mp_->avatars) if (a.id && a.present) feet.push_back(glm::vec3(a.st.px, a.st.py, a.st.pz));
    std::vector<npc::VBox> there;
    yard_there(eng.jeep_all_, feet, there);
    const int b = yard_spot(there, false, [this](glm::vec3 pos, float yaw) { return eng.sys<TownWorkSys>().vspace_free(pos, yaw, npc::kTowSpotHl, npc::kTowSpotHw); });
    if (b < 0) { log::infof("[tow] wreck %u is at the depot: no bay free in the tow yard for an NPC car - scrapped", wreck); return; }
    char what[48]; std::snprintf(what, sizeof(what), "wreck %u, from the depot,", wreck);
    yard_make(t, Y.bays[size_t(b)], what);
}

}  // namespace vibe
