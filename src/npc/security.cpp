// The security centre: see security.h.
#include "npc/security.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace vibe::npc {

const char* incident_name(IncidentKind k) {
    static const char* n[] = { "explosion", "road crater", "shots fired", "car wreck", "person hit" };
    return int(k) < int(IncidentKind::kCount) ? n[int(k)] : "?";
}

void SecurityCentre::say(const char* fmt, ...) {
    char b[320];
    va_list ap; va_start(ap, fmt); std::vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
    log_ += b; log_ += '\n';
}
// ---- the radio
void SecurityCentre::send(radio::Net net, radio::Say what, int unit, glm::vec3 place, std::string text) {
    radio::Message m; m.at = clock_; m.net = net; m.say = what; m.unit = unit; m.place = place; m.text = std::move(text);
    say("[radio] %s: %s", net == radio::Net::Police ? "police" : "army", m.text.c_str());
    radio_.say(std::move(m));
}
std::string SecurityCentre::name(const SecUnit& u) {
    auto [it, fresh] = number_.try_emplace(u.id, u.type, 0);
    if (fresh || it->second.first != u.type) it->second = { u.type, ++numbers_[size_t(u.type)] };
    return radio::callsign(u.type, it->second.second);
}
std::string SecurityCentre::where(glm::vec3 p) const {
    const std::pair<std::string, glm::vec3>* best = nullptr; float bd = 1e30f;
    for (const auto& q : places_) if (const float d = glm::distance(glm::vec2(q.second.x, q.second.z), glm::vec2(p.x, p.z)); d < bd) { bd = d; best = &q; }
    char b[160];
    if (!best) std::snprintf(b, sizeof(b), "at %.0f, %.0f", double(p.x), double(p.z));
    else if (bd < 150.0f) std::snprintf(b, sizeof(b), "near %s", best->first.c_str());
    else if (bd < 950.0f) std::snprintf(b, sizeof(b), "%d metres %s of %s", int(bd / 100.0f + 0.5f) * 100, radio::heading(p - best->second), best->first.c_str());
    else std::snprintf(b, sizeof(b), "%.1f kilometres %s of %s", double(bd) / 1000.0, radio::heading(p - best->second), best->first.c_str());
    return b;
}
namespace {
std::string soon(float metres) {
    if (metres < 80.0f) return "we are right there";
    const int s = int(metres / 19.0f / 10.0f + 0.5f) * 10;
    return s < 20 ? "a few seconds away" : s < 90 ? std::to_string(s) + " seconds away" : std::to_string((s + 30) / 60) + " minutes away";
}
const char* said_of(IncidentKind k) {
    static const char* const n[] = { "an explosion", "a hole in the road", "shots fired", "a wrecked car", "somebody hurt" };
    return int(k) < int(IncidentKind::kCount) ? n[int(k)] : "something wrong";
}
}  // namespace

void SecurityCentre::help(int unit, Response type, glm::vec3 at) {
    SecUnit u; u.id = unit; u.type = type;
    const radio::Net net = radio::net_of(type);
    send(net, radio::Say::Help, unit, at, (unit >= 0 ? name(u) + ": I" : std::string("I")) + " am hit, and alone, " + where(at) + ". I need help!");
    send(net, radio::Say::Backup, -1, at, "All units: one of us is hurt, " + where(at) + ". The next nearest goes there now.");
}

