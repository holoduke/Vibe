// gpu_yield.cpp - see gpu_yield.h.
#include "gpu_yield.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace vibe {
bool gpu_yield_to_others() {
    // (gdi32's own entry; its header comes with the driver kit only. Class 0 = D3DKMT_SCHEDULINGPRIORITYCLASS_IDLE. A process
    //  may lower itself without any rights.)
    using Set = LONG(WINAPI*)(HANDLE, int);
    const HMODULE gdi = LoadLibraryW(L"gdi32.dll");
    const auto set = gdi ? reinterpret_cast<Set>(reinterpret_cast<void*>(GetProcAddress(gdi, "D3DKMTSetProcessSchedulingPriorityClass"))) : nullptr;
    return set && set(GetCurrentProcess(), 0) >= 0;
}
}
