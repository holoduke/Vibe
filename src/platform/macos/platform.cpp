// macOS only (tools/cmake/macos_targets.cmake): the functions whose Windows version is written against windows.h.
#include <GLFW/glfw3.h>
#include "gpu_yield.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <execinfo.h>
#include <stdexcept>
#include <typeinfo>
#include <unistd.h>

// vk_engine.cpp declares these two itself and only ever ends its own process with them.
extern "C" void* GetCurrentProcess() { return nullptr; }
extern "C" int TerminateProcess(void*, unsigned int code) { ::_exit(int(code)); }

// What needs a GPU feature MoltenVK does not have (draws with a GPU-written count, 64-bit atomics) starts switched off,
// by the engine's own switches. Before main(): some of them are read into constants.
__attribute__((constructor(101))) static void mac_switches() {
    for (const char* k : { "VIBE_NO_CLUSTERS", "VIBE_NO_STATIC_CLUSTERS", "VIBE_NO_PART_CULL", "VIBE_NO_FAR_OBJECT_SHADOW", "VIBE_NO_SSDM" }) ::setenv(k, "1", 0);
    // What costs most on a laptop's GPU for the least to see (measured at five places, 2026-12-29). Each can be set otherwise.
    static constexpr struct { const char* name; const char* value; } kLight[] = {
        { "VIBE_TEST_PATCH_SPLIT", "1.2" },      // the ground's mesh a little coarser
        { "VIBE_SEA_GRID_PX", "6" },             // the sea's mesh: a cell of 6 pixels
        { "VIBE_NO_SOLVER", "1" },               // the sea and the streams by formula alone
        { "VIBE_NO_GRASS_TRAIL", "1" },          // no trodden grass
        { "VIBE_LV_TILES", "0" },
        { "VIBE_NO_PART_IMPOSTORS", "1" },
        // A single command buffer that fails (a GPU address fault) ended the game. MoltenVK goes on with the next: one wrong
        // frame. (setup.cpp has no debug callback for this: its message about the queue ended the game after all.)
        { "MVK_CONFIG_RESUME_LOST_DEVICE", "1" },
    };
    for (const auto& l : kLight) ::setenv(l.name, l.value, 0);
}

// Declared inside a block at the place of use: the standard (and clang) puts them in namespace vibe there, the
// definitions in people/talk.cpp are global.
float talk_world_duck();
void talk_lights_add();

namespace vibe::level_code { int (*mac_city_code)(uint64_t) = nullptr; }      // (set by city_entry.cpp in the game; the tools have no city)

namespace vibe {
float talk_world_duck() { return ::talk_world_duck(); }
void talk_lights_add() { ::talk_lights_add(); }
bool gpu_yield_to_others() { return false; }
void install_big_alloc_log() {}      // (big_alloc_log.cpp hooks the Windows heap)
}  // namespace vibe

// main() does not print an exception's words (main.cpp says why); here they are, where it is thrown. Only runtime errors.
extern "C" __attribute__((noreturn)) void __cxa_throw(void* what, std::type_info* type, void (*destroy)(void*)) {
    using Throw = void (*)(void*, std::type_info*, void (*)(void*));
    static const auto real = reinterpret_cast<Throw>(::dlsym(RTLD_NEXT, "__cxa_throw"));
    if (*type == typeid(std::runtime_error)) {
        std::fprintf(stderr, "[throw] %s\n", static_cast<std::runtime_error*>(what)->what());
        void* at[12];
        ::backtrace_symbols_fd(at, ::backtrace(at, 12), 2);
    }
    real(what, type, destroy);
    __builtin_unreachable();
}

// What window.cpp and ImGui call for glfwGetFramebufferSize (tools/cmake/macos_targets.cmake).
extern "C" void vibe_mac_framebuffer_size(GLFWwindow* window, int* w, int* h) {
    static const bool retina = std::getenv("VIBE_RETINA") != nullptr;      // (window.cpp: the same switch)
    if (retina) glfwGetFramebufferSize(window, w, h);
    else glfwGetWindowSize(window, w, h);
}
