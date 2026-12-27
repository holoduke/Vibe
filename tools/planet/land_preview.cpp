// The planet's land from above, drawn on the processor: to work on shaders/planet_relief.glsl without starting the game.
//   cl /O2 /arch:AVX2 /fp:fast /EHsc /std:c++20 /I shaders /I <glm> /I <stb> tools/planet/land_preview.cpp /Fe:land_preview.exe
//   land_preview.exe <out.ppm> <pixels> <km across> <km east> <km south> [0 colour, 1 as it was before, 2 height, 3 slopes alone] [relief.png]
// (compose_planet.glsl feeds it: what it hands over - climate, relief, field, the parts - is repeated here, keep them alike)
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <thread>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "planet_detail.glsl"
using namespace glm; using vibe::planet_detail::planet_resolve;
static std::vector<std::vector<vec4>> mips; static vec4 lv(int l,vec2 uv){ int n=1024>>l; uv=fract(uv)*float(n)-.5f; ivec2 i=ivec2(floor(uv)); vec2 f=uv-vec2(i); auto a=[&](int x,int y){ return mips[l][((i.y+y)&(n-1))*n+((i.x+x)&(n-1))]; }; return mix(mix(a(0,0),a(1,0),f.x),mix(a(0,1),a(1,1),f.x),f.y); }
static vec4 PR_MAP(vec2 uv,float lod){ lod=clamp(lod,0.f,9.f); int l=int(lod); return mix(lv(l,uv),lv(min(l+1,9),uv),lod-l); }
static void load(const char*f){ int w,h,c; auto*p=stbi_load(f,&w,&h,&c,4); mips.emplace_back(w*h); for(int i=0;i<w*h;++i) mips[0][i]=vec4(p[i*4],p[i*4+1],p[i*4+2],p[i*4+3])/255.f; for(int n=w/2;n>=2;n/=2){ auto&a=mips.back(); std::vector<vec4> b(n*n); for(int y=0;y<n;++y)for(int x=0;x<n;++x) b[y*n+x]=(a[2*y*2*n+2*x]+a[2*y*2*n+2*x+1]+a[(2*y+1)*2*n+2*x]+a[(2*y+1)*2*n+2*x+1])*.25f; mips.push_back(b);} }
#include "climate.glsl"
#include "planet_relief.glsl"
static float h3(vec3 p){ return cl_hash(ivec3(p)); }
static vec4 ng(vec3 p){ vec3 i=floor(p),f=p-i; vec3 u=f*f*(3.f-2.f*f);
  vec4 a(h3(i),h3(i+vec3(1,0,0)),h3(i+vec3(0,1,0)),h3(i+vec3(1,1,0))), b(h3(i+vec3(0,0,1)),h3(i+vec3(1,0,1)),h3(i+vec3(0,1,1)),h3(i+1.f));
  vec4 c=mix(a,b,u.z); vec2 y=mix(vec2(c.x,c.z),vec2(c.y,c.w),u.x); vec4 dz=b-a; vec2 z=mix(vec2(dz.x,dz.z),vec2(dz.y,dz.w),u.x);
  vec3 g(mix(c.y-c.x,c.w-c.z,u.y),y.y-y.x,mix(z.x,z.y,u.y)); vec3 k=6.f*f*(1.f-f); return vec4(mix(y.x,y.y,u.y),g.x*k.x,g.y*k.y,g.z*k.z); }
