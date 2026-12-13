#pragma once
// POLICE VOICES (2026-12-13; the owner: "at least 50 different police voices from various people. Put your hands up, You
// are under arrest etc. ... realistic sounding ... integrated in the environment in tone, level"). The rules, no engine
// types (tests/test_police_voice.cpp, tag [polvoice]); the sound itself is vk_engine/people/police_voice.cpp.
//
//   THE BANK   assets/voice/police/voices.txt: one row a recording - `<voice> <male|female> <group> <file> <its words>` -
//              the file is assets/voice/police/<voice>/<file>.ogg (mono 48 kHz, -18 LUFS, trimmed: tools/voice/
//              make_police.sh). Every voice has every group (complete()).
//   WHO        an officer has ONE voice: voice_of(his number, woman) - a hash over the voices of his sex, the same on
//              every machine (the number is his view's id, the sex his drawn body's).
//   WHEN       Chooser::ask - the game asks at the moments (the challenge, the arrest, he runs, shots, a reload, lost,
//              in custody, hit) and is refused when
//                - he still speaks, or spoke less than kOwnGapS ago;
//                - another officer began to speak less than kStaggerS ago, or kMaxTalking speak already;
//                - ANY officer said a line of that group less than its gap ago (group_gap_s: two officers at one event
//                  do not both call it);
//                - his only recording of the group was heard less than kRepeatS ago (with two, the other one is taken).
//   RADIO      the calm lines to the dispatcher (radio(): lost, custody) are also heard from another officer's radio:
//              RadioTone - a 400 Hz .. 2.8 kHz band, pushed into a soft clip, a little hiss under the words.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vibe::npc::voice {

enum class Line : uint8_t { Challenge = 0, Car, Arrest, Chase, Fire, Reload, Lost, Custody, Hit, Count };
constexpr int kLines = int(Line::Count);
inline const char* line_name(Line l) {
    static const char* n[kLines] = { "challenge", "car", "arrest", "chase", "fire", "reload", "lost", "custody", "hit" };
    return int(l) < kLines ? n[int(l)] : "?";
}
inline bool radio(Line l) { return l == Line::Lost || l == Line::Custody; }      // said calmly into his radio
// seconds before ANY officer says a line of this group again
inline float group_gap_s(Line l) {
    static const float g[kLines] = { 6.0f, 6.0f, 5.0f, 8.0f, 7.0f, 4.0f, 20.0f, 20.0f, 3.0f };
    return int(l) < kLines ? g[int(l)] : 5.0f;
}
constexpr float kOwnGapS = 1.2f;       // s of breath after his own line
constexpr float kStaggerS = 0.7f;      // s after somebody began before the next may begin
constexpr int   kMaxTalking = 2;       // officers heard at once
constexpr float kRepeatS = 12.0f;      // s before the same recording is heard again

struct Clip { std::string file, text; };
struct Voice { std::string id; bool female = false; std::vector<Clip> lines[kLines]; };

