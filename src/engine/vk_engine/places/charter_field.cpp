// NEO CITY'S AIRFIELD AT WORK (systems/charter.h; docs/systems/charter.md "The airport"): the lamps of its runway, taxiways and masts as points of light, and what
// the boards in its hall say - the flights that are really on their way (npc/charter.h).
//
//   THE LAMPS     stand in the airfield's own file, assets/sectors/neo-airfield/ground.col (tools/planet/neo_airport.py makes them with their posts):
//                 `rwy_light x y z colour, the way it shines (-1: all round), strength`; `papi x y z k`: red to who comes in too low, white to who comes
//                 too high; `flood x y z way`, `warn x y z` on the masts. The light they throw on what is near them is the package's (`lightin`).
//   THE BOARDS    `mark board` in assets/kits/neo/airhall.col says where each one's face is (tools/planet/neo_airhall.py `board`); the letters are board.font's,
//                 one mesh an ink, made again only when the text changes and while somebody is near enough to read it (as levels/city/code/bus_boards.cpp has it).
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/state/environment.h"

#include "engine/globe.h"
#include "engine/log.h"
#include "engine/place_marks.h"
#include "engine/resource.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace vibe {
std::vector<place_marks::Mark> place_marks_read(const char* uri, glm::vec3 base);      // (island_traffic.cpp)
namespace {
using R = npc::Regional;
using J = npc::CharterJet;
constexpr float kNear = 60.0f;                       // m: from further off nobody can read a board
constexpr glm::vec3 kHall = R::neo + glm::vec3(216.0f, 0.0f, 0.0f);      // (neo_airhall.py CX: the hall's model is made round it)
enum Ink { White, Cyan, Green, Amber, Dim, kInks };

glm::vec3 tint_of(char c) {      // (as the lamps of home's runway: tools/airfield)
    return c == 'r' ? glm::vec3(3.2f, 0.12f, 0.045f) : c == 'g' ? glm::vec3(0.09f, 2.7f, 0.63f) : c == 'b' ? glm::vec3(0.10f, 0.58f, 3.8f) : c == 'y' ? glm::vec3(2.9f, 1.45f, 0.18f) : glm::vec3(2.6f, 2.36f, 1.98f);
}
}  // namespace

// ------------------------------------------------------------------------------------------------ the lamps
void CharterSys::field_read() {
    field_read_ = true;
    std::ifstream f(res::resolve("assets/sectors/neo-airfield/ground.col"));
    std::string line, what;
    while (std::getline(f, line)) {
        if (line.empty() || (line[0] != 'r' && line[0] != 'p' && line[0] != 'f' && line[0] != 'w')) continue;
        std::istringstream in(line); FieldLamp l; std::string c; float way = -1.0f;
        if (!(in >> what >> l.p.x >> l.p.y >> l.p.z)) continue;
        if (what == "rwy_light") { if (!(in >> c >> way >> l.k)) continue; l.tint = tint_of(c[0]); l.kind = 0; if (l.k >= 1.4f && std::abs(l.p.x) < 0.1f && way == 180.0f) l.flash = l.p.z; }
        else if (what == "papi")  { in >> l.k; l.kind = 1; way = 180.0f; }
        else if (what == "flood") { in >> way; l.kind = 2; l.k = 3.4f; l.tint = glm::vec3(2.7f, 2.5f, 2.2f); }
        else if (what == "warn")  { l.kind = 3; l.k = 1.0f; l.tint = tint_of('r'); }
        else continue;
        l.way = way < 0.0f ? glm::vec2(0.0f) : glm::vec2(std::sin(glm::radians(way)), -std::cos(glm::radians(way)));
        l.p += R::neo;
        field_.push_back(l);
    }
    if (field_.empty()) log::warnf("[charter] no lamps in assets/sectors/neo-airfield/ground.col (tools/planet/neo_airport.py)");
}

