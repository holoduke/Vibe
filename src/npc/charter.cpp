#include "npc/charter.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace vibe::npc {
namespace {
constexpr float kPi = 3.14159265f, kH = JetBody::kStep;
float toward(float x, float to, float by) { return x < to ? std::min(to, x + by) : std::max(to, x - by); }
glm::dvec2 dir(float yaw) { return {std::sin(double(yaw)), -std::cos(double(yaw))}; }
constexpr float kHomeY = Regional::ground;
}

// The paving: home's falls one in a hundred along the runway to the west (engine/airfield.h), Neo City's is level. Elsewhere: far down.
JetGround CharterMap::ground(float x, float z) {
    JetGround g;
    if (x < -20000.f) g.y = std::abs(x - Regional::neo.x) < 700.f && std::abs(z - Regional::neo.z) < 1500.f ? Regional::neo.y : -1000.f;
    else if (std::abs(x - 780.f) < 1500.f && std::abs(z + 330.f) < 700.f) {
        g.y = kHomeY + .01f * std::clamp(1000.f - x, 0.f, 900.f);
        if (x > 100.f && x < 1000.f) g.up = glm::normalize(glm::vec3(.01f, 1.f, 0.f));
    } else g.y = -1000.f;
    return g;
}

CharterMap::CharterMap() {
    using R = Regional;
    const double b = JetBody::kBase, m = JetBody::kMainZ;
    // --- home: runway 27, landed on and left to the west; the turn at its end and back along it; connector A; the stand
    Aerodrome& H = field[R::Home];
    H.runway = {{1380, kHomeY, -330}, -.5f * kPi, 1200, 300};
    H.exit_at = 850; H.from = 700;
    {
        const glm::vec3 st = R::stand(R::Home, 0);
        const double z = -330;
        GroundWay in({1380 - H.from, z}, -.5f * kPi);
        // (a loop on the runway's 45 m: over to the north side, round by the south, back to the middle)
        in.forward({{560, z, 40, 11}, {500, z - 8.5, 40, 8}, {470, z - 8.5, 0, 6}, {456, z - 8.5, 11.9, 5}, {456, z + 15.3, 11.9, 5}, {500, z + 15.3, 40, 6}, {560, z, 40, 8}, {1300, z, 20, 13.5},
                    {1300, st.z + m - b, 0, 7}});
        in.settle({st.x, st.z + m}, 0, 40).done();
        in.hold = in.find_z(-352, 600) - 3.f;
        H.in.push_back(std::move(in));
        GroundWay out({st.x, st.z + m}, 0);
        out.back({{1300, -478, 11, 1.6f}, {1278, -478, 0, 1.6f}});
        out.forward({{1300, -478, 14, 3}, {1300, -330, 20, 9}, {1262, -330, 0, 7}});
        out.settle({1270, -330}, -.5f * kPi, 8).done();
        out.hold = out.find_z(-358, 40) - 2.f;
        H.out.push_back(std::move(out));
    }
    // --- Neo City: landed on and left to the north; rapid exit into the taxiway, down it, a turn before the hall, past the stands
    Aerodrome& N = field[R::Neo];
    const double X = R::neo.x, Z = R::neo.z;
    N.runway = {{X, R::neo.y, Z + 850}, 0.f, 1700, 300};
    N.exit_at = 960; N.from = 820;
    for (int g = 0; g < R::gates; ++g) {
        const glm::vec3 st = R::stand(R::Neo, g);
        const double lane = X + 112, taxi = X + 70;
        GroundWay in({X, Z + 850 - N.from}, 0);
        in.forward({{X, Z - 195, 35, 11}, {taxi, Z - 195, 35, 6}, {taxi, Z + 170, 21, 12}, {lane, Z + 170, 21, 6}, {lane, st.z + 47, 24, 6}, {st.x, st.z + 21, 15, 4.5f}, {st.x, st.z + m - b, 0, 3.5f}});
        in.settle({st.x, st.z + m}, 0, 22).done();
        N.in.push_back(std::move(in));
        GroundWay out({st.x, st.z + m}, 0);
        out.forward({{st.x, st.z - 26, 15, 4}, {lane, st.z - 52, 24, 5}, {lane, Z - 170, 21, 7}, {taxi, Z - 170, 21, 6}, {taxi, Z + 838, 35, 14}, {X, Z + 838, 35, 7}, {X, Z + 770, 0, 6}});
        out.settle({X, Z + 780}, 0, 10).done();
        out.hold = out.find_z(Z + 768, 300) - 2.f;
        N.out.push_back(std::move(out));
    }
    // --- through the air (y: over the sea's zero; the mountains between reach 1110 m)
    N.arrive = AirWay::through({{1380, -330, 60, 66}, {200, -330, 80, 110}, {-9200, -300, 140, 1290}, {-11800, 500, 148, 1420}, {-23940, 6900, 76, 400}}, &N.runway);
    H.arrive = AirWay::through({{X, 1250, 60, 59}, {X, -200, 80, 140}, {X, -6000, 112, 660}, {-13500, -4600, 140, 1390}, {-10500, -4200, 148, 1390}, {6300, -3500, 76, 420}, {6300, -330, 76, 340}}, &H.runway);
    H.ring_at = 0;
    for (double s = 0; s < H.arrive.length(); s += 20) if (H.arrive.point(s).p.x > -6500 && H.arrive.point(s).p.z < -3000) { H.ring_at = s; break; }
    H.circuit = AirWay::through({{1380, -330, 60, 66}, {200, -330, 76, 120}, {-3200, -330, 84, 520}, {-3200, -3700, 84, 560}, {6300, -3700, 76, 430}, {6300, -330, 76, 340}}, &H.runway);
    N.circuit = AirWay::through({{X, 1250, 60, 59}, {X, -400, 76, 130}, {X, -3300, 84, 480}, {X - 3600, -3300, 84, 500}, {X - 3600, 6900, 76, 430}, {X, 6900, 76, 400}}, &N.runway);
}
const CharterMap& CharterMap::the() { static const CharterMap m; return m; }

