// THE PEOPLE'S OWN SHOES. The cast's builds share a few pairs in loud colours (pink flip-flops, bright blue slip-ons and runners, red canvas):
// whatever is loud on a shoe takes the wearer's shoe colour, with its own light and dark; laces, soles, straps and leather stay as they are.
// `pack` is the look block's row 5 a: 2 x (the colour's number + 12 x (the nail polish's + 7 x (how hairy his arms and legs are + 5 x his swimming
// trunks'))) + the freckles (engine/mh_people.h shoe_colour, nail_polish, limb_hair, swim; 0 = as the build has them).
float people_limb_hair(float pack) { return float(int(pack * 0.5) / 84 % 5 - 1) / 3.0; }      // (a man 0 .. 1, a woman below 0)
int   people_swim(float pack) { return int(pack * 0.5) / 420; }
// Included by people.glsl and hit_surface.glsl (what a mirror sees).
vec3 people_shoe_dye(vec3 c, float pack) {
    const vec3 kShoe[12] = vec3[12](vec3(0.0),
        vec3(0.022, 0.021, 0.021), vec3(0.075, 0.040, 0.022), vec3(0.260, 0.150, 0.080), vec3(0.620, 0.600, 0.560),      // black, dark brown, tan, off-white
        vec3(0.170, 0.170, 0.172), vec3(0.030, 0.042, 0.085), vec3(0.120, 0.022, 0.026), vec3(0.440, 0.370, 0.270),      // grey, navy, burgundy, sand
        vec3(0.105, 0.112, 0.062), vec3(0.420, 0.130, 0.085), vec3(0.085, 0.230, 0.235));                                // olive, coral, sea green
    int i = int(pack * 0.5) % 12;
    if (i == 0) return c;
    bool issued = int(pack * 0.5) / 12 % 7 == 6;      // (a uniform's: black all over, whatever the build had - an officer stood there in pale grey slip-ons)
    float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b));
    float leather = step(c.b, c.g) * step(c.g, c.r) * smoothstep(0.32, 0.46, c.g / max(c.r, 1e-4));      // (tan and brown are no loud colours)
    float loud = smoothstep(0.35, 0.80, (hi - lo) / max(hi, 1e-4)) * smoothstep(0.05, 0.16, hi) * (1.0 - leather);
    if (issued) loud = max(loud, smoothstep(0.06, 0.16, hi));
    return mix(c, kShoe[i] * clamp(hi / 0.55, 0.45, issued ? 0.9 : 1.25), loud);
}

// THE NAILS of fingers and toes: the skin's colour picture has none, but the map's specular marks them (0.84, skin 0.45 - 0.65). A bare nail is
// a little paler and pinker than the skin round it; polish covers it. Returns the colour, `nail` how much of a nail is there.
vec3 people_nails(vec3 skin, float spec, float pack, out float nail) {
    const vec3 kPolish[6] = vec3[6](vec3(0.0), vec3(0.420, 0.012, 0.018), vec3(0.150, 0.008, 0.020), vec3(0.560, 0.330, 0.270),      // -, red, dark red, nude
                                    vec3(0.045, 0.012, 0.030), vec3(0.620, 0.130, 0.105));                                          // plum, coral
    nail = smoothstep(0.68, 0.79, spec);
    if (nail <= 0.0) return skin;
    int i = int(pack * 0.5) / 12 % 7;
    if (i > 5) i = 0;      // (6: a uniform's shoes)
    vec3 bare = mix(skin, vec3(0.62, 0.40, 0.34), 0.30) * 1.06;
    return mix(skin, i > 0 ? kPolish[i] : bare, nail);
}
