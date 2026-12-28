// Adapted from Cloud Lab by Lovis Odin (MIT, see THIRD_PARTY.md).
// Local formation coordinates are kilometres. Engine space and the moving
// light volume use metres. Each atlas slab is one seed-18 distance field.
layout(binding=9) uniform sampler3D form;
layout(binding=10) uniform sampler3D cells;
layout(binding=11) uniform sampler3D field;
layout(binding=12) uniform sampler3D lab_density;
layout(binding=13) uniform sampler3D lighting;
layout(binding=14, r16f) uniform writeonly image3D out_field;
layout(binding=15, r16f) uniform writeonly image3D out_density;
layout(binding=16, rgba16f) uniform writeonly image3D out_light;
layout(binding=18) uniform sampler3D advection;
layout(binding=19, rgba16f) uniform writeonly image3D out_advection;

const vec4 families[8] = vec4[](
    vec4(11.6,7.5,11.6,2), vec4(21,14,17,5), vec4(24,9,17,3), vec4(16,8,12,2),
    vec4(21,9,21,2.2), vec4(21,6,21,1.1), vec4(23,12,21,3.3), vec4(24,7,24,1.3));
const vec3 offset = vec3(.39816199,.60339867,.52627602);
const vec3 flow = vec3(.36,.55,.32);
int kind;
vec3 span, origin;
float erosion, seconds;
ivec2 shapeCell;
void lab_setup() {
    kind = clamp(int(pc.params.z)-1,0,7);
    span = families[kind].xyz;
    origin = vec3(0,families[kind].w,0);
    erosion = pc.params3.w * (1.38/.54);
    seconds = pc.eye.w / 28.6;
    // Both lattices travel with the same wind. Subtract the fractional
    // tile before rounding so the key stays put across camera cell edges.
    shapeCell = ivec2(round((pc.wx_a.xy+pc.wx_a.zw)*(kWeatherCell/kShapePeriod)-pc.shape0.xz));
}
// A read between the nodes of a coarse volume has a crease at every node: seen from the air a tower was a stack of contour
// lines, 90 m a step. Two reads this far to either side of the place are the smooth curve through them instead.
vec3 lab_round(vec3 uv, vec3 n) { vec3 q=fract(uv*n); return (q*(q-1.)+.5)/n; }
bool blanket(){return kind==5||kind==7;}
float textureStrength(){
  if(kind==3)return .132;
  if(kind==2)return .55;
  if(kind==4)return .305;
  return 1.;
}
const vec3 UP=vec3(0.,1.,0.);
float sat(float v){return clamp(v,0.,1.);}
vec4 noise3(vec3 p){return textureLod(cells,p+offset,0.);}
vec3 coord(vec3 p){return (p-origin)/span+.5;}
vec3 world(vec3 uv){return (uv-.5)*span+origin;}
// How near the eye the place is that is looked at (sample_cloud): x 1 within 400 m .. 0 from 1300, y the wisps right before the
// nose, 60 to 250 m, gone at 700. For clouds seen from the ground both are 0.
vec2 g_near = vec2(0.);
// (a cloud's edge is a ramp of 240 m: a crisp billow from afar, wool when one flies along it. Close by it is half as wide)
float mask(float d){return smoothstep(mix(-.018,.025,g_near.x),mix(.181,.138,g_near.x),d);}
float cell(vec4 a){return dot(a.gba,vec3(.64,.265,.095))-.485;}
vec3 atlasUV(vec3 p) {
    vec3 halfCell = .5/vec3(112,80,112);
    vec3 uv = clamp(coord(p),halfCell,1.-halfCell);
    uv.z = (uv.z+float(kind))/8.;
    return uv;
}
// (the form is a coarse grid, 94 m from layer to layer, and on a gentle slope its layers stood out as terraces: read with a
//  soft kernel over its neighbours. Only the bake does this, once)
float macro(vec3 p){
  vec3 step_=span/vec3(112,80,112);
  float sum=0.;
  for(int k=-1;k<=1;++k) for(int j=-1;j<=1;++j) for(int i=-1;i<=1;++i)
    sum+=float((2-abs(i))*(2-abs(j))*(2-abs(k)))*textureLod(form,atlasUV(p+vec3(i,j,k)*step_),0.).x;
  return (sum/64.-.5)*1.68;
}
float structure(vec3 p){
  float base=macro(p);
  if(base<-.61&&kind!=7&&kind!=6&&kind!=2&&kind!=3)return -.5;
  vec4 m=noise3(p*.077);
  vec4 a=noise3(.147*p+.064*(m.brg-.5));
  vec4 b=noise3(.359*p+.046*(a.rab-.5));
  vec4 c=noise3(.782*p+.041*(b.rga-.5));
  if(kind==2){
    float curve=.24*sin(.75*p.x+.48*p.z+offset.z*4.)+.27*sin(p.z*.8);
    vec3 pos=p-vec3(0.,curve+.13*p.x-.019*p.x*p.x,.21*p.x);
    vec4 tails=noise3(pos*vec3(.052,.61,.239)+.069*(m.rga-.5));
    vec4 fibres=noise3(pos*vec3(.076,1.41,.61)+.041*(tails.rgb-.5));
    float lines=.48*(tails.r-.5)+.26*cell(tails)+.18*cell(fibres)+.16*(fibres.r-.5);
    return .44*macro(pos+.31*(m.brg-.5))+erosion*lines-.131;
  }
  if(kind==3){
    vec3 q=p;
    q.y+=.019*p.x*p.x+.01*p.z*p.z+.032*sin(p.x*1.72+offset.y*6.);
    float d=macro(q+.09*(a.rgb-.5));
    return d+erosion*(.079*(m.r-.5)+.049*cell(b)+.033*cell(c));
  }
  if(kind==4){
    return macro(p+.235*(m.gbr-.5)+.133*(a.rgb-.5))+
           .25*(m.r-.5)+erosion*(.106*cell(a)+.06*cell(b)+.053*cell(c));
  }
  vec3 q=p+.49*(a.rbg-.5)+.28*(m.gbr-.5);
  float d=macro(q);
  if(kind==6){
    vec2 axis=p.xz-vec2(-1.04+p.y*.24,-.23)+.44*(m.gb-.5);
    float radius=length(axis*vec2(.96,1.14));
    float spin=atan(axis.y,axis.x)+offset.x*6.28;
    float band=p.y+.17*radius+.39*sin(spin*2.+radius*.61)+.49*(m.r-.5);
    float shelf=.32-abs(fract(.81*band+.13*sin(spin))-.5);
    float wall=1.67+.96*p.y+.79*sin(band*4.9)+.63*sin(spin*3.-p.y)+.53*(a.g-.5)-radius;
    float lathe=min(min(wall,.65*shelf),min(p.y-1.27,6.2-p.y));
    d=max(d-.28,lathe*2.32);
    return d+.38*(a.r-.5)+erosion*(.28*cell(b)+.182*cell(c)+.21*(b.r-.5)-.018);
  }
  if(kind==7){
    float sea=1.26+1.22*(m.r-.5)+.91*cell(a)-p.y;
    d=max(d,min(sea,p.y+.6));
  }
  if(kind==1&&p.y>7.){
    vec4 ice=noise3(p*vec3(.038,.58,.21)+.044*(a.grb-.5));
    d+=smoothstep(7.,8.3,p.y)*(.53*(ice.r-.5)+.39*cell(ice));
  }
  d+=.58*(m.r-.5)+.52*cell(a)+.23*(a.r-.5);
  d+=erosion*(.43*cell(b)+.275*cell(c)+.24*(b.r-.5)-.045);
  if(kind!=0)return min(d,p.y+.08+.14*(m.g-.5)+.15*cell(b));
  // Dry air entrained between rising columns leaves irregular, connected
  // low-density pockets. They admit sunlight well inside the formation.
  vec3 axis=vec3(.48+.27*sin(1.8*p.z+offset.y*5.),
                 1.99+.24*sin(1.47*p.z+.3)+.15*p.x,0.);
  vec2 gap=(p.xy-axis.xy)+.57*(m.br-.5)+.33*(a.rb-.5);
  float ch=length(gap*vec2(.91,1.24))-.32-.17*sin(p.z*2.1+offset.x*6.);
  float cleft=length(vec2(p.y-axis.y+.26*(a.g-.5),p.z-.6*p.x+.34*(m.r-.5)))-.31;
  d=min(d,min(ch,cleft)+.56*(a.r-.5)+.31*cell(b)+.17*cell(c));
  // The condensation level flattens only the underside.
  d=min(d,p.y+.095+.18*(m.g-.5)+.11*cell(b));
  return d;
}
vec3 advect(vec3 p){
  float h=coord(p).y;
  float t=seconds*.018;
  vec3 q=p;
  // Sample backwards along a sheared streamline. Open decks can advect
  // indefinitely, isolated towers taper to zero displacement at the walls.
  float drift=sin(t)*.84;
  q.x-=flow.x*drift*(.1+h*h);
  float spin=flow.z*(kind==6?.74:.23)*sin(t*.86)*(.4+.7*h);
  if(kind==6)spin+=.074*sin(.007*seconds+p.y*.25);
  q.xz=mat2(cos(spin),-sin(spin),sin(spin),cos(spin))*q.xz;
  vec4 w=noise3(q*.126+seconds*vec3(-.0011,-.00053,.00034));
  float billow=sin(t*1.27+.54*q.x+.75*q.z)-sin(.54*q.x+.75*q.z);
  float layer=kind==3?.33:kind==4?-.52:1.;
  q.y-=layer*flow.y*(.22*sin(t*1.67)*(.5+w.r)+.142*billow)*smoothstep(.05,.52,h);
  q+=textureStrength()*(.174+.21*flow.z*sin(.68*t))*(w.rgb-.5);
  q.x+=.09*sin(.017*seconds+.8*p.y);
  if(blanket())q.y+=.34*sin(q.x*.43+q.z*.13+seconds*.002);
  vec3 edge=abs(coord(p)-.5);
  float wall=blanket()?edge.y:max(max(edge.x,edge.y),edge.z);
  return mix(q,p,smoothstep(.396,.499,wall));
}
float boundary(vec3 p,float d,float fine){
  vec3 scroll=seconds*vec3(-.0031,-.0018,.00048);
  if(kind==2){
    p.y-=.24*sin(.75*p.x+.48*p.z+offset.z*4.)+.13*p.x-.019*p.x*p.x;
    p*=vec3(.082,1.73,.62);
  }
  vec4 a=noise3(p*1.48+scroll);
  vec4 b=noise3(p*3.84+.047*(a.brg-.5)+scroll*1.72);
  float ripple=.207*cell(a)+.101*(a.r-.5)+.096*cell(b);
  if(fine>0.){
    vec4 c=noise3(p*9.5+.052*(b.rab-.5)+scroll*2.96);
    ripple+=fine*(.052*cell(c)+.029*(c.r-.5));
    if(g_near.y>0.){
      vec4 e=noise3(p*21.+.07*(c.gbr-.5)+scroll*5.1);
      ripple+=g_near.y*(.056*cell(e)+.030*(e.r-.5));
    }
  }
  return d+erosion*ripple*textureStrength();
}

