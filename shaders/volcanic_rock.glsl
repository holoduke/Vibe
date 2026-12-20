// Summer snow on the old hills starts just above the forest. The young
// scoria on Bruna is bare at that height. Winter weather is applied separately.
float brunaBare(vec3 p) {
    if (scene.globe_info.x>.5 || p.y<108.) return 0.;
    float d=distance(p.xz,vec2(-3064.635,2984.268));
    return (1.-smoothstep(2550.,3400.,d))*smoothstep(108.,159.,p.y);
}
float brunaSnow(vec3 p,float aspect) {
    return snow_summer(p.y,.5,aspect)*(1.-brunaBare(p));
}
