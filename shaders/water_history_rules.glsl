// 8x8 blocks alternate between producing a fresh result and trying the
// preceding one. A reused sample is never published again.
int water_history_slot(uint x, uint y, uint columns, uint stride) {
    uint block = (y >> 3u) * columns + (x >> 3u);
    if (stride > 1u) {
        if (block % stride != 0u) return -1;
        block /= stride;
    }
    return int(64u * block + (y & 7u) * 8u + (x & 7u));
}

bool water_history_write(uint x, uint y, uint frame) {
    return (((x >> 3u) ^ (y >> 3u) ^ frame) & 1u) == 0u;
}

uint water_history_stamp(uint frame, bool shadow) {
    return ((frame + 1u) << 1u) | (shadow ? 1u : 0u);
}

bool water_history_match(uint stamp, uint frame, bool shadow, vec3 origin, vec3 previous, float tolerance) {
    vec3 delta = origin - previous;
    return stamp != 0u && stamp == water_history_stamp(frame - 1u, shadow) &&
           dot(delta, delta) <= tolerance * tolerance;
}
