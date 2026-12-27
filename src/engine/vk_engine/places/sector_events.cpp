// WHAT HAPPENS IN THE PLACES NEAR THE PLAYER (systems/sectors.h; the rules' own words: engine/sector_logic.h; docs/systems/places.md
// "Logic"). The game's events go in, the places' requests come out and are carried out here - or not: a place asks, the game
// decides (a sound is heard as far as sounds are, a heal is the player's own, a message reaches a place that is awake).
//
// THE COST is bounded whatever the files say: kStepsAFrame steps for all places together, kStepsAPlace for one, the crowd is
// looked at five times a second, one kind at a time. `heard` is one word: an event nobody waits for costs that test.
//
// IN MULTIPLAYER each machine runs the rules for its own player: words, sounds and props are each player's own (what one opens
// stands open for that player). The host's logic for all is a later step: the event list has a version for it.
#include "engine/vk_engine/systems/sectors.h"
#include "engine/vk_engine/systems/combat.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/ui/hud_style.h"

#include "engine/cpu_prof.h"
#include "engine/log.h"
#include "engine/resource.h"
#include "engine/world_sound.h"
#include "npc/npc.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace vibe {
namespace {
namespace sl = sector_logic;
constexpr size_t kStepsAFrame = 6000, kStepsAPlace = 1500;
constexpr float  kLookEvery = 0.07f;      // seconds between two looks (player, people, cars in turn: each kind every 0.2 s)

// The game's sounds a place may ask for, by name.
struct Sound { const char* name; ClipID clip; int n; };
const Sound kSounds[] = {
    { "splash", ClipID::Splash, 1 }, { "beep", ClipID::Beep, 1 }, { "door", ClipID::Door1, 1 }, { "shut", ClipID::Door2, 1 }, { "locked", ClipID::Door3, 1 },
    { "slide", ClipID::Door4, 1 }, { "garage", ClipID::Door5, 1 }, { "glass", ClipID::GlassShatter, 1 }, { "crack", ClipID::GlassCrack1, 2 }, { "metal", ClipID::Impact, 1 },
    { "bird", ClipID::Bird1, 9 }, { "thunder", ClipID::Thunder1, 3 }, { "siren", ClipID::Siren, 1 }, { "laser", ClipID::Laser, 1 }, { "boom", ClipID::ExplFar1, 5 }, { "shot", ClipID::GunRifleMid1, 3 },
};
std::string kept_file() { return res::where("cache:logic") + "/kept.txt"; }
}  // namespace

void SectorsSys::logic_arrived(const std::string& id, sl::Place& p) {
    if (!kept_read_) {      // (once: a small text - a line `= <id>` and that place's variables)
        kept_read_ = true;
        std::ifstream f(std::filesystem::u8path(kept_file()), std::ios::binary);
        std::string l;
        while (std::getline(f, l)) { if (l.rfind("= ", 0) == 0) kept_.push_back({ l.substr(2), {} }); else if (!kept_.empty()) kept_.back().second += l + "\n"; }
    }
    for (const auto& k : kept_) if (k.first == id) p.restore(k.second);
    log::infof("[logic] %s: %zu rules of %zu steps, %zu areas, %zu targets, %zu props", id.c_str(), p.program().rules.size(), p.program().steps.size(), p.program().areas.size(), p.program().targets.size(), p.program().props.size());
}
void SectorsSys::logic_left(const std::string& id, const sl::Place& p) {
    const std::string t = p.kept();
    if (t.empty()) return;
    for (auto& k : kept_) if (k.first == id) { kept_new_ = kept_new_ || k.second != t; k.second = t; return; }
    kept_.push_back({ id, t });
    kept_new_ = true;
}
void SectorsSys::logic_save() {
    std::vector<PkgLogic> all;
    eng.sys<PackagesSys>().pkg_logic_list(all);
    for (const PkgLogic& a : all) logic_left(*a.id, *a.place);
    if (!kept_new_) return;
    kept_new_ = false;
    std::error_code ec;
    const std::filesystem::path file = std::filesystem::u8path(kept_file());
    std::filesystem::create_directories(file.parent_path(), ec);
    std::string out;
    for (const auto& k : kept_) out += "= " + k.first + "\n" + k.second;
    { std::ofstream f(file.string() + ".part", std::ios::binary | std::ios::trunc); f << out; }
    std::filesystem::rename(file.string() + ".part", file, ec);
}