inline uint32_t mix(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

struct Bank {
    std::vector<Voice> voices;
    std::vector<int> men, women;      // (indices into voices)

    // The manifest's text. False: a row that is not one (err says which).
    bool parse(std::string_view text, std::string& err) {
        voices.clear(); men.clear(); women.clear();
        std::istringstream in{ std::string(text) };
        std::string row; int no = 0;
        while (std::getline(in, row)) {
            ++no;
            if (!row.empty() && row.back() == '\r') row.pop_back();
            if (row.empty() || row[0] == '#') continue;
            std::istringstream r(row);
            std::string v, sex, group, file;
            if (!(r >> v >> sex >> group >> file) || (sex != "male" && sex != "female")) { err = "row " + std::to_string(no) + ": want <voice> <male|female> <group> <file> <words>"; return false; }
            int g = -1;
            for (int k = 0; k < kLines; ++k) if (group == line_name(Line(k))) g = k;
            if (g < 0) { err = "row " + std::to_string(no) + ": no group '" + group + "'"; return false; }
            std::string words; std::getline(r, words);
            if (const size_t a = words.find_first_not_of(" \t"); a != std::string::npos) words.erase(0, a); else words.clear();
            auto it = std::find_if(voices.begin(), voices.end(), [&](const Voice& x) { return x.id == v; });
            if (it == voices.end()) { voices.push_back({}); it = voices.end() - 1; it->id = v; it->female = sex == "female"; }
            it->lines[g].push_back({ file, words });
        }
        for (size_t i = 0; i < voices.size(); ++i) (voices[i].female ? women : men).push_back(int(i));
        return true;
    }
    // Every voice has a recording of every group ("" when so, else the first gap).
    std::string gap() const {
        if (voices.empty()) return "no voices";
        for (const Voice& v : voices)
            for (int k = 0; k < kLines; ++k) if (v.lines[k].empty()) return v.id + " has no '" + line_name(Line(k)) + "'";
        return {};
    }
    // An officer's voice (-1: no voices at all). A woman without women's voices in the bank gets a man's, and the reverse.
    int voice_of(uint32_t officer, bool female) const {
        const std::vector<int>& own = female ? women : men;
        const std::vector<int>& set = !own.empty() ? own : (female ? men : women);
        if (set.empty()) return -1;
        return set[mix(officer * 2654435761U + 0x9E3779B9U) % uint32_t(set.size())];
    }
    // "<voice>/<file>" of a recording, under assets/voice/police/, without the extension.
    std::string path(int voice, Line l, int clip) const { const Voice& v = voices[size_t(voice)]; return v.id + "/" + v.lines[int(l)][size_t(clip)].file; }
};

struct Say { int voice = -1, clip = -1; };

// ON THE WIRE (2026-12-13 review): the host's word "that officer says this" is an Event::NpcFire without a way, and an
// NpcFire goes only to the clients within 1.5 km of its place `a` (net/car_interest.h event_near_only). The line's
// numbers were in `a` - read as a place near the world's origin, so a client further than 1.5 km from there (the tower,
// Shoreside) never heard an officer. Now `a` is the officer's place and the numbers travel in the event's one free
// float: voice (6 bits) | group (4) | recording (6) | tenths of a second from now (7) - under 2^23, exact in a float.
inline float pack_said(int voice, Line l, int clip, float after_s) {
    const int t = std::clamp(int(after_s * 10.0f + 0.5f), 0, 127);
    return float((voice & 63) | ((int(l) & 15) << 6) | ((clip & 63) << 10) | (t << 16));
}
inline bool unpack_said(float f, int& voice, Line& l, int& clip, float& after_s) {
    if (!(f >= 0.0f && f < 8388608.0f) || f != float(int(f))) return false;
    const int c = int(f);
    voice = c & 63; clip = (c >> 10) & 63; after_s = float((c >> 16) & 127) * 0.1f;
    const int g = (c >> 6) & 15;
    if (g >= kLines) return false;
    l = Line(g);
    return true;
}

class Chooser {
public:
    // May this officer say a line of this group now, and which recording. seconds: how long a line lasts (the recording's,
    // when the game knows it). rnd: any number (which of two recordings).
    bool ask(const Bank& b, uint32_t officer, bool female, Line l, double now, uint32_t rnd, Say& out, float seconds = 2.0f) {
        const int v = b.voice_of(officer, female);
        if (v < 0 || int(l) >= kLines) return false;
        const std::vector<Clip>& cl = b.voices[size_t(v)].lines[int(l)];
        if (cl.empty()) return false;
        if (now < group_at_[int(l)] + double(group_gap_s(l)) || now < began_ + double(kStaggerS)) return false;
        int talking = 0;
        for (const auto& [id, o] : who_) if (now < o.until) ++talking;
        if (talking >= kMaxTalking) return false;
        One& me = who_[officer];
        if (now < me.until + double(kOwnGapS)) return false;
        // which recording: not the one he said last, not one heard less than kRepeatS ago
        int pick = -1;
        const int n = int(cl.size()), first = int(mix(rnd) % uint32_t(n));
        for (int k = 0; k < n && pick < 0; ++k) {
            const int c = (first + k) % n;
            const auto it = heard_.find(key(v, l, c));
            if (it != heard_.end() && now < it->second + double(kRepeatS)) continue;
            pick = c;
        }
        if (pick < 0) return false;
        me.until = now + double(seconds);
        group_at_[int(l)] = now; began_ = now;
        heard_[key(v, l, pick)] = now;
        if (who_.size() > 64) std::erase_if(who_, [&](const auto& p) { return now > p.second.until + 60.0; });
        out.voice = v; out.clip = pick;
        return true;
    }
    // The line turned out to last this long (its recording was read): his breath counts from its end.
    void lasts(uint32_t officer, double now, float seconds) { if (auto it = who_.find(officer); it != who_.end()) it->second.until = now + double(seconds); }
    bool talking(uint32_t officer, double now) const { const auto it = who_.find(officer); return it != who_.end() && now < it->second.until; }
    void clear() { who_.clear(); heard_.clear(); for (double& g : group_at_) g = -1e9; began_ = -1e9; }

private:
    struct One { double until = -1e9; };
    static uint32_t key(int v, Line l, int c) { return uint32_t(v) << 16 | uint32_t(l) << 8 | uint32_t(c); }
    std::unordered_map<uint32_t, One> who_;
    std::unordered_map<uint32_t, double> heard_;
    double group_at_[kLines] = { -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9 };
    double began_ = -1e9;
};

// A HAND RADIO'S SPEAKER (audio thread: no allocation, no branch a sample beyond the clip): a 400 Hz .. 2.8 kHz band (two
// one-pole pairs each side: 12 dB an octave), the band pushed into a soft clip, a faint hiss while words come through.
struct RadioTone {
    float hp_k = 0.0f, lp_k = 0.0f;
    float h1 = 0.0f, h2 = 0.0f, x1 = 0.0f, x2 = 0.0f, l1 = 0.0f, l2 = 0.0f, env = 0.0f;
    uint32_t seed = 0x1234567u;
    void set(float rate) {
        hp_k = std::exp(-6.2831853f * 400.0f / rate);
        lp_k = 1.0f - std::exp(-6.2831853f * 2800.0f / rate);
    }
    float step(float x) {
        // two high-passes
        const float a = hp_k * (h1 + x - x1); x1 = x; h1 = a;
        const float b = hp_k * (h2 + a - x2); x2 = a; h2 = b;
        // drive into a soft clip (a small speaker played loud)
        const float d = std::tanh(b * 4.0f) * 0.42f;
        // hiss under the words
        env += ((std::fabs(b) > 0.004f ? 1.0f : 0.0f) - env) * 0.0008f;
        seed = seed * 1664525u + 1013904223u;
        const float n = (float(seed >> 8) * (1.0f / 8388608.0f) - 1.0f) * 0.012f * env;
        // two low-passes
        l1 += lp_k * (d + n - l1);
        l2 += lp_k * (l1 - l2);
        return l2;
    }
};

}  // namespace vibe::npc::voice
