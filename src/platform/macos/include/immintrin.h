#pragma once
// macOS on Apple silicon only: the one x86 intrinsic the engine calls. Windows never sees this folder
// (tools/cmake/macos.cmake puts it on the include path).
#if defined(__aarch64__)
static inline void _mm_pause() { __asm__ volatile("yield"); }
#else
#include_next <immintrin.h>
#endif