float forwardPhase(float mu,float g){
  float d=1.+g*g-2.*g*mu;
  return (1.-g*g)/(d*sqrt(d));
}

void lab_bake(ivec3 id) {
    vec3 uv = (vec3(id)+.5)/vec3(imageSize(out_field));
    float f = structure(world(uv));
    vec3 edge = abs(uv-.5);
    float wall = blanket() ? edge.y : max(max(edge.x,edge.z),edge.y);
    imageStore(out_field,id,vec4(clamp(mix(f,-.5,smoothstep(.456,.498,wall)),-.5,.5)));
}

float lab_field(vec3 q) {
    vec3 halfCell=.5/vec3(textureSize(field,0));
    return textureLod(field,clamp(coord(q),halfCell,1.-halfCell),0.).r;
}

// Evaluate the slow shear, rotation and billows once per atlas node.
// Store displacement instead of absolute position to preserve precision.
// The outermost nodes lie on the walls where advection vanishes.
void lab_advect(ivec3 id) {
    vec3 p=world(vec3(id)/vec3(imageSize(out_advection)-1));
    vec3 q=advect(p);
    imageStore(out_advection,id,vec4(q-p,lab_field(q)));
}

// Position a formation with one transform for the entire cell. Distorting
// the horizontal lattice per sample can fold it over itself and turn a
// single lobe into many parallel streaks. Detail belongs in the 3D field.
// `detail`: x the finest billows, close by; y the ones of a hundred metres and the full erosion field, seen from afar too.
float lab_shape(vec2 ho, float hp, float mapCov, float base, vec2 detail) {
    vec2 grid = pc.shape0.xz + ho/(kShapePeriod*pc.params2.w);
    // Every row of cells stands at an offset of its own: no columns, seen from the air.
    if (!blanket()) grid.x += wx_hash(ivec2(int(floor(grid.y)) + shapeCell.y, 911));
    vec2 uv = fract(grid);
    ivec2 tile = ivec2(floor(grid)) + shapeCell;
    float stretch = 1.;
    float rise = 1.;
    if (blanket()) {
        // Each tile spans a full deck, mirrored across its shared edge.
        uv = mix(uv, 1.-uv, notEqual(tile & 1,ivec2(0)));
    } else {
        // Eight rigid orientations with an independent variation in size.
        // Rotating the whole cell keeps the sides of each tower together.
        float r = wx_hash(tile + ivec2(73,-131)) * 8.;
        int orientation = int(r);
        if ((orientation & 1) != 0) uv.x=1.-uv.x;
        if ((orientation & 2) != 0) uv.y=1.-uv.y;
        if ((orientation & 4) != 0) uv=uv.yx;
        float small = fract(r);
        stretch = 1. + 1.35*small*small;      // (large ones and small ones: down to under half the size, and lower)
        if (kind == 0) {
            // Mix lower and taller plumes above the same condensation
            // level. The lee side leans with height inside the cell.
            float plume=wx_hash(tile+ivec2(-43,71));
            rise=mix(1.,1.48,plume);
            // Shift the whole formation inside its unused margin so
            // neighbours are not spaced like a row of tiles. The wall
            // still reaches the empty part of the atlas on both sides.
            vec2 shift=fract(vec2(r*7.31,plume*13.21))-.5;
            uv+=(1.-1./stretch)*shift;
            float margin=1.-smoothstep(.30,.49,max(abs(uv.x-.5),abs(uv.y-.5)));
            uv.x+=margin*(plume-.5)*.24*hp;
        }
        uv = .5+(uv-.5)*stretch*max(span.x,span.z)/span.xz;
        if (any(greaterThan(abs(uv-.5),vec2(.5)))) return 0.;
    }
    float y = .5-origin.y/span.y-.035;
    vec3 st=vec3(uv.x,mix(y,.98,hp*stretch*rise),uv.y);
    vec3 plain=world(st);
    if (!blanket()) {
        // There is one formation of a kind. Every cell bends it in its own way, by a kilometre or two over the breadth of a
        // tower and nothing at the walls: no cloud is the one next to it turned round.
        vec3 own=vec3(wx_hash(tile+ivec2(17,5)),wx_hash(tile+ivec2(-9,41)),wx_hash(tile+ivec2(63,-27)));
        // (broad waves only: a bend shorter than the billows smears them out like something melted. And not steeper than about
        //  a half: at a slope of one the cloud is read at the same place along the whole of it, and it was a stack of slabs)
        vec3 bent=textureLod(cells,world(st)*.013+own,0.).gba+.10*textureLod(cells,world(st)*.031+own.zxy,0.).gba-.55;
        float give=1.-smoothstep(.10,.48,max(abs(st.x-.5),abs(st.z-.5)));
        st+=bent*vec3(2.4,1.*smoothstep(0.,.35,hp),2.4)/span*give;
    }
    vec3 n=vec3(textureSize(advection,0));
    vec3 at=(clamp(st,0.,1.)*(n-1.)+.5)/n, aside=lab_round(at,n);
    vec4 flowSample=.5*(textureLod(advection,at-aside,0.)+textureLod(advection,at+aside,0.));
    vec3 q=world(st)+flowSample.xyz;
    // Preserve the full erosion field close up. Fade to its filtered
    // sample over the same distance as the fine boundary noise.
    float d=flowSample.w;
    if (detail.y>0.) d=mix(d,lab_field(q),detail.y);
    if (d<-.33) return 0.;
    if (detail.y>0. && d<.39) d=mix(d,boundary(plain+flowSample.xyz,d,detail.x),detail.y);      // (the fine billows are not bent with it: they stay round)
    d += (kind==0?.33:.15)*(base-.5)-.16*(1.-mapCov);
    return mask(d)*mapCov;
}