void SectorsSys::events_tick(float dt) {
    CPU_SCOPE("+sectors-logic");
    static thread_local std::vector<PkgLogic> close;
    close.clear();
    eng.sys<PackagesSys>().pkg_logic_list(close);
    awake_.clear(); heard_ = 0; offer_place_ = -1;
    if (close.empty()) { hit_place_ = -1; return; }
    const auto t0 = std::chrono::steady_clock::now();
    const glm::vec3 feet = eng.player_.position;
    for (const PkgLogic& n : close) {
        const glm::vec3 l(n.Xi * glm::vec4(feet, 1.0f));
        const float w = n.place->program().wake;
        if (n.place->asleep() || l.x * l.x + l.z * l.z > w * w) {
            // (who left is told so: nobody stands in an area of a place that sleeps)
            for (int k = 0; k < 3; ++k) n.place->look(sl::Who(k), nullptr, 0);
            continue;
        }
        awake_.push_back({ *n.id, n.place, n.X, n.Xi });
        heard_ |= n.place->program().listens;
    }
    if (awake_.empty()) return;
    // who is where: one kind a turn
    look_in_ -= dt;
    if (look_in_ <= 0.0f) {
        look_in_ = kLookEvery;
        const sl::Who who = sl::Who(look_k_); look_k_ = (look_k_ + 1) % 3;
        sl::Seen s[64];
        for (const Awake& a : awake_) {
            if (!a.place->program().watched[int(who)]) continue;
            size_t n = 0;
            const float w = a.place->program().wake;
            const auto add = [&](uint32_t id, glm::vec3 p) { const glm::vec3 l(a.Xi * glm::vec4(p, 1.0f)); if (n < std::size(s) && l.x * l.x + l.z * l.z < w * w) s[n++] = { id, l }; };
            if (who == sl::Who::Player) add(0, feet);
            else for (const npc::View& v : eng.npc_views_) {
                const bool person = v.kind == npc::Kind::Person;
                if (person == (who == sl::Who::Npc) && !(person && v.hidden)) add(v.id, v.pos);
            }
            if (who == sl::Who::Car && eng.jeep_driving()) add(0x10000u, feet);
            a.place->look(who, s, n);
        }
    }
    // what is offered where the player stands
    if (heard(sl::On::Use) && eng.state_ == State::Playing) for (size_t i = 0; i < awake_.size() && offer_place_ < 0; ++i)
        if (const int r = awake_[i].place->offer(glm::vec3(awake_[i].Xi * glm::vec4(feet, 1.0f))); r >= 0) { offer_place_ = int(i); offer_rule_ = r; }
    // the rules, each place its share - the one that did not get its turn last frame first
    const sl::Now now{ time_, eng.rt_.time_of_day, glm::clamp(eng.env_ ? eng.env_->night : 0.0f, 0.0f, 1.0f), eng.wx_cur_.rain };
    size_t left = kStepsAFrame;
    for (size_t k = 0; k < awake_.size() && left; ++k) {
        const size_t i = (turn_ + k) % awake_.size();
        Awake& a = awake_[i];
        asked_.clear();
        const bool was = a.place->asleep();
        left -= a.place->tick(now, std::min(left, kStepsAPlace), asked_);
        if (a.place->asleep() && !was) log::warnf("[logic] %s is put to sleep: %s", a.id.c_str(), a.place->why().c_str());
        for (size_t q = 0; q < asked_.size(); ++q) carry_out(a, asked_[q]);
        if (!left) turn_ = i;
    }
    save_in_ -= dt;
    if (save_in_ <= 0.0f) { save_in_ = 60.0f; logic_save(); }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    cost_ms_ += ms; worst_ms_ = std::max(worst_ms_, ms);
    static const bool lg = std::getenv("VIBE_LOG_LOGIC") != nullptr;      // VIBE_LOG_LOGIC=1: what the places' rules ask for, and every 600 frames what running them costs
    if (++cost_n_ >= 600) {
        if (lg) log::infof("[logic] %.1f microseconds a frame, %.2f ms at most: %zu places awake", cost_ms_ * 1000.0 / cost_n_, worst_ms_, awake_.size());
        cost_n_ = 0; cost_ms_ = worst_ms_ = 0.0;
    }
}

