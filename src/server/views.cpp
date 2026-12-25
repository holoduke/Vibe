// What each class of entity puts on the wire, and back - see views.h.
#include "npc/pastime.h"
#include "npc/beach_life.h"
#include "server/views.h"
#include "npc/sports.h"
#include "npc/football.h"

#include <algorithm>
#include <cmath>

namespace vibe::server {

namespace sk = npc::shark;

// Whose hands are free for a pastime (npc_step.cpp sets one only then), and the item number that says so: nothing carried has it.
static constexpr uint8_t kPastimeItem = 15;
static bool idles(const npc::View& v) {
    return v.kind == npc::Kind::Person && !v.hidden && v.act == npc::Act::None && v.pose == npc::Pose::Stand && !v.item &&
           !npc::beachlife::game(v.style) && !npc::sports::active(v.style) && !npc::football::playing(v.style);
}

void pack_view(const npc::View& v, Ent& e) {
    e = Ent();
    e.cls = Cls::View; e.id = v.id; e.sub = v.kind == npc::Kind::Car ? 1 : 0;
    e.at = v.pos;
    e.has_dyn = !(v.kind == npc::Kind::Person && v.hidden);
    e.rolls = v.kind == npc::Kind::Car;
    e.urgent = v.kind == npc::Kind::Car && (v.style & npc::kCarSiren) != 0;      // (a siren counts as near from twice as far)
    e.pos = v.pos; e.yaw = v.yaw; e.speed = v.speed;
    e.slow_n = 16;
    e.slow[0] = uint8_t(uint8_t(v.kind) | (uint8_t(v.pose) << 1) | ((v.seat & 3) << 4) | (v.hidden ? 0x80 : 0));
    e.slow[1] = v.look;
    e.slow[2] = uint8_t(v.car); e.slow[3] = uint8_t(v.car >> 8);
    // (a car has no act and its style is flags up to 64 - kCarAmbulance 32, kCarLights 64: the whole byte.
    //  Until protocol 29 they were cut off with a person's five bits: a police car at a scene did not flash
    //  on a client, an ambulance of the NPC world was a plain car)
    e.slow[4] = v.kind == npc::Kind::Car ? v.style : uint8_t(uint8_t(v.act) | (v.style << 3));
    e.slow[5] = v.item; e.slow[6] = v.mood;
    // Walking residents and idle bystanders have no action target. Reuse
    // those nine bytes for a social cue, leaving the slow delta mask and
    // packet budget unchanged. Never alias seats, gestures with props, or
    // a greeting aimed at a particular player with another client's camera.
    // A recovering walker has no seat target. Send the choice once in
    // the existing slow record, including for a client entering range late.
    const auto& rise=v.recovery;
    if (rise.active() && v.kind==npc::Kind::Person && !v.hidden && v.act==npc::Act::None &&
        (v.pose==npc::Pose::Walk || v.pose==npc::Pose::Run || v.pose==npc::Pose::Stand) && !v.item) {
        e.slow[6]|=0x80;
        e.slow[7]=uint8_t(uint8_t(rise.result) | (uint8_t(rise.face)<<2) | (rise.right?16:0));
        for (int i=0;i<4;++i) e.slow[8+i]=uint8_t(rise.seed>>(8*i));
        e.slow[12]=uint8_t(rise.serial);
        e.slow[13]=uint8_t(rise.serial>>8);
        const auto ticks=uint16_t(std::lround(rise.elapsed*20.f));
        e.slow[14]=uint8_t(ticks>>8);
        e.slow_tick=uint8_t(ticks);
        e.slow[15]=0;
        return;
    }
    const auto& c=v.civic;
    if (v.kind==npc::Kind::Person && !v.hidden && v.act==npc::Act::None && !v.style && !v.item &&
        (v.pose==npc::Pose::Walk || (v.pose==npc::Pose::Stand && v.aim==glm::vec3(0))) &&
        c.resident && c.resident<=0xffffff && (c.reaction!=npc::town::Reaction::None || c.performing) &&
        (c.reaction!=npc::town::Reaction::Greet || c.partner>=0)) {
        e.slow[0]|=0x40;
        for (int i=0;i<3;++i) e.slow[7+i]=uint8_t(c.resident>>(8*i));
        const uint16_t partner=uint16_t(c.partner+1);
        e.slow[10]=uint8_t(partner); e.slow[11]=uint8_t(partner>>8);
        e.slow[12]=uint8_t(uint8_t(c.reaction) | (uint8_t(c.event)<<3) |
                           (c.watching?64:0) | (c.performing?128:0));
        e.slow[13]=c.line;
        e.slow[14]=uint8_t(c.reputation);
        e.slow[15]=uint8_t(uint8_t(c.group) | (uint8_t(c.story)<<2));
        e.slow_tick=uint8_t(std::clamp(std::lround(c.phase*(c.performing?5.f:20.f)),0L,255L));
        return;
    }
    for (int k = 0; k < 3; ++k) { const int32_t c = q_cm(v.aim[k]); e.slow[7 + k * 3] = uint8_t(c); e.slow[8 + k * 3] = uint8_t(c >> 8); e.slow[9 + k * 3] = uint8_t(c >> 16); }
    // (npc/pastime.h: which one goes with the hands' byte - they are empty then -, so that its beginning and its end are a change)
    if (idles(v)) if (const int k = npc::pastime::of(v.act_t)) e.slow[5] = uint8_t(kPastimeItem | (k << 4));
    e.slow_tick = uint8_t(std::clamp(std::lround(v.act_t * 20.0f), 0L, 255L));
}

bool unpack_view(const Shown& s, npc::View& v) {
    if (s.cls != Cls::View || s.slow_n != 16 || s.id >= npc::kMaxViews) return false;
    v = npc::View();
    v.id = s.id;
    v.kind = npc::Kind(s.slow[0] & 1);
    const uint8_t pose = (s.slow[0] >> 1) & 7;
    if (pose > uint8_t(npc::Pose::Run)) return false;
    v.pose = npc::Pose(pose);
    v.seat = uint8_t((s.slow[0] >> 4) & 3);
    v.hidden = (s.slow[0] & 0x80) != 0;
    v.look = s.slow[1];
    v.car = uint16_t(s.slow[2] | (uint16_t(s.slow[3]) << 8));
    const uint8_t act = s.slow[4] & 7;
    v.act = npc::Act(act <= uint8_t(npc::Act::PickUp) ? act : 0);
    v.style = uint8_t(s.slow[4] >> 3);
    if (v.kind == npc::Kind::Car) { v.act = npc::Act::None; v.style = s.slow[4]; }
    v.item = s.slow[5]; v.mood = s.slow[6];
    if ((s.slow[6]&0x80) && v.kind==npc::Kind::Person) {
        if ((s.slow[0]&0x40) || v.hidden || act || v.item || s.slow[15] || s.slow[14]>2 ||
            (v.pose!=npc::Pose::Stand && v.pose!=npc::Pose::Walk && v.pose!=npc::Pose::Run)) return false;
        v.mood&=0x7f;
        const uint8_t flags=s.slow[7];
        game::RecoveryCue cue;
        cue.result=game::FallOutcome(flags&3);
        cue.face=game::Landing((flags>>2)&3);
        cue.right=(flags&16)!=0;
        for (int i=0;i<4;++i) cue.seed|=uint32_t(s.slow[8+i])<<(8*i);
        cue.serial=uint16_t(s.slow[12] | (uint16_t(s.slow[13])<<8));
        if ((flags&0xe0) || !cue.active() || !std::isfinite(s.slow_age) || s.slow_age<0) return false;
        cue.elapsed=.05f*float(s.slow_tick+256*s.slow[14])+s.slow_age;
        if (cue.active()) v.recovery=cue;
    } else if (s.slow[0]&0x40) {
        if (v.kind!=npc::Kind::Person || v.act!=npc::Act::None || v.hidden || v.style || v.item ||
            (v.pose!=npc::Pose::Walk && v.pose!=npc::Pose::Stand)) return false;
        auto& c=v.civic;
        for (int i=0;i<3;++i) c.resident|=uint32_t(s.slow[7+i])<<(8*i);
        const int partner=int(s.slow[10])+256*int(s.slow[11])-1;
        if (!c.resident || partner>=npc::kMaxViews || partner==int(v.id) ||
            (s.slow[15]>>2)>int(npc::town::Story::Thanks)) return false;
        c.partner=int16_t(partner);
        c.reaction=npc::town::Reaction(s.slow[12]&7);
        c.event=npc::town::Event((s.slow[12]>>3)&7);
        c.watching=(s.slow[12]&64)!=0; c.performing=(s.slow[12]&128)!=0;
        c.line=s.slow[13]; c.reputation=int8_t(s.slow[14]);
        c.group=npc::town::Group(s.slow[15]&3); c.story=npc::town::Story(s.slow[15]>>2);
        c.phase=float(s.slow_tick)*(c.performing?.2f:.05f)+s.slow_age;
    } else for (int k = 0; k < 3; ++k) {
        const uint32_t c = uint32_t(s.slow[7 + k * 3]) | (uint32_t(s.slow[8 + k * 3]) << 8) | (uint32_t(s.slow[9 + k * 3]) << 16);
        v.aim[k] = cm_m(int32_t(c << 8) >> 8);
    }
    // (an act goes on between two tellings: its time is what was told and the time since)
    v.act_t = v.act != npc::Act::None ? float(s.slow_tick) * 0.05f + s.slow_age : 0.0f;
    if (s.has_dyn) { v.pos = s.pos; v.yaw = s.yaw; v.speed = s.speed; }
    if (v.kind==npc::Kind::Person && v.act==npc::Act::None && npc::football::playing(v.style))
        v.act_t=float(s.slow_tick)*.05f;
    if (v.kind == npc::Kind::Person && (s.slow[5] & 15) == kPastimeItem) {
        v.item = 0;
        const int k = s.slow[5] >> 4;
        if (k < npc::pastime::kKinds && idles(v)) v.act_t = npc::pastime::code(npc::pastime::Kind(k));
    }
    // (the beach's ball games: the phase told, carried on)
    if (v.kind == npc::Kind::Person && !v.hidden && v.pose == npc::Pose::Stand && v.act == npc::Act::None && npc::beachlife::game(v.style)) {
        if (!std::isfinite(s.slow_age) || s.slow_age < 0.f) return false;
        v.act_t = npc::sports::phase(float(s.slow_tick) * .05f + s.slow_age * npc::beachlife::kClockRate);
    }
    // The slow record contains the fixed baseline and strike phase. Sample
    // between packets so a receiver's feet and racket share the ball clock.
    if (v.kind==npc::Kind::Person && !v.hidden && v.pose==npc::Pose::Stand &&
        v.act==npc::Act::None && npc::sports::active(v.style) && s.has_dyn) {
        if (!std::isfinite(s.slow_age) || s.slow_age<0.f) return false;
        v.act_t=npc::sports::phase(float(s.slow_tick)*.05f+s.slow_age*npc::sports::clock_rate(v.style));
        v.pos=npc::sports::position(v.aim,v.yaw,v.style,v.act_t);
    }
    return std::isfinite(v.pos.x + v.pos.y + v.pos.z);
}

float view_accel(const float* pace, const float* dt, int n) {
    if (n < kPaceN) return 0.0f;
    bool up = true, down = true;
    float t = 0.0f;
    for (int i = 1; i < n; ++i) {
        const float dv = pace[i] - pace[i - 1];
        up = up && dv > 0.02f; down = down && dv < -0.02f;
        t += dt[i];
    }
    if (!(up || down) || t < 0.05f) return 0.0f;
    const float a = (pace[n - 1] - pace[0]) / t;
    return std::abs(a) < kAccelMin ? 0.0f : std::clamp(a, -kAccelMax, kAccelMax);
}

void views_to_ents(const std::vector<npc::View>& views, uint32_t stamp_ms, std::vector<ViewCut>& cut, std::vector<Ent>& out) {
    if (cut.size() < views.size()) cut.resize(views.size());
    for (size_t i = 0; i < views.size(); ++i) {
        const npc::View& v = views[i];
        ViewCut& c = cut[i];
        if (view_absent(v) || v.id >= npc::kMaxViews) { c.have = false; c.moved = false; continue; }
        const uint8_t act = uint8_t(v.act), sit = v.pose == npc::Pose::Sit ? 1 : 0, hid = v.hidden ? 1 : 0, kind = uint8_t(v.kind);
        if (!c.have || c.act != act || c.sit != sit || c.hidden != hid || c.kind != kind) c.at = stamp_ms;
        const bool cut_now = c.at == stamp_ms;
        c.act = act; c.sit = sit; c.hidden = hid; c.kind = kind; c.have = true;
        // how it moves: from the world's last step to this one (the same step asked again: as measured then)
        if (stamp_ms != c.stamp) {
            float dt = float(int32_t(stamp_ms - c.stamp)) * 0.001f;
            // (the world steps a tenth of a second at a time; its stamps follow the clock by a millisecond or two a step -
            //  Server::stamp_ms - which is 2 % of a pace measured over one step: the steps are counted, not the milliseconds)
            { const float n = std::round(dt / npc::kStep); if (n >= 1.0f && std::abs(dt - n * npc::kStep) < 0.012f) dt = n * npc::kStep; }
            const bool was_paced = c.paced;
            const float turn_was = c.turn;
            c.turn = 0.0f; c.grade = 0.0f; c.paced = false; c.accel = 0.0f;
            if (!c.moved || cut_now) c.leap = false;
            if (c.moved && !cut_now && dt > 0.02f && dt < 0.5f) {
                const glm::vec3 d = v.pos - c.pos;
                // A CAR CARRIED ALONG ITS ROUTE IN LEAPS. A commuter at the far level of simulation is put on along its lane
                // every twelfth step - 26 m at a go - and stands in between (seen in the game's log, 2026-12-13: "car 471,
                // 708 m from the eye, 0.0 m/s" jumping 26 m a second on a client, as on the host). A client is told an EVEN
                // car instead: from where the last leap put it, on along its heading at the simulation's speed - the next
                // leap lands where that has got to, give or take a metre, and nothing is sent in between.
                // (2026-12-13, second round - traced in the game with two copies, VIBE_NET_TRACE_VIEW: the world does not only
                //  leap. A car 300 - 900 m from a player is put on 30 m, stands a second, goes evenly for a second, is put on again -
                //  the world's own picture cuts when a stretch is longer than it allows (npc_step.cpp show) - at 24 m/s on average
                //  where its speed says 18.7; and every leap after an even stretch reached the client as a leap, 6 - 9 a second.
                //  So the even car is a car of its OWN: from the first leap on it drives behind the world's car, along its heading,
                //  at that car's speed times a gear (1 at first; a quarter up when it has fallen 55 m behind, a quarter down when it
                //  is ahead - at most every second and a half: an even pace is what a client carries on for nothing). It is never put
                //  anywhere in a jump unless it is 80 m behind, 30 m ahead or 25 m beside (the world put its car somewhere else),
                //  and it is the world's car again once that has not leapt for six seconds and it has caught up.)
                if (v.kind == npc::Kind::Car) {
                    const float len = glm::length(d);
                    if (std::abs(v.speed) > 0.5f && len > 3.0f * std::abs(v.speed) * dt + 0.5f) {
                        if (!c.leap) { c.even = c.pos; c.even_pace = v.speed; c.gear = 1.0f; c.gear_stamp = stamp_ms; }
                        c.leap = true; c.leap_last = stamp_ms;
                    }
                    if (c.leap) {
                        const glm::vec3 dir(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
                        const float behind = glm::dot(v.pos - c.even, dir);
                        const float beside = glm::length(v.pos - c.even - dir * behind);
                        const bool settle = int32_t(stamp_ms - c.leap_last) > 6000 || std::abs(v.speed) <= 0.5f;      // (no leap any more, or it stands for good: up to it, and stop)
                        float adv = 0.0f;
                        if (behind > 80.0f || behind < -30.0f || beside > 25.0f) { adv = behind; c.even_pace = v.speed; c.gear = 1.0f; }
                        else if (settle) { adv = std::clamp(behind, 0.0f, 1.25f * std::max(std::abs(v.speed), 4.0f) * dt); c.even_pace = adv / dt; }
                        else {
                            if (int32_t(stamp_ms - c.gear_stamp) > 1500) {
                                if (behind > 55.0f && c.gear < 2.0f) { c.gear += 0.25f; c.gear_stamp = stamp_ms; }
                                else if (behind < -5.0f && c.gear > 0.5f) { c.gear -= 0.25f; c.gear_stamp = stamp_ms; }
                            }
                            c.even_pace = v.speed * c.gear;
                            adv = c.even_pace * dt;
                        }
                        c.even = v.pos - dir * (behind - adv);
                        if (settle && std::abs(behind - adv) < 1.0f) c.leap = false;
                    }
                }
                const float along = d.x * std::sin(v.yaw) - d.z * std::cos(v.yaw);
                if (!c.leap && std::abs(along) > 0.05f && glm::dot(d, d) < 400.0f) c.grade = std::clamp(d.y / along, -0.31f, 0.31f);
                if (v.kind == npc::Kind::Car && !c.leap) {
                    // (A CAR'S PACE AS IT REALLY MOVED: the world shows a car evenly over its own interval - npc.cpp "SHOWN OVER
                    //  ITS OWN INTERVAL" - and View::speed is the simulation's, on average 1 m/s off what the shown car does
                    //  (measured: tools/server, 2026-12-13). Carried on by that speed a client was 30 cm wrong in a third of
                    //  a second, every car, all the time.)
                    // (... and EVENLY: a car at the middle level of simulation is stepped every other step with the time that
                    //  passed and shown over it - its shown pace goes 42.6, 46.8, 44.4, 42.9 m/s from one stretch to the next
                    //  round what it really does (traced: tools/server VIBE_SERVER_TRACE). The pace told is the eased one; a
                    //  change of more than 8 % - a real one: braking, pulling away - is taken at once. The turn the same.)
                    if (glm::dot(d, d) < 400.0f) {
                        const float raw = along / dt;
                        if (!was_paced || std::abs(raw - c.pace) > std::max(0.6f, 0.08f * std::abs(c.pace))) c.pace = raw;
                        else c.pace += (raw - c.pace) * 0.25f;
                        c.paced = true;
                        // (ITS ACCELERATION: the last paces, all rising or all falling - view_accel)
                        if (!was_paced) c.pn = 0;
                        if (c.pn == kPaceN) { for (int k = 1; k < kPaceN; ++k) { c.ph[k - 1] = c.ph[k]; c.pdt[k - 1] = c.pdt[k]; } c.pn = kPaceN - 1; }
                        c.ph[c.pn] = c.pace; c.pdt[c.pn] = dt; ++c.pn;
                        c.accel = view_accel(c.ph, c.pdt, c.pn);
                    }
                    float w = v.yaw - c.yaw;
                    while (w > 3.14159265f) w -= 6.2831853f;
                    while (w < -3.14159265f) w += 6.2831853f;
                    const float raw_turn = std::clamp(w / dt, -1.27f, 1.27f);
                    c.turn = was_paced && std::abs(raw_turn - turn_was) < std::max(0.03f, 0.3f * std::abs(turn_was)) ? turn_was + (raw_turn - turn_was) * 0.25f : raw_turn;
                }
            }
            c.pos = v.pos; c.yaw = v.yaw; c.stamp = stamp_ms; c.moved = true;
        }
        Ent e;
        pack_view(v, e);
        e.cut_ms = c.at;
        e.turn = c.turn; e.grade = c.grade;
        if (c.paced) e.speed = c.pace;
        if (c.paced && c.accel != 0.0f) {
            // (the eased pace runs three steps behind one that changes evenly: told as it is now - and never through standing still)
            const float now_pace = c.pace + c.accel * 3.0f * npc::kStep;
            e.speed = (now_pace > 0.0f) == (c.pace > 0.0f) ? now_pace : 0.0f;
            e.accel = c.accel;
        }
        if (c.leap) { e.pos = c.even; e.speed = c.even_pace; }
        // (somebody who sits in a car counts as being where the car is)
        if (!e.has_dyn && v.car != npc::kNoCar && size_t(v.car) < views.size()) e.at = views[v.car].pos;
        out.push_back(e);
    }
}

void views_from_shown(const std::vector<Shown>& shown, std::vector<npc::View>& out) {
    out.assign(size_t(npc::kMaxViews), npc::View());
    for (size_t i = 0; i < out.size(); ++i) { out[i].id = uint16_t(i); out[i].hidden = true; out[i].pos = glm::vec3(0.0f, -20000.0f, 0.0f); }
    std::vector<uint8_t> have(out.size(), 0);
    for (const Shown& s : shown) {
        npc::View v;
        // (something that has a place of its own is not shown before that place has arrived)
        if (!unpack_view(s, v)) continue;
        if (!s.has_dyn && !(v.kind == npc::Kind::Person && v.hidden)) continue;
        out[v.id] = v; have[v.id] = 1;
    }
    // somebody in a car: where the car is; the car not told (it is further off than he counts for): not there
    for (npc::View& v : out) {
        if (!have[v.id] || v.kind != npc::Kind::Person || !v.hidden) continue;
        if (v.car < out.size() && have[v.car]) { v.pos = out[v.car].pos; v.yaw = out[v.car].yaw; }
        else { v.car = npc::kNoCar; v.pos = glm::vec3(0.0f, -20000.0f, 0.0f); }
    }
}

void world_to_ents(const World& w, std::vector<Ent>& out) {
    const auto& J = w.centre.junctions();
    for (size_t j = 0; j < J.size(); ++j) {
        Ent e;
        e.cls = Cls::Light; e.id = name_id(J[j].name); e.has_dyn = false;
        e.at = glm::vec3(J[j].centre.x, 0.0f, J[j].centre.y);
        for (const LightHead& h : w.lights) if (h.junction == int(j)) { e.at.y = h.foot.y; break; }
        e.slow_n = 2; e.slow[0] = uint8_t(J[j].phase); e.slow[1] = uint8_t(J[j].stage);
        out.push_back(e);
    }
    for (size_t k = 0; k < w.gates.size(); ++k) {
        const GateBar& b = w.gates[k];
        Ent e;
        e.cls = Cls::Gate; e.id = name_id(b.name); e.has_dyn = false; e.at = b.bar;
        e.slow_n = 1; e.slow[0] = uint8_t(b.g.st);
        // (the check's time so far, in tenths: the scanner's light runs by it. No change of the slow part.)
        e.slow_tick = b.g.st == npc::GateBarrier::Check ? uint8_t(std::clamp(std::lround(b.g.t * 10.0f), 0L, 255L)) : 0;
        if (b.g.st==npc::GateBarrier::Broken) {
            e.slow_n=2;
            e.slow[1]=uint8_t(std::clamp(std::lround(b.g.strike)+128L,1L,255L));
            e.slow_tick=uint8_t(std::clamp(std::lround(b.g.t*4.f),0L,255L));
        }
        out.push_back(e);
    }
    // the doors: the wish and the opening in one byte, the count of tries at a locked one in a second
    for (size_t k = 0; k < w.doors.size(); ++k) {
        const DoorEnt& d = w.doors[k];
        if (d.key >= kIdMax) continue;      // (keyed by name: world.h unique_name_ids)
        Ent e;
        e.cls = Cls::Door; e.id = d.key; e.has_dyn = false; e.at = d.mid; e.sub = door::big(d.def) ? 1 : 0;
        e.slow_n = 2; e.slow[0] = door::pack(d.st); e.slow[1] = d.st.rattle;
        out.push_back(e);
    }
    for (size_t k = 0; k < w.flares.size(); ++k) {
        Ent e;
        e.cls = Cls::Flare;
 e.id = uint16_t(k); e.at = e.pos = w.flares[k];
        e.slow_n = 1; e.slow[0] = 1;
        out.push_back(e);
    }
    for (const sk::Shark& s : w.sharks.s) {
        Ent e;
        e.cls = Cls::Shark; e.id = uint16_t(s.id & 0xFFFu); e.at = e.pos = s.pos; e.rolls = true;
        e.yaw = s.yaw; e.speed = s.speed * std::cos(s.pitch);      // (over the ground: what carries it on between two tellings)
        e.dyn[0] = uint8_t(int8_t(std::clamp(std::lround(s.pitch * 80.0f), -127L, 127L)));
        e.dyn[1] = uint8_t(std::clamp(std::lround(s.jaw * 15.0f), 0L, 15L) | (std::clamp(std::lround(s.beat * 15.0f), 0L, 15L) << 4));
        e.slow_n = 3; e.slow[0] = s.kind; e.slow[1] = uint8_t(s.mood); e.slow[2] = uint8_t(std::clamp(std::lround(s.hp * 0.5f), 0L, 255L));
        out.push_back(e);
    }
}

void show(World& w, const Replica& rep, double now_ms, float dt) {
    std::vector<Shown> sh;
    rep.sample(now_ms, Cls::Light, sh);
    for (const Shown& s : sh) {
        if (s.slow_n != 2) continue;
        const auto& J = w.centre.junctions();
        for (size_t j = 0; j < J.size(); ++j) if (name_id(J[j].name) == s.id) w.centre.set(int(j), int(s.slow[0]), int(s.slow[1]));
    }
    // the booms: the state is told, the boom moves here as it does there
    std::vector<uint8_t> told(w.gates.size(), 0);
    rep.sample(now_ms, Cls::Gate, sh);
    for (const Shown& s : sh) {
        if (s.slow_n==0 || s.slow[0]>uint8_t(npc::GateBarrier::Broken)) continue;
        const bool broken=s.slow[0]==uint8_t(npc::GateBarrier::Broken);
        if (s.slow_n!=(broken ? 2:1)) continue;
        for (size_t k = 0; k < w.gates.size(); ++k) {
            if (name_id(w.gates[k].name) != s.id) continue;
            npc::GateBarrier& g = w.gates[k].g;
            if (g.st==npc::GateBarrier::Broken && !broken) {
                g.up=g.strike=g.t=0.f;
                g.striker=0;
            }
            g.st = npc::GateBarrier::St(s.slow[0]);
            if (g.st == npc::GateBarrier::Check) g.t = float(s.slow_tick) * 0.1f + s.slow_age;
            if (broken) {
                g.strike=float(s.slow[1])-128.f;
                g.t=float(s.slow_tick)*.25f+s.slow_age;
                w.gates[k].barred=false;
            }
            told[k] = 1;
        }
    }
    for (size_t k = 0; k < w.gates.size(); ++k) {
        npc::GateBarrier& g = w.gates[k].g;
        if (!told[k]) { g.st = npc::GateBarrier::Down; g.up = 0.0f; continue; }       // (too far to be told: it is not seen either)
        const float rate = dt / npc::kGateBoomS;
        switch (g.st) {
        case npc::GateBarrier::Broken: g.up=1.f; break;
        case npc::GateBarrier::Rising:  g.up = std::min(1.0f, g.up + rate); break;
        case npc::GateBarrier::Up:      g.up = std::min(1.0f, g.up + rate * 4.0f); break;      // (joined while it was up: it is up)
        case npc::GateBarrier::Falling: g.up = std::max(0.0f, g.up - rate); break;
        default:                        g.up = std::max(0.0f, g.up - rate * 4.0f); break;
        }
    }
    // the doors: each leaf moves here toward what the host says of it (a door never told stays as it was)
    rep.sample(now_ms, Cls::Door, sh);
    for (const Shown& s : sh) {
        const int k = s.slow_n == 2 ? w.door_of(s.id) : -1;      // (by its key, not its place in the list)
        if (k < 0) continue;
        DoorEnt& d = w.doors[size_t(k)];
        uint8_t want = 0; float open = 0.0f;
        door::unpack(s.slow[0], want, open);
        door::follow(d.def, d.st, want, open, dt);
        d.st.rattle = s.slow[1];
    }
    rep.sample(now_ms, Cls::Flare, sh);
    w.flares.clear();
    for (const Shown& s : sh) if (s.has_dyn) w.flares.push_back(s.pos);
    // the sharks: where each is, is told; how its body moves is made here from that (the tail's beat, the bank in a turn)
    rep.sample(now_ms, Cls::Shark, sh);
    std::vector<sk::Shark> next;
    for (const Shown& s : sh) {
        if (!s.has_dyn || s.slow_n != 3 || s.slow[1] > uint8_t(sk::Mood::Breach)) continue;
        sk::Shark k;
        bool old = false;
        for (const sk::Shark& o : w.sharks.s) if (o.id == s.id) { k = o; old = true; }
        k.id = s.id; k.kind = uint8_t(std::min<int>(s.slow[0], sk::kKinds - 1)); k.mood = sk::Mood(s.slow[1]); k.hp = float(s.slow[2]) * 2.0f;
        const float yaw_was = k.yaw;
        k.pos = s.pos; k.yaw = s.yaw;
        // (told in steps of a degree, a fifteenth: eased, or the jaws of a big one are seen to click)
        const float ease = old ? std::min(1.0f, dt * 12.0f) : 1.0f;
        k.pitch += (float(int8_t(s.dyn[0])) / 80.0f - k.pitch) * ease;
        k.speed = s.speed / std::max(std::cos(k.pitch), 0.25f);
        k.jaw += (float(s.dyn[1] & 15) / 15.0f - k.jaw) * ease; k.beat += (float(s.dyn[1] >> 4) / 15.0f - k.beat) * ease;
        if (old && dt > 1e-4f) {
            const float rate = sk::wrap_pi(k.yaw - yaw_was) / dt;
            k.yaw_rate += (std::clamp(rate, -3.0f, 3.0f) - k.yaw_rate) * std::min(1.0f, dt * 3.0f);
        }
        const bool down = !sk::alive(k);
        const float roll_goal = down ? 3.14159265f : k.mood == sk::Mood::Breach ? sk::giant_side(k) * 1.35f * sk::smooth01(1.05f, 0.2f, k.pitch) : std::clamp(-k.yaw_rate * (0.35f + 0.09f * k.speed), -0.7f, 0.7f);
        k.roll += (roll_goal - k.roll) * std::min(1.0f, dt * (down ? 1.5f : 2.5f));
        const float hz = k.mood == sk::Mood::Dying ? 2.6f : k.mood == sk::Mood::Dead ? 0.0f : k.mood == sk::Mood::Breach ? 0.55f : k.speed / (0.62f * sk::kind(k.kind).len) * (k.beat < 0.15f ? 0.35f : 1.0f);
        k.phase += 6.2831853f * hz * dt;
        if (k.phase > 6.2831853f) k.phase -= 6.2831853f;
        next.push_back(k);
    }
    w.sharks.s.swap(next);
}

}  // namespace vibe::server
