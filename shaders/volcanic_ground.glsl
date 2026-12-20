// R, G and A repeat for clinker, iron staining and joints. B is a single
// drainage map in the coordinates of the height survey.
layout(set=0,binding=82) uniform sampler2D u_bruna_crust;
vec4 brunaRock(vec2 m,float span,float t) {
    return textureLod(u_bruna_crust,m/span,clamp(log2(max(.001,t)*1.25/span),0.,10.));
}
// Project the broken crust onto each visible face. Carry the height change
// back into world space so the lighting follows the grain around a corner.
void brunaFace(vec2 uv,float w,float t,inout vec4 chip,inout vec4 grain,out vec2 slope) {
    slope=vec2(0.);
    if (w<.002) return;
    vec4 c=brunaRock(uv,9.7,t);
    chip+=w*c;
    grain+=w*brunaRock(mat2(.8,.6,-.6,.8)*uv,2.14,t);
    if (t<95.) {
        vec2 delta=vec2(.017,0.);
        slope=w*(vec2(brunaRock(uv+delta,9.7,t).r,brunaRock(uv+delta.yx,9.7,t).r)-c.rr);
    }
}
void brunaGround(vec3 p,float t,inout vec3 albedo,inout vec3 n) {
    if (rm_far_chart()) return;
    vec3 f = brunaField(p.xz);
    if (f.z < .001) return;
    vec2 d = p.xz-brunaCentre;
    mat2 rot = mat2(.8,.6,-.6,.8);
    vec4 farRock = brunaRock(d,1670.,t);
    vec4 midRock = brunaRock(rot*d + farRock.rg*31.,277.,t);
    vec4 chip=vec4(0.), grain=vec4(0.);
    vec3 weights=n*n;
    weights*=weights;
    weights/=dot(weights,vec3(1.));
    vec2 sx,sy,sz;
    brunaFace(vec2(d.y,p.y),weights.x,t,chip,grain,sx);
    brunaFace(d,weights.y,t,chip,grain,sy);
    brunaFace(vec2(d.x,p.y),weights.z,t,chip,grain,sz);
    // Concentrated runoff cuts through weathered scoria to cold basalt.
    // Fine ash collects in the shelter of the older, gentler slopes.
    vec2 survey=p.xz-vec2(-7140.,108.);
    float drainage=brunaRock(survey,6912.,t).b;
    float channel=smoothstep(.33,.79,drainage+.22*(midRock.r-.53));
    float face=1.-smoothstep(.48,.91,n.y);
    float summit=smoothstep(1440.,1970.,p.y+130.*(farRock.g-.5));
    float oxidation=smoothstep(.38,.72,farRock.g*.65+midRock.g*.35+.10*summit);
    float ash=smoothstep(.58,.98,n.y)*(.24+.62*farRock.r);
    // Dipping layers of welded material exposed by the cuts.
    vec2 bedding=vec2(dot(d,vec2(.72,.39)),p.y+.031*d.x-.022*d.y);
    vec4 strata=brunaRock(bedding*vec2(.34,1.3)+vec2(17.,6.)*midRock.rg,92.,t);
    float basalt=face*smoothstep(.45,.69,strata.r+.13*midRock.a);
    float cinder=smoothstep(.43,.69,.60*midRock.r+.40*farRock.r);
    vec3 stone=mix(vec3(.060,.061,.068),vec3(.183,.092,.054),oxidation);
    stone=mix(stone,vec3(.214,.187,.153),ash*(.77+.33*cinder));
    stone=mix(stone,vec3(.044,.045,.052),basalt*.69);
    stone=mix(stone,vec3(.023,.026,.032)*(.68+.74*midRock.g),channel*.86);
    stone*=(.48+.65*midRock.r+.47*farRock.r+face*(strata.g-.46)*.51)*
           (.39+.66*chip.r+.39*grain.g+.38*grain.r);
    // Fissure shadows and bright chipped edges fade with the mip level.
    stone *= 1.+(.085*grain.r-.21*chip.a-.11*grain.a)*(1.-smoothstep(24.,145.,t));
    float r = length(d);
    float tongue = dot(d/max(1.,r),vec2(-.997,.078))+.024*(midRock.g-.5);
    stone *= 1.-.53*smoothstep(.935,.999,tongue)*smoothstep(196.,485.,r);
    // Sulphur and bleached ash on the inner walls near the fumaroles.
    float vent = length(d+vec2(56.,28.));
    float hotRock=1.-smoothstep(17.,62.,vent+18.*(midRock.r-.5));
    stone *= 1.-.52*hotRock;
    float deposit = smoothstep(.57,.81,.50*midRock.g+.26*chip.g+.24*midRock.r);
    stone = mix(stone,vec3(.39,.241,.069)*(.48+chip.r),
        .78*deposit*(1.-smoothstep(22.,105.,vent))*smoothstep(21.,37.,vent));
    // Cover the old summer snow line at the toe. The weather layer
    // can still lay fresh snow on top during a winter storm.
    float barren = smoothstep(83.,142.,p.y+35.*(farRock.g-.55));
    float paved = 1.-smoothstep(4.53,4.76,f.y+.14*(grain.g-.5));
    float edge = 1.-smoothstep(5.1,7.4,f.y+.45*midRock.r);
    stone = mix(stone,vec3(.16,.131,.105)*(.34+chip.r+grain.g*.4),edge);
    vec3 tar = vec3(.068,.073,.079)*(.59+.34*midRock.r+.49*grain.g+.17*chip.g);
    tar *= 1.-.19*(1.-smoothstep(.18,.57,abs(abs(f.y-2.27)-.86)));
    float aa = clamp(t*.00095,.025,.75);
    float stripe = 1.-smoothstep(.078,.078+aa,abs(f.y-4.08));
    tar = mix(tar,vec3(.56,.51,.405),stripe*(.46+.47*grain.g)*(.10/(aa+.075)));
    // The survey distance inside the overlook describes the boundary
    // of the apron. Keep lane wear and the roadside stripe out of the bays.
    vec2 lot=p.xz-vec2(-2520.,3195.);
    if (abs(lot.y)<26. && lot.x>-26. && lot.x<18.) {
        float entry = smoothstep(-24.,-19.,lot.x)*(1.-smoothstep(6.,10.,abs(lot.y)));
        float apron = max(entry,smoothstep(-17.,-11.,lot.x));
        vec3 aggregate=vec3(.081,.082,.084)*(.54+.42*chip.r+.56*grain.g+.15*midRock.g);
        tar=mix(tar,aggregate,apron);
    }
    float w = max(smoothstep(0.,.44,f.z)*barren,f.z*edge);
    albedo = mix(albedo,mix(stone,tar,paved),w);
    if (t<95.) {
        vec3 grad=vec3(sy.x+sz.x,sx.y+sz.y,sx.x+sy.y);
        grad-=n*dot(n,grad);
        n=normalize(n-grad*w*(1.-.89*paved)*(1.-smoothstep(38.,95.,t)));
    }
}