void SecurityCentre::hunt(uint32_t who, int level, bool seen, glm::vec3 at, const std::vector<SecUnit>& units, const std::vector<int>& on_it) {
    using radio::Net; using radio::Say;
    const auto it = hunts_.find(who);
    if (level <= 0) {
        if (it == hunts_.end()) return;
        send(Net::Police, Say::Over, -1, it->second.at, "All cars: it is over. Everybody back to your posts.");
        if (it->second.army) send(Net::Military, Say::Over, -1, it->second.at, "All units: it is over. Back to your posts.");
        hunts_.erase(it);
        return;
    }
    Hunt& H = hunts_[who];
    if (!H.level) send(Net::Police, Say::Report, -1, at, "All cars: we are looking for a suspect, " + where(at) + ".");
    else if (level > H.level) { send(Net::Police, Say::Backup, -1, at, "All cars: this is getting worse. More units to the suspect, " + where(at) + "."); }
    if (level >= 4 && !H.army) { H.army = true; send(Net::Military, Say::Report, -1, at, "All units: the police ask for our help. Armed suspect " + where(at) + "."); }
    H.level = level;
    // ---- the units: sent, there, hit
    const SecUnit* eyes = nullptr; float ed = 1e30f;
    std::map<int, uint8_t> on;
    for (const int id : on_it) {
        const SecUnit* u = nullptr;
        for (const SecUnit& x : units) if (x.id == id) u = &x;
        if (!u) continue;
        const Net net = radio::net_of(u->type);
        const float d = glm::distance(u->pos, at);
        const auto was = H.on.find(id);
        const uint8_t now = u->dead ? 9 : was != H.on.end() && was->second == 2 ? 2 : u->state == 2 ? 2 : 1;
        if (was == H.on.end()) {
            send(net, Say::Send, -1, at, name(*u) + ", go after him: " + where(at) + ".");
            send(net, Say::Copy, id, u->pos, name(*u) + ", on our way, " + soon(d * 1.3f) + ".");
        }
        if (now == 9 && was != H.on.end() && was->second != 9) send(net, Say::Down, id, u->pos, name(*u) + ": we are hit! Officer down, " + where(u->pos) + "!");
        else if (now == 2 && (was == H.on.end() || was->second == 1)) send(net, Say::Arrived, id, u->pos, name(*u) + ", we are there. Going in on foot.");
        on[id] = now;
        if (now != 9 && d < ed) { ed = d; eyes = u; }
    }
    H.on = std::move(on);
    // ---- in sight or not: said when it lasts
    if (seen) {
        if (!H.seen && eyes) {
            const glm::vec3 m = at - H.at;
            const bool moved = glm::length(glm::vec2(m.x, m.z)) > 12.0f;
            send(radio::net_of(eyes->type), Say::Sighted, eyes->id, at, name(*eyes) + ": I see him, " + where(at) + (moved ? std::string(", he went ") + radio::heading(m) : std::string()) + ".");
            H.said = clock_;
        } else if (eyes && clock_ - H.said > 20.0 && glm::distance(at, H.at) > 120.0f) {
            send(radio::net_of(eyes->type), Say::Sighted, eyes->id, at, name(*eyes) + ": he is going " + radio::heading(at - H.at) + ", " + where(at) + ".");
            H.said = clock_; H.at = at;
        }
        if (!H.seen || H.said < -1e8) { H.at = at; H.said = std::max(H.said, clock_ - 10.0); }
        H.seen = true; H.unseen_at = clock_;
    } else if (H.seen && clock_ - H.unseen_at > 4.0) {
        H.seen = false; H.at = at;
        const SecUnit* u = eyes;
        send(u ? radio::net_of(u->type) : Net::Police, Say::Lost, u ? u->id : -1, at, (u ? name(*u) + ": we" : std::string("All cars: we")) + " lost him. Last seen " + where(at) + ". Search there.");
    }
}

std::string SecurityCentre::take_log() { std::string s; s.swap(log_); return s; }

float SecurityCentre::hold_seconds(IncidentKind kind, float severity) {
    const float s = std::clamp(severity, 0.0f, 1.0f);
    switch (kind) {
    case IncidentKind::RoadCrater: return 90.0f + 90.0f * s;
    case IncidentKind::Explosion:  return 60.0f + 60.0f * s;
    case IncidentKind::CarWreck:   return 90.0f + 60.0f * s;
    case IncidentKind::PersonHit:  return 80.0f + 40.0f * s;
    case IncidentKind::ShotsFired: return 40.0f + 40.0f * s;
    default: return 60.0f;
    }
}

const Incident* SecurityCentre::find(uint32_t id) const {
    for (const Incident& i : inc_) if (i.id == id) return &i;
    return nullptr;
}
int SecurityCentre::open() const {
    int n = 0;
    for (const Incident& i : inc_) n += i.state != Incident::Closed ? 1 : 0;
    return n;
}

