#include "engine/crash_handler.h"
#include "engine/log.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/player/animlab.h"
#include "game/mesh_pack.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <typeinfo>
#include "game/showcase.h"
#ifdef _WIN32
#include <windows.h>
#endif

namespace vibe::showcase {
#ifdef _WIN32
static HANDLE child = nullptr;
static HANDLE finished = nullptr;
static std::wstring event_name(DWORD pid) {
    return L"Local\\VibeFilmFinished-" + std::to_wstring(pid);
}
#endif
bool child_running() {
#ifdef _WIN32
    if (child) {
        if (WaitForSingleObject(child, 0) == WAIT_TIMEOUT) return true;
        DWORD code = 1;
        GetExitCodeProcess(child, &code);
        launch_failed = code != 0;
        if (finished) CloseHandle(finished);
        finished = nullptr;
        CloseHandle(child);
        child = nullptr;
    }
#endif
    return false;
}
// The last frame can precede process exit by a long shader cache write.
// Return control immediately, but do not start a third renderer during teardown.
bool playing() {
    if (!child_running()) return false;
#ifdef _WIN32
    return !finished || WaitForSingleObject(finished,0) != WAIT_OBJECT_0;
#else
    return false;
#endif
}
static void notify_parent() {
#ifdef _WIN32
    if (HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, event_name(GetCurrentProcessId()).c_str())) {
        SetEvent(event);
        CloseHandle(event);
    }
#endif
}
bool play(const Choice& choice) {
#ifdef _WIN32
    if (child_running() || active != Off) return false;
    wchar_t exe[32768];
    const DWORD n = GetModuleFileNameW(nullptr, exe, 32768);
    if (!n || n >= 32768) return false;
    std::wstring cmd = L"vibe.exe --demo ";
    for (const char* p = choice.key; *p; ++p) cmd += wchar_t(*p);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) return false;
    CloseHandle(process.hThread);
    child = process.hProcess;
    finished = CreateEventW(nullptr, TRUE, FALSE, event_name(process.dwProcessId).c_str());
    return true;
#else
    (void)choice;
    return false;
#endif
}

// Only the new process receives capture controls. No script is run in the player's world.
static void configure() {
    auto set = [](const char* k, const char* v) {
#ifdef _WIN32
        _putenv_s(k,v);
#else
        setenv(k,v,1);
#endif
    };
    set("VIBE_NO_NET","1");
    set("VIBE_NO_REGIONS","1");
    set("VIBE_SHOT_NO_HUD","1");
    set("VIBE_TEST_MENU","");
    set("VIBE_TEST_TPS","0");
    if (active != Action) set("VIBE_SHOT_NO_BODY","1");
    switch (active) {
    case Drive:
        set("VIBE_TEST_JEEP","0.7,9");
        set("VIBE_TEST_DRIVE",drives[0].route);
        set("VIBE_TEST_JEEP_VIEW","0");
        set("VIBE_NO_NPC","1");
        break;
    case Impact:
        set("VIBE_TEST_JEEP","0,0");
        set("VIBE_TEST_JEEP_AT","250,-330,-1.5708");
        set("VIBE_TEST_JEEP_VIEW","0");
        set("VIBE_TEST_CAR_SLAM","340,36,4,0.28");
        set("VIBE_TEST_CAR_DROP","740,6");
        set("VIBE_TEST_JEEP_DRONE","0:2.4,-.17,10,1.3;320:1.55,-.13,11,1;500:1.1,-.38,15,1.5;740:2,-.44,15,1.4;1100:3.3,-.17,8,1");
        break;
    case Action:
        set("VIBE_TEST_WEAPON","0");
        set("VIBE_TEST_PLAY","160:F,-2;260:-;320:RF,3;410:-;485:T;510:W;590:RF,-3;710:-;760:F,3;870:-");
        break;
    case Flight:
        set("VIBE_TEST_PILOT","150,1");
        set("VIBE_TEST_PILOT_CAM","2");
        set("VIBE_TEST_PILOT_ROLL","2230,0.45,70");
        break;
    case Launch:
        set("VIBE_TEST_ROCKET","1");
        set("VIBE_TEST_TOD_JUMP","1:18.9");
        break;
    default: break;
    }
}
} // namespace vibe::showcase