// A slowly overturning skin broken by glowing seams. Evaluated after the
// ground bake and before aerial perspective, so the heat stays animated.
vec3 brunaHeat(vec3 p,float t) {
    vec2 d=p.xz-brunaCentre+vec2(56.,28.);
    if (rm_far_chart() || dot(d,d)>44.*44.) return vec3(0.);
    float sec=scene.water_params.w;
    vec4 c=brunaRock(d+vec2(.018,-.033)*sec,38.,t);
    vec4 plates=brunaRock(d+1.5*c.rg,123.,t);
    // A spill in the low notch of the vent. Seams outlast the molten core.
    float along = dot(d,vec2(.8944,.4472));
    float crossFlow = dot(d,vec2(-.4472,.8944))+3.7*sin(.36*along)+4.*(plates.r-.5);
    float spill = (1.-smoothstep(1.,6.,abs(crossFlow)))*(1.-smoothstep(22.,40.,along))*smoothstep(7.,19.,along);
    float glow=max(.50*spill,1.-smoothstep(13.,30.,length(d)+9.*(c.g-.5)));
    float joints=smoothstep(.40,.92,plates.a+.32*c.a);
    float pulse=.80+.20*sin(1.3*sec+plates.r*5.);
    return vec3(1.,.113,.009)*glow*pulse*(.24+4.*joints+1.8*c.a)
         + vec3(2.,.64,.08)*glow*joints*c.a;
}
