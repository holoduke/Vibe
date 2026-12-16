#pragma once
// MSVC lacks the GNU statement expression in TinyEXR's pointer move.
// Include only for TinyEXR C sources. Every _Take operand is a pointer.
#define __SAFEC_EDITOR 1
#include "safec.h"
#include <intrin.h>
#undef _Take
#define _Take(lv) _InterlockedExchangePointer((void * volatile *)&(lv), (void*)0)

// The upstream AVX2 byte scanner uses GCC's bit-count intrinsics.
static inline int vibe_ctz32(unsigned int x) {
    unsigned long bit;
    return _BitScanForward(&bit, x) ? (int)bit : 32;
}
static inline int vibe_clz32(unsigned int x) {
    unsigned long bit;
    return _BitScanReverse(&bit, x) ? 31 - (int)bit : 32;
}
#define __builtin_ctz vibe_ctz32
#define __builtin_clz vibe_clz32