static vec4 bands(vec3 p,float fp,int o){ vec4 h(.5f,0,0,0); float A=.54f,s=.55f; for(int i=0;i<o;++i){ float w=planet_resolve(fp,1.f); if(w<=0)break; vec4 n=ng(p); h.x+=(n.x-.5f)*(A*w); h.y+=n.y*s*w; h.z+=n.z*s*w; h.w+=n.w*s*w; p=p*2.03f+11.7f; fp*=2.03f; A*=.5f; s*=.86f;} return h; }
static float h21(vec2 p){ vec3 q=fract(vec3(p.x,p.y,p.x)*0.1031f); q+=dot(q,vec3(q.y,q.z,q.x)+19.19f); return fract((q.x+q.y)*q.z); }
static float n2(vec2 p){ vec2 i=floor(p),f=p-i; vec2 u=f*f*(3.f-2.f*f); return mix(mix(h21(i),h21(i+vec2(1,0)),u.x),mix(h21(i+vec2(0,1)),h21(i+vec2(1,1)),u.x),u.y); }
static float ranges2(vec2 mk){ return smoothstep(.60f,.78f,n2(mk*.08f+7.3f)*.65f+n2(mk*.21f+3.1f)*.35f); }
int main(int c,char**v){ // out.ppm size km cx cz mode
  int n=atoi(v[2]); float km=float(atof(v[3])), cx=float(atof(v[4])), cz=float(atof(v[5])); int mode=c>6?atoi(v[6]):0; load(c>7?v[7]:"assets/planet/relief.png");
  std::vector<unsigned char> px(n*n*3); float pk=km/n;
  auto row=[&](int y){ for(int x=0;x<n;++x){ vec2 m(cx+(x+.5f-n*.5f)*pk, cz+(y+.5f-n*.5f)*pk); float d=max(length(m),1e-3f),a=d/6360.f; vec3 G(m.x/d*sin(a),cos(a),m.y/d*sin(a)); vec3 P=G*6360.f;
    float climate=bands(P/850.f+5.2f,pk/850.f,5).x; vec4 relief=bands(P/105.f+3.f,pk/105.f,mode==1?5:4); float field=bands(P/3.2f+9.f,pk/3.2f,4).x;
    const mat3 turn(.8f,0.f,.6f,0.f,1.f,0.f,-.6f,0.f,.8f); vec4 folds=bands((turn*P)/17.f+13.2f,pk/17.f,mode==1?4:3);
    float res=planet_resolve(pk*1000.f,3200.f); float rng=res>0?ranges2(m)*smoothstep(2.6f,6.f,d):0.f;
    float highland=smoothstep(.39f,.75f,relief.x*.67f+climate*.33f); float high=mix(highland,.78f*rng+.22f*highland,res);
    vec3 grad=vec3(relief.y,relief.z,relief.w)+(vec3(folds.y,folds.z,folds.w)*turn)*clamp((.52f-folds.x)*22.f,-1.f,1.f); grad-=G*dot(grad,G);
    vec3 s0=grad*(.085f+.37f*high); vec3 col,sl;
    if(mode==1){ float ridge=1.f-smoothstep(.0f,.20f,abs(folds.x-.52f)); float region=1.1f*(folds.x-.5f)+.9f*(relief.x-.5f)+.5f*(climate-.5f);
      float patchy=mix(.16f,.85f,smoothstep(.38f,.62f,.5f*relief.x+.3f*folds.x+.2f*climate)); float meadow=smoothstep(.2f,.8f,.5f+patchy*(field-.5f)+region);
      col=mix(vec3(.021f,.055f,.022f),vec3(.078f,.132f,.047f),meadow); float arid=smoothstep(.43f,.71f,climate+.18f*(relief.x-.5f)+.09f*(field-.5f)); col=mix(col,mix(vec3(.147f,.104f,.057f),vec3(.33f,.222f,.122f),field),arid);
      col=mix(col,mix(vec3(.065f,.06f,.046f),vec3(.142f,.126f,.1f),ridge),high*(.29f+.39f*ridge)); sl=s0; }
    else { PrGround g=pr_ground(P,G,9.f*ng(P*(1.f/620.f)+4.4f).x+2.5f*ng(P*(1.f/240.f)+8.1f).x,highland,pk); sl=g.slope*.62f; { float zone=clamp(.5f+1.5f*(ng(P*(1.f/2600.f)+6.7f).x-.5f),0.f,1.f), dry=clamp(cl_dry(vec3(zone,climate,relief.x),abs(G.z),.2f)+.16f*(bands(P/7.3f+23.1f,pk/7.3f,4).x-.5f),0.f,1.f); vec3 kinds=cl_kinds(dry,cl_sand(bands(P/390.f+17.3f,pk/390.f,3).x,relief.x,bands(P/17.f+31.7f,pk/17.f,3).x),.2f); col=pr_colour(g,dry,kinds,climate,relief.x,field,abs(G.z),0.f); } if(mode==2) col=vec3(.3f*g.height); if(mode==3) col=vec3(.2f); }
    vec3 N=normalize(G-sl), sun=normalize(vec3(-.55f,.72f,-.42f)); float dif=max(dot(N,sun),0.f);
    vec3 L=col*(vec3(1.f,.95f,.86f)*3.1f*dif+vec3(.35f,.45f,.62f)*.55f*(.5f+.5f*dot(N,G)))*1.5f; L=1.f-exp(-L*1.6f);
    for(int k=0;k<3;++k) px[(y*n+x)*3+k]=(unsigned char)(255.f*pow(clamp(L[k],0.f,1.f),1.f/2.2f)); } };
  std::vector<std::thread> T; int nt=8; for(int t=0;t<nt;++t) T.emplace_back([&,t]{ for(int y=t;y<n;y+=nt) row(y); }); for(auto&t:T) t.join();
  FILE*f=fopen(v[1],"wb"); fprintf(f,"P6\n%d %d\n255\n",n,n); fwrite(px.data(),1,px.size(),f); fclose(f); }