uint32_t SecurityCentre::report(IncidentKind kind, glm::vec3 pos, float severity, float radius) {
    severity = std::clamp(severity, 0.0f, 1.0f);
    // (the same place as something being dealt with: one incident)
    for (Incident& i : inc_) {
        if (i.state == Incident::Closed || glm::distance(i.pos, pos) > kMerge + i.radius) continue;
        // (a report that changes nothing - the tenth shot of a burst, the same body seen again - is not logged)
        const bool news = severity > i.severity || (kind == IncidentKind::RoadCrater && i.kind == IncidentKind::Explosion) || radius > i.radius;
        if (severity > i.severity) { i.severity = severity; i.kind = kind; }
        else if (kind == IncidentKind::RoadCrater && i.kind == IncidentKind::Explosion) i.kind = kind;       // (the blast left a hole: that is what stays)
        if (radius > i.radius) { i.radius = radius; if (i.state != Incident::OnScene) i.pos = pos; }
        if (news) say("[security] incident %u: also reported as %s (severity %.2f) - one incident", i.id, incident_name(kind), double(severity));
        return i.id;
    }
    if (int(inc_.size()) >= kMax) {
        // (full: a closed one goes first, else the least bad one that still waits - never one a unit is on)
        int drop = -1;
        for (int k = 0; k < int(inc_.size()); ++k) if (inc_[size_t(k)].state == Incident::Closed) { drop = k; break; }
        if (drop < 0)
            for (int k = 0; k < int(inc_.size()); ++k)
                if (inc_[size_t(k)].state == Incident::Waiting && inc_[size_t(k)].severity < severity && (drop < 0 || inc_[size_t(k)].severity < inc_[size_t(drop)].severity)) drop = k;
        if (drop < 0) { say("[security] %s at (%.0f, %.0f) not taken: %d incidents are being dealt with", incident_name(kind), double(pos.x), double(pos.z), kMax); return 0; }
        inc_.erase(inc_.begin() + drop);
    }
    Incident n;
    n.id = next_id_++; n.kind = kind; n.pos = pos; n.severity = severity; n.radius = std::max(radius, 0.0f); n.time = clock_;
    inc_.push_back(n);
    say("[security] incident %u: %s at (%.0f, %.0f, %.0f), severity %.2f, radius %.1f m", n.id, incident_name(kind), double(pos.x), double(pos.y), double(pos.z), double(severity), double(n.radius));
    send(radio::Net::Police, radio::Say::Report, -1, pos, "All cars: " + std::string(said_of(kind)) + ", " + where(pos) + ".");
    return n.id;
}

