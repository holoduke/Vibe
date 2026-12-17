// Binding 64, RGBA32F. Water records keep the ray distance in x and shore
// distance in w. y below zero belongs to a later compositing pass, zero
// means no surface and values from 3 up are ground.
const float kWaterLevelHit = 0.75f;

vec4 water_hit_record(float distanceToHit, float level, float streamLevel,
                      float swell, float fft, float shore) {
    if (streamLevel > -1e8f)
        return vec4(distanceToHit, 2.0f, streamLevel, shore);
    // When both wave weights are zero, store the exact level in their
    // place. The shore distance can still be negative on the swash.
    if (swell == 0.0f && fft == 0.0f)
        return vec4(distanceToHit, kWaterLevelHit, level, shore);
    return vec4(distanceToHit, 1.0f + 0.4f * clamp(fft, 0.0f, 1.0f), swell, shore);
}

bool water_has_hit(float kind) { return kind >= 0.5f && kind <= 2.5f; }
bool water_stream_hit(float kind) { return kind > 1.5f && kind <= 2.5f; }
bool water_has_level(float kind) { return kind == kWaterLevelHit || water_stream_hit(kind); }
float water_fft_weight(float kind) {
    return water_has_level(kind) ? 0.0f : clamp((kind - 1.0f) / 0.4f, 0.0f, 1.0f);
}
