// THE PEOPLE'S OWN SHOES. The cast's builds share a few pairs in loud colours (pink flip-flops, bright blue slip-ons and runners, red canvas):
// whatever is loud on a shoe takes the wearer's shoe colour, with its own light and dark; laces, soles, straps and leather stay as they are.
// `pack` is the look block's row 5 a: 2 x the colour's number + the freckles (engine/mh_people.h shoe_colour; 0 = as the build has them).
// Included by people.glsl and hit_surface.glsl (what a mirror sees).
vec3 people_shoe_dye(vec3 c, float pack) {
    const vec3 kShoe[12] = vec3[12](vec3(0.0),
        vec3(0.022, 0.021, 0.021), vec3(0.075, 0.040, 0.022), vec3(0.260, 0.150, 0.080), vec3(0.620, 0.600, 0.560),      // black, dark brown, tan, off-white
        vec3(0.170, 0.170, 0.172), vec3(0.030, 0.042, 0.085), vec3(0.120, 0.022, 0.026), vec3(0.440, 0.370, 0.270),      // grey, navy, burgundy, sand
        vec3(0.105, 0.112, 0.062), vec3(0.420, 0.130, 0.085), vec3(0.085, 0.230, 0.235));                                // olive, coral, sea green
    int i = clamp(int(pack * 0.5), 0, 11);
    if (i == 0) return c;
    float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b));
    float leather = step(c.b, c.g) * step(c.g, c.r) * smoothstep(0.32, 0.46, c.g / max(c.r, 1e-4));      // (tan and brown are no loud colours)
    float loud = smoothstep(0.35, 0.80, (hi - lo) / max(hi, 1e-4)) * smoothstep(0.05, 0.16, hi) * (1.0 - leather);
    return mix(c, kShoe[i] * clamp(hi / 0.55, 0.45, 1.25), loud);
}