// World-space cache around the viewer. Keep all sampling inside the volume
// so the repeat sampler never brings a shadow in from the opposite edge.
const float lab_width = cloud_light_cell*cloud_light_cells;
vec3 lab_extent() { return vec3(lab_width,pc.params3.y,lab_width); }
vec3 lab_middle() { return vec3(cloud_light_middle(pc.eye.x),0.,cloud_light_middle(pc.eye.z)); }
vec3 lab_uv(vec3 p) {
    vec3 mid=lab_middle();
    return vec3((p.x-mid.x)/lab_width+.5,(altitude(p)-pc.params3.x)/pc.params3.y,
                (p.z-mid.z)/lab_width+.5);
}
float lab_mass(vec3 uv) {
    if (any(greaterThan(abs(uv-.5),vec3(.5)))) return 0.;
    vec3 halfCell=.5/vec3(textureSize(lab_density,0));
    return textureLod(lab_density,clamp(uv,halfCell,1.-halfCell),0.).r;
}
void lab_light(ivec3 id) {
    vec3 v=(vec3(id)+.5)/vec3(imageSize(out_light));
    vec3 dir=pc.sun.xyz/lab_extent();
    float extinction=pc.params.y*kSigma;
    float tau=0., s=63.;
    vec3 uv=v;
    for(int i=0;i<15;++i){
        // We start inside the volume and march in one direction. Once
        // outside, all remaining samples of this ray are zero.
        vec3 tap=uv+dir*(.49*s);
        if(any(greaterThan(abs(tap-.5),vec3(.5)))) break;
        tau+=s*lab_mass(tap)*extinction;
        if(tau>85.) break;
        uv+=dir*s;
        s*=1.304;
    }
    vec3 up=UP/lab_extent();
    float cover=.31*lab_mass(v+up*110.)+.30*lab_mass(v+up*320.)
               +.23*lab_mass(v+up*740.)+.16*lab_mass(v+up*1540.);
    vec3 side=normalize(vec3(pc.sun.x,.001,pc.sun.z))/lab_extent();
    float lower=.26*lab_mass(v-up*120.)+.28*lab_mass(v-up*290.)
               +.24*lab_mass(v+side*380.-up*160.)+.22*lab_mass(v+side*890.-up*300.);
    float reflected=lab_mass(v)*(.67*exp(-.21*tau)+.33*exp(-.047*tau));
    imageStore(out_light,id,vec4(1./(1.+.24*tau),exp(-3.8*cover),reflected,exp(-4.15*lower)));
}

