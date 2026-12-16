#include "game/showcase.h"
#include <string>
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
void notify_parent() {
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
} // namespace vibe::showcase
