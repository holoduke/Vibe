// POLICE VOICES, the sound (2026-12-13; police_voice.h here, the rules npc/police_voice.h, docs/ARCHITECTURE.md
// "Police voices").
//
//   - The bank (assets/voice/police/voices.txt) is read at the first use; a voice's recordings are decoded on a worker
//     when an officer with that voice is within kNearM of the listener, and kept.
//   - A line is a STREAM through WorldSound at the officer's head (three speakers: two mouths, one radio), so it has the
//     distance law, the low-pass of what is between (a car, a wall, a hill), its share of the surroundings' echo. The
//     source is given the listener's own velocity: no Doppler on a voice.
//   - A shout is heard to about 80 m outdoors (kShout: -6 dB at 9 m, -22 dB at 60 m, nothing at 100 m); a calm line to
//     the dispatcher is 9 dB quieter, and also comes out of another officer's radio near by (npc::voice::RadioTone), or
//     out of his own car's when he sits in it.
#include "engine/vk_engine/people/police_voice.h"

#include "engine/audio.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/sound_space.h"
#include "engine/vk_engine/state/people.h"
#include "engine/world_sound.h"
#include "npc/npc.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

namespace vibe::police_voice {
namespace {

namespace nv = npc::voice;

constexpr int   kRate = 48000;
constexpr float kNearM = 300.0f;          // an officer this near: his voice's recordings are read
constexpr float kHeadM = 1.62f;           // his mouth over his feet
constexpr float kShoutLevel = 1.6f;       // a shout against a recording at -18 LUFS (a talk's line is 1)
constexpr float kCalmLevel = 0.55f;       // a calm line to the dispatcher
constexpr float kRadioLevel = 0.9f;       // ... out of a radio's speaker
constexpr float kRadioReachM = 150.0f;    // another officer this near the speaker has him on his radio
constexpr float kRadioLateS = 0.12f;      // the radio is that much behind his mouth
// (ref_m, top_hz, hear_m, excess dB a metre, the air's half distance)
const sound_space::Shape kShout{ 5.0f, 8000.0f, 100.0f, 0.04f, sound_space::kAirHalfM };
const sound_space::Shape kRadio{ 1.2f, 3200.0f, 30.0f, 0.05f, sound_space::kAirHalfM };

struct PClip { std::vector<int16_t> pcm; float seconds = 0.0f; };

// (a worker) one recording, mono at kRate
std::shared_ptr<PClip> load_clip(std::string path) {
    jobs::Background bg;      // (engine/jobs.h STREAMING: twelve of these start at once when an officer's voice is first wanted)
    int rate = 0, ch = 0;
    std::vector<int16_t> all;
    if (!AudioEngine::decode_file(path.c_str(), rate, ch, all) || ch < 1 || rate < 8000) { log::warnf("[polvoice] %s could not be read", path.c_str()); return nullptr; }
    auto c = std::make_shared<PClip>();
    const size_t fr = all.size() / size_t(ch);
    if (!fr) return nullptr;
    const size_t n = size_t(double(fr) * double(kRate) / double(rate));
    c->pcm.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const double p = double(i) * double(rate) / double(kRate);
        const size_t a = std::min(size_t(p), fr - 1), b = std::min(a + 1, fr - 1);
        const float x = float(p - double(a));
        float sa = 0.0f, sb = 0.0f;
        for (int k = 0; k < ch; ++k) { sa += float(all[a * size_t(ch) + size_t(k)]); sb += float(all[b * size_t(ch) + size_t(k)]); }
        c->pcm[i] = int16_t(std::clamp((sa + (sb - sa) * x) / float(ch), -32767.0f, 32767.0f));
    }
    c->seconds = float(n) / float(kRate);
    return c;
}

// What the audio thread reads: a recording from its start (after `late` samples of nothing), dry or through the radio.
struct Reader {
    std::atomic<const PClip*> clip{ nullptr };
    std::atomic<uint32_t> seq{ 0 };
    std::atomic<int> late{ 0 };
    bool radio = false;
    // AUDIO THREAD
    uint32_t seen = 0; size_t pos = 0; int wait = 0;
    nv::RadioTone tone;
    size_t read(float* out, size_t n) {
        // (the recording and its number read as a pair: start() stores the recording, then the number - with the number read
        //  first a block could play the NEW recording from the OLD one's position, a click at a line's start)
        uint32_t sq; const PClip* c;
        do { sq = seq.load(std::memory_order_acquire); c = clip.load(std::memory_order_acquire); } while (sq != seq.load(std::memory_order_acquire));
        if (sq != seen) { seen = sq; pos = 0; wait = late.load(std::memory_order_relaxed); }
        const size_t len = c ? c->pcm.size() : 0;
        for (size_t i = 0; i < n; ++i) {
            float x = 0.0f;
            if (wait > 0) --wait;
            else if (pos < len) {
                x = float(c->pcm[pos]) * (1.0f / 32768.0f);
                if (len - pos < 480) x *= float(len - pos) * (1.0f / 480.0f);      // (the last 10 ms fade: a trimmed end is not a click)
                ++pos;
            }
            out[i] = radio ? tone.step(x) : x;
        }
        return n;
    }
};
size_t read_cb(void* u, float* out, size_t n) { return static_cast<Reader*>(u)->read(out, n); }

struct Speaker {
    Reader rd;
    uint32_t snd = 0;                 // its world-sound stream (0: none yet)
    int   view = -1;                  // whose (-1: a fixed place)
    glm::vec3 pos{0.0f};
    float up = kHeadM;                // over the view's feet
    float level = 0.0f;
    double until = -1.0;              // the line ends then
    float idle = 0.0f;
    std::shared_ptr<PClip> clip;      // (kept while it plays)
};
struct Wait {                         // a line asked for whose recording is still being read, or that is said later
    uint32_t view = 0; int voice = -1, clip = -1; nv::Line line = nv::Line::Challenge; double at = 0.0, give_up = 0.0; glm::vec3 pos{0.0f}; bool fixed = false;
};

struct State {
    bool tried = false, ok = false;
    nv::Bank bank;
    nv::Chooser chooser;
    std::map<std::string, std::shared_ptr<PClip>> clips;                  // by "<voice>/<file>"; null: unreadable
    std::map<std::string, std::future<std::shared_ptr<PClip>>> loading;
    std::vector<char> wanted;                                             // (a voice whose recordings are asked for)
    Speaker spk[3];                                                       // 0, 1 mouths; 2 the radio
    std::vector<Wait> waits;
    double now = 0.0;
    float look_t = 0.0f;
    uint32_t rnd = 0x51ED270Bu;
    std::vector<npc::View> views;                                         // (last frame's police people and cars: who has a radio)
    glm::vec3 ear{0.0f};
};
State& S() { static State s; return s; }
bool off() { static const bool o = std::getenv("VIBE_NO_POLICE_VOICE") != nullptr; return o; }      // VIBE_NO_POLICE_VOICE=1: officers say nothing
bool lg() { static const bool l = std::getenv("VIBE_LOG_POLICE_VOICE") != nullptr; return l; }      // VIBE_LOG_POLICE_VOICE=1: every line an officer says (who, his voice, the words, how far) and every one refused for want of its recording

bool bank() {
    State& s = S();
    if (s.tried) return s.ok;
    s.tried = true;
    std::ifstream f("assets/voice/police/voices.txt", std::ios::binary);
    if (!f) { log::warnf("[polvoice] no assets/voice/police/voices.txt: officers are silent"); return false; }
    std::stringstream ss; ss << f.rdbuf();
    std::string err;
    if (!s.bank.parse(ss.str(), err)) { log::warnf("[polvoice] voices.txt: %s", err.c_str()); return false; }
    if (const std::string g = s.bank.gap(); !g.empty()) log::warnf("[polvoice] voices.txt: %s", g.c_str());
    s.wanted.assign(s.bank.voices.size(), 0);
    s.ok = !s.bank.voices.empty();
    log::infof("[polvoice] %zu voices (%zu men, %zu women)", s.bank.voices.size(), s.bank.men.size(), s.bank.women.size());
    return s.ok;
}
void want_voice(int v) {
    State& s = S();
    if (v < 0 || size_t(v) >= s.wanted.size() || s.wanted[size_t(v)]) return;
    s.wanted[size_t(v)] = 1;
    for (int g = 0; g < nv::kLines; ++g)
        for (int c = 0; c < int(s.bank.voices[size_t(v)].lines[g].size()); ++c) {
            const std::string key = s.bank.path(v, nv::Line(g), c);
            if (!s.clips.count(key) && !s.loading.count(key)) s.loading[key] = std::async(std::launch::async, load_clip, "assets/voice/police/" + key + ".ogg");
        }
}
// A recording if it is read (nullptr: not yet, or unreadable - *failed says which).
std::shared_ptr<PClip> cached_clip(const std::string& key, bool* failed) {
    State& s = S();
    if (auto it = s.clips.find(key); it != s.clips.end()) { if (failed) *failed = !it->second; return it->second; }
    if (auto lt = s.loading.find(key); lt != s.loading.end() && lt->second.valid() && lt->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto c = lt->second.get(); s.loading.erase(lt); s.clips[key] = c;
        if (failed) *failed = !c;
        return c;
    }
    return nullptr;
}
bool female_of(const npc::View& v) { return people_look(((uint32_t(v.id)) << 8 | uint32_t(v.look)) + 1u, uint8_t(npc::dress_of(v.look))).female; }

void start(Speaker& sp, std::shared_ptr<PClip> c, int view, glm::vec3 pos, float up, float level, float late_s) {
    State& s = S();
    sp.clip = std::move(c); sp.view = view; sp.pos = pos; sp.up = up; sp.level = level; sp.idle = 0.0f;
    sp.until = s.now + double(sp.clip->seconds + late_s) + 0.05;
    sp.rd.late.store(int(late_s * float(kRate)), std::memory_order_relaxed);
    sp.rd.clip.store(sp.clip.get(), std::memory_order_release);
    sp.rd.seq.fetch_add(1, std::memory_order_release);
}
// The line begins: his mouth, and for a calm line a radio near by.
void begin(const Wait& w, std::shared_ptr<PClip> c) {
    State& s = S();
    const bool calm = nv::radio(w.line);
    const npc::View* me = !w.fixed && w.view < s.views.size() ? &s.views[w.view] : nullptr;
    const bool in_car = me && me->hidden;      // (he sits in his car: its radio is what is heard)
    glm::vec3 pos = w.fixed || !me ? w.pos : me->pos;
    if (!in_car) {
        Speaker* sp = s.now >= s.spk[0].until ? &s.spk[0] : s.now >= s.spk[1].until ? &s.spk[1] : nullptr;
        if (sp) start(*sp, c, w.fixed ? -1 : int(w.view), pos, kHeadM, calm ? kCalmLevel : kShoutLevel, 0.0f);
    }
    if (calm && s.now >= s.spk[2].until) {
        // whose radio: his own car's when he sits in it, else the police person or car nearest the listener within reach of him
        int best = in_car ? int(w.view) : -1; float bd = 1e9f;
        if (!in_car)
            for (size_t k = 0; k < s.views.size(); ++k) {
                const npc::View& o = s.views[k];
                if (k == w.view && !w.fixed) continue;
                const bool cop = o.kind == npc::Kind::Person && !o.hidden && npc::is_police(o.look);
                const bool car = o.kind == npc::Kind::Car && !o.hidden && (o.style & npc::kCarPolice);
                if (!cop && !car) continue;
                if (glm::distance(o.pos, pos) > kRadioReachM) continue;
                const float d = glm::distance(o.pos, s.ear);
                if (d < bd) { bd = d; best = int(k); }
            }
        if (best >= 0) start(s.spk[2], c, best, s.views[size_t(best)].pos, 1.25f, kRadioLevel, in_car ? 0.0f : kRadioLateS);
    }
    if (lg()) {
        const nv::Voice& vo = s.bank.voices[size_t(w.voice)];
        log::infof("[polvoice] officer %d (%s) says %s '%s', %.1f m away, %.2f s%s", w.fixed ? -1 : int(w.view), vo.id.c_str(), nv::line_name(w.line),
                   vo.lines[int(w.line)][size_t(w.clip)].text.c_str(), double(glm::distance(pos, s.ear)), double(c->seconds), in_car ? " (from his car's radio)" : "");
    }
}
void queue(uint32_t view, int voice, nv::Line l, int clip, float after_s, bool fixed = false, glm::vec3 pos = glm::vec3(0.0f)) {
    State& s = S();
    if (voice < 0 || size_t(voice) >= s.bank.voices.size() || int(l) >= nv::kLines || clip < 0 || size_t(clip) >= s.bank.voices[size_t(voice)].lines[int(l)].size()) return;
    want_voice(voice);
    Wait w; w.view = view; w.voice = voice; w.clip = clip; w.line = l; w.at = s.now + double(after_s); w.give_up = w.at + 0.6; w.fixed = fixed; w.pos = pos;
    s.waits.push_back(w);
}

}  // namespace

