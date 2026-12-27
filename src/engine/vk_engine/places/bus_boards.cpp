// THE BUS STATION'S LIVE BOARDS (2026-12-27, the owner: "make the schedule boards much more modern and nicer"): the departures boards and
// the sign over each bay say which bus goes when, from which bay - the buses that are really on their way (npc::World::bus_due).
//
//   THE BOARD     case, glass, heading, column names, the bay's number: the place's own mesh (tools/airfield/make_air_gate.py), which also
//                 says where each one hangs: `mark board` in gate.col (engine/place_marks.h).
//   THE LETTERING one mesh an ink, laid out here from the outlines in levels/city/signal/board.font (tools/signal/make_board_font.py) and made
//                 again only when what it says changes - every ten seconds or so -, and only while somebody is near enough to read it.
//                 All boards of a kind show the same mesh.
#include "engine/vk_engine/systems/bus_boards.h"

#include "engine/airfield.h"
#include "engine/bus_station.h"
#include "engine/gate_sites.h"
#include "engine/island_traffic.h"
#include "engine/log.h"
#include "engine/place_marks.h"
#include "engine/resource.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/world_places.h"
#include "npc/npc.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace vibe {

namespace {
constexpr float kNear = 55.0f;          // m: from further off nobody can read it
constexpr int   kRows = 5;
// The departures board (make_air_gate.py `departures`: the same numbers)
constexpr float kW = 2.90f, kRowTop = 0.830f, kRowH = 0.148f, kPad = 0.10f, kTowards = 0.47f, kBayX = 2.13f, kCap = 0.068f, kClockY = 1.040f;
// A bay's sign
constexpr float kBayW = 1.90f, kBayText = 0.56f, kBayLine = 0.115f;

const char* line_name(bool north) { return north ? "C1" : "C2"; }
const char* towards(bool north) { return north ? "Quarry, Kestrel Court" : "Launch Site, Kestrel Court"; }

void pill(game::LevelMesh& m, float x0, float y0, float x1, float y1, float r) {
    const glm::vec3 n(0.0f, 0.0f, 1.0f);
    const uint32_t i0 = uint32_t(m.verts.size());
    auto add = [&](float x, float y) { const glm::vec3 p(x, y, 0.0f); m.verts.push_back({ p, n, x, y }); m.bmin = glm::min(m.bmin, p); m.bmax = glm::max(m.bmax, p); };
    add(0.5f * (x0 + x1), 0.5f * (y0 + y1));
    constexpr int kN = 5; int k = 0;
    for (const glm::vec3 c : { glm::vec3(x1 - r, y1 - r, 0.0f), glm::vec3(x0 + r, y1 - r, 1.0f), glm::vec3(x0 + r, y0 + r, 2.0f), glm::vec3(x1 - r, y0 + r, 3.0f) })
        for (int i = 0; i <= kN; ++i, ++k) { const float a = 1.5707963f * (c.z + float(i) / float(kN)); add(c.x + r * std::cos(a), c.y + r * std::sin(a)); }
    for (int i = 0; i < k; ++i) m.idx.insert(m.idx.end(), { i0, i0 + 1 + uint32_t(i), i0 + 1 + uint32_t((i + 1) % k) });
}

std::string when(const npc::World::BusDue& d) {
    if (d.here) return d.s < 20.0f ? "Leaving" : "Boarding";
    if (d.s < 1.0f) return {};
    char b[24]; std::snprintf(b, sizeof(b), "%d min", std::max(1, int(std::ceil(d.s / 60.0f)))); return b;
}
}  // namespace

void BusBoardsSys::setup() {
    ready = true;
    const places::Place* at = places::home().find("airfield_gate");
    if (!at || res::resolve("pkg:airfield_gate/gate.col").empty()) return;
    std::ifstream f(res::resolve("assets/signal/board.font"));
    std::string line;
    font.assign(128, {});
    while (std::getline(f, line)) {
        std::istringstream in(line); std::string what; int code = 0; Glyph g; glm::vec2 p;
        if (!(in >> what >> code >> g.adv) || what != "glyph" || code < 0 || code > 127) continue;
        while (in >> p.x >> p.y) g.tri.push_back(p);
        font[size_t(code)] = std::move(g);
    }
    if (font['A'].tri.empty()) { log::warnf("[boards] assets/signal/board.font missing (blender -b --python tools/signal/make_board_font.py)"); return; }
    for (const place_marks::Mark& m : place_marks_read("pkg:airfield_gate/gate.col", places::home().origin("airfield_gate", glm::vec3(0.0f)))) {
        if (m.kind != "board") continue;
        const int bay = m.name.rfind("bay", 0) == 0 ? std::atoi(m.name.c_str() + 3) : m.name == "clock" ? -1 : 0;
        auto p = std::find_if(pages.begin(), pages.end(), [&](const Page& q) { return q.bay == bay; });
        if (p == pages.end()) { pages.push_back({}); p = pages.end() - 1; p->bay = bay; }
        const glm::vec3 fwd(m.fwd().x, 0.0f, m.fwd().y), right(-fwd.z, 0.0f, fwd.x);
        p->at.push_back(glm::mat4(glm::vec4(right, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fwd, 0.0f), glm::vec4(m.p, 1.0f)));
    }
    log::infof("[boards] the bus station: %zu texts", pages.size());
}

