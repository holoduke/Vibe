#pragma once
namespace vibe::aircraft {
// The stand number is also the persistent aircraft id on the wire.
// Keep the original four stands in their original order.
constexpr int kJets = 4;
constexpr int kTrainers = 3;
constexpr int kCount = kJets + kTrainers;
constexpr bool trainer(int stand) { return stand >= kJets && stand < kCount; }
constexpr float kGearHeight = 1.36f;
constexpr float kTrainerX[kTrainers] = {-52.5f, -17.5f, 17.5f};
constexpr float kTrainerZ = -32.0f;
} // namespace vibe::aircraft