bool say(uint32_t view, const npc::View& v, npc::voice::Line l, npc::voice::Say* said, float after_s) {
    if (off() || !bank()) return false;
    State& s = S();
    s.rnd = s.rnd * 1664525u + 1013904223u;
    nv::Say sy;
    const bool fem = female_of(v);
    float secs = 2.0f;
    if (!s.chooser.ask(s.bank, view, fem, l, s.now + double(after_s), s.rnd >> 8, sy, secs)) return false;
    if (auto c = cached_clip(s.bank.path(sy.voice, l, sy.clip), nullptr)) s.chooser.lasts(view, s.now + double(after_s), c->seconds);
    queue(view, sy.voice, l, sy.clip, after_s);
    if (said) *said = sy;
    return true;
}

void heard(uint32_t view, int voice, npc::voice::Line l, int clip, float after_s) {
    if (off() || !bank()) return;
    queue(view, voice, l, clip, std::clamp(after_s, 0.0f, 10.0f));
}

// ---------------------------------------------------------------------------------------------------------------------
// THE MOMENTS (the host). The challenge and the arrest below the level officers fire from are the officer's duty's
// (npc/officer_duty.h: wanted_world.cpp notes them); the rest is read here from who is wanted and where.
// ---------------------------------------------------------------------------------------------------------------------
namespace {
constexpr float kChallengeM = 16.0f, kChallengeOutM = 22.0f;      // a fight's first officer calls from here; again once the suspect was this far
constexpr float kRunV = 3.5f;              // m/s: the suspect runs
constexpr float kHearShotM = 60.0f;        // an officer this near a player's shot calls it
constexpr float kCustodyAfterS = 4.0f;     // the report to the dispatcher after the arrest's words
struct Mem { bool challenged = false, searching = false; int stars = 0; float chase_t = 0.0f; };
struct Pend { Note what; glm::vec3 at; uint32_t view; };
struct Moments {
    std::unordered_map<uint32_t, Mem> mem;
    std::vector<Pend> notes;
    std::vector<uint32_t> quiet;
};
Moments& M() { static Moments m; return m; }
bool on_foot(const npc::View& v) { return v.kind == npc::Kind::Person && !v.hidden && npc::is_police(v.look) && v.pose != npc::Pose::Sit; }
// the officer on foot nearest a place (within r; not the one at `not_at`): his index, or -1
int nearest(std::span<const npc::View> views, glm::vec3 p, float r, bool any_police = false, const glm::vec3* not_at = nullptr) {
    int best = -1; float bd = r;
    for (size_t k = 0; k < views.size(); ++k) {
        const npc::View& v = views[k];
        if (!(any_police ? (v.kind == npc::Kind::Person && npc::is_police(v.look)) : on_foot(v))) continue;
        if (not_at && glm::distance(v.pos, *not_at) < 1.0f) continue;
        if (std::abs(v.pos.y - p.y) > 2000.0f) continue;      // (an officer who was killed is kept far under the ground until he is brought back: npc.cpp - he reports nothing)
        const float d = glm::distance(glm::vec2(v.pos.x, v.pos.z), glm::vec2(p.x, p.z));
        if (d < bd) { bd = d; best = int(k); }
    }
    return best;
}
}  // namespace

