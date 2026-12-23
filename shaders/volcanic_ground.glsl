// R, G and A repeat for clinker, iron staining and joints. B is a single
// signed map of drainage and old lava in height survey coordinates.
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
// Four corners of stand::vnoise, in the same home frame as the live trees.
float brunaGrove(vec2 p) {
    uvec2 ij=uvec2(ivec2(floor(p)));
    uvec4 h=(ij.x+uvec4(0,1,0,1))*0x9E3779B1u ^
            ((ij.y+uvec4(0,0,1,1))*0x85EBCA77u+0xC2B2AE3Du);
    h^=h>>15u; h*=0x2C1B3C6Du; h^=h>>12u; h*=0x297A2D39u; h^=h>>15u;
    vec4 v=vec4(h>>8u)*(1./16777216.);
    vec2 q=fract(p);
    q=q*q*(3.-2.*q);
    return mix(mix(v.x,v.y,q.x),mix(v.z,v.w,q.x),q.y);
}
// Match woodland::cover on both slopes. Low scrub and lichens extend
// beyond the last pines onto old clinker and the margins of the flows.
const float brunaTreeLine=1430.;
vec3 brunaMeadow(vec3 p,float aspect,float up,float road,float channel,
                 vec4 midRock,vec4 chip,vec4 grain,vec3 stone) {
    float altitude=(p.y-scene.water_params.y)/brunaTreeLine;
    if (altitude>=1.2 || road<=6.7 || up<=.66) return stone;
    float grove=brunaGrove(p.xz/210.+vec2(17.,-9.));
    float clump=brunaGrove(p.xz/53.+vec2(-12.,32.));
    float rain=.79+.21*smoothstep(-.8,.63,aspect+.44*(grove-.5));
    float band=1.-smoothstep(.59,1.08,altitude+.22*(.5-grove));
    float lush=.64*grove+.36*clump+.23*(midRock.g-.5)+.28*(chip.g-.5)+.19*(grain.g-.5);
    float cover=rain*band*smoothstep(.66,.93,up)*smoothstep(6.7,12.,road)*
                (.19+.81*smoothstep(.14,.57,lush))*(1.-.83*channel);
    vec3 turf=mix(vec3(.171,.15,.058),vec3(.057,.104,.033),smoothstep(.24,.56,lush));
    turf=mix(turf,vec3(.024,.052,.019),smoothstep(.53,.8,lush));
    turf*=.38+.45*midRock.r+.44*chip.r+.33*grain.g;
    return mix(stone,turf,.98*cover);
}

