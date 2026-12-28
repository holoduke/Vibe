// THE OPEN AIR'S OWN LIFE (state/outdoor.h): what the yachts, balloons, paragliders, kites and butterflies share.
//   outdoor_tick        once a frame: each kind's own tick (its file beside this one)
//   outdoor_model       a model's coming and going: read by a worker when a copy is within its reach, made into parts 2 ms a frame, given
//                       back when the last copy has left (the way of levels/city/code/cargo_ship.cpp)
//   outdoor_parts       what is drawn (castle_mesh.cpp), outdoor_lamps (lights.cpp), outdoor_glows (fx.cpp)
//   outdoor_people      who is aboard or holds a line (npc_world.cpp), outdoor_hands: where their hands are
// VIBE_LOG_OUTDOOR=1: every 5 s what is out, what is read, what it costs the CPU.
#include "engine/vk_engine/internal.h"
#include "engine/resource.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/systems/yachts.h"
#include "engine/vk_engine/systems/balloons.h"
#include "engine/vk_engine/systems/airfield.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/outdoor.h"
#include "engine/globe.h"
#include "engine/hotel_cast.h"
#include "engine/log.h"
#include <chrono>
#include <cstring>

namespace vibe {
using Clock = std::chrono::steady_clock;

float OutdoorSys::outdoor_night() const { return eng.env_ && eng.env_->night >= 0.0f ? eng.env_->night : 1.0f - glm::smoothstep(4.0f, 16.0f, eng.rt_.sun_pitch_deg); }

// The test hook of a kind: its own one, or its turn in a round of them - one run, one film, all of it.
const char* OutdoorSys::outdoor_test(const char* kind, const char* own) const {
    static const char* all = std::getenv("VIBE_TEST_OUTDOOR");      // VIBE_TEST_OUTDOOR=<frame>:<kind>=<spec>;..: from that frame on the hook of that kind (YACHT, BALLOON, GLIDER, KITE, INSECT, DOG) is set to spec, till the next
    if (!all) return own;
    static std::string now; static uint64_t at = ~0ull;
    if (at != eng.frame_number_) {
        at = eng.frame_number_; now.clear(); std::string s = all;
        for (size_t i = 0; i < s.size();) { size_t e = s.find_first_of(";|", i); if (e == std::string::npos) e = s.size(); const std::string one = s.substr(i, e - i); if (const size_t c = one.find(':'); c != std::string::npos && uint64_t(std::atoll(one.c_str())) <= eng.frame_number_) now = one.substr(c + 1); i = e + 1; }
    }
    const size_t n = std::strlen(kind); return now.compare(0, n, kind) == 0 && now.size() > n && now[n] == '=' ? now.c_str() + n + 1 : nullptr;
}

// Can the eye see a ball there now (its frustum, a little wider; what stands before it does not count)?
bool OutdoorSys::outdoor_seen(glm::vec3 at, float radius) const {
    const glm::vec4 c = eng.current_frame_view_.vp * glm::vec4(at, 1.0f);
    const float r = radius * 1.6f + 0.06f * std::abs(c.w);
    return c.w > -radius && std::abs(c.x) < c.w + r * 1.8f && std::abs(c.y) < c.w + r * 1.8f;
}
// (it comes and goes only while it is out of view or a mere speck; in the first seconds, while hour and weather are being read, it simply is as it should be)
bool OutdoorSys::outdoor_out(bool& on, bool& set, bool want, glm::vec3 at, float radius, float speck) const {
    if (on != want && (!set || eng.outdoor_->age < 3.0f || glm::distance(at, eng.player_.eye_position()) > speck || !outdoor_seen(at, radius))) on = want;
    set = true;
    return on;
}

void OutdoorSys::outdoor_model(void* model, float away) {
    OutdoorState::Model& M = *static_cast<OutdoorState::Model*>(model);
    if (M.missing) return;
    const bool have = M.made || M.loading.valid() || !M.got.groups.empty(), want = away < (have ? M.out : M.in);
    const bool read = M.loading.valid() && M.loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    if (!want) {
        if (read) M.loading.get();                       // (still being read: let go of once it is there)
        if (M.parts.empty() && M.got.groups.empty()) { M.made = false; return; }
        std::vector<CastleMeshGpu> gone; for (auto& p : M.parts) gone.push_back(p.g);
        const size_t n = gone.size(); eng.sys<PackagesSys>().destroy_mesh_parts(gone);
        M.parts.clear(); M.got = {}; M.next = 0; M.made = false; ++M.version;
        log::infof("[outdoor] %s given back at %.0f m: %zu parts", M.file, double(away), n);
        return;
    }
    if (M.made) return;
    if (M.got.groups.empty()) {
        if (!M.loading.valid()) {
            M.loading = std::async(std::launch::async, [file = std::string(M.file)] {
                OutdoorState::Model::Read r;
                for (auto& g : game::load_mesh_groups(file.c_str())) {
                    r.lods.push_back(build_mesh_lods_cached(reinterpret_cast<const Vertex*>(g.mesh.verts.data()), g.mesh.verts.size(), g.mesh.idx.data(), g.mesh.idx.size()));
                    r.groups.push_back(std::move(g));
                }
                return r;
            });
            return;
        }
        if (!read) return;
        M.got = M.loading.get(); M.next = 0;
        if (M.got.groups.empty()) { M.missing = true; log::warnf("[outdoor] %s is missing", M.file); return; }
    }
    const auto t0 = Clock::now();
    for (; M.next < M.got.groups.size(); ++M.next) {
        if (std::chrono::duration<float, std::milli>(Clock::now() - t0).count() > 2.0f) return;
        auto& grp = M.got.groups[M.next];
        const size_t dot = grp.name.find('.');
        if (dot == std::string::npos || grp.mesh.verts.empty()) continue;
        OutdoorState::Part p; p.set = grp.name.substr(0, dot); p.mat = grp.name.substr(dot + 1);
        if (const size_t u = p.set.find('_'); u != std::string::npos && u > 1 && (p.set[0] == 'd' || p.set[0] == 'f') && p.set[1] >= '0' && p.set[1] <= '9') {
            const float m = float(std::atof(p.set.c_str() + 1)); (p.set[0] == 'd' ? p.far_m : p.near_m) = m; p.set = p.set.substr(u + 1);
        }
        game::LevelMesh& m = grp.mesh;
        m.tex_albedo = -1; m.tex_normal = -1; m.relief = 0.0f; m.clean = true; m.tint = glm::vec3(0.5f);
        bool known = false;
        for (int i = 0; i < M.mat_count; ++i) if (const auto& k = M.mats[i]; p.mat == k.name) {
            known = true; m.tex_albedo = k.tex; m.tint = k.tint; m.uv_scale = 1.0f / k.tile; p.glow = k.glow;
            if (k.glow != glm::vec3(0.0f)) { m.emissive = k.glow; m.full_emissive = true; m.lit_by_day = k.day; }
        }
        if (!known) log::warnf("[outdoor] %s: no such material: %s", M.file, p.mat.c_str());
        m.fallback = m.tint;
        p.lmin = glm::vec3(1e9f); p.lmax = glm::vec3(-1e9f);
        for (const auto& v : m.verts) { p.lmin = glm::min(p.lmin, v.p); p.lmax = glm::max(p.lmax, v.p); }
        m.bmin = p.lmin; m.bmax = p.lmax;
        stash_mesh_lods(reinterpret_cast<const Vertex*>(m.verts.data()), m.verts.size(), m.idx.data(), m.idx.size(), std::move(M.got.lods[M.next]));
        std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(m) };
        eng.sys<PackagesSys>().build_mesh_part_blas(one);
        p.g = one[0]; p.g.articulated = true; p.g.afloat = M.afloat;
        if (p.far_m < 1e8f) p.g.show_m = p.far_m;
        M.parts.push_back(std::move(p));
    }
    M.made = true; M.got = {}; ++M.version;
    log::infof("[outdoor] %s: %zu parts at %.0f m", M.file, M.parts.size(), double(away));
}