namespace {

struct Args {
    vibe::RunOptions opts;
    std::string log_path = "vibe.log";
};

bool parse_args(int argc, char** argv, Args& out) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value after %s\n", what);
                return nullptr;
            }
            return argv[++i];
        };
        if (a == "--demo") {
            const char* v = next("--demo");
            if (!v || !(vibe::showcase::active = vibe::showcase::find(v))) return false;
            out.log_path = "vibe-demo.log";
        } else if (a == "--frames") {
            const char* v = next("--frames"); if (!v) return false;
            out.opts.max_frames = std::atoi(v);
        } else if (a == "--screenshot") {
            const char* v = next("--screenshot"); if (!v) return false;
            out.opts.screenshot_path = v;
        } else if (a == "--screenshot-after") {
            const char* v = next("--screenshot-after"); if (!v) return false;
            out.opts.screenshot_after_frames = std::atoi(v);
        } else if (a == "--screenshot-burst") {
            const char* v = next("--screenshot-burst"); if (!v) return false;
            out.opts.screenshot_burst = std::atoi(v);
        } else if (a == "--log") {
            const char* v = next("--log"); if (!v) return false;
            out.log_path = v;
        } else if (a == "--autodemo") {
            const char* v = next("--autodemo"); if (!v) return false;
            out.opts.autodemo_seconds = static_cast<float>(std::atof(v));
        } else if (a == "--scene") {
            const char* v = next("--scene"); if (!v) return false;
            out.opts.scene = std::atoi(v);
        } else if (a == "--deferred") {
            const char* v = next("--deferred"); if (!v) return false;
            out.opts.deferred = std::atoi(v);
        } else if (a == "--animlab") {
            // --animlab [<scenario>,...|all]: the animation lab (docs/animation/animlab.md); with names, those scenarios run
            const char* v = (i + 1 < argc && argv[i + 1][0] != '-') ? argv[++i] : "1";
            _putenv_s("VIBE_ANIMLAB", v);
        } else if (a == "--help" || a == "-h") {
            std::printf("usage: vibe [options]\n"
                        "  --frames N            Run N frames then exit (-1 = forever)\n"
                        "  --screenshot PATH     Capture one frame to PATH (PPM) and exit\n"
                        "  --screenshot-after N  Wait N frames before capturing (default 5)\n"
                        "  --log PATH            Log file path (default vibe.log)\n"
                        "  --autodemo SECS       Synthesise walk+fire input for SECS, then exit\n"
                        "  --scene N             Teleport to deferred-renderer reference scene 1..7\n"
                        "  --animlab [NAMES]     The animation lab; NAMES: scenarios to run (all, walk,run,...)\n");
            std::exit(0);
        } else {
            std::fprintf(stderr, "unknown arg: %s\n", a.c_str());
            return false;
        }
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    Args args{};
    if (!parse_args(argc, argv, args)) return 2;
    if (vibe::showcase::active) vibe::showcase::configure();
    if (std::getenv("VIBE_ANIMLAB")) vibe::animlab_preset_env();      // VIBE_ANIMLAB=1 | all | <scenario>,...: start in the animation lab (as --animlab; docs/animation/animlab.md), with names running those scenarios

    vibe::log::open(args.log_path);
    vibe::game::meshcook::set_report([](const char* line) { vibe::log::errorf("[mesh] %s", line); });      // (a model with a part missing: game/mesh_pack.h)
    vibe::crash::install();
    vibe::crash::hang_watchdog();
    vibe::log::infof("Vibe startup (argc=%d)", argc);

    int rc = 0;
    try {
        // A start nobody scripted is a player's: the whole monitor (engine/window.h). Test runs keep their window.
        vibe::Window::player_launch = args.opts.max_frames <= 0 && args.opts.screenshot_path.empty() &&
                                      args.opts.autodemo_seconds <= 0.0f && !std::getenv("VIBE_TEST_SIZE") &&
                                      !std::getenv("VIBE_TEST_HOLD");
        vibe::VulkanEngine engine;
        try { engine.init(); }
        catch (...) { engine.dump_device_fault_public(); throw; }      // which GPU fault killed the start?
        engine.run(args.opts);
        if (vibe::showcase::active) vibe::showcase::notify_parent();
        engine.shutdown();
    } catch (const std::exception& e) {
        // Log type via typeid (safe — rdata) and DELIBERATELY do not touch
        // e.what(). On the gameplay-stall path the runtime_error's
        // heap-allocated message is freed before we catch (we've reproduced
        // an AV here on `raw[scan_len]` read). The throw site already logs
        // the cause via VIBE_VK_CHECK / vk_check_loc, so the message is
        // already in the log file — the catch only needs to record that we
        // exited via exception.
        const char* type = typeid(e).name();
        vibe::log::errorf("fatal: caught std::exception (type=%s) — see "
                           "earlier '[vk_check]' line for cause", type);
        std::fprintf(stderr, "fatal: caught std::exception (type=%s)\n", type);
        rc = 1;
    } catch (...) {
        vibe::log::error("fatal: caught non-std exception (type unknown)");
        std::fprintf(stderr, "fatal: caught non-std exception (type unknown)\n");
        rc = 1;
    }

    if (rc != 0 && vibe::crash::start_again()) return 3;      // (the driver was not back yet: a new copy has been started - crash_handler.h)
    vibe::log::info("Vibe shutdown");
    vibe::log::close();
    return rc;
}
