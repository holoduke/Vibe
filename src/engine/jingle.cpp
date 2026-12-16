// The signature tune's playing side (rules and what it is: jingle.h). Each jingle is a stream of AudioEngine::music_*
// - read and decoded on the sound engine's own threads, so a loading hitch on the main thread does not cut it.
#include "engine/jingle.h"
#include "engine/first_run.h"

#include "engine/audio.h"
#include "engine/log.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace vibe::jingle {

namespace {
Session  g_s;
bool     g_begun = false;        // (once a process: a level loaded again within the session does not play "start" again)
uint32_t g_voice = 0;            // the jingle that plays (one at a time: the next fades the last out)
float    g_voice_level = 0.0f;

void play(AudioEngine& audio, Kind k) {
    if (g_voice) audio.music_stop(g_voice, 0.25f);
    const std::string file = path(g_s.set, k);
    // (the mix's duck lowers everything, this too: given back here and followed in tick)
    g_voice_level = kLevel / (std::max)(audio.duck(), 0.05f);
    g_voice = audio.music_start(file, g_voice_level, 0.0f);
    log::infof("[jingle] %s: %s%s", k == Kind::Start ? "start" : k == Kind::Busted ? "busted" : "again", file.c_str(), g_voice ? "" : " - NOT PLAYED (no sound device, or the file is unreadable)");
}
bool g_want_busted = false;
}  // namespace

void begin(AudioEngine& audio, bool player_launch) {
    if (g_begun) return;
    g_begun = true;
    const bool off = std::getenv("VIBE_NO_JINGLE") != nullptr;      // VIBE_NO_JINGLE=1: no signature tune (start, busted, back again)
    const bool test = test_env(_environ);
    const bool force = std::getenv("VIBE_JINGLE_FORCE") != nullptr;      // VIBE_JINGLE_FORCE=1: the signature tune also in a scripted / test run (to check that it plays: the log's [jingle] lines)
    const bool en = force || enabled(player_launch, test, off);
    const int sets = en ? count_sets() : 0;
    g_s.open(en, sets, uint64_t(std::chrono::system_clock::now().time_since_epoch().count()));
    if (!g_s.on) {
        log::infof("[jingle] off (%s)", off ? "VIBE_NO_JINGLE" : (!player_launch || test) ? "a scripted run" : "no set under assets/sounds/jingle");
        return;
    }
    log::infof("[jingle] set %d of %d for this session", g_s.set + 1, sets);
    if (g_s.start() && !first_run::title) play(audio, Kind::Start);
}

void busted(float back_after_s) { if (g_s.busted(back_after_s)) g_want_busted = true; }
void again(float after_s) { g_s.again(after_s); }

float tick(AudioEngine& audio, float dt) {
    if (!g_s.on) return 1.0f;
    if (g_want_busted) { g_want_busted = false; play(audio, Kind::Busted); }
    if (g_s.tick(dt)) play(audio, Kind::Again);
    if (g_voice) {
        if (audio.music_time(g_voice) < 0.0f) g_voice = 0;
        else {
            const float want = kLevel / (std::max)(audio.duck(), 0.05f);
            if (std::abs(want - g_voice_level) > 0.01f) { g_voice_level = want; audio.music_volume(g_voice, want, 0.05f); }
        }
    }
    return g_s.world_duck();
}

}  // namespace vibe::jingle
