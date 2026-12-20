#pragma once
// The trees' ray-tracing shapes come in two banks (nature/vegetation.cpp build_veg_blas): the shapes as
// drawn, built and compacted at start-up, and the broadleaves' bare branches, which exist only while the
// season can show them (engine/veg_rt_slots.h winter_bank_wanted). The TLAS build asks here whether the
// winter bank may be traced yet, and takes the banks' state into its change signature.
#include <cstdint>

namespace vibe::vegbank {

// 0: not there, 1: being built (not traceable yet), 2: traceable.
int winter_state();
// Changes whenever a bank came, went or became traceable.
uint64_t signature();

} // namespace vibe::vegbank
