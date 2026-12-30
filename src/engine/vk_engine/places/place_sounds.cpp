// What a place sounds like: systems/place_sounds.h.
#include "engine/vk_engine/systems/place_sounds.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/sound_env.h"

#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/place_package.h"
#include "engine/resource.h"
#include "engine/station_music.h"
#include "engine/world_sound.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <string>
#include <vector>

namespace vibe {
namespace {
constexpr size_t kVoices = 8;                // sounds of places heard at once, the loudest
constexpr float  kReadFrom = 40.0f;          // (m) a file is read when its sound is that far from being heard
constexpr float  kKeep = 25.0f;              // (s) nobody near: its samples are given back
constexpr float  kRise = 1.2f, kFall = 2.0f; // (1/s) how fast one comes and goes
constexpr float  kSilent = 0.002f;
constexpr uint64_t kLongest = 48000u * 300u; // samples: five minutes (a longer file stays silent: it may come from anybody)
using Set = std::vector<station_music::Record>;

struct Tune {                                // a file, however many places sound with it
    std::string uri;
    std::future<Set> pending;
    std::shared_ptr<const Set> set;
    float idle = 0.0f;
    bool  none = false;                      // (not there, or not a sound file: said once)
};
struct Voice {                               // one `sound` line that is heard
    std::string id; size_t line = 0;
    std::shared_ptr<const Set> set;          // (held for the audio thread as long as the voice is)
    station_music::RecordPlayer player;
    uint32_t sound = 0;
    float level = 0.0f, want = 0.0f;
    glm::vec3 from{ 0.0f };
    bool wanted = false;
    float round_hz = 0.0f;                   // (> 0: from all sides, through this low-pass; its level has the distance in it)
};
Set read_tune(const std::string& uri) {
    jobs::Background bg;
    Set out;
    station_music::Record r; r.file = r.title = uri;
    int ch = 0; std::vector<int16_t> pcm;
    const std::string path = res::resolve(uri);
    if (path.empty() || !AudioEngine::decode_file(path.c_str(), r.rate, ch, pcm, kLongest) || ch < 1 || r.rate < 8000) return out;
    r.pcm = station_music::mono_loop(pcm, ch, 0, 0);
    if (!r.pcm.empty()) out.push_back(std::move(r));
    return out;
}
}  // namespace

struct PlaceSounds {
    std::vector<Tune> tunes;
    std::vector<std::unique_ptr<Voice>> voices;
    double clock = 0.0;                      // seconds played: where in its loop a sound is when somebody comes near
    struct Near { const std::string* id; size_t line; const place_package::Sound* s; float gain; glm::vec3 from; };
    std::vector<Near> close;
    std::vector<PkgNear> packages;

