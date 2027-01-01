// rock_plants.glsl - A PLANT BENT OVER THE EDGE IT GROWS AT (2027-01-01; engine/rock_plants.h). Its mesh lies flat (x across, y over the
// surface, z along from the root: scatter_rock_meshes.inl); here the surface it lies on goes `lip` metres level, rounds the edge and falls
// with the face: `lean` metres out for a metre down. Used by the colour pass (scatter.vert) and the shadow (tuft_shadow.vert) alike.
// t: the clock; gust: 0 .. 1, the wind's strength here.
bool rp_part(float u) { int p = int(u + 0.5); return p == 15 || p == 78; }

vec3 rp_bend(vec3 q, inout vec3 n, vec3 base, float size, float yaw, float lip, float lean, float t, float gust) {
    q *= size;
    float k   = 0.09 + 0.20 * lip;                                 // (how round the edge is)
    float e   = q.z - lip, r = sqrt(e * e + k * k);
    float w   = 0.5 + 0.5 * e / r;                                 // 0 level .. 1 down the face
    float w0  = 0.5 * (sqrt(lip * lip + k * k) - lip);
    float fal = max(0.5 * (e + r) - w0, 0.0);                      // how much of it is over the edge
    vec2  F   = vec2(lean, -1.0) / sqrt(1.0 + lean * lean);        // (out, up) down the face
    vec2  T   = normalize(mix(vec2(1.0, 0.0), F, w)), N = vec2(-T.y, T.x);
    vec2  p   = vec2(q.z - fal, 0.0) + F * fal + N * (q.y + 2.2 * k * w * (1.0 - w));
    // what hangs swings: away from the rock and back, and a little along it
    float ph  = dot(base.xz, vec2(1.7, 2.3)) + q.x * 3.0;
    float sw  = gust * fal * fal / (0.35 + fal);
    p.x += sw * (0.10 + 0.09 * sin(t * 1.9 + ph) + 0.05 * sin(t * 4.3 + ph * 1.7));
    float x = q.x + sw * 0.07 * sin(t * 1.3 + ph * 0.7);
    vec3  nl = vec3(n.x, n.y * N.y + n.z * T.y, n.y * N.x + n.z * T.x);
    float c = cos(yaw), s = sin(yaw);
    n = normalize(vec3(c * nl.x - s * nl.z, nl.y, s * nl.x + c * nl.z));
    return base + vec3(c * x - s * p.x, p.y, s * x + c * p.x);
}
