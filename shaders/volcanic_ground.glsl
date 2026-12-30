// R, G and A repeat for clinker, iron staining and joints. B is a single
// signed map of drainage and old lava in height survey coordinates.
#include "bruna_snow.glsl"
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
    if (t<190.) {
        vec2 delta=vec2(min(.11,.017+t*.0009),0.);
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
const float brunaTreeLine=715.;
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

// Resolve loose scree at pixel scale after filtering the ground cache.
// Keep the low-frequency colour of the underlying ash, moss or basalt.
void brunaDetail(vec3 p,float t,vec3 rd,vec3 gm,inout vec3 albedo,inout vec3 n) {
    vec3 f=brunaField(p.xz);
    if (f.z<.05 || f.y<=5.4) return;
    float px=t*1.45*scene.viewport.w*inversesqrt(max(.15,abs(dot(gm,rd))));
    float gain=smoothstep(12.,30.,t)*smoothstep(.05,.46,f.z)*smoothstep(5.4,8.,f.y)*
               (1.-smoothstep(.035,.145,px))*(1.-smoothstep(70.,120.,t));
    gain*=1.-snow_of(albedo);      // (2026-12-30: a scree's light and dark at two thirds of the snow's white made a field of terrazzo of the summit)
    if (gain<.01) return;
    vec2 uv,uv1; vec4 k,k1; float w1;
    rm_slope_proj(p,gm,uv,uv1,w1,k,k1);
    const int scree=43;
    const float scale=.48;
    float lod=log2(max(1.,px*scale*float(textureSize(u_albedo[scree],0).x)));
    RmAt tile=rm_at(uv*scale+vec2(4.3,1.8),lod);
    vec4 rock=rm_slope_turn(rm_at_normal(scree,tile,lod),k);
    const vec3 luma=vec3(.2126,.7152,.0722);
    float fine=dot(luma,rm_at_albedo(scree,tile,lod));
    float base=dot(luma,rm_at_albedo(scree,tile,lod+2.5));
    // The meadow is the only green material in the baked cone. Follow
    // its actual edge, including the little patches between boulders.
    float green=max(.025,albedo.g);
    float turf=smoothstep(-.105,.18,(albedo.g-albedo.r)/green)*
               smoothstep(.16,.47,(albedo.g-albedo.b)/green);
    float detail=.72*clamp(fine/max(.02,base)-1.,-.46,.66);
    if (turf>.01) {
        const int grass=8;
        float grassLod=log2(max(1.,px*scale*float(textureSize(u_albedo[grass],0).x)));
        float grassFine=dot(luma,rm_at_albedo(grass,tile,grassLod));
        float grassBase=dot(luma,rm_at_albedo(grass,tile,grassLod+2.5));
        detail=mix(detail,clamp(grassFine/max(.02,grassBase)-1.,-.36,.4),turf);
    }
    albedo*=1.+detail*gain;
    vec3 tangent=abs(gm.x)<.9999 ? normalize(vec3(1.,0.,0.)-gm*gm.x) : vec3(0.,0.,1.);
    n=normalize(n+1.38*gain*(1.-.77*turf)*(tangent*(rock.x-.5)+cross(gm,tangent)*(rock.y-.5)));
}
#include "lava_stream_flow.glsl"
// How far a lava stream has burnt the ground beside it, 0..1: bare black clinker, wider in places. d: metres from the vent.
// (that evening, the owner: "this black thick stroke is not nice" - from afar the snow and the slope go up to the thread of light itself)
float brunaBurnt(vec2 d,float edge,float t) { return (1.-smoothstep(250.,900.,t))*(1.-smoothstep(1.5,10.,edge+7.*(brunaRock(d,57.,t).r-.5))); }      // (2026-12-26: 30 m of black on either side made a thin stream a broad dark band from afar)
// The old snow brunaGround laid on this pixel, 0..1, its relief (m), colour and surface: the ground pass lays it once more, over what is
// loose on the ground (terrain_rm_main_light.glsl).
float g_bruna_drift=0.,g_bruna_snow_h=0.;
vec3  g_bruna_snow_c=vec3(0.),g_bruna_snow_n=vec3(0.,1.,0.);
void brunaGround(vec3 p,float t,vec3 f,vec3 scanTint,inout vec3 albedo,inout vec3 n) {
    if (f.z < .001) return;
    vec2 d = p.xz-brunaCentre;
    mat2 rot = mat2(.8,.6,-.6,.8);
    vec4 farRock = brunaRock(d,1670.,t);
    vec4 midRock = brunaRock(rot*d + farRock.rg*31.,277.,t);
    // Fractured outcrops between the broad weather bands and the loose chips.
    vec4 crag=brunaRock(transpose(rot)*d+4.*(midRock.rg-.5),54.,t);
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
    vec4 basin=brunaRock(survey,6912.,t);
    float geology=(basin.b*255.-128.)/127.;
    float drainage=max(0.,-geology);
    float channel=smoothstep(.33,.79,drainage+.22*(midRock.r-.53));
    float face=1.-smoothstep(.48,.91,n.y);
    float summit=smoothstep(735.,996.,p.y+64.*(farRock.g-.5));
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
    stone*=clamp(1.+.56*(crag.r-.54)+.33*(chip.r-.54)+.27*(midRock.r-.54)-
                 .24*(crag.a-.12),.54,1.46);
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
    // The scan's cavities and ridges are also what displaces this pixel.
    // Let the height-blended soil, turf, scree and cliff textures show
    // through the local mineral colour. Preserve clinker and sulphur.
    float closeLayer=(1.-smoothstep(22.,40.,t))*smoothstep(5.4,8.,f.y);
    if (closeLayer>0.) {
        float intact=(1.-smoothstep(.08,.58,geology))*(1.-hotRock);
        vec3 exposed=clamp(albedo,vec3(.01),vec3(.45));
        float lum=max(.025,dot(stone,vec3(.2126,.7152,.0722)));
        vec3 mineral=mix(vec3(1.),clamp(stone/lum,vec3(.36),vec3(1.7)),.72);
        vec3 layer=mix(stone*scanTint,exposed*min(1.,.45+3.5*lum)*mineral,
                       intact*mix(.36,.76,face));
        stone=mix(stone,layer,closeLayer);
    }
    // A band of washed pumice on the sheltered shelves, broken by
    // exposed basalt on the headlands. Keep the angular chips in the sand.
    if (brunaLakeZone(p.xz)) {
        float line=p.y-(scene.water_params.y+brunaLakeRise);
        float bank=smoothstep(.72,.96,n.y)*(1.-smoothstep(1.0,4.2,line+2.*(crag.g-.5)));
        float gravel=smoothstep(.32,.68,.44*crag.r+.32*chip.r+.24*midRock.g);
        vec3 strand=mix(vec3(.32,.258,.172),vec3(.076,.074,.068),gravel);
        strand*=.58+.52*chip.g+.31*grain.r;
        strand*=mix(.53,1.,smoothstep(.05,.67,line+.32*(grain.g-.5)));
        stone=mix(stone,strand,bank*.92);
    }
    // Use the landscape slope before the scan's small bumps. Above the
    // highest possible end of the snow band the noise cannot change it.
    float drift=0.;
    vec3 firn=n, hollow=vec3(1.);
    if (p.y>kSnowLowest && f.y>7. && vent>119.) {
        vec3 slope=g_nb_ok ? normalize(vec3(g_nb.x,1.,g_nb.y)) : n;
        float nz=.5;
        if (p.y<kSnowLine+16.+kSnowBand)
            nz=tile_noise2(p.xz,.04,vec2(0.))*tile_noise2(p.xz,.005,vec2(0.));
        float summer=snow_summer(p.y,nz,slope.z);
        float shelter=basin.g+.34*(crag.r-.54)+.22*(chip.r-.54);
        // (how steep it is for the snow: over the neighbouring points of the 3 m survey. The surface itself is one slope a cell, and the
        //  snow ended in straight steps along the cells, 2026-12-30)
        vec3 bank=slope;
#ifndef VIBE_WATER
        vec4 hs;
        RM_ONE_COPY for (int i=0;i<4;++i) hs[i]=brunaField(p.xz+vec2(i==0 ? 3. : i==1 ? -3. : 0.,i==2 ? 3. : i==3 ? -3. : 0.)).x;
        bank=normalize(vec3(hs.y-hs.x,6.,hs.w-hs.z));
#endif
        drift=brunaRetention(summer,bank.y,bank.z,vent,f.y,drainage,shelter);
        drift=brunaCover(drift,p.y,bank.y,bank.z,vent,f.y,drainage,shelter);
        // (no snow in the ground itself where the lava has burnt it: what is drawn from this ground - the tops of rocks, stones,
        //  pebbles, out of the baked texture - wore white caps on the black banks, which are only laid over it later)
        if (drift>.004) { vec2 fromVent=d+vec2(56.,28.); float e=lavaStream(fromVent).edge; if (e<40.) drift*=1.-brunaBurnt(fromVent,e,t); }
#ifndef VIBE_WATER
        float spx=t*1.5*scene.viewport.w;
        drift=snow_edge(drift,p.xz,spx,1.1*(drainage-.35));
        if (drift>.01) {
            vec4 rel=snow_relief(p.xz,spx,slope.y);
            firn=normalize(slope/max(slope.y,.2)-vec3(rel.xy,0.).xzy);
            hollow=snow_hollow(rel.z,spx);
            g_bruna_snow_h=.02+.45*rel.z+.05*smoothstep(.25,.85,drift);      // (a blanket over a whole mountain: no thicker than its edge has to show; its ridges low - the sun grazes these banks)
        }
#endif
        // Ash accumulates around melting edges. Dark grit breaks up the
        // cleaner centres without a second set of texture reads.
        float dirt=.37+.41*(1.-drift)+.48*(midRock.g-.5)+.52*(grain.r-.54)+.26*chip.a;
        float fresh=brunaSummit(p.y);                     // (up there it is this year's, clean and white)
        g_bruna_snow_c=mix(brunaIce(dirt)*(.82+.32*chip.r),vec3(.735,.765,.81)*(.93+.12*chip.r),fresh*smoothstep(.35,.9,drift))*hollow;
        g_bruna_snow_n=firn;
        stone=mix(stone,g_bruna_snow_c,drift);
    }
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
    if (t<190.) {
        vec3 grad=vec3(sy.x+sz.x,sx.y+sz.y,sx.x+sy.y);
        grad-=n*dot(n,grad);
        n=normalize(n-1.22*grad*w*(1.-.72*drift)*(1.-.91*paved)*(1.-smoothstep(60.,190.,t)));
    }
    n=normalize(mix(n,firn,.85*drift*w*(1.-paved)));
    g_bruna_drift=drift*w*(1.-paved);
}

#include "lava_flow.glsl"
#include "bruna_activity.glsl"

// Radiance is in linear scene space. Cooling rapidly suppresses green
// and blue, leaving a dim red seam long after the centre turns black.
vec3 lavaEmission(float heat) {
    float h2=heat*heat, h4=h2*h2;
    // (2026-12-25: more green, less blue - the hottest places went to pink on the screen instead of orange and yellow)
    return vec3(8.4*h2*heat,2.75*h4*heat,.10*h4*h4);
}

// BY DAY, FROM AFAR (2026-12-23, the owner: "during the day the lava is glowing too much from large distance"): in sunlight
// the eye is stopped down and kilometres of lit air lie before it - a dull red thread. Beside it, and at night, as it was.
// (the haze of distance comes after this, terrain_rm_main_gi.glsl. By night the glow is given what that haze will take:
// it shines through the dark air as strongly as it did)
vec3 lavaSeen(float t) {
    // (later that day, "still too much": it was .88 by 1100 m and came back with a low sun. That evening, with .965 by 600 m: "now too dim at
    //  a distance". What had glowed too much was the haze over it, fx.cpp: that stays off by day; the liquid itself is a red thread again)
    return (1.-.66*scene.sun_direction.w*smoothstep(90.,1100.,t))/mix(ground_haze_ext(t),vec3(1.),scene.sun_direction.w);
}

// CLOSE BY the open melt fills the view: the eye stops down for it, and it is orange and yellow instead of a white hole in the picture.
float lavaNear(float t) { return mix(.84,1.,smoothstep(25.,260.,t)); }

// Read the crust's joint field at two scales. Advect coordinates before
// erosion so fresh fissures and the clinker on their rims travel together.
vec4 lavaPlates(vec2 p,float t) {
    vec4 rubble=brunaRock(p,13.7,t);
    vec4 grain=brunaRock(mat2(.8,.6,-.6,.8)*p,3.8,t);
    vec2 warp=(rubble.rg-.5)*.49+(grain.rg-.5)*.10;
    vec4 raft=brunaRock(p+warp,135.,t);
    vec4 shard=brunaRock(mat2(.6,.8,-.8,.6)*p+warp*.45,43.,t);
    return vec4(raft.a,shard.a,.57*raft.r+.27*rubble.g+.16*grain.r,
                .51*rubble.r+.49*grain.a);
}

// THE BODY OF THE LAVA (2026-12-23, the owner: "flowing magma super realistic with actual thickness"). The liquid is a melt with plates of
// crust riding on it, and the plates have edges: the eye's ray is followed down through the layer between their tops and the melt. How hot
// a place glows is how deep in that layer it lies - black on top, red a hand further in, orange, yellow at the melt - so an edge shows the
// plate's thickness, and a fold in the melt its own round. (volcano.cpp stream_beds gives the whole stream its bulge: that is in the land.)
// `p`: metres along (x) and across (y) in coordinates that run with the liquid. 1: a plate's top .. 0: the bottom of a seam.
// `rope`: how much of the skin's ropes stand up. The ray goes through a skin without any: fine ridges along the stream, crossed at a slant, hid
// one another line by line - the bright patches looked combed (2026-12-25). They are drawn on what the ray has found, a hand wide at least.
float lavaTop(vec2 p,float close_,float t,float ropes) {
    vec4 rubble=brunaRock(p,13.7,t);
    vec4 raft=brunaRock(p+(rubble.rg-.5)*.62,58.,t);
    float body=.62*raft.r+.26*rubble.g+.12*(1.-raft.a);                  // (plates of a metre or two, cut by the scan's own joints)
    float top=smoothstep(.40-.16*close_,.50-.14*close_,body);
    // ropes in the skin between them, drawn out along the stream; clinker on the plates
    float rope=ropes>0. ? brunaRock(vec2(p.x*.30,p.y*1.0)+(rubble.gb-.5)*.4,7.3,max(2.*t,95.)).r : .5;       // (out of the scan, not a sine: evenly spaced lines read as a comb)
    return clamp(top*(.80+.20*rubble.r)+(1.-top)*(.10+.34*ropes*(rope-.5)),0.,1.);
}
struct LavaBody { float top; vec2 at; vec2 slope; };
// `eye`: the ray in the same coordinates, y the way into the lava (metres a metre of depth); `depth` the layer (m).
LavaBody lavaBody(vec2 p,vec2 eye,float depth,float close_,float t) {
    LavaBody b=LavaBody(0.,p,vec2(0.));
    float near_=1.-smoothstep(45.,110.,t);
    if (near_>0.) {
        depth*=near_;
        float l=length(eye); eye*=min(1.,3.2/max(l,1e-3));
        // (2026-12-25: 12 even steps drew every slope of a plate as a staircase - the combed lines in the bright patches. More steps near by,
        //  begun at another depth in each pixel and frame, and the crossing itself halved in on)
        int N=int(mix(24.,9.,smoothstep(5.,45.,t)));
        float jit=vl_ign(gl_FragCoord.xy,scene.rt_flags.w,67.);
        float h0=1.,g0=1.-lavaTop(p,close_,t,0.);
        for (int i=1;i<=N && g0>0.;++i) {
            float h1=i==N ? 0. : 1.-(float(i)-.98*jit)/float(N);
            float g1=h1-lavaTop(p+eye*(depth*(1.-h1)),close_,t,0.);
            if (g1<=0. || i==N) {
                for (int j=0;j<3 && g1<=0.;++j) {
                    float hm=.5*(h0+h1),gm=hm-lavaTop(p+eye*(depth*(1.-hm)),close_,t,0.);
                    if (gm>0.) { h0=hm; g0=gm; } else { h1=hm; g1=gm; }
                }
                float u=clamp(g0/max(g0-g1,1e-4),0.,1.); b.at=p+eye*(depth*(1.-mix(h0,h1,u))); break;
            }
            h0=h1; g0=g1;
        }
    }
    b.top=lavaTop(b.at,close_,t,1.);
    if (near_>0.) {
        float E=max(.05,.004*t);
        b.slope=vec2(lavaTop(b.at+vec2(E,0.),close_,t,1.)-b.top,lavaTop(b.at+vec2(0.,E),close_,t,1.)-b.top)*(depth/E);
    }
    return b;
}
// THE PATH AS A CURVE (2026-12-25, "some artifacts closeup": a straight cut across the stream). The traced path is made of straight pieces; read from
// the nearest one, how far along a place lies jumps by a metre or two where the next piece takes over - a cut through every plate, and one tilt
// of the crust beside another. Each node has a direction half-way between its two pieces, and a place is held between the lines ACROSS the
// stream at a piece's two ends: the same line for both pieces that meet there, so nothing jumps.
bool lavaPiece(int s,int k) {
    if (s<k*kStreamNodes || s+1>=(k+1)*kStreamNodes) return false;
    vec4 a=streamNode(s),b=streamNode(s+1);
    return a.w+b.w>0. && distance(a.xy,b.xy)>1.;
}
vec3 lavaRun(int s) { vec4 a=streamNode(s),b=streamNode(s+1); float l=max(distance(a.xy,b.xy),.01); return vec3((b.xy-a.xy)/l,(a.z-b.z)/l); }
vec3 lavaTurn(int s,int k) {                              // (the direction and the fall at node s)
    bool p=lavaPiece(s-1,k),q=lavaPiece(s,k);
    if (!p && !q) return vec3(1.,0.,0.);
    vec3 v=p&&q ? lavaRun(s-1)+lavaRun(s) : (q ? lavaRun(s) : lavaRun(s-1));
    return vec3(normalize(v.xy),p&&q ? .5*v.z : v.z);
}
void lavaCurve(vec2 d,inout LavaStream r) {
    int k=r.seg/kStreamNodes,s=r.seg;
    for (int i=0;i<2;++i) {
        vec4 a=streamNode(s),b=streamNode(s+1);
        vec3 ta=lavaTurn(s,k),tb=lavaTurn(s+1,k);
        float qa=dot(d-a.xy,ta.xy),qb=dot(d-b.xy,tb.xy);
        if (i==0 && qa<0. && lavaPiece(s-1,k)) { --s; continue; }
        if (i==0 && qb>0. && lavaPiece(s+1,k)) { ++s; continue; }
        float u=clamp(qa/max(qa-qb,.01),0.,1.);
        vec3 f=mix(ta,tb,u);
        r.dir=normalize(f.xy); r.fall=f.z;
        vec2 o=d-mix(a.xy,b.xy,u);
        r.side=o.y*r.dir.x-o.x*r.dir.y;
        r.along=(float(s-k*kStreamNodes)+u)*kStreamStep;
        break;
    }
}
// The streams on the flanks. Steep and quick: near a mouth almost all of it is open and yellow, further down it carries
// more and more dark rafts, torn along the stream, and the slow margins freeze.
// (2026-12-26, the owner: "more and thinner ones; from a distance more like a red stripe; the centre of the stream is hotter and streams
//  faster": `mid` is 1 in the middle and 0 at the banks, and speed, heat and how much of it lies open all go by it)
void brunaStreams(vec3 p,vec2 d,vec3 n,vec3 rd,float t,inout vec3 col) {
    LavaStream s=lavaStream(d);
    if (s.edge>42.) return;
    float sec=scene.water_params.w;
    float px=t*max(.0012,1.15*scene.viewport.w);         // (a pixel's width there: far off it stays a bright thread)
    vec2 across=vec2(-s.dir.y,s.dir.x);
    float old=smoothstep(60.,760.,s.along);
    // FROM AFAR (2026-12-26, the owner: "during the day it's hardly visible ... only in the night a thin glow red strip, but really thin"):
    // `far_` the hair-thin thread in the middle takes over from the stream as it is, `faint` how little of it the daylight leaves.
    float far_=smoothstep(300.,1100.,t), faint=1.-.90*far_*scene.sun_direction.w;
    // Its light on the banks and on the slope beside it.
    float dy=p.y-s.level;
    float e=max(s.edge,0.);
    vec3 to=vec3(-across*sign(s.side)*(e+.5*s.width),1.4-dy).xzy;
    float facing=max(0.,dot(n,normalize(to)));
    float flick=1.+.07*sin(sec*1.9+s.along*.11)+.05*sin(sec*4.3+s.along*.31);
    // No snow and no soil lasts beside it: bare black clinker, wider in places.
    float burnt=brunaBurnt(d,s.edge,t);
    col=mix(col,col*(.34/(1.+4.*dot(col,vec3(.2126,.7152,.0722)))),burnt);
    col+=vec3(.95,.135,.016)*(.16+.84*facing)*flick*lavaSeen(t)*mix(1.,.16,scene.sun_direction.w)*faint*(1.-.75*far_)*(1.-.35*old)*(1.-smoothstep(20.,42.,s.edge))/(1.+.045*(e*e+dy*dy));
    if (s.edge>2.+px) return;
    lavaCurve(d,s); across=vec2(-s.dir.y,s.dir.x);
    vec4 bank=brunaRock(d,21.,t);
    float thin=clamp(s.width/4.5,.3,1.);                  // (everything on it is as small as it is narrow)
    float margin=s.edge+(1.7*(bank.r-.49)+.5*(bank.g-.48))*thin;
    float wet=1.-smoothstep(-.5*thin-px,.35*thin+px,margin);
    // (a pixel and a half at least, dimmer where the stream is less than that: no string of dots)
    float hair=max(.24*s.width,.70*px);
    wet=mix(wet,(1.-smoothstep(.35*hair,1.3*hair,s.edge+s.width))*clamp(s.width/px,.35,1.),far_)*faint;
    if (wet<=0.) return;
    float inside=clamp(-margin/s.width,0.,1.), mid=smoothstep(.12,.88,inside);
    // Coordinates that run with the liquid: the middle fastest. Two traces half a period apart, each begun anew when
    // it does not show (as in the crater), so the shear never winds up.
    float speed=(1.5+3.4*clamp(s.fall,0.,.8))*(.14+1.05*inside*(2.-inside))*(1.-.45*old);
    float fine=inversesqrt(thin);
    vec2 q=vec2(s.along*.62,s.side)*fine;
    float a=fract(sec/6.), b=fract(a+.5);
    // (the ray in the stream's own frame, per metre into the slope)
    vec3 fall3=normalize(vec3(s.dir.x,-s.fall,s.dir.y)), side3=vec3(across.x,0.,across.y), up3=normalize(cross(fall3,side3)); if (up3.y<0.) up3=-up3;
    float into=max(-dot(rd,up3),.12);
    vec2 eye=vec2(dot(rd,fall3)*.62,dot(rd,side3))*fine/into;
    float thick=thin*mix(.16,.32,old)*mix(.55,1.,smoothstep(0.,.4,inside));
    // (2026-12-25: .30 -> .06 and a thinner skin - with a ray that no longer slips between its steps hardly a seam was seen from the bank)
    float closed=clamp(.06+.80*old-(.50-.22*old)*mid+.62*(1.-smoothstep(0.,.42,inside))+.10*sin(s.along*.045),0.,1.);
    float turn=smoothstep(.04,.46,abs(a-.5));
    LavaBody b0=lavaBody(q-vec2(speed*.62*fine*(a-.5)*6.,0.),eye,thick,closed,t),b1=lavaBody(q-vec2(speed*.62*fine*(b-.5)*6.,0.)+17.3,eye,thick,closed,t);
    float top=mix(b0.top,b1.top,turn);
    vec2 slope=mix(b0.slope,b1.slope,turn);
    vec4 plate=mix(brunaRock(b0.at,3.8,t),brunaRock(b1.at,3.8,t),turn);
    float surge=.5+.5*sin(s.along*.21-sec*speed*.21);     // (pulses that run down it)
    // (hot by how deep it lies; the finest cracks of a plate let a little of it out)
    float hot=mix(1.04,.80,old)*pow(clamp(1.-top*1.10,0.,1.),.62)+.08*surge*(1.-top)+.16*(1.-old)*smoothstep(.62,.9,plate.a)*top;
    hot*=mix(.62,1.10,mid);
    // (from afar the eye takes the seams' light, not the mean of seam and crust: a pixel that holds both glows as the brighter)
    // (and what is left of it over kilometres is red: a thread of melt between dark skins, 2026-12-26)
    hot=mix(hot,mix(mix(.92,.74,old)*mix(.86,1.,mid),mix(.57,.47,old),far_)*(.90+.10*surge),mix(.85*smoothstep(160.,1100.,t),1.,far_));
    // the plates are stone and glass: the sun on their relief, the sky in their skin
    vec3 cn=normalize(up3-fall3*slope.x-side3*slope.y+(plate.rgb-.5)*.55*top);
    vec3 L3=normalize(scene.sun_direction.xyz); float sunk=max(dot(cn,L3),0.);
    vec3 crust=vec3(.020,.019,.021)*(.6+1.1*plate.r)*(scene.sun_color.rgb*scene.sun_color.a*sunk*.32+scene.sky_color.rgb*(.35+.4*cn.y));
    vec3 hv=normalize(L3-rd); crust+=scene.sun_color.rgb*scene.sun_color.a*(.05*pow(max(dot(cn,hv),0.),46.)*step(.01,sunk));
    crust+=scene.sky_color.rgb*.05*pow(1.-clamp(dot(-rd,cn),0.,1.),4.);
    crust*=smoothstep(.10,.75,top);
    col=mix(col,crust+lavaEmission(clamp(hot,0.,1.12))*lavaSeen(t)*lavaNear(t),wet);
}

void brunaLava(vec3 p,vec3 n,vec3 rd,float t,inout vec3 col) {
    vec2 d=p.xz-brunaCentre+vec2(56.,28.);
    if (rm_far_chart()) return;
    if (dot(d,d)>400.*400. && dot(d,d)<1700.*1700. && p.y>220.) { brunaStreams(p,d,n,rd,t,col); return; }
    if (dot(d,d)>118.*118.) return;
    vec2 f=lavaCoord(d);
    float s=clamp(f.x,0.,88.);
    float edge=lavaEdge(d,f);
    if (edge>32.) return;
    float sec=scene.water_params.w;
    float surge=brunaBurst(sec).pulse;
    float pool=1.-smoothstep(11.,23.,f.x);
    float cool=smoothstep(39.,97.,f.x);
    float dy=p.y-lavaSurface(s);
    // Warm inward-facing clinker and the first few metres of the levees.
    vec2 src=mix(-lavaAcross*f.y-lavaAxis*(f.x-s),-d,pool);
    float facing=max(0.,dot(n,normalize(vec3(src.x,1.6-dy,src.y))));
    float dist2=max(edge,0.)*max(edge,0.)+dy*dy;
    float bounce=(.12+.78*facing)*(1.-.86*cool)*(1.+.38*surge*pool)
                 * (1.-smoothstep(16.,32.,edge))/(1.+.068*dist2);
    col+=vec3(.68,.083,.01)*bounce*lavaSeen(t)*mix(1.,.30,scene.sun_direction.w);      // (the sun outshines it on the banks)
    if (edge>2. || abs(dy)>1.) return;

    // Stationary banks freeze first. The moving surface follows the
    // spillway centre and slows in the broad fan at the end of the run.
    vec4 bank=brunaRock(d,32.,t);
    float margin=edge+2.35*(bank.r-.49)+.44*(bank.g-.48);
    float wet=(1.-smoothstep(-.55,.36,margin))*(1.-smoothstep(.38,1.,abs(dy)));
    if (wet<=0.) return;
    float mobile=smoothstep(0.,3.7,-margin);
    float width=lavaWidth(s);
    float shear=max(.1,1.-.84*pow(min(1.,abs(f.y)/width),2.));
    float speed=(.31+.52*shear+.47*smoothstep(23.,34.,s)*(1.-smoothstep(37.,53.,s)))*(1.-.83*cool);
    vec2 radial=d*inversesqrt(dot(d,d)+8.);
    vec2 lakeVel=.23*radial+.105*vec2(-radial.y,radial.x)+.14*lavaAxis;
    // The local flow turns with the channel. Restart two short traces
    // half a period apart, each when its blend weight is zero. This
    // bounds stretch around bends and keeps settled crust fixed.
    float slope=.432*cos(.12*(s-8.))+.33495*cos(.231*(s+4.))+.04;
    vec2 vel=mix((lavaAxis+slope*lavaAcross)*speed,lakeVel,pool)*mobile;
    vec2 q=d+vec2(.17*sin(.8*d.y+.41*sec),.11*sin(d.x-.32*sec))*mobile;
    float a=fract(sec/8.), b=fract(a+.5);
    vec4 plate=mix(lavaPlates(q-vel*((a-.5)*8.),t),lavaPlates(q-vel*((b-.5)*8.),t),
                   smoothstep(.04,.46,abs(a-.5)));
    float joints=plate.x;
    float chips=plate.y;
    float fine=plate.w;
    // (the same body as the streams': plates with edges, hotter the deeper)
    float lidded=clamp(.10+.95*cool+.45*(1.-smoothstep(-.5,3.,-margin)),0.,1.);
    vec2 eyeL=rd.xz/max(-rd.y,.14);
    float turnL=smoothstep(.04,.46,abs(a-.5));
    LavaBody k0=lavaBody(q-vel*((a-.5)*8.),eyeL,.45,lidded,t),k1=lavaBody(q-vel*((b-.5)*8.),eyeL,.45,lidded,t);
    float topL=mix(k0.top,k1.top,turnL); vec2 slopeL=mix(k0.slope,k1.slope,turnL);
    float breakup=1.-smoothstep(.29,.50,plate.z+.14*(fine-.48));
    float open=smoothstep(.15,.83,joints+.38*chips+.20*breakup);
    // Incandescent upwelling and pressure waves, with wider glowing
    // seams at the source and dark rafts collecting in the margins.
    vec2 core=d+vec2(1.9*sin(.47*sec),1.5*sin(.62*sec));
    float r=length(core);
    float boil=1.-smoothstep(1.1,4.2+2.5*surge,r+2.7*(plate.z-.45));
    float wave=.5+.5*sin(2.4*r-3.1*sec+5.*fine);
    float fresh=mobile*(1.-.85*cool);
    float hot=clamp(.05+.18*fine+.52*open+.17*chips+.24*breakup+.14*fresh,0.,1.);
    hot=mix(hot,pow(clamp(1.-1.08*topL,0.,1.),.62)*1.04,.72);
    hot*=mix(.48,1.,smoothstep(-.5,2.4,-margin))*(1.-.57*cool);
    hot=mix(hot,.79+.15*wave+.15*surge,boil);
    hot+=.095*surge*exp(-r*.088)*open;
    // The folded crust is dark glass between the hot seams. Broken
    // grazing highlights trace the relief as the viewing angle changes.
    vec3 crust=col*(.10+.47*plate.z+.14*fine);
    vec3 micro=normalize(vec3((plate.z-.5)*.57-slopeL.x,1.,(fine-.44)*.51-slopeL.y));
    float grazing=pow(1.-clamp(dot(-rd,micro),0.,1.),4.);
    crust+=scene.sky_color.rgb*(.012+.16*grazing)*(.42+fine);
    col=mix(col,crust+lavaEmission(clamp(hot,.0,1.12))*lavaSeen(t)*lavaNear(t),wet);
}
