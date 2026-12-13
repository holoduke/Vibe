// Police voices (npc/police_voice.h): the bank's list, one voice an officer, who may speak when, the radio's tone.
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "engine/sound_space.h"
#include "npc/police_voice.h"

using namespace vibe;
namespace nv = vibe::npc::voice;

namespace {
std::string read_all(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
nv::Bank game_bank() {
    nv::Bank b; std::string err;
    REQUIRE(b.parse(read_all(VIBE_SOURCE_DIR "/assets/voice/police/voices.txt"), err));
    return b;
}
nv::Bank small_bank() {
    nv::Bank b; std::string err;
    std::string t;
    for (const char* v : { "m1 male", "m2 male", "m3 male", "f1 female", "f2 female" })
        for (int g = 0; g < nv::kLines; ++g) {
            t += std::string(v) + " " + nv::line_name(nv::Line(g)) + " " + nv::line_name(nv::Line(g)) + "_1 Words one.\n";
            if (g == 0) t += std::string(v) + " challenge challenge_2 Words two.\n";
        }
    REQUIRE(b.parse(t, err));
    return b;
}
}  // namespace

TEST_CASE("police voices: the game's bank has every group for every voice, and every file", "[polvoice]") {
    const nv::Bank b = game_bank();
    CHECK(b.gap() == "");
    CHECK(b.voices.size() >= 10);
    CHECK(b.men.size() >= 3);
    CHECK(b.women.size() >= 3);
    int lines = 0;
    for (size_t v = 0; v < b.voices.size(); ++v)
        for (int g = 0; g < nv::kLines; ++g) {
            CHECK_FALSE(b.voices[v].lines[g].empty());
            for (size_t c = 0; c < b.voices[v].lines[g].size(); ++c) {
                ++lines;
                INFO(b.path(int(v), nv::Line(g), int(c)));
                CHECK(std::filesystem::exists(VIBE_SOURCE_DIR "/assets/voice/police/" + b.path(int(v), nv::Line(g), int(c)) + ".ogg"));
                CHECK_FALSE(b.voices[v].lines[g][c].text.empty());
            }
        }
    CHECK(lines >= 50);      // (the owner: "at least 50 different police voices")
}

TEST_CASE("police voices: a bad row is refused, a missing group is named", "[polvoice]") {
    nv::Bank b; std::string err;
    CHECK_FALSE(b.parse("m1 male shouting x_1 Words.\n", err));
    CHECK(err.find("shouting") != std::string::npos);
    CHECK_FALSE(b.parse("m1 man challenge x_1 Words.\n", err));
    REQUIRE(b.parse("# a comment\n\nm1 male challenge c_1 Hands up!\n", err));
    CHECK(b.voices[0].lines[0][0].text == "Hands up!");
    CHECK(b.gap().find("m1 has no") != std::string::npos);
}

TEST_CASE("police voices: an officer has one voice, of his sex, the same every time", "[polvoice]") {
    const nv::Bank b = game_bank();
    std::set<int> men, women;
    for (uint32_t id = 0; id < 400; ++id) {
        const int m = b.voice_of(id, false), w = b.voice_of(id, true);
        REQUIRE(m >= 0); REQUIRE(w >= 0);
        CHECK(m == b.voice_of(id, false));      // (asked again, on another machine: the same)
        CHECK_FALSE(b.voices[size_t(m)].female);
        CHECK(b.voices[size_t(w)].female);
        men.insert(m); women.insert(w);
    }
    CHECK(men.size() == b.men.size());          // (every voice is somebody's)
    CHECK(women.size() == b.women.size());
    // a bank with men only: a woman still has a voice
    nv::Bank only; std::string err;
    REQUIRE(only.parse("m1 male challenge c_1 Hands up!\n", err));
    CHECK(only.voice_of(7, true) == 0);
    CHECK(nv::Bank().voice_of(7, false) == -1);
}

TEST_CASE("police voices: he does not speak over himself, nor repeat a recording at once", "[polvoice]") {
    const nv::Bank b = small_bank();
    nv::Chooser c; nv::Say s1, s2, s3;
    REQUIRE(c.ask(b, 5, false, nv::Line::Challenge, 10.0, 1, s1, 2.0f));
    CHECK(c.talking(5, 11.0));
    CHECK_FALSE(c.ask(b, 5, false, nv::Line::Fire, 11.0, 2, s2, 2.0f));          // (still speaking)
    CHECK_FALSE(c.ask(b, 5, false, nv::Line::Fire, 12.0 + 0.5, 2, s2, 2.0f));    // (his breath: kOwnGapS)
    REQUIRE(c.ask(b, 5, false, nv::Line::Fire, 13.3, 2, s2, 2.0f));
    // the challenge again after its gap: the other recording of the two
    REQUIRE(c.ask(b, 5, false, nv::Line::Challenge, 17.0, 1, s3, 2.0f));
    CHECK(s3.voice == s1.voice);
    CHECK(s3.clip != s1.clip);
    // a group with one recording: not within kRepeatS, then again
    nv::Say r1, r2;
    REQUIRE(c.ask(b, 5, false, nv::Line::Reload, 30.0, 1, r1, 1.0f));
    CHECK_FALSE(c.ask(b, 5, false, nv::Line::Reload, 30.0 + nv::kRepeatS - 1.0, 1, r2, 1.0f));
    CHECK(c.ask(b, 5, false, nv::Line::Reload, 30.0 + nv::kRepeatS + 0.1, 1, r2, 1.0f));
}

TEST_CASE("police voices: two officers do not both call one event, and at most two speak at once", "[polvoice]") {
    const nv::Bank b = small_bank();
    nv::Chooser c; nv::Say s;
    REQUIRE(c.ask(b, 1, false, nv::Line::Challenge, 0.0, 1, s, 2.0f));
    CHECK_FALSE(c.ask(b, 2, false, nv::Line::Challenge, 1.0, 1, s, 2.0f));       // (the same event: its gap)
    CHECK_FALSE(c.ask(b, 2, false, nv::Line::Fire, 0.3, 1, s, 2.0f));            // (he only just began: kStaggerS)
    REQUIRE(c.ask(b, 2, false, nv::Line::Fire, 0.8, 1, s, 2.0f));                // (another event, a moment later: both are heard)
    CHECK_FALSE(c.ask(b, 3, true, nv::Line::Hit, 1.6, 1, s, 1.0f));              // (two speak already)
    CHECK(c.ask(b, 3, true, nv::Line::Hit, 2.9, 1, s, 1.0f));                    // (the first has ended)
    CHECK(c.ask(b, 4, false, nv::Line::Challenge, double(nv::group_gap_s(nv::Line::Challenge)) + 0.1, 1, s, 2.0f));
    // every group has a gap, the radio's lines the longest
    for (int g = 0; g < nv::kLines; ++g) CHECK(nv::group_gap_s(nv::Line(g)) >= 3.0f);
    CHECK(nv::radio(nv::Line::Lost)); CHECK(nv::radio(nv::Line::Custody)); CHECK_FALSE(nv::radio(nv::Line::Challenge));
}

TEST_CASE("police voices: the radio's speaker passes its band and little else, and never clips", "[polvoice]") {
    auto level = [](float hz) {
        nv::RadioTone r; r.set(48000.0f);
        double e = 0.0; float peak = 0.0f;
        for (int i = 0; i < 48000; ++i) {
            const float y = r.step(0.05f * std::sin(6.2831853f * hz * float(i) / 48000.0f));
            if (i > 24000) { e += double(y) * double(y); peak = std::max(peak, std::fabs(y)); }
        }
        return float(std::sqrt(e / 24000.0));
    };
    const float mid = level(1000.0f), low = level(100.0f), high = level(9000.0f);
    CHECK(mid > 4.0f * low);
    CHECK(mid > 4.0f * high);
    nv::RadioTone r; r.set(48000.0f);
    float peak = 0.0f;
    for (int i = 0; i < 48000; ++i) peak = std::max(peak, std::fabs(r.step(i % 96 < 48 ? 1.0f : -1.0f)));      // (a full-scale square at 500 Hz)
    CHECK(peak < 0.6f);
    // silence in: silence out (the hiss is under words only)
    nv::RadioTone q; q.set(48000.0f);
    float z = 0.0f;
    for (int i = 0; i < 4800; ++i) z = std::max(z, std::fabs(q.step(0.0f)));
    CHECK(z == 0.0f);
}

TEST_CASE("police voices: a shout carries to about 80 m outdoors", "[polvoice]") {
    // (the shape vk_engine/people/police_voice.cpp gives the voice's stream)
    const sound_space::Shape shout{ 5.0f, 8000.0f, 100.0f, 0.04f, sound_space::kAirHalfM };
    const float g5 = sound_space::gain(5.0f, shout), g30 = sound_space::gain(30.0f, shout), g60 = sound_space::gain(60.0f, shout), g80 = sound_space::gain(80.0f, shout);
    CHECK(g5 > 0.6f);
    CHECK(g30 > 0.12f); CHECK(g30 < 0.2f);
    CHECK(g60 > 0.05f);                     // (-25 dB: clearly there)
    CHECK(g80 > 0.015f); CHECK(g80 < g60);
    CHECK(sound_space::gain(100.0f, shout) == 0.0f);
}

TEST_CASE("police voices: a line's numbers cross the wire in one float, whatever the voice, group, recording and delay", "[polvoice]") {
    // (2026-12-13 review: they travelled in the event's place, which the host reads to send it only to clients near by -
    //  a client beyond 1.5 km of the world's origin never heard an officer. The place is the officer's now.)
    for (int voice = 0; voice < 12; ++voice)
        for (int g = 0; g < nv::kLines; ++g)
            for (int clip : { 0, 1, 5, 63 })
                for (float after : { 0.0f, 0.3f, 4.0f, 10.0f }) {
                    const float f = nv::pack_said(voice, nv::Line(g), clip, after);
                    REQUIRE(f == float(int(f)));                     // a whole number a float holds exactly
                    int v2 = -1, c2 = -1; float a2 = -1.0f; nv::Line l2 = nv::Line::Count;
                    REQUIRE(nv::unpack_said(f, v2, l2, c2, a2));
                    CHECK(v2 == voice); CHECK(int(l2) == g); CHECK(c2 == clip);
                    CHECK(std::abs(a2 - after) < 0.051f);
                }
    int v = 0, c = 0; float a = 0.0f; nv::Line l = nv::Line::Challenge;
    CHECK_FALSE(nv::unpack_said(-1.0f, v, l, c, a));                 // nonsense off the wire is refused
    CHECK_FALSE(nv::unpack_said(0.5f, v, l, c, a));
    CHECK_FALSE(nv::unpack_said(1e12f, v, l, c, a));
    CHECK_FALSE(nv::unpack_said(std::nanf(""), v, l, c, a));
    CHECK_FALSE(nv::unpack_said(float(15 << 6), v, l, c, a));        // a group that does not exist
}
