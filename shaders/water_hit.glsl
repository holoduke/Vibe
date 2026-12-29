// Binding 64, RGBA32F. Water records keep the ray distance in x and the
// bed's slope at the shore in w (water_shore_pack). y below zero belongs to a later compositing pass, zero
// means no surface and values from 3 up are ground.
const float kWaterLevelHit = 0.75f;

vec4 water_hit_record(float distanceToHit, float level, float streamLevel,
                      float swell, float fft, float shore) {
    if (streamLevel > -1e8f)
        return vec4(distanceToHit, 2.0f, streamLevel, shore);
    // When both wave weights are zero, store the exact level in their
    // place.
    if (swell == 0.0f && fft == 0.0f)
        return vec4(distanceToHit, kWaterLevelHit, level, shore);
    return vec4(distanceToHit, 1.0f + 0.4f * clamp(fft, 0.0f, 1.0f), swell, shore);
}

// The bed's slope across the shore (d height / d xz, each within +-3), so that the shading need not ask the formula for it again:
// 15 + 16 bits as a float that is never negative, never a NaN and never a denormal. kNoShore: deep or open water, a stream.
const float kNoShore = -1.0f;
float water_shore_pack(vec2 g) {
    uint x = uint(clamp(g.x / 6.0f + 0.5f, 0.0f, 1.0f) * 65535.0f + 0.5f);
    uint z = uint(clamp(g.y / 6.0f + 0.5f, 0.0f, 1.0f) * 32000.0f + 0.5f) + 300u;
    return uintBitsToFloat((z << 16) | x);
}
bool water_has_shore(float w) { return w > 0.0f; }
vec2 water_shore_slope(float w) {
    uint b = floatBitsToUint(w);
    return (vec2(float(b & 65535u) / 65535.0f, float((b >> 16) - 300u) / 32000.0f) - 0.5f) * 6.0f;
}

bool water_has_hit(float kind) { return kind >= 0.5f && kind <= 2.5f; }
bool water_stream_hit(float kind) { return kind > 1.5f && kind <= 2.5f; }
bool water_has_level(float kind) { return kind == kWaterLevelHit || water_stream_hit(kind); }
float water_fft_weight(float kind) {
    return water_has_level(kind) ? 0.0f : clamp((kind - 1.0f) / 0.4f, 0.0f, 1.0f);
}
