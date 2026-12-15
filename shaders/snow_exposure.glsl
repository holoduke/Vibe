// All four half-metre samples must agree. -1 requests the original 40 m
// upward ray at edges, near overhangs, around foliage or on steep roofs.
// Heights are relative to the snapped window base.
float snow_exposure(float low, float high, float origin) {
    if (low <= -999.0f || high - low > 0.125f) return -1.0f;
    if (low > origin + 0.60f && high < origin + 39.5f) return 1.0f;
    if (low >= origin - 0.20f && high <= origin - 0.04f) return 0.0f;
    return -1.0f;
}
