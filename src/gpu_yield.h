// A SCRIPTED COPY OF THE GAME YIELDS THE GRAPHICS CARD (2026-12-23). A test copy beside a game somebody plays took half
// the card: the player's log showed every pass twice as long, the upscaler 2.4 -> 5 ms, for exactly the seconds
// another copy ran. Windows schedules the card by process: a copy that asks for the "idle" class gets what the others
// leave. Alone on the card it loses nothing, so a measurement stays a measurement.
// VIBE_TEST_GPU_FULL=1: a scripted copy asks for nothing (two copies timed against each other).
#pragma once

namespace vibe {
// True when Windows took the request.
bool gpu_yield_to_others();
}