    Tune& tune(const std::string& uri) {
        for (Tune& t : tunes) if (t.uri == uri) return t;
        tunes.emplace_back(); tunes.back().uri = uri;
        return tunes.back();
    }
};

PlaceSoundsSys::Sys(VulkanEngine& engine) : SysBase(engine), s_(std::make_unique<PlaceSounds>()) {}
PlaceSoundsSys::~Sys() = default;

void PlaceSoundsSys::stop() {
    if (eng.world_sound_) for (auto& v : s_->voices) if (v->sound) eng.world_sound_->stream_stop(v->sound);
    s_->voices.clear();
    s_->tunes.clear();      // (a file that is being read is waited for)
}

void PlaceSoundsSys::tick(float dt) {
    if (!eng.world_sound_) return;
    PlaceSounds& S = *s_;
    S.packages.clear(); S.close.clear();
    eng.sys<PackagesSys>().pkg_near_list(S.packages);
    if (S.packages.empty() && S.voices.empty() && S.tunes.empty()) return;
    S.clock += dt;
    const glm::vec3 ear = eng.current_frame_view_.eye_pos;
    const float hour = eng.rt_.time_of_day;
    for (Tune& t : S.tunes) t.idle += dt;
    for (const PkgNear& P : S.packages) {
        if (P.p->sounds.empty()) continue;
        const glm::vec3 l(P.Xi * glm::vec4(ear, 1.0f));
        for (size_t i = 0; i < P.p->sounds.size(); ++i) {
            const place_package::Sound& s = P.p->sounds[i];
            if (!s.on(hour)) continue;
            const glm::vec3 at = s.nearest(l);
            const float d = glm::distance(at, l);
            if (d > s.hear + kReadFrom) continue;
            Tune& t = S.tune(P.p->uri(s.file));
            t.idle = 0.0f;
            if (!t.set && !t.none && !t.pending.valid()) t.pending = std::async(std::launch::async, read_tune, t.uri);
            if (d >= s.hear || !t.set) continue;
            const sound_space::Shape shape{ s.full, s.tone, s.hear };
            S.close.push_back({ P.id, i, &s, s.level * sound_space::gain(d, shape), glm::vec3(P.X * glm::vec4(at, 1.0f)) });
        }
    }
    for (Tune& t : S.tunes) {
        if (!t.pending.valid() || t.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
        Set got = t.pending.get();
        t.none = got.empty();
        if (t.none) log::warnf("[place sound] %s: not there, not a sound file, or longer than five minutes", t.uri.c_str());
        else t.set = std::make_shared<const Set>(std::move(got));
    }
    std::erase_if(S.tunes, [](const Tune& t) { return t.idle > kKeep && !t.pending.valid(); });
    if (S.close.size() > kVoices) {
        std::partial_sort(S.close.begin(), S.close.begin() + kVoices, S.close.end(), [](const PlaceSounds::Near& a, const PlaceSounds::Near& b) { return a.gain > b.gain; });
        S.close.resize(kVoices);
    }
    for (auto& v : S.voices) v->wanted = false;
    for (const PlaceSounds::Near& n : S.close) {
        Voice* v = nullptr;
        for (auto& o : S.voices) if (o->line == n.line && o->id == *n.id) { v = o.get(); break; }
        if (!v) {
            S.voices.push_back(std::make_unique<Voice>());
            v = S.voices.back().get();
            v->id = *n.id; v->line = n.line;
            for (const PkgNear& P : S.packages) if (P.id == n.id) v->set = S.tune(P.p->uri(n.s->file)).set;
            const station_music::Record& r = v->set->front();
            v->player.set(v->set.get(), 0, 1);
            v->player.seek({ 0, size_t(std::fmod(S.clock, double(r.pcm.size()) / double(r.rate)) * double(r.rate)), 0 });
            v->sound = eng.world_sound_->stream_start(n.id->c_str() + (":" + n.s->file), [](void* p, float* out, size_t k) { return static_cast<station_music::RecordPlayer*>(p)->read(out, k); },
                                                      &v->player, r.rate, sound_space::Shape{ n.s->full, n.s->tone, n.s->hear });
        }
        v->wanted = true; v->from = n.from;
        const float in = eng.sound_env_ ? eng.sound_env_->outside_gain : 1.0f, in_hz = eng.sound_env_ ? eng.sound_env_->outside_hz : 14000.0f;      // (the wind's own rule: less of it under a roof)
        v->want = n.s->round ? n.gain * in : n.s->level; v->round_hz = n.s->round ? std::min(n.s->tone, in_hz) : 0.0f;
    }
    for (auto& v : S.voices) {
        const float target = v->wanted ? v->want : 0.0f;
        v->level += (target - v->level) * (1.0f - std::exp(-(target > v->level ? kRise : kFall) * dt));
        if (v->sound) eng.world_sound_->stream_update(v->sound, v->from, glm::vec3(0.0f), v->level, v->round_hz);
        if (!v->wanted && v->level < kSilent && v->sound) { eng.world_sound_->stream_stop(v->sound); v->sound = 0; }
    }
    std::erase_if(S.voices, [](const std::unique_ptr<Voice>& v) { return !v->wanted && !v->sound; });
}

} // namespace vibe
