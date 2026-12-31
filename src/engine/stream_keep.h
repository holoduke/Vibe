#pragma once
// Where a brook stays its quiet self (2026-12-31): its clefts, gravel flats and block fields (water_course.cpp lay_course) keep off the
// roads, the trails and the cut tracks. ONE rule for the game (places/world.cpp) and for the tools that lay the same brooks
// (tools/roads/roadbake_main.cpp --avoid, --near).
#include "engine/highway.h"
#include "engine/terrain.h"
#include "engine/trails.h"
namespace vibe {
inline bool stream_keep_quiet(float x, float z) {
    return world_highway_distance(x, z) < 26.0f || trails::home().within(x, z, 14.0f) || world_track_works(x, z, 12.0f);
}
}
