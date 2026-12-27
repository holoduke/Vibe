// WRITTEN BY tools/foliage/make_plant_cards.py - do not edit. The cut at which a mip of the plant cards leaves as much standing as
// the full picture cut at one half (0.263 of it). Index = the mip.
const float kPlantCut[8] = float[8](0.500, 0.500, 0.500, 0.500, 0.484, 0.452, 0.386, 0.380);
// The two spikes of yellow flowers in slot 18: u0, v0 (its tip), u1, v1.
const vec4 kPlantRaceme[2] = vec4[2](vec4(0.632812, 0.003906, 0.696289, 0.257812), vec4(0.700195, 0.003906, 0.763672, 0.257812));
