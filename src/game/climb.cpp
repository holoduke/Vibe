// The takes of a climb over a low barrier, measured (game/vault.h ClimbTake).
#include "game/vault.h"

namespace vibe::game {
namespace {
constexpr ClimbTake kTakes[kClimbKinds] = {
    { "hop_stand", 0.60f, 0.90f, 1.17f, 0.93f, 1.20f, 1.95f, 0.33f, 0.60f, 0.72f, 1.12f, 0.2f, 0.71f,
      { 0.00f, 0.01f, 0.03f, 0.05f, 0.09f, 0.15f, 0.23f, 0.32f, 0.43f, 0.54f, 0.66f, 0.76f, 0.85f, 0.92f, 0.98f, 1.02f, 1.06f, 1.08f, 1.10f, 1.12f, 1.13f, 1.13f, 1.13f, 1.13f, 1.13f, 1.13f, 1.13f, 1.13f, 1.13f, 1.13f } },
    { "hop_walk", 0.60f, 0.73f, 0.97f, 0.73f, 1.03f, 1.55f, 0.22f, 0.40f, 0.55f, 0.95f, 1.3f, 0.71f,
      { 0.00f, 0.03f, 0.06f, 0.11f, 0.19f, 0.28f, 0.39f, 0.52f, 0.65f, 0.78f, 0.92f, 1.05f, 1.18f, 1.32f, 1.45f, 1.57f, 1.70f, 1.82f, 1.95f, 1.99f, 1.99f, 1.99f, 1.99f, 1.99f, 1.99f, 1.99f, 1.99f, 1.99f, 1.99f, 1.99f } },
    { "hop_hurry", 0.60f, 0.57f, 0.80f, 0.57f, 0.87f, 1.20f, 0.16f, 0.33f, 0.43f, 0.72f, 2.1f, 0.71f,
      { 0.00f, 0.04f, 0.10f, 0.18f, 0.29f, 0.42f, 0.58f, 0.76f, 0.95f, 1.16f, 1.37f, 1.59f, 1.80f, 2.01f, 2.22f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f, 2.42f } },
    { "hop_fence", 0.60f, 0.97f, 1.27f, 0.97f, 1.30f, 2.00f, 0.33f, 0.57f, 0.70f, 1.22f, 0.5f, 0.97f,
      { 0.00f, 0.01f, 0.02f, 0.05f, 0.08f, 0.14f, 0.21f, 0.30f, 0.41f, 0.52f, 0.64f, 0.77f, 0.88f, 0.97f, 1.06f, 1.13f, 1.19f, 1.24f, 1.29f, 1.34f, 1.38f, 1.39f, 1.39f, 1.39f, 1.39f, 1.39f, 1.39f, 1.39f, 1.39f, 1.39f } },
};
}  // namespace
const ClimbTake& climb_take(ClimbKind k) { return kTakes[std::clamp(int(k), 0, kClimbKinds - 1)]; }
}  // namespace vibe::game
