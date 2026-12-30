// The fine square of the tracks' picture (track_stamp.comp, track_rim.comp, track_read.glsl): only in snow, rows N .. 2 N of the same picture.
const float kTrkNearTexel = 0.025;      // m
const float kTrkNearSide = 25.6;        // m (1024 texels)
const float kTrkNearOff = 19.2;         // its corner from the 64 m window's: both have the player in the middle
// Snow breaks off in clods, not along a line: value noise of the place, the same whoever comes by.
float clod_h(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float clod(vec2 p) {
    vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(clod_h(i), clod_h(i + vec2(1, 0)), f.x), mix(clod_h(i + vec2(0, 1)), clod_h(i + 1.0), f.x), f.y);
}