void OutdoorSys::outdoor_model_free(void* model) {
    OutdoorState::Model& M = *static_cast<OutdoorState::Model*>(model);
    if (M.loading.valid()) M.loading.wait();
    std::vector<CastleMeshGpu> gone; for (auto& p : M.parts) gone.push_back(p.g);
    eng.sys<PackagesSys>().destroy_mesh_parts(gone); M.parts.clear();
}

bool VulkanEngine::OutdoorState::fresh(const Model& m, Copy& c, const Paint& paint) {
    if (!m.made) { c.g.clear(); c.show.clear(); c.version = m.version; c.placed = false; return false; }
    if (c.version == m.version && c.g.size() == m.parts.size()) return true;
    c.g.clear(); c.version = m.version; c.placed = false;
    for (const Part& p : m.parts) { c.g.push_back(p.g); if (paint) paint(p, c.g.back()); }
    c.show.assign(c.g.size(), 0);
    return true;
}
void VulkanEngine::OutdoorState::put(const Model& m, Copy& c, size_t i, const glm::mat4& M, float away, float night) {
    const Part& p = m.parts[i]; CastleMeshGpu& g = c.g[i];
    const bool was = c.show[i] && c.placed && glm::distance(glm::vec3(g.xf[3]), glm::vec3(M[3])) < 6.0f;
    c.show[i] = away < p.far_m + 12.0f && away >= p.near_m;
    if (!c.show[i]) return;
    g.xf_prev = was ? g.xf : M; g.xf = M;
    if (p.glow != glm::vec3(0.0f)) g.emissive = night > 0.01f ? glm::vec4(p.glow * night, 1.0f) : glm::vec4(0.0f);
    const glm::vec3 k = 0.5f * (p.lmin + p.lmax), h = 0.5f * (p.lmax - p.lmin), w(M * glm::vec4(k, 1.0f));
    const glm::vec3 r = glm::abs(glm::vec3(M[0])) * h.x + glm::abs(glm::vec3(M[1])) * h.y + glm::abs(glm::vec3(M[2])) * h.z;
    g.bmin = w - r; g.bmax = w + r;
}

