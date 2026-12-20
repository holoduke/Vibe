// Water on a painted part. Use the same coordinates for the pigment and
// the drops, including on an opening door. All distances are in metres.
void car_beads(vec3 p, vec3 localN, mat3 basis, float wet, float pixel,
               inout vec3 normal, inout vec3 colour) {
    // Choose a projection once per face. The long axis on a door points up.
    vec3 n = abs(localN);
    bool top = n.y >= max(n.x, n.z);
    vec3 u = !top && n.x > n.z ? vec3(0,0,1) : vec3(1,0,0);
    vec3 v = top ? vec3(0,0,1) : vec3(0,1,0);
    vec2 grid = vec2(dot(p,u), dot(p,v)) / .022;
    vec3 h = fract(floor(grid).xyx * vec3(.1031,.1030,.0973));
    h += dot(h,h.yzx + 33.33);
    h = fract((h.xxy + h.yzz) * h.zyx);
    // Fade deposits individually as the panel dries. A bead and its
    // footprint stay inside their cell so adjacent cells need no reads.
    float fill = smoothstep(.02,.85,wet) * mix(.57,1.0,clamp(normal.y,0.0,1.0));
    float amount = smoothstep(h.z, h.z + .16, fill);
    if (amount <= .001) return;
    float radius = mix(.0015,.0049,fract(h.x*18.7+h.y*6.9));
    vec2 offset = .022 * (fract(grid) - .5 - (h.xy - .5) * .34);
    if (!top) offset.y *= .78;
    float width = max(pixel * .55, .0002);
    float d = length(offset);
    float vis = 1.0 - smoothstep(radius, 2.8 * radius, pixel);
    float cover = amount * vis * (1.0 - smoothstep(radius-width, radius+width, d));
    if (cover <= .001) return;
    vec3 slope = basis * (u * offset.x + v * offset.y) / radius;
    slope -= normal * dot(slope,normal);
    normal = normalize(normal + slope * (.36 * cover));
    colour *= 1.0 - .18 * cover * smoothstep(.3,1.0,d/radius);
}
