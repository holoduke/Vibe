// THE SECTORS ROUND THE PLAYER (systems/sectors.h; docs/systems/places.md "Sectors").
//
// All of it on one worker: the register's branches are read, the villages found by their rule and written to the cache, a
// hosted place's stand-in fetched and looked over. The frame thread starts a round when the player has moved, takes what is
// ready, and hands each folder to the package loader (pkg_stream_arrive), which has its own worker and its own share of
// the frame. Nothing here waits for a file or a server on the frame thread.
#include "engine/vk_engine/systems/sectors.h"
#include "engine/vk_engine/systems/film.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/settings_types.h"

#include "engine/cpu_prof.h"
#include "engine/globe.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/place_fetch.h"
#include "engine/resource.h"
#include "engine/sector.h"
#include "engine/sector_check.h"
#include "engine/sector_register.h"
#include "engine/settlements.h"
#include "engine/terrain.h"
#include "engine/world_sources.h"
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <map>
#include <set>
#include <unordered_map>

namespace vibe {
namespace {
namespace sr = sector_register;
constexpr double kNames = 52000.0;           // the names of what stands within this many metres
constexpr double kAhead = 9.0;               // seconds of flight a place is asked for ahead of its reach
constexpr double kMostAhead = 9000.0;
constexpr size_t kFetchAtOnce = 4;
constexpr double kSpace = 30000.0;           // over this height nothing on the land is a pixel: only what hangs up there is asked for
double steady() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

struct Ready { std::string id, folder, name; bool hosted = false; };
struct Round { std::vector<Ready> ready; std::vector<SectorName> names; std::vector<std::string> log; double ms = 0.0; size_t cells = 0, found = 0; };
struct Host  { sr::Entry e; std::string root; bool ok = false, keep_out = false, hopeless = false; std::string why; double ms = 0.0; uint64_t bytes = 0; };
}  // namespace

struct SectorPlan {
    // the worker's own (one round at a time; the frame thread touches none of it)
    std::unique_ptr<sr::Register> reg;
    settlements::Kit kit;
    bool villages = true, kit_read = false;
    std::unordered_map<uint64_t, std::shared_ptr<settlements::Village>> found;      // sector (and wish) -> its village; null: none
    // the frame thread's
    std::future<Round> round;
    std::vector<std::future<Host>> hosts;
    std::map<std::string, place_fetch::Retry> retry;
    std::set<std::string> busy, known, refused;      // places by id: being fetched; handed to the loader; kept out for good
    std::vector<std::pair<sr::Entry, double>> want_hosts;
    std::map<std::string, int> came;
    glm::dvec3 at{0.0}; double at_t = -1e9; bool off = false;