void CharterSys::field_lamps(glm::vec3 eye, glm::vec3 fwd, float dusk, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow, float now) {
    constexpr float kFar = 9000.0f;      // (from the air one sees them long before the field)
    if (!here() || glm::distance(eye, R::neo) > kFar) return;
    if (!field_read_) field_read();
    for (const FieldLamp& l : field_) {
        const glm::vec3 v = l.p - eye;
        if (glm::dot(v, fwd) <= 0.0f || eye.y < l.p.y - 0.6f - (l.kind >= 2 ? 40.0f : 0.0f)) continue;
        const float d = std::max(glm::length(v), 0.1f);
        const float by_day = l.k < 1.25f ? 0.010f : 0.06f;      // (by day only the bright ones: the approach, the thresholds)
        float k = (l.kind == 1 ? 1.0f : l.k) * (by_day + (1.0f - by_day) * dusk) * (1.0f - glm::smoothstep(6500.0f, kFar, d));
        if (l.way != glm::vec2(0.0f)) k *= glm::smoothstep(-0.05f, l.kind == 1 ? 0.6f : 0.22f, -(v.x * l.way.x + v.z * l.way.y) / d);
        if (l.k >= 1.4f && l.kind == 0) k *= 1.0f - 0.80f * dusk;      // (five in a row, one bar behind the other: at night they ran into one sheet of light)
        glm::vec3 c = l.tint;
        float r = 0.098f, reach = 420.0f * std::max(l.k, 0.5f);
        if (l.kind == 1) {      // the box nearest the runway turns white last; at three degrees two are white
            const float up = glm::degrees(std::atan2(-v.y, glm::length(glm::vec2(v.x, v.z)))), at = 3.5f - l.k / 3.0f;
            c = glm::mix(tint_of('r') * 1.5f, tint_of('w') * 1.5f, glm::smoothstep(at - 0.04f, at + 0.04f, up));
            k = (0.55f + 0.45f * dusk) * (1.0f - glm::smoothstep(6500.0f, kFar, d)) * (k > 0.0f ? 1.0f : 0.0f);
            r = 0.16f; reach = 1400.0f;
        } else if (l.kind == 2) { k *= dusk; r = 0.55f; reach = 1500.0f; }
        else if (l.kind == 3) { r = 0.12f; reach = 900.0f; }
        else if (l.flash > 0.0f) {      // the flash that runs to the runway, twice a second: from the far end of the approach in
            const float t = std::fmod(now * 2.0f + (l.flash - 850.0f) / 420.0f, 1.0f);
            if (t < 0.07f && d > 60.0f) { c = glm::vec3(3.4f, 3.6f, 4.0f); k *= 1.0f + 6.0f * dusk; r = 0.2f; reach = 1500.0f; }
        }
        if (k < 0.001f) continue;
        glow(l.p - v * std::min(0.03f, 30.0f / d), r, 3.0f, reach, c * k);      // (a little nearer to the eye: far off its point of light is larger than its post is high, and the ground cut it in half)
    }
}

// ------------------------------------------------------------------------------------------------ the boards
void CharterSys::boards_setup() {
    boards_ready_ = true;
    std::ifstream f(res::resolve("assets/signal/board.font"));
    std::string line;
    font_.assign(128, {});
    while (std::getline(f, line)) {
        std::istringstream in(line); std::string what; int code = 0; Glyph g; glm::vec2 p;
        if (!(in >> what >> code >> g.adv) || what != "glyph" || code < 0 || code > 127) continue;
        while (in >> p.x >> p.y) g.tri.push_back(p);
        font_[size_t(code)] = std::move(g);
    }
    if (font_['A'].tri.empty()) { log::warnf("[charter] assets/signal/board.font missing (blender -b --python tools/signal/make_board_font.py)"); return; }
    for (const place_marks::Mark& m : place_marks_read("pkg:neo_kit/airhall.col", kHall)) {
        if (m.kind != "board") continue;
        const int what = m.name == "all" ? 0 : m.name == "few" ? -1 : m.name.rfind("gate", 0) == 0 ? std::atoi(m.name.c_str() + 4) : -2;
        if (what < -1 || what > R::gates) continue;
        auto p = std::find_if(boards_.begin(), boards_.end(), [&](const Board& b) { return b.what == what; });
        if (p == boards_.end()) { boards_.push_back({}); p = boards_.end() - 1; p->what = what; }
        const glm::vec3 to(m.fwd().x, 0.0f, m.fwd().y), right(-to.z, 0.0f, to.x);      // (the mark's yaw: the way who reads it looks)
        p->at.push_back(glm::mat4(glm::vec4(right, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-to, 0.0f), glm::vec4(m.p, 1.0f)));
    }
    log::infof("[charter] the boards in Neo City's hall: %zu texts", boards_.size());
}

float CharterSys::put(game::LevelMesh& m, const std::string& s, float x, float y, float cap, float align) const {
    float w = 0.0f;
    for (const char c : s) w += font_[size_t(c) & 127u].adv * cap;
    x -= align * w;
    for (const char c : s) {
        const Glyph& g = font_[size_t(c) & 127u];
        for (const glm::vec2& t : g.tri) {
            const glm::vec3 p(x + t.x * cap, y + t.y * cap, 0.004f);
            m.idx.push_back(uint32_t(m.verts.size()));
            m.verts.push_back({ p, glm::vec3(0.0f, 0.0f, 1.0f), p.x, p.y });
            m.bmin = glm::min(m.bmin, p); m.bmax = glm::max(m.bmax, p);
        }
        x += g.adv * cap;
    }
    return w;
}

