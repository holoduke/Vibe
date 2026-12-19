// The engine clock wraps every hour. Use whole cycles per hour so the
// previous frame of foam still belongs to the same waves at the wrap.
float sea_angle(float omega, float seconds) {
    const float tau = 6.28318530718f;
    float cycles = round(omega * (3600.0f / tau));
    return tau * fract(cycles * (seconds / 3600.0f));
}

// The inverse FFT uses exp(+ikx). A component with k pointing downwind
// travels that way with phase kx - omega*t. Its horizontal displacement
// is -sin(phase), so neighbours converge where the height cos(phase) peaks.
vec2 sea_phase(float angle) {
    return vec2(cos(angle), -sin(angle));
}

vec2 sea_horizontal(vec2 h) {
    return vec2(-h.y, h.x);
}

// Work in the moving coordinates of the wave particles. Only wind drift
// relative to the water remains. The four neighbours are already available
// from the displacement derivatives. Keep the upwind stencil convex.
float sea_drift(float centre, vec4 adjacent, vec2 drift) {
    vec2 w = abs(drift);
    w *= 1.0f / max(1.0f, w.x + w.y);
    float x = drift.x > 0.0f ? adjacent.x : adjacent.y;
    float z = drift.y > 0.0f ? adjacent.z : adjacent.w;
    return centre + w.x * (x - centre) + w.y * (z - centre);
}

// F' = production * (1-F) - decay * F. Integrate exactly for a constant
// fold over the step so a patch lasts the same time at different frame rates.
float sea_breaker(float oldFoam, float fold, float wind, float dt) {
    float breeze = smoothstep(3.0f, 12.0f, wind);
    float production = 9.0f * breeze * smoothstep(0.32f, 0.70f, fold);
    float rate = production + mix(1.60f, 0.92f, breeze);
    return clamp(mix(production / rate, oldFoam, exp(-rate * dt)), 0.0f, 1.0f);
}