double CharterJet::left() const { return state == Flying ? std::max(0.0, way()->length() - pilot.along) + (ringing ? CharterMap::the().field[to].arrive.length() - CharterMap::the().field[to].ring_at : 0) : 1e9; }
float CharterJet::eta() const { const double l = left(); return float(std::min(l, 9000.0) / 72.0 + std::max(0.0, l - 9000.0) / 118.0); }

void CharterJet::park(Field f, int g) {
    state = Parked; field = from = f; to = f == Home ? Neo : Home; gate = g;
    committed = ringing = round = false; s = pace = pull = hang = 0;
    phase = Away;      // (also from one stand to another)
    start(Stand);
    body = {}; body.place(glm::dvec3(p), 0, CharterMap::ground(p.x, p.z));
    body.want = {}; body.want.brake = 1; body.want.engine[0] = body.want.engine[1] = false;
    show();
}

void CharterJet::fly(double along) {
    state = Flying; from = to == Home ? Neo : Home; ++journey; committed = ringing = round = false;
    const auto& w = CharterMap::the().field[to].arrive; const auto a = w.point(along);
    body = {}; body.cg = a.p + glm::dvec3(0, JetBody::kCg.y, 0);
    body.turn = glm::angleAxis(-a.yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(std::atan(a.grade) + .02f, glm::vec3(1, 0, 0));
    body.vel = glm::vec3(std::sin(a.yaw), a.grade, -std::cos(a.yaw)) * a.v;
    body.gear = 0; body.want = {}; body.want.gear = 0; body.n1[0] = body.n1[1] = .6f;
    pilot = {}; pilot.doing = JetPilot::OnWay; pilot.along = along; pilot.t = 60;
    phase = Cruise; t = 0;
    show();
}

void CharterJet::show() {
    const Phase was = phase;
    if (state != Parked) { p = body.origin(); turn = body.turn; yaw = body.yaw(); pitch = body.pitch(); roll = body.roll(); velocity = body.vel; }
    v = state == Parked ? 0 : body.ground_speed();
    for (int i = 0; i < 2; ++i) n1[i] = body.n1[i];
    reverse = body.reverse; wheels = body.gear; flaps = body.flap; brakes = body.spoiler;
    field = p.x < -11500.f ? Neo : Home;
    const float g = CharterMap::ground(p.x, p.z).y;
    above = state == Flying && body.flying() ? std::max(0.f, p.y - (g > -500.f ? g : field == Neo ? neo.y : ground)) : 0;
    if (state == TaxiIn || state == TaxiOut) {
        const auto& F = CharterMap::the().field[field]; const GroundWay& w = state == TaxiIn ? F.in[size_t(gate)] : F.out[size_t(gate)];
        const auto a = w.point(s);
        if (state == TaxiIn) phase = field == Home ? s < 235.f ? Roll : s < 330.f ? Turn : s < w.hold ? Backtrack : p.z > -390.f ? Exit : Apron : s < 230.f ? Exit : s < w.length() - 90.f ? Backtrack : Apron;
        else phase = a.back ? Push : LineUp;
    } else if (state == Flying) switch (pilot.doing) {
        case JetPilot::Standing: case JetPilot::RunUp: phase = Depart; break;
        case JetPilot::TakeOff: phase = body.flying() ? Climb : Depart; break;
        case JetPilot::OnWay: phase = round ? Missed : left() < 9000.0 ? Approach : pilot.along < 9000.0 && !ringing && from == field ? Climb : Cruise; break;
        case JetPilot::Final: case JetPilot::Flare: phase = Approach; break;
        case JetPilot::Rollout: phase = Roll; break;
        case JetPilot::GoAround: phase = Missed; break;
    }
    if (phase != was && phase != Stand && state != Parked) t = 0;
}

// ---------------------------------------------------------------------------------------------- the three together
void CharterLine::begin() {
    jet[0].arrivals = jet[1].arrivals = jet[2].arrivals = 0;
    jet[0].park(Regional::Home, 0);
    jet[1].park(Regional::Neo, 1); jet[1].t = Regional::call - 20.f;
    jet[2].to = Regional::Neo; jet[2].gate = 0; jet[2].fly(12500);
    for (auto& j : jet) { j.journey = 1; j.arrivals = 1; }
}

void CharterLine::choose(glm::vec3 at) {
    if (const int k = aboard(); k >= 0) { shown = k; return; }
    float best = 1e18f; int who = shown;
    for (int k = 0; k < kJets; ++k) {
        const float d = glm::distance(jet[k].p, at) * (k == shown ? .8f : 1.f);      // (not to and fro between two)
        if (d < best) { best = d; who = k; }
    }
    shown = who;
}

bool CharterLine::home_moving() const { for (const auto& j : jet) if (j.field == Regional::Home && (j.state == CharterJet::TaxiIn || j.state == CharterJet::TaxiOut || (j.state == CharterJet::Flying && j.phase == Regional::Roll))) return true; return false; }
bool CharterLine::home_final() const { for (const auto& j : jet) if (j.state == CharterJet::Flying && j.to == Regional::Home && j.committed && j.left() < 5200.0 && j.phase == Regional::Approach) return true; return false; }
bool CharterLine::home_leaves() const { for (const auto& j : jet) if (j.state == CharterJet::Parked && j.field == Regional::Home && j.t >= Regional::visit) return true; return false; }
bool CharterLine::home_holds() const {
    for (const auto& j : jet) if (j.field == Regional::Home) {
        if (j.state == CharterJet::TaxiIn || j.state == CharterJet::TaxiOut || j.phase == Regional::Roll || j.phase == Regional::Depart) return true;
        if (j.phase == Regional::Climb && j.above < 65.f) return true;
        if (j.phase == Regional::Missed && j.above < 65.f) return true;
    }
    return false;
}

// Nobody of ours on it, nor about to come down on it.
bool CharterLine::runway_free(Regional::Field f, const CharterJet& me) const {
    if (f == Regional::Home && !home.runway) return false;
    const auto& F = CharterMap::the().field[f];
    const bool comes = me.state == CharterJet::Flying;
    for (const auto& j : jet) {
        if (&j == &me) continue;
        // (home has one stand and one way to it: who comes down gives way to who is still on it)
        if (f == Regional::Home && comes && j.field == f && (j.state == CharterJet::Parked || j.state == CharterJet::TaxiOut)) return false;
        if (j.state == CharterJet::Flying) {
            if (j.to == f && j.committed && j.left() < (comes ? me.left() : f == Regional::Home ? 1700.0 : 3600.0)) return false;
            if (j.field == f && (j.phase == Regional::Depart || j.phase == Regional::Roll || (j.phase == Regional::Climb && j.above < 40.f))) return false;
        } else if (j.field == f && (j.state == CharterJet::TaxiIn ? std::abs(F.runway.of(glm::dvec3(j.p)).y) < 34.0 || f == Regional::Home
                                                                  : j.state == CharterJet::TaxiOut && j.s > F.out[size_t(j.gate)].hold + 1.f)) return false;
    }
    return true;
}

// Whether home's stand will be free when somebody who leaves Neo City now gets there.
bool CharterLine::room_at_home(const CharterJet& me) const {
    float busy = 0;
    for (const auto& j : jet) {
        if (&j == &me) continue;
        float until = 0;
        // (s, as they were flown: from the touch to the stand 143; from the doors here to the touch there 600)
        constexpr float in = 143.f, over = 600.f, stay = Regional::visit + 8.f;
        if (j.state == CharterJet::Flying && j.to == Regional::Home) until = j.eta() + in + stay;
        else if (j.field == Regional::Home && j.state == CharterJet::TaxiIn) until = in + stay;
        else if (j.field == Regional::Home && j.state == CharterJet::Parked) until = std::max(0.f, Regional::visit - j.t) + 8.f;
        else if (j.field == Regional::Neo && j.state == CharterJet::TaxiOut) until = over - j.t + in + stay;
        else if (j.field == Regional::Neo && j.state == CharterJet::Parked && j.t > Regional::call + 1.f) until = Regional::visit - j.t + over + in + stay;
        busy = std::max(busy, until);
    }
    // (from the call to board until it has to know whether it may come down: the boarding, the taxiway, the mountains)
    return busy < Regional::visit - Regional::call + 170.f + 208.f - 20.f;
}

// Nobody else rolls in the way: the next metres of it, as far as it takes to stop, and a wing's width.
bool CharterLine::ahead_free(const CharterJet& me, const GroundWay& w) const {
    const float reach = 26.f + .9f * me.pace * me.pace;
    for (const auto& j : jet) {
        if (&j == &me || j.field != me.field || j.state == CharterJet::Parked || (j.state == CharterJet::Flying && j.above > 15.f)) continue;
        if (glm::distance(j.p, me.p) > reach + 40.f) continue;
        // (two that wait for each other: the one with the lower number goes)
        for (float s = me.s + 6.f; s < std::min(w.length(), me.s + reach); s += 3.f) {
            const auto a = w.point(s).mains;
            if (glm::length(glm::dvec2(j.p.x, j.p.z) - a) < 21.0) {
                const glm::dvec2 to_me = glm::dvec2(me.p.x, me.p.z) - glm::dvec2(j.p.x, j.p.z);
                const bool it_waits_for_me = glm::dot(dir(j.yaw), to_me) > 0 && j.pace < .1f;
                if (!(it_waits_for_me && &me < &j)) return false;
            }
        }
    }
    return true;
}

// Along the ground's way: as fast as it is comfortable there, and no faster than it can stop before a line that is closed.
void CharterLine::drive(CharterJet& j, const GroundWay& w, bool stop, float h) {
    const float a = .75f, end = w.length();
    float most = w.point(j.s + std::max(.3f, .55f * j.pace)).v;
    if (end - j.s < 8.f) most = std::min(most, std::max(.16f, std::sqrt(1.24f * std::max(0.f, end - j.s))));
    const auto here = w.point(j.s);
    most = std::max(most, here.back ? .25f : .16f);                                        // (never quite nothing: between two legs, at the very end)
    if (stop && j.s <= w.hold) most = std::min(most, std::sqrt(2.f * a * std::max(0.f, w.hold - j.s - .3f)));
    j.going += h;
    if (j.state == CharterJet::TaxiOut && j.t < 7.f && j.s < .1f) most = 0;                // (the fans first)
    const float want = std::clamp((most - j.pace) / .45f, -1.5f, here.back ? .35f : .72f);
    j.pull = toward(j.pull, want, (want < j.pull ? 2.6f : 1.1f) * h);
    j.pace = std::max(0.f, j.pace + j.pull * h);
    if (most <= 0.f && j.pace < .06f) { j.pace = 0; j.pull = std::max(j.pull, 0.f); }
    j.s = std::min(end, j.s + j.pace * h);
    const auto p = w.point(j.s);
    const float keep = std::exp(-j.pace * h / 11.f);
    j.off *= double(keep); j.off_yaw *= keep;
    const float v = (p.back ? -1.f : 1.f) * j.pace * p.share, rate = p.bend * j.pace;
    auto& W = j.body.want;
    W.steer = j.pace > .02f || std::abs(j.body.steer) > .3f ? std::atan2(JetBody::kBase * p.bend * (p.back ? -1.f : 1.f), std::max(p.share, .05f)) : 0.f;
    // (out at the stand already, in again on the way in: whoever stands there sees it go)
    W.flap = j.state == CharterJet::TaxiOut && j.going > 4.f ? .4f : 0.f; W.spoiler = 0; W.reverse = 0; W.gear = 1;
    // Controls, full and free: as it sets off, each once all the way to either side.
    const auto swing = [&](float from) { const float u = (j.going - from) / 3.2f; return j.state == CharterJet::TaxiOut && u > 0.f && u < 1.f ? std::sin(6.2831853f * u) : 0.f; };
    W.aileron = swing(2.f); W.elevator = swing(5.4f); W.rudder = swing(8.8f);
    W.brake = j.pull < -.2f ? .3f : 0.f;
    // What the fans do: more to get it rolling than to keep it so, and more in a bend.
    const float n = j.pull < -.35f || j.pace < .02f ? JetBody::kIdle : JetBody::kIdle + .008f * j.pace + .30f * std::abs(rate) + .13f * std::max(j.pull, 0.f) + (j.pace < 2.f && j.pull > .02f ? .05f : 0.f);
    W.throttle = p.back ? 0.f : (n - JetBody::kIdle) / (1.f - JetBody::kIdle);
    j.body.guide(CharterMap::ground, p.mains + j.off, p.yaw + j.off_yaw, v, j.pull * (p.back ? -1.f : 1.f), rate);
}

void CharterLine::one(CharterJet& j, float h) {
    const CharterMap& map = CharterMap::the();
    j.t += j.state == CharterJet::Parked ? 0.f : h;
    switch (j.state) {
    case CharterJet::Parked: {
        // (it stands where its stairs and its passengers have it; the engines run down, and come up again before it goes)
        j.hang += h;
        auto& W = j.body.want; const bool on = (j.t >= Regional::visit && j.field == Regional::Neo) || j.hang < 5.f * float(j.journey > 1);
        W.engine[0] = W.engine[1] = on; W.throttle = 0; W.brake = 1; W.steer = 0;
        for (int i = 0; i < 2; ++i) { const float to = on ? JetBody::kIdle : 0.f; j.body.n1[i] += (to - j.body.n1[i]) * (1.f - std::exp(-h / 2.6f)); }
        if (j.t < Regional::visit) break;
        const bool clear = j.field == Regional::Home ? home.way && runway_free(Regional::Home, j) : true;
        bool other = false;      // (one is about to come in here)
        for (const auto& k : jet) if (&k != &j && ((k.state == CharterJet::Flying && k.to == j.field && k.committed && k.left() < (j.field == Regional::Home ? 5200.0 : 7000.0)) || (k.field == j.field && (k.state == CharterJet::TaxiIn || k.state == CharterJet::TaxiOut) && (j.field == Regional::Home || k.s < 330.f || k.state == CharterJet::TaxiIn)))) other = true;
        if (!clear || other || j.visitor) break;
        j.state = CharterJet::TaxiOut; j.s = j.pace = j.pull = 0; j.off = {}; j.off_yaw = 0; j.t = j.going = 0; ++j.journey;
        j.from = j.field; j.to = j.field == Regional::Home ? Regional::Neo : Regional::Home;
        break; }

    case CharterJet::TaxiOut: {
        const auto& F = map.field[j.field]; const GroundWay& w = F.out[size_t(j.gate)];
        // (home's pushback: the right engine first, then the left)
        for (int i = 0; i < 2; ++i) j.body.want.engine[i] = j.field == Regional::Neo || j.t > (i ? .5f : 4.3f) || j.s > 12.f;
        const bool home_way = j.field != Regional::Home || home.way;
        const bool stop = !home_way || !runway_free(j.field, j);
        if (j.s < w.hold && ((j.field == Regional::Home && !home_way) || !ahead_free(j, w))) {      // (somebody stands in the way: at once)
            j.pull = toward(j.pull, -1.4f, 3.f * h); j.pace = std::max(0.f, j.pace + j.pull * h);
            const float s = j.s; const float keep = j.pull; drive(j, w, true, 0.f); j.s = std::min(w.length(), s + j.pace * h); j.pull = keep;
            const auto p = w.point(j.s); j.body.guide(CharterMap::ground, p.mains, p.yaw, (p.back ? -1.f : 1.f) * j.pace * p.share, j.pace > 0 ? j.pull : 0.f, p.bend * j.pace);
        } else drive(j, w, stop, h);
        if (j.s >= w.length() - .06f) {
            j.state = CharterJet::Flying; j.pace = 0; j.round = j.ringing = j.committed = false;
            j.pilot = {}; j.pilot.take_off(j.body);
        }
        break; }

    case CharterJet::Flying: {
        const auto& A = map.field[j.from]; const auto& B = map.field[j.to];
        // (a runway home shares with others: not before it is theirs)
        j.pilot.ready = true;
        if (!j.committed && !j.ringing && j.pilot.doing == JetPilot::OnWay && (j.round || j.to == Regional::Neo ? j.left() < 9000.0 : j.pilot.along >= B.ring_at)) {
            bool room = true;
            if (j.to == Regional::Home) { for (const auto& k : jet) if (&k != &j && ((k.field == Regional::Home && (k.state == CharterJet::Parked || k.state == CharterJet::TaxiIn || (k.state == CharterJet::Flying && k.phase == Regional::Roll))) || (k.state == CharterJet::Flying && k.to == Regional::Home && k.committed))) room = false; }
            else {      // (a stand nobody has, nor is on his way to)
                int free = -1;
                for (int g : {1, 2, 0}) { bool taken = false; for (const auto& k : jet) if (&k != &j && ((k.field == Regional::Neo && k.state != CharterJet::Flying && k.gate == g && !(k.state == CharterJet::TaxiOut && k.s > 90.f)) || (k.state == CharterJet::Flying && k.to == Regional::Neo && k.committed && k.gate == g))) taken = true; if (!taken) { free = g; break; } }
                if (free >= 0) j.gate = free; else room = false;
            }
            if (room) {
                j.committed = true;
                if (j.to == Regional::Home) j.gate = 0;
                // Who waits there and who is in it are two groups: seen by nobody, they are told apart now.
                for (const auto& k : jet) if (&k != &j && k.state == CharterJet::Parked && k.field == j.to && !j.passenger) { j.arrivals += (j.arrivals ^ k.arrivals) & 1u; break; }
            } else if (j.to == Regional::Home && !j.round) {      // once round, and look again
                const auto at = B.arrive.point(B.ring_at); const double r = 2300;
                j.ring = {};
                const int n = int(2 * kPi * r / AirWay::kStep); const glm::dvec2 f = dir(at.yaw), left(f.y, -f.x);
                for (int i = 0; i <= n; ++i) {
                    const double w = double(i) * AirWay::kStep / r; const glm::dvec2 q = left * (r * (1 - std::cos(w))) + f * (r * std::sin(w));
                    j.ring.at.push_back({at.p + glm::dvec3(q.x, 0, q.y), at.yaw - float(w), -1.f / float(r), 0.f, 96.f});
                }
                j.ringing = true; ++j.rings; j.pilot.along = 0;
            }
        }
        if (j.ringing && j.pilot.along >= j.ring.length() - 25.0) { j.ringing = false; j.pilot.along = B.ring_at; }
        j.pilot.lands = !j.ringing;
        j.pilot.clear = j.committed && runway_free(j.to, j) && (j.to != Regional::Home || home.way);
        j.pilot.exit_at = B.exit_at;
        const AirWay& w = *j.way();
        // (a landing broken off: straight on up, then the circuit)
        if (j.pilot.doing == JetPilot::GoAround && j.above > 110.f) {
            j.round = true; j.committed = false; j.pilot.doing = JetPilot::OnWay; j.pilot.t = 0;
            double best = 1e18; for (double s = 0; s < B.circuit.length() * .5; s += AirWay::kStep) { const auto q = B.circuit.point(s).p - j.body.cg; const double d = q.x * q.x + q.z * q.z; if (d < best) { best = d; j.pilot.along = s; } }
        }
        const float low = std::clamp((j.above + 6.f) / 40.f, .3f, 1.f);
        const glm::vec3 air = wind * low + gust_ * glm::vec3(1, low, 1) * std::clamp(low + .2f, 0.f, 1.f);
        j.pilot.step(j.body, A.runway, B.runway, *j.way(), CharterMap::ground, air);
        (void)w;
        j.body.step(CharterMap::ground, air);
        // Slow enough, and past where the ground's line begins: on along that.
        if (j.pilot.doing == JetPilot::Rollout && j.body.leg[0].down && j.body.ground_speed() < JetPilot::kTaxi + .3f) {
            const GroundWay& g = B.in[size_t(j.gate)];
            const glm::dvec3 mains(j.body.world({0, 0, JetBody::kMainZ}));
            const double along = B.runway.of(mains).x;
            if (along > B.from) {
                j.s = std::min(float(along - B.from), B.exit_at - float(B.from));
                const auto p = g.point(j.s);
                j.off = glm::dvec2(mains.x, mains.z) - p.mains; j.off_yaw = std::remainder(j.body.yaw() - p.yaw, 2.f * kPi);
                j.pace = j.body.ground_speed(); j.pull = -1.2f; j.state = CharterJet::TaxiIn; j.field = j.to; j.t = 0;
            }
        }
        break; }

    case CharterJet::TaxiIn: {
        const auto& F = map.field[j.field]; const GroundWay& w = F.in[size_t(j.gate)];
        const bool stop = j.field == Regional::Home && !home.way;
        drive(j, w, stop || !ahead_free(j, w), h);
        if (j.s >= w.length() - .04f && j.pace < .3f) {
            const float n0 = j.body.n1[0], n1 = j.body.n1[1]; const auto turned = std::array{j.body.leg[0].turned, j.body.leg[1].turned, j.body.leg[2].turned};
            const Regional::Field f = j.field; const int g = j.gate;
            j.park(f, g);
            j.body.n1[0] = n0; j.body.n1[1] = n1; for (int i = 0; i < 3; ++i) j.body.leg[i].turned = turned[size_t(i)];
        }
        break; }
    }
}

void CharterLine::step(float dt) {
    CharterMap::the();
    acc_ += std::clamp(dt, 0.f, .5f);
    const int n = int(acc_ / kH); acc_ -= float(n) * kH;
    if (n <= 0) return;
    // The air is never quite still: gusts of a few seconds, stronger with the wind.
    const auto rnd = [&] { seed_ = seed_ * 1664525u + 1013904223u; return float(seed_ >> 8) / 8388608.f - 1.f; };
    const float amp = .25f + .11f * glm::length(wind);
    for (int k = 0; k < n; ++k) {
        gust_ += (glm::vec3(rnd() * 14.f, rnd() * 9.f, rnd() * 14.f) * amp - gust_ * glm::vec3(.4f, .7f, .4f)) * kH;
        for (auto& j : jet) one(j, kH);
    }
    const float h = float(n) * kH;
    for (auto& j : jet) {
        if (j.state == CharterJet::Parked) { j.go = j.field == Regional::Home || room_at_home(j); j.stay(h, j.go); }
        j.show();
    }
}

}  // namespace vibe::npc
