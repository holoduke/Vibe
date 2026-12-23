// Shared by the deferred tyre decal and the forward strip. A sideways
// slide smears the tread. At distance integrate the grooves across a pixel.
float tyre_ribs(float side, float detail, float sideways) {
    float groove = min(side, abs(side - .48));
    float rib = smoothstep(.032, .125, groove);
    float sharp = detail * (1. - smoothstep(.1, .72, sideways));
    return mix(.86, .32 + .68 * rib, sharp);
}

float tyre_edge(float side, float detail, float grain) {
    return 1. - smoothstep(.62, 1., side + (grain - .5) * .24 * detail);
}