float BusBoardsSys::put(game::LevelMesh& m, std::string_view s, float x, float y, float cap, float align) const {
    float w = 0.0f;
    for (const char c : s) w += font[size_t(c) & 127u].adv * cap;
    x -= align * w;
    for (const char c : s) {
        const Glyph& g = font[size_t(c) & 127u];
        for (const glm::vec2& t : g.tri) {
            const glm::vec3 p(x + t.x * cap, y + t.y * cap, 0.005f);      // (5 mm before the plates it stands on: in one plane with them the line numbers showed in shreds)
            m.idx.push_back(uint32_t(m.verts.size()));
            m.verts.push_back({ p, glm::vec3(0.0f, 0.0f, 1.0f), p.x, p.y });
            m.bmin = glm::min(m.bmin, p); m.bmax = glm::max(m.bmax, p);
        }
        x += g.adv * cap;
    }
    return w;
}

void BusBoardsSys::write(Page& p, const std::vector<std::pair<int, game::LevelMesh>>& ink) {
    static const glm::vec3 kGlow[kInks] = { { 1.08f, 1.13f, 1.19f }, { 0.16f, 1.50f, 0.62f }, { 0.42f, 0.52f, 0.62f }, { 0.0f, 0.125f, 0.115f }, { 0.36f, 0.070f, 0.006f }, { 0.004f, 0.005f, 0.006f } };
    static const glm::vec3 kTint[kInks] = { { 0.94f, 0.97f, 1.0f }, { 0.10f, 1.0f, 0.42f }, { 0.45f, 0.56f, 0.66f }, { 0.0f, 0.42f, 0.40f }, { 0.90f, 0.20f, 0.02f }, { 0.018f, 0.018f, 0.020f } };      // (as the place's materials board_* have it)
    GpuAsyncBatch uploads(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);
    eng.sys<PackagesSys>().destroy_mesh_parts(p.ink);
    p.ink.clear(); p.shown.clear();
    for (const auto& [k, src] : ink) {
        if (src.idx.empty()) continue;
        game::LevelMesh m = src;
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

void BusBoardsSys::tick(float dt) {
    if (!globe::current().home || !eng.npc_) return;
    if (!ready) setup();
    if ((look -= dt) > 0.0f || pages.empty()) return;
    look = 1.0f;
    const glm::vec3 eye = eng.player_.eye_position();
    const auto near_one = [&](const Page& p) { return std::any_of(p.at.begin(), p.at.end(), [&](const glm::mat4& M) { return glm::distance(glm::vec3(M[3]), eye) < kNear; }); };
    if (std::none_of(pages.begin(), pages.end(), near_one)) return;

    // who goes when: those on their way to it get the next bay of their side that will be free
    using namespace bus_station;
    std::vector<npc::World::BusDue> due = eng.npc_->bus_due(0);
    std::stable_sort(due.begin(), due.end(), [](const auto& a, const auto& b) { return a.s < b.s; });      // (who comes first gets the first bay; on the board by the minutes it shows:
    std::vector<int> order;                                                                               //  two that are as good as together changed places every other second)
    const glm::vec3 base = gate_junction::airbase_site().at;
    struct Row { std::string when, bay; bool north, here; int no; };
    std::vector<Row> rows;
    bool taken[2 * kBays + 1] = {};
    const auto number = [&](glm::vec3 p) { int b = 0; float bd = 1e9f; for (int k = 0; k < 2 * kBays; ++k) if (const float d = glm::distance(glm::vec2(p.x - base.x, base.z - p.z), glm::vec2(bay_x(k), bay_y(k))); d < bd) { bd = d; b = k + 1; } return b; };
    for (const auto& d : due) if (d.placed) taken[number(d.bay)] = true;
    for (const auto& d : due) {
        const bool north = d.way.y < 0.0f;
        int no = d.placed ? number(d.bay) : 0;
        for (int k = 0; k < kBays && !no; ++k) if (const int b = (north ? 0 : kBays) + k + 1; !taken[b]) { no = b; taken[b] = true; }
        rows.push_back({ when(d), no ? std::to_string(no) : "-", north, d.here, no });
        order.push_back(d.here ? 0 : int(std::ceil(d.s / 60.0f)));
    }
    {
        std::vector<size_t> by(rows.size()); for (size_t i = 0; i < by.size(); ++i) by[i] = i;
        std::stable_sort(by.begin(), by.end(), [&](size_t a, size_t b) { return std::pair(order[a], rows[a].no) < std::pair(order[b], rows[b].no); });
        std::vector<Row> r; for (const size_t i : by) r.push_back(rows[i]);
        rows = std::move(r);
    }
    // (another machine's world: known here is only what stands there now)
    if (eng.npc_->replica())
        for (const npc::View& v : eng.npc_views_)
            if (v.kind == npc::Kind::Car && (v.style & npc::kCarBus)) if (const int b = number(v.pos); glm::distance(glm::vec2(v.pos.x - base.x, base.z - v.pos.z), glm::vec2(bay_x(b - 1), bay_y(b - 1))) < 2.0f)
                rows.push_back({ "Boarding", std::to_string(b), b <= kBays, true, b });
    for (const bool north : { true, false })
        if (std::none_of(rows.begin(), rows.end(), [&](const Row& r) { return r.north == north; })) {
            char b[32]; std::snprintf(b, sizeof(b), "Every %d min", std::max(1, int(std::lround(eng.npc_->bus_every() / 60.0f))));
            rows.push_back({ b, north ? "1" : "4", north, false, north ? 1 : 4 });
        }
    const int minute = eng.env_ ? eng.env_->local_minute / 5 * 5 : 0;

    for (Page& p : pages) {
        if (!near_one(p)) continue;
        std::string text;
        std::vector<std::pair<int, game::LevelMesh>> ink(kInks);
        for (int k = 0; k < kInks; ++k) ink[size_t(k)].first = k;
        const auto on = [&](Ink k) -> game::LevelMesh& { return ink[size_t(k)].second; };
        const auto badge = [&](bool north, float x, float y, float h) { pill(on(north ? North : South), x, y, x + 1.75f * h, y + h, 0.28f * h); };
        if (p.bay < 0) {
            text = std::to_string(minute % 720);
            if (text == p.text) continue;
            const auto hand = [&](float turn, float l, float w) {
                const glm::vec2 u(std::sin(6.2831853f * turn), std::cos(6.2831853f * turn)), v(u.y, -u.x);
                game::LevelMesh& m = on(Black); const uint32_t i0 = uint32_t(m.verts.size());
                for (const glm::vec2 q : { u * -0.05f - v * w, u * -0.05f + v * w, u * l + v * w, u * l - v * w }) { const glm::vec3 a(q, 0.0f); m.verts.push_back({ a, { 0.0f, 0.0f, 1.0f }, q.x, q.y }); m.bmin = glm::min(m.bmin, a); m.bmax = glm::max(m.bmax, a); }
                m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
            };
            hand(float(minute % 720) / 720.0f, 0.20f, 0.017f); hand(float(minute % 60) / 60.0f, 0.29f, 0.011f);
        } else if (p.bay == 0) {
            char clock[8]; std::snprintf(clock, sizeof(clock), "%02d:%02d", minute / 60 % 24, minute % 60);
            text = clock;
            for (size_t i = 0; i < rows.size() && i < size_t(kRows); ++i) text += '|' + std::string(line_name(rows[i].north)) + rows[i].bay + rows[i].when;
            if (text == p.text) continue;
            put(on(White), clock, kW - kPad, kClockY, 0.088f, 1.0f);
            for (size_t i = 0; i < rows.size() && i < size_t(kRows); ++i) {
                const Row& r = rows[i]; const float y = kRowTop - kRowH * float(i + 1) + 0.5f * (kRowH - kCap);
                badge(r.north, kPad, y - 0.018f, kCap + 0.036f);
                put(on(White), line_name(r.north), kPad + 0.875f * (kCap + 0.036f), y + 0.005f, kCap - 0.010f, 0.5f);
                put(on(White), towards(r.north), kTowards, y, kCap);
                put(on(White), r.bay, kBayX, y, kCap, 0.5f);
                put(on(r.here ? Green : White), r.when, kW - kPad, y, kCap, 1.0f);
            }
        } else {
            const auto r = std::find_if(rows.begin(), rows.end(), [&](const Row& q) { return q.no == p.bay; });
            const bool north = r != rows.end() ? r->north : p.bay <= kBays;
            text = r != rows.end() ? line_name(north) + r->when : std::string("none");
            if (text == p.text) continue;
            badge(north, kBayText, kBayLine - 0.022f, 0.104f);
            put(on(White), line_name(north), kBayText + 0.091f, kBayLine + 0.006f, 0.048f, 0.5f);
            if (r != rows.end()) put(on(r->here ? Green : White), r->when, kBayW - 0.09f, kBayLine, 0.062f, 1.0f);
            else put(on(Dim), "No bus due", kBayW - 0.09f, kBayLine, 0.050f, 1.0f);
        }
        p.text = text;
        write(p, ink);
    }
}

void BusBoardsSys::parts(std::vector<const CastleMeshGpu*>& out) const {
    const glm::vec3 eye = eng.player_.eye_position();
    for (const Page& p : pages) {
        if (p.at.empty()) continue;
        const size_t n = p.shown.size() / p.at.size();
        for (size_t b = 0; b < p.at.size(); ++b) {
            const glm::vec3 d = eye - glm::vec3(p.at[b][3]);
            if (glm::dot(d, d) > kNear * kNear || glm::dot(d, glm::vec3(p.at[b][2])) < -6.0f) continue;      // (its other side; the camera may stand some metres behind him)
            for (size_t k = 0; k < n; ++k) out.push_back(&p.shown[b * n + k]);
        }
    }
}

void BusBoardsSys::destroy() {
    for (Page& p : pages) eng.sys<PackagesSys>().destroy_mesh_parts(p.ink);
    pages.clear(); ready = false;
}

}  // namespace vibe
