#ifndef NORTHBANK_BOUNDS_GLSL
#define NORTHBANK_BOUNDS_GLSL
// The prepared site in levels/city/places/northbank/circuit.places.
bool circuit_bounds(vec2 p) {
    return p.x >= 40.0 && p.x <= 1230.0 && p.y >= -4510.0 && p.y <= -3490.0;
}
#endif
