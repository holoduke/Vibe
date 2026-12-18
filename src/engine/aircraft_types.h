#pragma once
namespace vibe::aircraft {
// The stand number is also the persistent aircraft id on the wire.
// Keep the original four stands in their original order.
constexpr int kJets = 4;
constexpr int kTrainers = 3;
constexpr int kCount = kJets + kTrainers;
constexpr bool trainer(int stand) { return stand >= kJets && stand < kCount; }
// The tachometer, two-blade propeller and seven-cylinder engine share
// one shaft. A negative throttle means ignition off.
constexpr float kTrainerMaxRpm = 2190.0f;
constexpr float trainer_rpm(float throttle) {
    return throttle < 0 ? 0.0f : 610.0f + 1580.0f * (throttle > 1 ? 1 : throttle);
}
constexpr float trainer_response(bool running) { return running ? 3.5f : 1.8f; }
constexpr float kGearHeight = 1.36f;
constexpr float kTrainerX[kTrainers] = {-52.5f, -17.5f, 17.5f};
constexpr float kTrainerZ = -32.0f;
} // namespace vibe::aircraft