// The raised sides oxidise while dark plates and collapsed seams remain
// in the drained bed. Break the contact with the soil at three scales.
vec3 brunaOldFlow(vec3 p,float t,float bed,float road,vec4 midRock,vec4 chip,vec4 grain,
                  vec3 stone,float up,inout vec2 slope) {
    if (bed<.001 || road<6.7) return stone;
    float edge=bed+.28*(midRock.r-.5)+.32*(chip.r-.5)+.19*(grain.r-.5);
    float rim=smoothstep(.03,.25,edge)*(1.-smoothstep(.32,.68,edge));
    float oxidised=smoothstep(.42,.8,midRock.g*.65+chip.g*.35+.16*rim);
    vec3 lava=mix(vec3(.024,.026,.031),vec3(.109,.059,.038),oxidised);
    float cracks=smoothstep(.35,.8,chip.a+.31*grain.a);
    lava*=.52+.45*chip.r+.43*grain.r+.32*midRock.r-.48*cracks;
    lava+=vec3(.041,.032,.022)*rim*(.4+chip.g);
    float cover=smoothstep(.01,.26,edge)*smoothstep(6.7,12.,road);
    // Metre-scale slabs split as the skin cools. Warp large joints apart
    // from the finer clinker, with pale lips above the dark broken seams.
    float joint=midRock.a;
    float detail=smoothstep(.43,.88,up)*(1.-smoothstep(165.,360.,t));
    if (detail>.001) {
        vec2 uv=p.xz+1.9*midRock.rg+.13*chip.rg;
        vec4 slab=brunaRock(uv,67.,t);
        joint=mix(joint,slab.a,detail);
        float lip=smoothstep(.09,.39,slab.a)*(1.-smoothstep(.39,.73,slab.a));
        lava*=1.+detail*(.72*(slab.r-.56)+.24*lip-.27*slab.a);
        if (t<95.) {
            vec2 e=vec2(.074,0.);
            vec2 grad=vec2(brunaRock(uv+e,67.,t).r,brunaRock(uv+e.yx,67.,t).r)-slab.rr;
            slope+=grad*cover*detail*(1.-smoothstep(55.,95.,t));
        }
    }
    float moss=(1.-smoothstep(.28,.65,bed))*(1.-smoothstep(.5,1.08,(p.y-scene.water_params.y)/brunaTreeLine));
    float lichen=smoothstep(.54,.71,.46*midRock.g+.24*chip.r+.22*grain.g+.20*joint);
    lava=mix(lava,mix(vec3(.109,.119,.047),vec3(.042,.073,.021),joint)*(.44+grain.r),moss*lichen*.91);
    return mix(stone,lava,cover);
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
    float geology=(brunaRock(survey,6912.,t).b*255.-128.)/127.;
    float drainage=max(0.,-geology);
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
    // Sulphur and bleached ash on the inner walls near the fumaroles.
    float vent = length(d+vec2(56.,28.));
    float hotRock=1.-smoothstep(17.,62.,vent+18.*(midRock.r-.5));
    stone *= 1.-.52*hotRock;
    float deposit = smoothstep(.57,.81,.50*midRock.g+.26*chip.g+.24*midRock.r);
    stone = mix(stone,vec3(.39,.241,.069)*(.48+chip.r),
        .78*deposit*(1.-smoothstep(22.,105.,vent))*smoothstep(21.,37.,vent));
    stone=brunaMeadow(p,(d.x-.23*d.y)/max(1.,r),n.y,f.y,channel,midRock,chip,grain,stone);
    stone=brunaOldFlow(p,t,geology,f.y,midRock,chip,grain,stone,n.y,sy);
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
#include "bruna_activity.glsl"
// Shade the hot surfaces after the ground bake and before aerial perspective.
vec3 brunaHeat(vec3 p,float t,vec3 normal) {
    vec2 d=p.xz-brunaCentre+vec2(56.,28.);
    if (rm_far_chart() || dot(d,d)>165.*165.) return vec3(0.);
    float sec=scene.water_params.w;
    float surge=brunaBurst(sec).pulse;
    // The fountain lights the slopes that face it. Its effective height
    // rises above the lip during a burst, exposing more of the outer bowl.
    vec3 toSource=vec3(-d.x,1774.+32.*surge-p.y,-d.y);
    float d2=dot(toSource,toSource);
    float facing=max(0.,dot(normal,toSource)*inversesqrt(max(1.,d2)));
    float r=length(d);
    vec3 reflected=vec3(1.,.139,.021)*(.09+.91*facing)*(.14+.72*surge)
                  *(1.-smoothstep(80.,165.,r))/(1.+.0019*d2);
    if (r>46.) return reflected;
    const vec2 axis=vec2(.894427,.447214);
    const vec2 across=vec2(-.447214,.894427);
    float along=dot(d,axis);
    float crossFlow=dot(d,across)+3.7*sin(.36*along);
    float stream=smoothstep(6.,17.,along)*(1.-smoothstep(25.,44.,along));
    vec4 c=brunaRock(d,38.,t);
    // Advect two overlapping samples, renewing each while its weight is zero.
    // The outer bank remains fixed even when the centre moves quickly.
    float spill=stream*(1.-smoothstep(1.1,6.,abs(crossFlow+2.7*(c.g-.5))));
    vec2 v=mix(.19*d/max(2.,r),.64*(axis-1.33*cos(.36*along)*across),spill);
    vec2 q=d+1.6*c.rg;
    float a=fract(sec/8.), b=fract(a+.5);
    vec4 plates=mix(brunaRock(q-v*(8.*a-4.),49.,t),brunaRock(q-v*(8.*b-4.),49.,t),abs(2.*a-1.));
    float pool=1.-smoothstep(9.,25.,r+9.*(c.g-.5));
    float joints=smoothstep(.33,.86,plates.a+.32*c.a);
    float hot=max(.82*spill,pool)*(.83+.17*sin(1.3*sec+plates.r*5.)+.48*surge);
    float core=max(spill,1.-smoothstep(4.,15.,r));
    return reflected+hot*(vec3(.69,.046,.006)*(.5+2.*c.a)
        +vec3(4.6,.79,.055)*joints+vec3(2.6,.72,.065)*core*(.44+plates.r));
}
