#pragma once
// How the player dances and bowls at the party centre (engine/vk_engine/systems/party.h asks it; engine/party_centre.h has the rules).

namespace vibe {
struct PlayerDance { const char* clip = nullptr; float share = 0.0f; };      // ... which clip, how far through its loop (0..1)
struct PlayerBowl { bool on = false, throws = false; float t = 0.0f; };      // the player bowls: t seconds from the moment the ball leaves the hand (before the run-up: -kThrowRelease); throws: the throw's clip plays
}  // namespace vibe