void gate_warning(glm::vec3 gate, glm::vec3 feet) {
    if (off()) return;
    State& s = S();
    static bool warned = false;
    static double next = 0;
    static int line = 1;
    const glm::vec3 offset = feet - gate;
    const float d = glm::length(offset);
    if (d > 11.0f) warned = false;
    if (d > 28.0f || warned || s.now < next || offset.z > 1.8f) return;
    const std::string key = "prison/gate" + std::to_string(line);
    if (!s.clips.count(key) && !s.loading.count(key))
        s.loading[key] = std::async(std::launch::async, load_clip, "assets/voice/" + key + ".ogg");
    bool failed = false;
    auto c = cached_clip(key, &failed);
    if (failed) { line = line % 6 + 1; next = s.now + 1.0; return; }
    if (!c || d > 6.5f || s.now < s.spk[0].until || s.now < s.spk[1].until) return;
    // Use the officer at the post. A deserted gate stays silent.
    for (size_t i = 0; i < s.views.size(); ++i) {
        const auto& v = s.views[i];
        if (!on_foot(v) || glm::distance(v.pos, gate) > 4.0f) continue;
        start(s.spk[0], c, int(i), v.pos, kHeadM, kShoutLevel, 0.0f);
        if (lg()) log::infof("[polvoice] prison gate warning %d, officer %zu", line, i);
        warned = true;
        next = s.now + 12.0;
        line = line % 6 + 1;
        break;
    }
}