// What a flight does, as its board says it.
std::string CharterSys::flight_says(const npc::CharterJet& j, bool arrives, int& ink) const {
    const auto min = [](float s) { return std::max(1, int(std::ceil(s / 60.0f))); };
    char b[32]; ink = White;
    if (arrives) {
        if (j.state == J::Flying && j.to == R::Neo) { const float s = j.eta(); if (s < 75.0f) { ink = Amber; return "Landing"; } std::snprintf(b, sizeof(b), "in %d min", min(s)); return b; }
        if (j.state == J::TaxiIn && j.field == R::Neo) { ink = Green; return "Landed"; }
        return {};
    }
    if (j.field != R::Neo) return {};
    if (j.state == J::TaxiOut) { ink = Dim; return "Departed"; }
    if (j.state != J::Parked) return {};
    if (j.t < R::call) { std::snprintf(b, sizeof(b), "in %d min", min(R::visit - j.t)); return b; }
    if (j.t < R::visit - 25.0f) { ink = Green; return "Boarding"; }
    ink = Amber; return j.t < R::visit ? "Last call" : "Closed";
}

void CharterSys::boards_tick(float dt) {
    if (!here() || (boards_look_ -= dt) > 0.0f) return;
    boards_look_ = 1.0f;
    const glm::vec3 eye = eng.player_.eye_position();
    if (glm::distance(eye, kHall) > 260.0f) return;
    if (!boards_ready_) boards_setup();
    const auto near_one = [&](const Board& p) { return std::any_of(p.at.begin(), p.at.end(), [&](const glm::mat4& M) { return glm::distance(glm::vec3(M[3]), eye) < kNear; }); };
    if (std::none_of(boards_.begin(), boards_.end(), near_one)) return;

    struct Row { int order = 0, ink = White, gate = 0; std::string no, says; };
    std::vector<Row> out, in;
    for (int k = 0; k < npc::CharterLine::kJets; ++k) {
        const J& j = line.jet[k];
        char no[16]; std::snprintf(no, sizeof(no), "GH %d", 801 + 2 * k);      // (an odd number to Vibe City, the even one after it back)
        Row r; r.no = no; r.gate = j.gate + 1; r.says = flight_says(j, false, r.ink);
        if (!r.says.empty()) { r.order = j.state == J::TaxiOut ? 9999 : int(R::visit - j.t); out.push_back(r); }
        std::snprintf(no, sizeof(no), "GH %d", 802 + 2 * k);
        r.no = no; r.says = flight_says(j, true, r.ink);
        if (!r.says.empty()) { r.order = j.state == J::TaxiIn ? -1 : int(j.eta()); in.push_back(r); }
    }
    for (auto* v : { &out, &in }) std::stable_sort(v->begin(), v->end(), [](const Row& a, const Row& b) { return a.order < b.order; });
    const int minute = eng.env_ ? eng.env_->local_minute : 0;
    char clock[8]; std::snprintf(clock, sizeof(clock), "%02d:%02d", minute / 60 % 24, minute % 60);

    for (Board& p : boards_) {
        if (!near_one(p)) continue;
        std::string text = p.what > 0 ? "" : clock;
        const auto add = [&](const std::vector<Row>& v) { for (const Row& r : v) text += '|' + r.no + char('0' + r.gate) + r.says; text += '#'; };
        const Row* mine = nullptr; bool comes = false;
        if (p.what > 0) {
            for (const Row& r : out) if (r.gate == p.what && r.order != 9999) mine = &r;
            if (!mine) for (const Row& r : in) if (r.gate == p.what) { mine = &r; comes = true; }
            text = mine ? mine->no + mine->says : "none";
        } else { add(out); if (p.what == 0) add(in); }
        if (text == p.text) continue;
        std::vector<game::LevelMesh> ink(kInks);
        const auto on = [&](int k) -> game::LevelMesh& { return ink[size_t(k)]; };
        const auto rule = [&](int k, float x0, float x1, float y, float h) {
            game::LevelMesh& m = on(k); const uint32_t i0 = uint32_t(m.verts.size());
            for (const glm::vec2 q : { glm::vec2(x0, y), glm::vec2(x1, y), glm::vec2(x1, y + h), glm::vec2(x0, y + h) }) { const glm::vec3 a(q, 0.004f); m.verts.push_back({ a, { 0.0f, 0.0f, 1.0f }, q.x, q.y }); m.bmin = glm::min(m.bmin, a); m.bmax = glm::max(m.bmax, a); }
            m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
        };
        if (p.what > 0) {                                    // over a gate: 3.4 x 0.95 m
            char g[4]; std::snprintf(g, sizeof(g), "%d", p.what);
            put(on(Cyan), g, 0.20f, 0.20f, 0.56f);
            rule(Cyan, 0.78f, 0.79f, 0.14f, 0.67f);
            if (mine) {
                put(on(White), comes ? "From Vibe City" : "Vibe City", 0.95f, 0.56f, 0.20f);
                put(on(Dim), mine->no, 0.95f, 0.20f, 0.13f);
                put(on(mine->ink), mine->says, 3.22f, 0.20f, 0.15f, 1.0f);
            } else put(on(Dim), "No flight", 0.95f, 0.40f, 0.16f);
        } else {                                             // over the desks: 6.4 x 2.0 m; both ways, in the middle: 9.6 x 3.0 m
            const bool all = p.what == 0;
            const float W = all ? 9.6f : 6.4f, k = all ? 1.0f : 0.80f, H = all ? 3.0f : 2.0f, pad = 0.30f * k;
            float y = H - 0.52f * k;
            put(on(White), clock, W - pad, y, 0.30f * k, 1.0f);
            const auto table = [&](const char* name, const std::vector<Row>& v, bool from, int rows) {
                put(on(Cyan), name, pad, y, 0.26f * k); y -= 0.16f * k; rule(Cyan, pad, W - pad, y, 0.012f); y -= 0.32f * k;
                for (int i = 0; i < rows; ++i, y -= 0.34f * k) {
                    if (i >= int(v.size())) { if (i == 0) put(on(Dim), from ? "No flight on its way" : "Next flight when an aircraft is in", pad, y, 0.17f * k); continue; }
                    const Row& r = v[size_t(i)]; const float cap = 0.19f * k; const int body = r.ink == Dim ? Dim : White;
                    put(on(body), r.no, pad, y, cap); put(on(body), "Vibe City", W * 0.215f, y, cap); put(on(Dim), "Gate", W * 0.53f, y, cap * 0.8f);
                    put(on(body), std::to_string(r.gate), W * 0.625f, y, cap, 0.5f); put(on(r.ink), r.says, W - pad, y, cap, 1.0f);
                }
            };
            table("Departures", out, false, all ? 3 : 3);
            if (all) { y -= 0.10f; table("Arrivals", in, true, 2); }
        }
        p.text = text;
        board_write(p, ink);
    }
}