vec4 lab_fetch(vec3 uv) {
    vec3 n=vec3(textureSize(lighting,0)), halfCell=.5/n;
    uv=clamp(uv,halfCell,1.-halfCell);
    vec3 aside=lab_round(uv,n);
    return .5*(textureLod(lighting,uv-aside,0.)+textureLod(lighting,uv+aside,0.));
}
// (by the way from the eye, not from the grid's middle: that one moves a cell at a time, and the blend with it)
float lab_weight(vec3 p) {
    vec2 far=abs(p.xz-pc.eye.xz)/lab_width;
    return 1.-smoothstep(.35,.49,max(far.x,far.y));
}
// 0 under the clouds .. 1 from among and above them. Up there one looks at their sunlit side only, all of it brighter than
// the picture can show: the light is held back a little and what is folded in lies deeper, so the billows keep their form.
float g_over = 0.;
vec3 lab_scatter(vec3 p,float mu,float weight,float nearDepth,float farDepth,vec3 sunLight,vec3 sky) {
    vec3 uv=lab_uv(p);
    // Beyond the local lighting volume the analytical solution has full
    // weight. Avoid six clamped 3D lookups per occupied ray step there.
    vec4 aperture=vec4(0.);
    vec4 cache=vec4(1.);
    float indirect=0.;
    if (weight>0.) {
        aperture=lab_fetch(uv);
        cache=lab_fetch(uv+205.*pc.sun.xyz/lab_extent());
        vec3 dx=vec3(.012,0,0), dz=vec3(0,.042,.024);
        indirect=weight*(.155*(lab_fetch(uv+dx).b+lab_fetch(uv-dx).b)
                       +.26*(lab_fetch(uv+dz).b+lab_fetch(uv-dz).b));
    }
    float tau=mix(farDepth,nearDepth+(1./max(.022,cache.r)-1.)/.24,weight);
    float h=sat(uv.y);
    float openSky=mix(exp(-.35*farDepth),aperture.g,weight);
    float phase=.22+.335*forwardPhase(mu,.64)+.043*forwardPhase(mu,.89)+.13*forwardPhase(mu,-.28);
    float beam=phase*exp(-tau);
    float multiple=(.406+.103*mu)*exp(-.32*tau)+(.221+.02*mu)*exp(-.094*tau)+.068*exp(-.034*tau);
    // Gather neighbouring illuminated mass at two radii without a mip chain.
    float baseLight=kind==4?1.06:kind==6?.73:.24;
#ifdef VIBE_FP16_EFFECTS
    // Pack the sky and sun fill coefficients together. Keep radiance,
    // transmittance and the phase function at full precision.
    f16vec2 fillWeights = f16vec2(.038+.095*h+(.16+.34*h)*openSky, 0.);
    fillWeights += f16vec2(.35, 0.) * float16_t(.245+.19*(1.-h));
    fillWeights += f16vec2(.358, .041) * float16_t(mix(.5,aperture.a,weight)*baseLight);
    vec3 fill=sky*float(fillWeights.x)+sunLight*float(fillWeights.y);
#else
    vec3 bounce=sky*.35;
    vec3 fill=sky*(.038+.095*h+(.16+.34*h)*openSky)+bounce*(.245+.19*(1.-h));
    fill+=mix(.5,aperture.a,weight)*baseLight*(bounce*.76+sunLight*.041+sky*.092);
#endif
    float shoulder=mix(1.,.49*mix(.42,1.,openSky)+.06,smoothstep(.03,.91,-mu));
    float lit=beam+multiple+indirect;
    lit/=1.+.30*g_over*lit;
    shoulder*=mix(1.,.56+.36*smoothstep(.10,.95,openSky),g_over);
    return (sunLight*lit*.22+fill)*shoulder;
}