void note(Note what, glm::vec3 at, uint32_t view) {
    if (off()) return;
    Moments& m = M();
    if (what == Note::Quiet) m.quiet.push_back(view);
    else if (m.notes.size() < 32) m.notes.push_back({ what, at, view });
}

void watch(std::span<const npc::View> views, std::span<const Suspect> suspects, float dt, std::vector<Told>& tell) {
    Moments& m = M();
    if (off() || !bank()) { m.notes.clear(); m.quiet.clear(); return; }
    auto says = [&](int view, nv::Line l, float after = 0.0f) {
        if (view < 0) return false;
        Told t; t.view = uint32_t(view); t.line = l; t.after_s = after;
        if (!say(uint32_t(view), views[size_t(view)], l, &t.say, after)) return false;
        tell.push_back(t);
        return true;
    };
    for (uint32_t who : m.quiet) m.mem.erase(who);
    m.quiet.clear();
    // (an arrest first: its stars are gone this frame, and that is not "lost")
    for (const Pend& n : m.notes) {
        if (n.what != Note::Arrested) continue;
        const int k = nearest(views, n.at, 12.0f);
        says(k, nv::Line::Arrest);
        if (!says(k, nv::Line::Custody, kCustodyAfterS)) says(nearest(views, n.at, 300.0f, true), nv::Line::Custody, kCustodyAfterS);
        for (const Suspect& s : suspects) if (s.stars <= 0) m.mem.erase(s.id);
    }
    for (const Suspect& s : suspects) {
        Mem& me = m.mem[s.id];
        me.chase_t = std::max(me.chase_t - dt, 0.0f);
        const float speed = glm::length(glm::vec2(s.vel.x, s.vel.z));
        if (s.stars > 0) {
            const int k = nearest(views, s.feet, 80.0f);
            const float d = k >= 0 ? glm::distance(glm::vec2(views[size_t(k)].pos.x, views[size_t(k)].pos.z), glm::vec2(s.feet.x, s.feet.z)) : 1e9f;
            // the challenge of a FIGHT (from the level officers fire at): once, by the first officer who has him within 16 m.
            // Below that level the officer's duty calls it (Note::Call, Note::ArrestCall).
            if (s.stars >= s.fire_from && d <= kChallengeM && !me.challenged) { if (says(k, s.in_car ? nv::Line::Car : nv::Line::Challenge)) me.challenged = true; }
            else if (d > kChallengeOutM) me.challenged = false;
            // he runs
            if (!s.in_car && speed > kRunV && d > 6.0f && d < 70.0f && me.chase_t <= 0.0f && says(k, nv::Line::Chase)) me.chase_t = 12.0f;
            // lost from sight: the search begins
            if (s.searching && !me.searching) says(nearest(views, s.feet, 300.0f, true), nv::Line::Lost);
        } else if (me.stars > 0) {
            // the stars went (not by an arrest - that erased his memory below - nor by his death): given up
            says(nearest(views, s.feet, 300.0f, true), nv::Line::Lost);
        }
        me.searching = s.searching; me.stars = s.stars;
    }
    for (const Pend& n : m.notes) {
        switch (n.what) {
        case Note::Shot: says(nearest(views, n.at, kHearShotM), nv::Line::Fire); break;
        case Note::Reload: if (n.view < views.size() && on_foot(views[n.view])) says(int(n.view), nv::Line::Reload); break;
        case Note::Call: if (n.view < views.size()) says(int(n.view), n.at.x > 0.5f ? nv::Line::Car : nv::Line::Challenge); break;
        case Note::ArrestCall: if (n.view < views.size()) says(int(n.view), nv::Line::Arrest); break;
        case Note::OfficerDown: says(nearest(views, n.at, kHearShotM, false, &n.at), nv::Line::Hit); break;
        default: break;
        }
    }
    m.notes.clear();
}

