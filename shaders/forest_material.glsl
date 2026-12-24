// Common rest-pose mapping for full mesh draws and secondary hits.
vec3 forest_bark_ring(float material, float heightScale, float phase) {
    uint wood = uint((material - 7.5) * 2097152.0);
    float angle = float(wood & 127u) * (6.28318530718 / 128.0);
    float along = float(wood >> 7) * (0.0055 * heightScale);
    return vec3(cos(angle),sin(angle),along + phase);
}

vec3 forest_card_tint(uint cell) {
    if (cell>=8u) return (cell & 1u)!=0u ? vec3(0.56,0.64,0.56) : vec3(0.56,0.60,0.50);      // (the third sheet: berries and blossom in it)
    if ((cell & 1u)!=0u) return cell>=4u ? vec3(0.52,0.62,0.46) : vec3(0.62,0.80,0.63);
    if (cell==2u) return vec3(0.46,0.52,0.40);
    return cell>=4u ? vec3(0.50,0.54,0.44) : vec3(0.60,0.64,0.50);
}
