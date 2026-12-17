// The RGBA32F hit record stores water radiance in xzw. A negative y
// carries frame (4 bits), transmission (8) and distance (0..4000 dm).
// The largest magnitude is 16,388,096, an exact integer in binary32.
float water_overlay_marker(uint frame, uint transmission, uint decimetres) {
    uint bits = (frame & 15u) | (transmission << 4u) | (decimetres << 12u);
    return -float(bits + 1u);
}

uint water_overlay_bits(float marker) {
    // At 204.8 m the spacing reaches one. Adding 0.5 there rounds odd
    // frame stamps to a neighbour and rejects the overlay every other frame.
    return uint(-marker) - 1u;
}
