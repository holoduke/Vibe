// Keep the native path byte-identical to the single-fetch shaders.
// Only the first display-sized consumer of scaled TAA uses the other variant.
#ifdef VIBE_SPATIAL_RESOLVE
#include "compose_upscale.glsl"
#define post_source(tex, uv, inv_output) display_sample(tex, uv, inv_output, false)
#else
#define post_source(tex, uv, inv_output) textureLod(tex, uv, 0.0)
#endif
