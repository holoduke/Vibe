#ifndef VIBE_SOIL_RELIEF
#define VIBE_SOIL_RELIEF
// Metres above the collision surface. The coarse march and placement use
// mean detail (0.5). Keep the CPU sampler in terrain.cpp in step.
float soil_relief(float mainCrack, float fineCrack, float detail) {
    return 0.036 * (1.0 - mainCrack) + 0.014 * (1.0 - fineCrack) + 0.020 * detail;
}
#endif