void CharterSys::board_write(Board& p, const std::vector<game::LevelMesh>& ink) {
    static const glm::vec3 kGlow[kInks] = { { 1.08f, 1.13f, 1.19f }, { 0.10f, 0.95f, 1.25f }, { 0.16f, 1.50f, 0.62f }, { 1.60f, 0.72f, 0.06f }, { 0.36f, 0.44f, 0.52f } };
    static const glm::vec3 kTint[kInks] = { { 0.94f, 0.97f, 1.0f }, { 0.10f, 0.80f, 1.0f }, { 0.10f, 1.0f, 0.42f }, { 1.0f, 0.55f, 0.05f }, { 0.42f, 0.50f, 0.58f } };
    GpuAsyncBatch uploads(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);
    eng.sys<PackagesSys>().destroy_mesh_parts(p.ink);
    p.ink.clear(); p.shown.clear();
    for (size_t k = 0; k < ink.size(); ++k) {
        if (ink[k].idx.empty()) continue;
        game::LevelMesh m = ink[k];
        m.tex_albedo = m.tex_normal = -1; m.relief = 0.0f;
        m.emissive = kGlow[k]; m.tint = m.fallback = kTint[k];
        m.full_emissive = m.lit_by_day = true;
        p.ink.push_back(eng.sys<PackagesSys>().make_mesh_part(m));
    }
    for (const glm::mat4& M : p.at)
        for (const CastleMeshGpu& g : p.ink) {
            CastleMeshGpu c = g;
            c.xf = c.xf_prev = M;
            const glm::vec3 a(M * glm::vec4(g.bmin, 1.0f)), b(M * glm::vec4(g.bmax, 1.0f));
            c.bmin = glm::min(a, b) - 0.02f; c.bmax = glm::max(a, b) + 0.02f;
            p.shown.push_back(c);
        }
}

void CharterSys::board_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (boards_.empty() || !here()) return;
    const glm::vec3 eye = eng.player_.eye_position();
    for (const Board& p : boards_) {
        const size_t n = p.shown.size() / std::max<size_t>(p.at.size(), 1);
        for (size_t b = 0; b < p.at.size(); ++b) {
            const glm::vec3 d = eye - glm::vec3(p.at[b][3]);
            if (glm::dot(d, d) > kNear * kNear || glm::dot(d, glm::vec3(p.at[b][2])) < -6.0f) continue;      // (its back; the camera may stand some metres behind him)
            for (size_t k = 0; k < n; ++k) out.push_back(&p.shown[b * n + k]);
        }
    }
}

void CharterSys::boards_destroy() {
    for (Board& p : boards_) eng.sys<PackagesSys>().destroy_mesh_parts(p.ink);
    boards_.clear(); boards_ready_ = false;
}

}  // namespace vibe