    Round make(glm::dvec3 G, glm::dvec3 ahead, double reach, double over, float wl, double now, std::set<std::string> here, std::vector<std::pair<sr::Entry, double>>& hosted);
};

Round SectorPlan::make(glm::dvec3 G, glm::dvec3 ahead, double reach, double over, float wl, double now, std::set<std::string> here, std::vector<std::pair<sr::Entry, double>>& hosted) {
    const auto t0 = std::chrono::steady_clock::now();
    Round R;
    if (!reg) {
        reg = std::make_unique<sr::Register>(sr::read_address);
        reg->add_source(res::where("asset:sectors"));
        for (const std::string& s : world_sources::get().registers) reg->add_source(s);
        if (const char* e = std::getenv("VIBE_TEST_REGISTER")) reg->add_source(e);      // VIBE_TEST_REGISTER=<folder | URL>: one more register of sectors, as a `register` line of world_sources.txt
    }
    if (!kit_read) {
        kit_read = true;
        const res::Blob b = res::read("asset:kits/village/kit.txt");
        if (b.ok) { kit = settlements::parse_kit(b.text()); res::mount("village_kit", res::where("asset:kits/village")); }
        else R.log.push_back("no village kit (" + b.error + "): the planet has no villages of its own");
    }
    std::vector<sr::Entry> said;
    reg->around(G, kNames, now, said);
    for (std::string& l : reg->take_log()) R.log.push_back("the register: " + l);
    const auto within = [&](const glm::dvec3& P, double r) { return std::min(globe::ground_distance(P, G), globe::ground_distance(P, ahead)) < r; };
    for (const sr::Entry& e : said) if (e.package()) {
        const glm::dvec3 c = sector::centre(e.sector);
        if (e.high > 0.0f) {      // (it hangs up there: from any height above it, and from 30 km below it on)
            if (over > double(e.high) - kSpace && over > 0.5 * double(e.high) && !world_sources::get().leaves_out(e.id) && within(c, 60000.0) && !here.count(e.id)) hosted.push_back({ e, globe::ground_distance(c, G) });
            continue;
        }
        if (over > kSpace) continue;
        if (e.what == sr::Entry::Place && e.name != "-") R.names.push_back({ e.id, e.name.empty() ? e.id : e.name, c, 0.0f, globe::ground_distance(c, G), true });
        if (!world_sources::get().leaves_out(e.id) && within(c, reach - 6000.0 + double(e.reach) + sector::radius_m(e.sector)) && !here.count(e.id)) hosted.push_back({ e, globe::ground_distance(c, G) });
    }
    std::sort(hosted.begin(), hosted.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    if (over <= kSpace && villages && world_sources::get().villages && kit.ok()) {
        std::vector<sector::Id> cells;
        sector::cover(G, kNames, settlements::kLevel, cells);
        std::vector<std::pair<double, std::shared_ptr<settlements::Village>>> close;
        for (const sector::Id c : cells) {
            const sr::Entry* e = sr::of_sector(said, c);
            if (e && e->what != sr::Entry::Village) continue;      // (somebody's place, or land to be left alone)
            uint64_t key = c.v;
            if (e) { const std::string w = e->name + "/" + std::to_string(int(e->wish.kind)) + "/" + std::to_string(e->wish.houses); key ^= res::fnv1a64(w.data(), w.size()) | 1u; }
            auto it = found.find(key);
            if (it == found.end()) {
                if (found.size() > 4000) found.clear();
                auto v = std::make_shared<settlements::Village>();
                ++R.found;
                if (!settlements::find(c, wl, kit, *v, e ? e->wish : settlements::Wish{})) v.reset();
                it = found.emplace(key, std::move(v)).first;
            }
            ++R.cells;
            if (!it->second) continue;
            const auto& v = it->second;
            // (somebody's place just over the sector's border, on the spot where this one would stand: theirs is what is there)
            if (std::any_of(said.begin(), said.end(), [&](const sr::Entry& s) { return s.what == sr::Entry::Place && globe::ground_distance(sector::centre(s.sector), v->G) < 700.0; })) continue;
            const double d = globe::ground_distance(v->G, G);
            R.names.push_back({ v->id, v->name, v->G, v->y, d, false });
            if (within(v->G, reach) && !here.count(v->id)) close.push_back({ d, v });
        }
        std::sort(close.begin(), close.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (close.size() > 6) close.resize(6);                       // (the nearest first; the next round has the rest)
        for (const auto& [d, v] : close) {
            const std::string folder = res::where("cache:settlements") + "/" + v->id;
            std::string err;
            if (settlements::write_package(*v, kit, folder, &err)) R.ready.push_back({ v->id, folder, v->name, false });
            else R.log.push_back(v->id + ": " + err);
        }
    }
    std::sort(R.names.begin(), R.names.end(), [](const SectorName& a, const SectorName& b) { return a.metres < b.metres; });
    R.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return R;
}

SectorsSys::Sys(VulkanEngine& engine) : SysBase(engine), plan_(std::make_unique<SectorPlan>()) {
    const char* e = std::getenv("VIBE_SECTORS");      // VIBE_SECTORS=0: no sectors - neither the register's places nor the planet's own villages; 1: only the register's
    plan_->off = e && *e == '0';
    if (e && *e == '1') plan_->villages = false;
}
SectorsSys::~Sys() = default;

void SectorsSys::stop() {
    SectorPlan& P = *plan_;
    P.off = true;
    place_fetch::cancel();
    if (P.round.valid()) P.round.wait();
    for (auto& h : P.hosts) if (h.valid()) h.wait();
    logic_save();
}

void SectorsSys::tick(float dt) {
    time_ = eng.sys<FilmSys>().on() ? glfwGetTime() : time_ + double(dt);      // (a film has one clock for everything, whichever of its runs this is)
    events_tick(dt);
    SectorPlan& P = *plan_;
    if (P.off || !eng.pkgs_) return;
    CPU_SCOPE("+sectors-plan");
    auto& packs = eng.sys<PackagesSys>();
    const double now = steady();
    // what the worker has: the names, the villages (written), the hosted places to fetch
    if (P.round.valid() && P.round.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        Round R = P.round.get();
        for (const std::string& l : R.log) log::warnf("[sectors] %s", l.c_str());
        for (const Ready& r : R.ready) if (packs.pkg_slot_of(r.id) < 0 && P.known.insert(r.id).second) {
            log::infof("[sectors] %s (%s) comes", r.name.c_str(), r.id.c_str());
            packs.pkg_stream_arrive(r.folder);
        }
        names_ = std::move(R.names);
        static const bool lg = std::getenv("VIBE_LOG_SECTORS") != nullptr;      // VIBE_LOG_SECTORS=1: every round of the sectors' plan: how many sectors, how long on its worker
        if (lg) log::infof("[sectors] a round: %zu sectors (%zu of them new), %zu names, %zu places asked for, %zu hosts to ask, %.2f ms on its worker", R.cells, R.found, names_.size(), R.ready.size(), P.want_hosts.size(), R.ms);
    }
    for (size_t i = 0; i < P.hosts.size();) {
        if (P.hosts[i].wait_for(std::chrono::seconds(0)) != std::future_status::ready) { ++i; continue; }
        Host h = P.hosts[i].get();
        P.hosts.erase(P.hosts.begin() + ptrdiff_t(i));
        P.busy.erase(h.e.id);
        if (h.keep_out) { P.refused.insert(h.e.id); log::warnf("[sectors] %s from %s stays out: %s", h.e.id.c_str(), h.e.from.c_str(), h.why.c_str()); continue; }
        if (!h.ok) { auto& r = P.retry[h.e.id]; r.failed(now, h.hopeless); log::warnf("[sectors] %s: %s - asked again in %.0f s", h.e.id.c_str(), h.why.c_str(), r.next_s - now); continue; }
        P.retry.erase(h.e.id);
        if (!h.why.empty()) log::infof("[sectors] %s, for its maker: %s", h.e.id.c_str(), h.why.c_str());
        log::infof("[sectors] %s from %s: its stand-in (%.0f KB) in %.0f ms on a worker", h.e.id.c_str(), h.e.from.c_str(), double(h.bytes) / 1024.0, h.ms);
        if (packs.pkg_slot_of(h.e.id) < 0) { P.known.insert(h.e.id); packs.pkg_stream_arrive(h.root); }
    }
    // the hosted ones, a few at a time: each its own worker, so that a slow server keeps nobody else waiting
    if (!P.round.valid()) for (const auto& [e, d] : P.want_hosts) {
        if (P.hosts.size() >= kFetchAtOnce) break;
        if (P.busy.count(e.id) || P.known.count(e.id) || P.refused.count(e.id) || packs.pkg_slot_of(e.id) >= 0) continue;
        if (const auto r = P.retry.find(e.id); r != P.retry.end() && !r->second.due(now)) continue;
        P.busy.insert(e.id);
        P.hosts.push_back(std::async(std::launch::async, [e = e]() {
            jobs::Background bg;
            const auto t0 = std::chrono::steady_clock::now();
            Host h; h.e = e;
            std::string err; int why = 0;
            if (e.hosted()) {
                h.root = res::where("cache:sectors") + "/" + e.id;
                place_fetch::host_place(h.root, e.from);
                if (!place_fetch::ensure_standin(e.id, h.root, e.version, {}, &err, &h.bytes, &why)) { h.why = err; h.keep_out = why == place_fetch::kManifest || why == place_fetch::kTooBig; h.hopeless = place_fetch::permanent(why); return h; }
            } else h.root = e.from;
            std::vector<std::string> said;
            h.ok = sector_check::folder(h.root, e.id, e.sector, said);
            h.keep_out = !h.ok;
            for (const std::string& s : said) h.why += (h.why.empty() ? "" : "; ") + s;
            h.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            return h;
        }));
    }
    // A NEW ROUND: when the player has moved far enough (sooner the faster), and now and then for the servers' sake
    if (P.round.valid()) return;
    const glm::vec3 eye = eng.player_.eye_position();
    const globe::Chart& c = globe::current();
    const glm::dvec3 G = globe::to_planet(c, double(eye.x), double(eye.z));
    const double dt_s = now - P.at_t;
    if (dt_s < 0.7 || (globe::ground_distance(G, P.at) < 900.0 && dt_s < (P.want_hosts.empty() ? 60.0 : 5.0))) return;
    const float over = eye.y - eng.rt_.water_level;
    if (over > float(kSpace)) names_.clear();      // (from space no village is a pixel: only what hangs up there is asked for)
    // where it will be: as far on as it came since the last round
    glm::dvec3 ahead = G; double lead = 0.0;
    if (dt_s < 30.0 && P.at != glm::dvec3(0.0)) {
        const double went = globe::ground_distance(G, P.at);
        lead = went < 60000.0 ? std::min(went / dt_s * kAhead, kMostAhead) : 0.0;      // (a jump by the travel menu is no speed)
        if (lead > 1.0) ahead = glm::normalize(G + glm::normalize(G - P.at) * (lead / globe::kR));
    }
    P.at = G; P.at_t = now;
    // (places by id that are here or on their way: not asked for again; one that left is forgotten, so that it may come back)
    std::set<std::string> here;
    for (auto it = P.known.begin(); it != P.known.end();) { if (packs.pkg_slot_of(*it) >= 0) { P.came[*it] = 0; here.insert(*it); ++it; } else if (packs.pkg_arriving() || ++P.came[*it] > 3) { here.insert(*it); ++it; } else it = P.known.erase(it); }      // (one the loader would not place three times over is not brought again)
    const double reach = over > 9000.0f ? 0.0 : 7200.0;
    P.want_hosts.clear();
    P.round = std::async(std::launch::async, [this, G, ahead, reach, over, wl = eng.rt_.water_level, now, here = std::move(here)]() mutable {
        jobs::Background bg;
        return plan_->make(G, ahead, reach, double(over), wl, now, std::move(here), plan_->want_hosts);
    });
}

// The travel menu: set down at the edge of it, looking at its middle.
void SectorsSys::travel_to(const SectorName& n) {
    const glm::dvec2 h = globe::home_az(n.G);
    globe::set_current(globe::near_home(h.x, h.y) ? globe::Chart{} : globe::near_chart(globe::Chart{}, h.x, h.y));
    const glm::dvec2 p = globe::to_chart(globe::current(), n.G);
    eng.player_.position = glm::vec3(float(p.x), 0.0f, float(p.y) + 85.0f);
    eng.player_.position.y = std::max(world_ground_height(eng.player_.position.x, eng.player_.position.z, eng.rt_.water_level, 9), eng.rt_.water_level) + 1.2f;
    eng.player_.yaw = 0.0f; eng.player_.pitch = 0.0f;
    eng.player_.velocity = glm::vec3(0.0f);
    eng.prev_player_position_ = eng.player_.position;
    eng.fly_mode_ = false;
    eng.globe_moved_player_ = true;
    eng.sys<PlantsSys>().wv_reset();
    eng.near_static_src_[0] = SIZE_MAX;
    eng.site_retry_at_ = 0.0;
    log::infof("[sectors] travelled to %s (%.0f, %.0f from home)", n.name.c_str(), h.x, h.y);
}

}  // namespace vibe
