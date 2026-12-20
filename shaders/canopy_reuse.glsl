#ifndef VIBE_CANOPY_REUSE_GLSL
#define VIBE_CANOPY_REUSE_GLSL

// Pure rules for what a lit pixel under trees may reuse instead of tracing.
// Also compiled in tests/test_light_vis_rule.cpp. Kept apart from
// lighting_budget.glsl, which the ground's shader includes as well.

// The bounce-light cache stores places. A body, a seat or a door that moves
// through a place must not read or feed its cells; a plant the wind sways
// stays in its own cell, so its motion vector does not exclude it.
bool cache_place(bool moves, bool foliage) { return !moves || foliage; }
#endif