void SectorsSys::event(sl::On e, glm::vec3 at, float value, sl::Who who) {
    if (!heard(e)) return;
    for (const Awake& a : awake_) if (a.place->program().hears(e)) a.place->post({ e, who, -1, {}, value, glm::vec3(a.Xi * glm::vec4(at, 1.0f)) });
}

bool SectorsSys::on_range(glm::vec3 p) const {
    for (const Awake& a : awake_) if (a.place->range_at(glm::vec3(a.Xi * glm::vec4(p, 1.0f)))) return true;
    return false;
}

bool SectorsSys::shot_target(glm::vec3 a, glm::vec3 b, glm::vec3& at) {
    hit_place_ = -1;
    if (!heard(sl::On::Hit)) return false;
    float best = 1.0f;
    for (size_t i = 0; i < awake_.size(); ++i) {
        const Awake& w = awake_[i];
        if (w.place->program().targets.empty()) continue;
        float t = 1.0f;
        const int k = w.place->target_on(glm::vec3(w.Xi * glm::vec4(a, 1.0f)), glm::vec3(w.Xi * glm::vec4(b, 1.0f)), t);
        if (k >= 0 && t <= best) { best = t; hit_place_ = int(i); hit_target_ = k; }
    }
    if (hit_place_ < 0) return false;
    at = hit_at_ = glm::mix(a, b, best);
    return true;
}
void SectorsSys::shot_hit(float from_metres) {
    if (hit_place_ < 0 || size_t(hit_place_) >= awake_.size()) return;
    const Awake& w = awake_[size_t(hit_place_)];
    w.place->post({ sl::On::Hit, sl::Who::Player, hit_target_, {}, from_metres, glm::vec3(w.Xi * glm::vec4(hit_at_, 1.0f)) });
    hit_place_ = -1;
}

void SectorsSys::shot_struck(glm::vec3 at, float from_metres) {
    for (const Awake& a : awake_) {
        const glm::vec3 l(a.Xi * glm::vec4(at, 1.0f));
        const auto& T = a.place->program().targets;
        for (size_t k = 0; k < T.size(); ++k)
            if (glm::all(glm::greaterThanEqual(l, T[k].lo - 0.06f)) && glm::all(glm::lessThanEqual(l, T[k].hi + 0.06f))) { a.place->post({ sl::On::Hit, sl::Who::Player, int(k), {}, from_metres, l }); return; }
    }
}

bool SectorsSys::use() {
    if (offer_place_ < 0 || size_t(offer_place_) >= awake_.size()) return false;
    const Awake& a = awake_[size_t(offer_place_)];
    a.place->use(offer_rule_, glm::vec3(a.Xi * glm::vec4(eng.player_.position, 1.0f)));
    return true;
}