// Thin cloth from below: it does not go dark against the sky, the day shines through it (a full emissive surface shows its tint as light).
void OutdoorSys::outdoor_cloth(void* part, glm::vec3 cloth, float share) const {
    CastleMeshGpu& g = *static_cast<CastleMeshGpu*>(part);
    const float day = (1.0f - outdoor_night()) * glm::smoothstep(-4.0f, 28.0f, eng.rt_.sun_pitch_deg) * (1.0f - 0.55f * eng.wx_cur_.overcast);
    g.tint = g.fallback = cloth * (share * day + 0.012f); g.emissive = glm::vec4(0.0005f, 0.0005f, 0.0005f, 2.0f);
}

void OutdoorSys::outdoor_tick(float dt) {
    if (!globe::current().home || res::no_level()) { if (eng.outdoor_) eng.outdoor_->draw.clear(); return; }
    if (!eng.outdoor_) eng.outdoor_ = new OutdoorState();
    OutdoorState& S = *eng.outdoor_;
    const auto t0 = Clock::now();
    S.draw.clear(); S.age += dt;
    const glm::vec3 stood = eng.player_.position;
    static const bool lg = std::getenv("VIBE_LOG_OUTDOOR") != nullptr;      // VIBE_LOG_OUTDOOR=1: every 300 frames the CPU time and the parts drawn
    int kind = 0; auto t1 = t0; const auto took = [&] { if (!lg) return; const auto now = Clock::now(); S.kind_ms[kind++] += std::chrono::duration<float, std::milli>(now - t1).count(); t1 = now; };
    eng.sys<YachtsSys>().yachts_tick(dt); took();
    eng.sys<BalloonsSys>().balloons_tick(dt); took();
    eng.sys<AirfieldSys>().gliders_tick(dt); took();
    eng.sys<BalloonsSys>().kites_tick(dt); took();
    eng.sys<TownLifeSys>().insects_tick(dt); took();
    eng.sys<TownLifeSys>().ducks_tick(dt); took();
    if (eng.player_.position != stood) eng.prev_player_position_ = eng.player_.position;      // (a test hook has put the player somewhere: no way between)
    if (!lg) return;
    S.cpu_ms += std::chrono::duration<float, std::milli>(Clock::now() - t0).count();
    if (++S.cpu_n >= 300) { log::infof("[outdoor] %.4f ms CPU a frame (%.4f %.4f %.4f %.4f %.4f %.4f), %zu parts, hour %.2f, wind %.1f m/s", double(S.cpu_ms / float(S.cpu_n)), double(S.kind_ms[0] / 300.0f), double(S.kind_ms[1] / 300.0f), double(S.kind_ms[2] / 300.0f), double(S.kind_ms[3] / 300.0f), double(S.kind_ms[4] / 300.0f), double(S.kind_ms[5] / 300.0f), S.draw.size(), double(eng.rt_.time_of_day), double(eng.env_->water_wind.z)); S.cpu_ms = 0.0f; S.cpu_n = 0; for (float& k : S.kind_ms) k = 0.0f; }
}
void OutdoorSys::outdoor_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (eng.outdoor_ && globe::current().home) out.insert(out.end(), eng.outdoor_->draw.begin(), eng.outdoor_->draw.end());
}
void OutdoorSys::outdoor_lamps(glm::vec3 eye, float night) const {
    if (eng.outdoor_ && globe::current().home) eng.sys<YachtsSys>().yachts_lamps(eye, night);
    if (eng.outdoor_ && globe::current().home) eng.sys<BalloonsSys>().balloons_lamps(eye, night);
}
void OutdoorSys::outdoor_glows(glm::vec3 eye, float night, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow) const {
    if (eng.outdoor_ && globe::current().home) eng.sys<YachtsSys>().yachts_glows(eye, night, glow);
    if (eng.outdoor_ && globe::current().home) eng.sys<BalloonsSys>().balloons_glows(eye, night, glow);
}
void OutdoorSys::outdoor_people(std::vector<npc::View>& views) {
    static const bool off = std::getenv("VIBE_NO_NPC") != nullptr;
    if (off || !eng.outdoor_ || !globe::current().home || views.empty()) return;
    npc::View v[outdoor_cast::count]; bool any = false;
    for (auto& q : v) { q.kind = npc::Kind::Person; q.car = npc::kNoCar; q.hidden = true; q.pos = glm::vec3(0.0f, -20000.0f, 0.0f); }
    eng.sys<YachtsSys>().yachts_people(v + outdoor_cast::yachts);
    eng.sys<BalloonsSys>().kites_people(v + outdoor_cast::kites);
    eng.sys<BalloonsSys>().balloons_people(v + outdoor_cast::balloons);
    eng.sys<SharksSys>().dogs_test_walker(v[outdoor_cast::dogs]);
    for (auto& q : v) any = any || !q.hidden;
    if (!any) return;
    hotel_cast::pad(views, hotel_cast::limit);
    if (views.size() != size_t(hotel_cast::limit)) return;
    for (auto& q : v) { q.id = uint16_t(views.size()); views.push_back(q); }
}
int OutdoorSys::outdoor_hands(const npc::View& v, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const {
    const int i = int(v.id) - hotel_cast::limit;
    if (!eng.outdoor_ || v.kind != npc::Kind::Person || i < 0 || i >= outdoor_cast::count) return 0;
    if (i >= outdoor_cast::dogs) { look = v.pos + glm::vec3(20.0f * std::sin(v.yaw), 1.4f, -20.0f * std::cos(v.yaw)); return 0; }
    if (i >= outdoor_cast::balloons) return eng.sys<BalloonsSys>().balloons_hands(i - outdoor_cast::balloons, grip, fingers, palm, look);
    if (i >= outdoor_cast::kites) return eng.sys<BalloonsSys>().kites_hands(i - outdoor_cast::kites, grip, fingers, palm, look);
    if (i < outdoor_cast::yachts + 14) return eng.sys<YachtsSys>().yachts_hands(i, grip, fingers, palm, look);
    return 0;
}
void OutdoorSys::outdoor_destroy() {
    if (!eng.outdoor_) return;
    eng.sys<YachtsSys>().yachts_destroy();
    eng.sys<BalloonsSys>().balloons_destroy();
    eng.sys<AirfieldSys>().gliders_destroy();
    eng.sys<BalloonsSys>().kites_destroy();
    eng.sys<TownLifeSys>().insects_destroy();
    eng.sys<TownLifeSys>().ducks_destroy();
    delete eng.outdoor_; eng.outdoor_ = nullptr;
}
} // namespace vibe
