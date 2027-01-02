// Short wind ripples with independent cross waves. Work in metres from
// the basin centre so small ripples keep their precision on the far shore.
vec3 brunaLakeNormal(vec2 p,float depth,float strength,float pixel,float clock) {
    vec2 d=p-brunaLakeCentre;
    vec2 drift=scene.water_swell.yz;
    float wind=smoothstep(.22,.76,noise2_t(d*.029-drift*.018));
    float shelter=mix(.36,1.,smoothstep(.06,3.,depth));
    // Transport the pattern with the integrated drift. Rotating it with
    // every gust would whip the crests sideways along the outer shore.
    vec2 w=kWaterAxis;
    mat2 frame=mat2(w,vec2(-w.y,w.x));
    vec2 q=transpose(frame)*(d-drift*.13);
    mat2 turn=mat2(.8,.6,-.6,.8);
    vec2 slope=noised_t(q*vec2(.46,.19)-clock*vec2(.31,.04)).yz*vec2(.15,.07);
    if (pixel<.8) {
        vec2 crossWave=noised_t(turn*q*1.14-clock*vec2(.51,-.14)).yz;
        slope+=(transpose(turn)*crossWave)*.135*(1.-smoothstep(.16,.80,pixel));
    }
    if (pixel<.22) {
        vec2 fine=noised_t(transpose(turn)*q*vec2(4.3,2.1)-clock*vec2(1.05,.17)).yz;
        slope+=turn*fine*.105*(1.-smoothstep(.034,.22,pixel));
    }
    slope=frame*slope*(strength*shelter*(.55+wind)*(1.-smoothstep(.7,3.8,pixel)));
    return normalize(vec3(-slope.x,1.,-slope.y));
}

// The castle height map ends well before this lake. Use the same 3 m
// survey as the island terrain and stop at its feathered outer boundary.
float brunaLakeReflection(vec3 origin,vec3 ray) {
    float a=0., b=1.5;
    for (int i=0;i<54;++i) {
        vec3 p=origin+b*ray;
        if (p.y>brunaCeiling || b>3200.) break;
        vec3 survey=brunaField(p.xz);
        if (survey.z<.5) break;
        float gap=p.y-survey.x;
        if (gap<0.) {
            for (int j=0;j<4;++j) {
                float m=.5*(a+b);
                vec3 mid=origin+m*ray;
                if (mid.y>brunaField(mid.xz).x) a=m;
                else b=m;
            }
            return .5*(a+b);
        }
        a=b;
        b+=max(2.5+.082*b,.74*gap);
    }
    return -1.;
}