void SecurityCentre::tick(float dt, const std::vector<SecUnit>& units, std::vector<SecOrder>& out, const Roads& roads) {
    clock_ += double(dt);
    const auto unit_of = [&](int id) -> const SecUnit* {
        for (const SecUnit& u : units) if (u.id == id) return &u;
        return nullptr;
    };
    // ---- who is on his post again
    for (const SecUnit& u : units) {
        const auto a = away_.find(u.id);
        if (u.posted && a != away_.end() && a->second) send(radio::net_of(u.type), radio::Say::Back, u.id, u.pos, name(u) + ", back at our post, " + where(u.pos) + ".");
        if (u.posted) away_[u.id] = false; else if (a != away_.end()) a->second = true;
    }
    // ---- each incident's story, from what its unit says
    for (Incident& i : inc_) {
        i.t_state += dt;
        if (i.state == Incident::Assigned || i.state == Incident::OnScene) {
            const SecUnit* u = unit_of(i.unit);
            if (i.state == Incident::Assigned) {
                if (u && u->state == 2) { i.state = Incident::OnScene; i.t_state = 0.0f; i.answered = true; say("[security] incident %u: unit %d on the scene, %.0f s after the report", i.id, i.unit, clock_ - i.time); send(radio::Net::Police, radio::Say::Arrived, i.unit, i.pos, name(*u) + ", we are there."); }
                else if (!u || !u->able || (u->state == 0 && i.t_state > 1.0f)) {      // (it no longer answers this call)
                    say("[security] incident %u: unit %d lost on its way - waiting again", i.id, i.unit);
                    i.state = Incident::Waiting; i.unit = -1; i.t_state = 0.0f;
                }
            } else if (!u || u->state == 0 || u->state == 1) {                         // (it has left the scene)
                say("[security] incident %u: closed, the scene was held %.0f s", i.id, double(i.t_state));
                if (u) send(radio::Net::Police, radio::Say::Over, i.unit, i.pos, name(*u) + ", all done " + where(i.pos) + ". Going back.");
                i.state = Incident::Closed; i.unit = -1; i.t_state = 0.0f;
            }
        } else if (i.state == Incident::Waiting && i.t_state > kGiveUp) {
            say("[security] incident %u: closed unanswered - nobody could be sent for %.0f s", i.id, double(kGiveUp));
            i.state = Incident::Closed; i.t_state = 0.0f;
        }
    }
    inc_.erase(std::remove_if(inc_.begin(), inc_.end(), [](const Incident& i) { return i.state == Incident::Closed && i.t_state > kKeepClosed; }), inc_.end());
    // ---- dispatch: the worst that waits first (then the oldest); the nearest unit that can go
    std::vector<int> taken;                                            // units given an order this tick
    for (;;) {
        Incident* w = nullptr;
        for (Incident& i : inc_) {
            if (i.state != Incident::Waiting || i.unit == -2) continue;
            if (!w || i.severity > w->severity + 1e-4f || (std::abs(i.severity - w->severity) <= 1e-4f && i.time < w->time)) w = &i;
        }
        if (!w) break;
        const SecUnit *best = nullptr, *next = nullptr; float bd = 1e30f, nd = 1e30f; Incident* robbed = nullptr;
        metres_.clear();
        if (roads && !roads(w->pos, units, metres_)) {                  // (how far each has to drive is being looked up)
            if (w->t_state < 5.0f) break;
            metres_.clear();
        }
        for (size_t k = 0; k < units.size(); ++k) {
            const SecUnit& u = units[k];
            if (u.type != Response::Patrol || !u.able || std::find(taken.begin(), taken.end(), u.id) != taken.end()) continue;
            Incident* its = nullptr;
            for (Incident& i : inc_) if (i.unit == u.id && (i.state == Incident::Assigned || i.state == Incident::OnScene)) its = &i;
            if (u.state == 1) {
                // (on its way to something lesser: it may be turned to this - by a clear margin, so calls do not flip)
                if (!its || its->state != Incident::Assigned || its->severity > w->severity - 0.25f) continue;
            } else if (u.state != 0 || its) continue;
            const float straight = glm::distance(u.pos, w->pos);
            const float d = cost(k < metres_.size() ? (metres_[k] < 1e8f ? metres_[k] : 1e6f + straight) : straight, u.posted) + (u.state == 1 ? 150.0f : 0.0f);      // (a free unit is preferred over turning one)
            if (d < bd) { if (best && best->state == 0) { nd = bd; next = best; } bd = d; best = &u; robbed = its; }
            else if (d < nd && u.state == 0) { nd = d; next = &u; }
        }
        if (!best) { w->unit = -2; continue; }                          // (nobody for it now: looked at again next tick)
        if (robbed) {
            say("[security] incident %u: unit %d is turned to incident %u (worse) - waiting again", robbed->id, best->id, w->id);
            robbed->state = Incident::Waiting; robbed->unit = -1; robbed->t_state = 0.0f;
        }
        w->state = Incident::Assigned; w->unit = best->id; w->t_state = 0.0f;
        taken.push_back(best->id);
        SecOrder o;
        o.what = SecOrder::Send; o.unit = best->id; o.incident = w->id; o.pos = w->pos;
        o.hold_s = hold_seconds(w->kind, w->severity);
        o.stand_off = w->radius + 30.0f;
        o.radius = w->radius;
        out.push_back(o);
        const auto order = [&](const SecUnit& u, float m) {
            send(radio::Net::Police, radio::Say::Send, -1, w->pos, name(u) + ", go to " + said_of(w->kind) + ", " + where(w->pos) + ".");
            send(radio::Net::Police, radio::Say::Copy, u.id, u.pos, name(u) + ", on our way, " + soon(m) + ".");
        };
        order(*best, std::min(bd, 9e5f));
        if (w->severity >= kTwoFrom && next && next != best && nd < 1e6f) {      // (bad: the next nearest too. It holds the scene and leaves as the first does)
            w->second = next->id; taken.push_back(next->id);
            SecOrder t = o; t.unit = next->id; t.stand_off += 9.0f;
            out.push_back(t);
            order(*next, nd);
        }
        say("[security] incident %u (%s): unit %d sent, %.0f m away; holds the scene %.0f s, stops %.0f m short", w->id, incident_name(w->kind), best->id, double(glm::distance(best->pos, w->pos)), double(o.hold_s), double(o.stand_off));
    }
    for (Incident& i : inc_) if (i.unit == -2) i.unit = -1;
}

void SecurityCentre::cannot(uint32_t incident) {
    for (Incident& i : inc_) {
        if (i.id != incident || i.state == Incident::Closed) continue;
        say("[security] incident %u: closed unanswered - the unit cannot get there (too far from the road it drives)", i.id);
        i.state = Incident::Closed; i.unit = -1; i.t_state = 0.0f;
    }
}

std::string SecurityCentre::report_line() const {
    int n[4] = { 0, 0, 0, 0 };
    for (const Incident& i : inc_) ++n[int(i.state)];
    char b[160];
    std::snprintf(b, sizeof(b), "incidents: %d waiting, %d driven to, %d held, %d closed lately", n[0], n[1], n[2], n[3]);
    return b;
}

}  // namespace vibe::npc