void SectorsSys::carry_out(const Awake& a, const sl::Request& r) {
    static const bool lg = std::getenv("VIBE_LOG_LOGIC") != nullptr;
    if (lg) log::infof("[logic] %s asks: %d \"%s\" \"%s\" %.2f", a.id.c_str(), int(r.what), r.words.c_str(), r.more.c_str(), double(r.value));
    const glm::vec3 at = r.placed ? glm::vec3(a.X * glm::vec4(r.at, 1.0f)) : eng.player_.eye_position();
    switch (r.what) {
    case sl::Ask::Say: say_ = { r.words, {}, a.id, time_ + double(r.seconds > 0.0f ? r.seconds : 2.0f + 0.05f * float(r.words.size())), time_ }; break;
    case sl::Ask::Title: title_ = { r.words, r.more, a.id, time_ + 4.5, time_ }; break;
    case sl::Ask::Task: task_ = { r.words, {}, a.id, r.words.empty() ? 0.0 : 1e18, time_ }; break;
    case sl::Ask::Sound:
        if (!eng.world_sound_) break;
        for (const Sound& s : kSounds) if (r.words == s.name) { eng.world_sound_->play_at(ClipID(int(s.clip) + int(time_ * 7.0) % s.n), at, std::min(r.value, 2.0f)); return; }
        { static int told = 0; if (told < 12) { ++told; log::warnf("[logic] %s asks for the sound %s, which there is not", a.id.c_str(), r.words.c_str()); } }
        break;
    case sl::Ask::Effect: {
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        if (r.words == "blast") { eng.sys<SmokeSys>().spawn_explosion(at, std::clamp(r.value, 0.2f, 3.0f), true); break; }
        for (int k = 0; k < std::clamp(int(r.value * 2.0f), 1, 6); ++k) eng.sys<CombatSys>().spawn_hit_particles(at, up, -up);
        break;
    }
    case sl::Ask::Heal: if (eng.mp_ && eng.mp_->health > 0.0f) eng.mp_->health = std::min(100.0f, eng.mp_->health + r.value); break;
    case sl::Ask::Send:
        for (const Awake& w : awake_) if (r.more.empty() ? w.place == a.place : w.id == r.more) w.place->post({ sl::On::Message, sl::Who::Player, -1, r.words, r.value });
        break;
    default: break;
    }
}

void SectorsSys::hud() {
    if (eng.state_ != State::Playing || eng.sys<StorySys>().story_active()) return;
    // (a place's line goes when the place sleeps)
    if (task_.until > time_ && std::none_of(awake_.begin(), awake_.end(), [&](const Awake& a) { return a.id == task_.from; })) task_.until = 0.0;
    const bool any = say_.until > time_ || title_.until > time_ || task_.until > time_ || offer_place_ >= 0;
    if (!any) return;
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* f = eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y, s = hud::scale(H);
    const auto fade = [&](const Line& l) { return float(std::clamp(std::min((time_ - l.since) / 0.35, (l.until - time_) / 0.6), 0.0, 1.0)); };
    if (title_.until > time_) {
        const float a = fade(title_), px = 58.0f * s, w = hud::spaced_w(f, px, title_.words.c_str());
        const float y = H * 0.21f;
        hud::spaced(dl, f, px, ImVec2(0.5f * (W - w), y), hud::kText, title_.words.c_str(), a);
        dl->AddRectFilled(ImVec2(0.5f * W - 60.0f * s, y + 74.0f * s), ImVec2(0.5f * W + 60.0f * s, y + 76.0f * s), hud::fade(hud::kText, 0.6f * a));
        if (!title_.more.empty()) { const float q = 23.0f * s, v = hud::spaced_w(f, q, title_.more.c_str()); hud::spaced(dl, f, q, ImVec2(0.5f * (W - v), y + 88.0f * s), hud::kText, title_.more.c_str(), 0.9f * a); }
    }
    if (say_.until > time_) hud::message(dl, f, s, W * 0.5f, H * 0.76f, say_.words.c_str(), hud::kText, fade(say_));
    if (task_.until > time_) hud::message(dl, f, s, W * 0.5f, H * 0.045f, task_.words.c_str(), hud::kText, fade(task_), 26.0f);
    if (offer_place_ >= 0 && size_t(offer_place_) < awake_.size()) hud::key_prompt(dl, f, s, W * 0.5f, H * 0.62f, eng.sys<HudSys>().bind_label(Action::Use).c_str(), awake_[size_t(offer_place_)].place->prompt(offer_rule_).c_str());
}

}  // namespace vibe