void tick(WorldSound* ws, std::span<const npc::View> views, glm::vec3 ear, glm::vec3 ear_fwd, glm::vec3 ear_vel, float dt, uint64_t frame) {
    if (off() || !ws) return;
    State& s = S();
    s.now += double(dt);
    s.ear = ear;
    s.views.assign(views.begin(), views.end());
    // VIBE_TEST_POLICE_VOICE=<frame>,<m>[,<group>]: from that frame a line every 3 s from a fixed place <m> metres ahead of
    // the listener (voices and groups by turns, or only that group: 0 challenge .. 8 hit); <m> negative: from 3 m behind
    // the nearest car, as the listener sees it; several <m> as a:b:c:d are taken by turns, three lines each. For
    // VIBE_LOG_WORLD_SOUND's levels.
    if (static const char* tv = std::getenv("VIBE_TEST_POLICE_VOICE"); tv && bank()) {      // VIBE_TEST_POLICE_VOICE=<frame>,<m>[,<group>]: a police line every 3 s from <m> metres ahead of the listener (negative: from behind the nearest car)
        static int at = 0, group = -1, n = 0, nm = 0; static float ms[4] = { 5.0f, 0.0f, 0.0f, 0.0f }; static double next = -1.0;
        static const bool parsed = (nm = std::sscanf(tv, "%d,%f:%f:%f:%f,%d", &at, &ms[0], &ms[1], &ms[2], &ms[3], &group) - 1, true);      // (<m> may be up to four, a:b:c:d - taken by turns, three lines each)
        (void)parsed;
        if (nm > 4) nm = 4;
        if (nm < 1) nm = 1;
        if (group < 0) { int a2 = 0; float f2 = 0.0f; if (std::sscanf(tv, "%d,%f,%d", &a2, &f2, &group) < 3) group = -1; }
        const float m = ms[(n / 3) % nm];
        if (int(frame) >= at) {
            for (size_t v = 0; v < s.bank.voices.size(); ++v) want_voice(int(v));
            if (next < 0.0) next = s.now + 1.5;      // (the recordings are read meanwhile)
            if (s.now >= next) {
                next = s.now + 3.0;
                glm::vec3 f(ear_fwd.x, 0.0f, ear_fwd.z);
                f = glm::dot(f, f) > 1e-6f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
                glm::vec3 p = ear + f * m - glm::vec3(0.0f, 0.1f, 0.0f);
                if (m < 0.0f) {
                    float bd = 80.0f; bool any = false;
                    for (const npc::View& o : views) {
                        if (o.kind != npc::Kind::Car || o.hidden) continue;
                        const float d = glm::distance(o.pos, ear);
                        if (d < bd && d > 3.0f && std::fabs(o.pos.y + 1.6f - ear.y) < 4.0f) { bd = d; any = true; glm::vec3 away(o.pos.x - ear.x, 0.0f, o.pos.z - ear.z); p = o.pos + glm::normalize(away) * 2.5f + glm::vec3(0.0f, 0.9f, 0.0f); }      // (a car on the listener's level; the speaker crouched behind it)
                    }
                    if (!any) log::infof("[polvoice] test: no car on the listener's level within 80 m");
                }
                const int v = n % int(s.bank.voices.size());
                const nv::Line l = nv::Line(group >= 0 ? group % nv::kLines : (n / int(s.bank.voices.size()) + n) % nv::kLines);
                ++n;
                queue(0, v, l, 0, 0.0f, true, p);
                log::infof("[polvoice] test: a line from (%.1f %.1f %.1f), %.1f m from the listener", double(p.x), double(p.y), double(p.z), double(glm::distance(p, ear)));
            }
        }
    }
    // the voices of the officers near the listener: read before they are needed
    if ((s.look_t -= dt) <= 0.0f && bank()) {
        s.look_t = 1.0f;
        for (size_t k = 0; k < views.size(); ++k) {
            const npc::View& v = views[k];
            if (v.kind != npc::Kind::Person || !npc::is_police(v.look)) continue;
            if (glm::distance(v.pos, ear) > kNearM) continue;
            want_voice(s.bank.voice_of(uint32_t(k), female_of(v)));
        }
    }
    // lines waiting for their moment or their recording
    for (size_t k = 0; k < s.waits.size();) {
        const Wait w = s.waits[k];
        if (s.now < w.at) { ++k; continue; }
        bool failed = false;
        std::shared_ptr<PClip> c = cached_clip(s.bank.path(w.voice, w.line, w.clip), &failed);
        if (c) { if (!w.fixed) s.chooser.lasts(w.view, s.now, c->seconds); begin(w, c); }
        else if (!failed && s.now < w.give_up) { ++k; continue; }
        else if (lg()) log::infof("[polvoice] officer %u: %s not said (its recording %s)", w.view, nv::line_name(w.line), failed ? "could not be read" : "was not read in time");
        s.waits.erase(s.waits.begin() + long(k));
    }
    // the speakers
    for (int i = 0; i < 3; ++i) {
        Speaker& sp = s.spk[i];
        const bool on = s.now < sp.until;
        if (!on) {
            if (sp.clip) { sp.rd.clip.store(nullptr, std::memory_order_release); sp.rd.seq.fetch_add(1, std::memory_order_release); sp.clip.reset(); }
            if (sp.snd && (sp.idle += dt) > 6.0f) { ws->stream_stop(sp.snd); sp.snd = 0; }      // (nobody speaks: no voice held)
            continue;
        }
        if (!sp.snd) {
            sp.rd.radio = i == 2;
            if (i == 2) sp.rd.tone.set(float(kRate));
            sp.snd = ws->stream_start(i == 2 ? "police radio" : "police voice", read_cb, &sp.rd, kRate, i == 2 ? kRadio : kShout);
            if (!sp.snd) continue;
        }
        if (sp.view >= 0 && size_t(sp.view) < views.size()) sp.pos = views[size_t(sp.view)].pos;
        ws->stream_update(sp.snd, sp.pos + glm::vec3(0.0f, sp.view >= 0 ? sp.up : 0.0f, 0.0f), ear_vel, sp.level);
    }
}

}  // namespace vibe::police_voice
