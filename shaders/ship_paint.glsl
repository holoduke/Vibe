// -78. Marea's shell plating. The UVs are ship metres, (station, height),
// so the tide stain, streaks and repair paint stay fixed to the moving steel.
void ship_paint(vec2 p, inout vec3 N, inout vec3 paint) {
    vec2 dx = dFdx(p), dy = dFdy(p);
    float foot = max(length(dx), length(dy));
    float near = 1.0 - smoothstep(.015, .10, foot);
    float micro = 1.0 - smoothstep(.002, .018, foot);
    float panel = 1.0 - smoothstep(.18, .90, foot);

    // Follow the upward sweep of the bow without a second, intersecting skin.
    float bow = max(0., (p.x - 19.) / 19.);
    float y = p.y - .92 * bow * bow;
    float aa = max(.001, .5 * fwidth(y));
    float band = smoothstep(-.94-aa,-.94+aa,y) - smoothstep(-.46-aa,-.46+aa,y);
    float edge = smoothstep(-.41-aa,-.41+aa,y) - smoothstep(-.34-aa,-.34+aa,y);
    paint = mix(paint, vec3(.045,.34,.35), band);
    paint = mix(paint, vec3(.86,.85,.78), edge);

    // Stagger the welded courses. A slight ripple and a pair of highlights
    // either side of the butt joint give the plating a rolled profile.
    float row = floor((p.y + 3.35) / 1.85);
    vec2 cell = vec2(p.x + 3.0 * mod(row, 2.0), p.y + 3.35) / vec2(6., 1.85);
    vec2 offset = (fract(cell + .5) - .5) * vec2(6., 1.85);
    float plate = mf_hash(floor(cell) + 71.);
    float broad = mf_noise(p * vec2(.45, .84));
    float pits = mix(.5, mf_noise(p * 46.), micro);
    float grain = mix(.5, mf_noise(p * vec2(13., 4.)), near);
    float seam = near * (1. - smoothstep(.002, .019, min(abs(offset.x), abs(offset.y))));
    paint *= 1. + panel * (.16 * (plate - .5) + .21 * (broad - .5))
                + .10 * (grain - .5) + .12 * (pits - .5) - .26 * seam;
    vec3 along = normalize(cross(vec3(0,1,0), N));
    vec3 up = cross(N, along);
    vec2 bend = sin(6.28318 * cell * vec2(7., 1.)) * (.007 * panel);
    bend += sign(offset) * (.16 * seam) * (1. - smoothstep(vec2(.003), vec2(.018), abs(offset)));
    N = normalize(N + along * (bend.x + .05 * (pits - .5)) + up * bend.y);

    // Runoff collects below the rubbing strakes and catches on chipped edges.
    float drop = p.y > .55 ? 1.92 - p.y : .55 - p.y;
    float trail = mix(.5, mf_noise(p * vec2(8.5, .61)), 1. - smoothstep(.04, .23, foot));
    float wet = smoothstep(.38, .94, .64 * trail + .36 * broad);
    float streak = wet * smoothstep(-.05, .06, drop) * exp(-max(drop, 0.) * 1.35);
    float rust = smoothstep(.63, .95, streak + .25 * grain + .22 * pits + .16 * seam);
    paint *= 1. - .43 * streak;
    paint = mix(paint, vec3(.24, .083, .026) * (.65 + grain), .68 * rust);
    float tide = p.y + 4.18 + .44 * (broad - .5) + .14 * (grain - .5);
    float wash = 1. - smoothstep(.12, 1.04, tide);
    paint = mix(paint, vec3(.038, .057, .044), wash * (.38 + .47 * grain));
    paint += vec3(.09,.10,.10) * (1. - smoothstep(.0, .34, abs(tide - .62))) * grain;
    g_kit_rm = vec2(.38 + .12 * grain + .28 * rust - .14 * wash, 0.);
}
