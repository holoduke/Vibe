// PEOPLE: how a skinned character's surface is coloured (cube.frag, the skinned branch of
// cube_main_surfaces.glsl). docs/ARCHITECTURE.md "People who look like people".
//
// The character files (tools/character/make_people.py) carry a REGION in the whole part of each
// vertex's u: u = region * 4 + u_atlas. Skin, the garments to be tinted, hair and the iris are
// stored normalised in the atlas (a linear 0.5 is the tile's mean); their colour is the person's,
// from the LOOK BLOCK: six rows of the bone palette after the 62 bones of the character's region
// (player_body.cpp people_look), found through vTexParams.z = the character's first palette row.
//   L0 skin tone (linear albedo), a: 1 = the older skin's texture, 2 = a woman's
//   L1 hair colour,               a: scalp hair (0 shaved .. 1 a full head)
//   L2 the unit's shade (camouflage, vest, helmet; 1 = as painted), a: beard
//   L3 top garment colour,        a: moustache
//   L4 bottom garment colour,     a: stubble
//   L5 iris colour,               a: shoes (0 black .. 1 brown)
// What it writes besides the colour: the G-buffer material (4 skin, 9 hair, 10 an eye, 11 cloth,
// 1 the rest - the deferred pass lights these their own way) and the roughness (or, for hair and
// the eye, what people_gbuf.glsl says).

// PEOPLE_LIVING (people.frag): the cast alone, whole and alive - no wounds, soot, race gear, older bodies. PEOPLE_FAR (people_far.frag): and small
// on the screen - the same regions, dyes, bands and badges; what is finer than a pixel there left out.

layout(set = 0, binding = 33, std430) readonly buffer PeopleLook { vec4 people_rows[]; };

const int   kPeopleLookRow = 62 * 3;           // (player_body.cpp kLookRow)
const vec2  kAtlas = vec2(4096.0, 5120.0);     // (make_people.py ATLAS x ATLAS_H)
// atlas tiles (make_people.py LAYOUT), in texture space: origin (u, v of the tile's bottom row
// in the image the game samples - v is flipped there) and size
const vec2  kSkinYoung = vec2(0.0, 2048.0) / kAtlas, kSkinOld = vec2(1024.0, 2048.0) / kAtlas, kMaskT = vec2(2048.0, 3584.0) / kAtlas,
            kSkinFemale = vec2(0.0, 4096.0) / kAtlas;
const vec2  kSkinSize = vec2(1024.0) / kAtlas, kMaskSize = vec2(512.0) / kAtlas;

// THE PEOPLE'S OWN TEXTURES (2026-12-07; make_people.py sections 4b and "THE NORMAL ATLAS"; slots: vk_engine.h kTexPeople):
//   u_albedo[53] the faces (people_face.jpg): the head's island of the skin pictures at their full resolution, a
//                column (1024 x 2048) each for the young, the older and the women's skin; the fourth column the
//                teeth, the tongue and the eyelashes (region 10)
//   u_normal[53] the faces' relief (rg, tangent space of the skin's uv, +y up the picture), roughness (b) - the cavity is
//                folded into the colour; the lashes' tile of the colour holds their coverage
//   u_normal[54] the atlas' normal maps, uv for uv with the colour atlas at half its size (garments' own, skin)
const int   kPeopleFaceSlot = 53, kPeopleNormalSlot = 54;
const vec4  kFaceRect = vec4(0.625, 0.125, 0.375, 0.75);     // the head's island in the skin's own uv (v up): u0, v0, du, dv (make_people.py FACE_RECT)
const vec2  kFaceTex = vec2(4096.0, 2048.0);                 // (make_people.py FW, FH; FACEX: teeth (3072, 1024, 1024), tongue (3072, 512, 512), lashes (3584, 512, 512))

int   g_people_mat = 0;        // 0 = not a person's pixel (or the plain material)
float g_people_rough = -1.0;
vec3  g_people_T = vec3(0.0, -1.0, 0.0);   // hair (9): the strand's direction, world (root to tip)
float g_people_aux = 1.0;                  // the eye (10), the mouth's inside (17): its occlusion
float g_people_spec = 0.5;                 // skin (4): its specular x cavity (people_gbuf.glsl people_skin_pack)

#include "people_gbuf.glsl"
#include "people_shoes.glsl"
#include "corner_hash.glsl"

float people_hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

// The image is stored bottom row first: a tile at atlas (x, y) is at v = 1 - (y + s) / 5120 .. 1 - y / 5120.
vec2 people_tile_uv(vec2 uv, vec2 from, vec2 from_size, vec2 to, vec2 to_size) {
    vec2 a = vec2(uv.x, 1.0 - uv.y);                         // back to the atlas' own rows
    vec2 t = (a - from) / from_size;
    vec2 b = to + t * to_size;
    return vec2(b.x, 1.0 - b.y);
}

vec3 people_surface_base(sampler2D atlas, vec2 vuv, int base, inout vec3 N, vec3 p);
// (2026-12-14, agent "belt") A skinned person's REST position (cube_skin.vert vShellBase), set by the caller before people_surface.
// Belts and reflective bands are laid on THIS, not on the posed p: on the posed p a band stayed at a fixed height in the
// model while the body moved under it (a crouch or a seat put the web belt across the chest; a stride slid it up and down).
// RULE: anything drawn by height on a person's clothes uses g_people_rest; wounds, which are placed where a hit was, keep p.
vec3 g_people_rest = vec3(0.0);

#ifndef PEOPLE_LIVING      // (wounds, a stump, a race driver: who has those is drawn by the whole shader)
// The two rows per hit are the posed centre and age, then the direction
// towards the entry and the impact scale (player_body.cpp, avatar_wound).
// Work in model metres. Keep pore and fibre detail on the rest surface.
const int kPeopleWoundRow = 64 * 3;
// WHERE A LIMB CAME OFF (people/gore.cpp gore_stumps): A the joint and its age, `axis` out of the flesh, R the limb's radius.
// The mesh there is a short stub drawn together over its end; what the end looks like is made here: bone with its marrow, bundles
// of torn muscle, a rim of fat, and the cloth or skin below soaked. Nothing finer than a pixel is drawn.
vec3 people_stump(vec3 col, vec4 A, vec3 axis, float R, vec3 p, inout vec3 N, float pixel) {
    vec3 v = p - A.xyz;
    float along = dot(v, axis);
    vec3 radial = v - axis*along;
    float r = length(radial);
    if (r > 2.2*R || along < -0.17 || along > 0.06) return col;
    vec3 ux = normalize(cross(axis, abs(axis.y) < 0.8 ? vec3(0,1,0) : vec3(1,0,0))), uy = cross(axis, ux);
    vec2 q = vec2(dot(radial, ux), dot(radial, uy));
    vec3 q3 = vec3(q, along);
    float dry = smoothstep(30.0, 170.0, A.w);
    float fine = (2.0*ap_noise(q3*vec3(520,520,210))-1.0)*(1.0-smoothstep(0.0008,0.003,pixel));
    float lump = (2.0*ap_noise(q3*105.0+7.0)-1.0)*(1.0-smoothstep(0.004,0.014,pixel));
    float rag  = 2.0*ap_noise(q3*38.0+3.0)-1.0;
    // the skin's or the cloth's torn edge
    float edge = 0.008 + 0.012*rag + 0.005*lump;
    float aa = clamp(0.8*pixel, 0.0004, 0.01);
    float raw = smoothstep(edge-aa, edge+aa, along);
    // soaked below it, running out in tongues
    float reach = 0.045 + 0.075*smoothstep(0.0,14.0,A.w)*(0.6+0.4*rag);
    float soak = smoothstep(-reach, -0.25*reach, along + 0.02*lump);
    vec3 blood = mix(vec3(0.150,0.006,0.005), vec3(0.048,0.011,0.006), dry);
    col = mix(col, blood*(0.8+0.3*lump+0.2*fine), 0.93*soak);
    g_people_rough = mix(g_people_rough, mix(0.27,0.7,dry), soak);
    if (raw <= 0.0) return col;

    float rr = r/R*(1.0+0.10*lump);
    // muscle: bundles with dark seams between them
    vec2 cell = q/(0.24*R) + 0.35*vec2(rag, lump);
    vec2 g = floor(cell), f = cell-g;
    float d1 = 9.0, d2 = 9.0;
    for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
        vec2 c = vec2(i,j), h = fract(sin(vec2(dot(g+c,vec2(127.1,311.7)),dot(g+c,vec2(269.5,183.3))))*43758.5453);
        float d = length(c+0.2+0.6*h-f);
        if (d < d1) { d2 = d1; d1 = d; } else d2 = min(d2, d);
    }
    float bundles = 1.0-smoothstep(0.05*R, 0.22*R, pixel);
    // (soft: with a sharp dark line between them the bundles read as cracked brick)
    float seam = (1.0-smoothstep(0.0,0.42,d2-d1+0.10*lump))*bundles;
    float wetp = smoothstep(-0.25,0.55,rag+0.5*lump);
    vec3 flesh = vec3(0.225,0.024,0.019)*(1.0+0.34*lump+0.42*fine)*(0.72+0.5*(1.0-d1));
    flesh = mix(flesh, vec3(0.30,0.105,0.075)*(1.0+0.4*fine), 0.30*seam*(1.0-wetp));      // (the pale skin round a bundle)
    flesh = mix(flesh, blood*0.8, 0.62*wetp + 0.25*seam*wetp);                             // (and blood standing in the hollows)
    // fat under the skin, bloodied
    float fat = smoothstep(0.80,0.90,rr+0.06*rag)*(1.0-smoothstep(1.02,1.12,rr));
    flesh = mix(flesh, vec3(0.46,0.25,0.11)*(1.0+0.35*lump), 0.55*fat);
    // bone: one in a thigh or an upper arm, two below the knee and the elbow
    bool two = R < 0.0585;
    float b0 = length(q-(two ? vec2(0.24*R,0.05*R) : vec2(0.05*R,-0.04*R)))/(two ? 0.21*R : 0.23*R);
    if (two) b0 = min(b0, length(q-vec2(-0.40*R,-0.12*R))/(0.14*R));
    b0 += 0.12*lump+0.10*fine;
    float baa = clamp(pixel/(0.2*R), 0.05, 1.0);
    float bone = 1.0-smoothstep(1.0-baa, 1.0+baa, b0);
    float marrow = 1.0-smoothstep(0.55-baa, 0.55+baa, b0);
    vec3 bc = mix(vec3(0.60,0.49,0.36), vec3(0.19,0.022,0.016), marrow)*(1.0+0.2*fine);
    bc = mix(bc, blood*2.0, 0.35+0.3*smoothstep(-0.2,0.5,rag));
    float gap = smoothstep(1.0,1.12,b0)*(1.0-smoothstep(1.12,1.5,b0));
    flesh *= 1.0-0.65*gap;
    vec3 face = mix(flesh, bc, bone);
    face *= mix(1.0, 0.52, dry);
    col = mix(col, face, raw);
    g_people_rough = mix(g_people_rough, mix(bone>0.5 ? 0.40 : 0.22, 0.72, dry), raw);
    g_people_spec = mix(g_people_spec, 0.62, raw*(1.0-dry));
    if (raw > 0.5) g_people_mat = kPeoplePlain;
    // a face that looks out along the limb, broken into lumps
    vec3 bump = axis + (0.55*bundles*(d1-0.35)*(ux*(f.x-0.5)+uy*(f.y-0.5))*2.0) + 0.35*lump*ux - 0.35*rag*uy + 0.5*radial/R;
    N = normalize(mix(N, normalize(mat3(pc.model)*bump), 0.85*raw));
    return col;
}

// A SKULL BLOWN OPEN (game/gore.h Head::Open): C the middle of the ball that is gone, to_head from there to the head's middle, R the
// ball's radius. No mesh is cut: where the eye's ray enters the head inside that ball it goes on to the ball's far side. If that lies in
// the head, the inside shows there; if not, there is nothing any more and what stands behind is seen.
vec3 people_skull(vec3 col, vec3 C, float age, vec3 to_head, float R, vec3 p, inout vec3 N, float pixel) {
    vec3 v = p - C;
    float r = length(v);
    if (r > R + 0.075 || dot(p-C-to_head, p-C-to_head) > 0.045) return col;
    float keep = 1.0-smoothstep(0.004,0.014,pixel);
    float jag  = 2.0*ap_noise(p*46.0+11.0)-1.0, jag2 = (2.0*ap_noise(p*150.0+3.0)-1.0)*keep;
    float dry = smoothstep(30.0,170.0,age);
    vec3 blood = mix(vec3(0.150,0.006,0.005),vec3(0.048,0.011,0.006),dry);
    float edge = R + 0.010*jag + 0.004*jag2;
    if (r > edge) {
        // the torn rim, and what ran and sprayed over the hair and the face around it
        float d = r-edge;
        float film = 1.0-smoothstep(0.004,0.030+0.030*max(jag,0.0)+0.012*smoothstep(0.0,10.0,age),d+0.008*jag2);
        float fleck = smoothstep(0.62,0.80,ap_noise(p*310.0))*(1.0-smoothstep(0.02,0.075,d))*keep;
        float wet = max(0.92*film,0.85*fleck);
        col = mix(col,blood*(0.85+0.35*jag2),wet);
        g_people_rough = mix(g_people_rough,mix(0.25,0.7,dry),wet);
        if (film > 0.6) g_people_mat = kPeoplePlain;
        float lip = 1.0-smoothstep(0.0,0.005+0.5*pixel,d);
        col = mix(col,vec3(0.27,0.045,0.032)*(1.0+0.4*jag2),0.8*lip);
        return col;
    }
    vec3 look = transpose(mat3(pc.model))*(vWorldPos-scene.camera_pos.xyz);
    look *= inversesqrt(max(dot(look,look),1e-12));
    float hb = dot(v,look);
    float t = -hb+sqrt(max(hb*hb-(r*r-edge*edge),0.0));
    vec3 e = v+look*t;                       // (on the ball's far side)
    vec3 h = e-to_head;
    float s = length(h)/0.098;
    if (s > 1.0) discard;
    vec3 q = p+look*t;
    float f1 = 2.0*ap_noise(q*85.0)-1.0, f2 = (2.0*ap_noise(q*230.0+9.0)-1.0)*keep, f3 = (2.0*ap_noise(q*620.0+2.0)-1.0)*(1.0-smoothstep(0.0008,0.003,pixel));
    // the brain's folds: winding ridges with blood standing between them
    float fold = 1.0-abs(2.0*ap_noise(q*135.0+0.55*vec3(f1,-f1,f1))-1.0);
    float groove = smoothstep(0.62,0.95,fold);
    vec3 inner = mix(vec3(0.36,0.150,0.125),blood*0.75,clamp(0.40+0.45*f1+0.55*groove,0.0,1.0))*(1.0+0.22*f2+0.2*f3);
    // the skull's edge, a pale broken ring; the scalp over it
    float ss = s+0.035*f1+0.018*f2;
    float aa = clamp(pixel/0.05,0.01,0.12);
    float bone = smoothstep(0.80-aa,0.80+aa,ss)*(1.0-smoothstep(0.895-aa,0.895+aa,ss));
    vec3 bc = mix(vec3(0.62,0.52,0.40),blood*1.6,clamp(0.30+0.5*f1,0.0,0.85))*(1.0+0.18*f3);
    vec3 scalp = mix(vec3(0.24,0.030,0.024),vec3(0.42,0.20,0.10),0.35*smoothstep(0.1,0.7,f2));
    col = mix(inner,scalp,smoothstep(0.895-aa,0.895+aa,ss));
    col = mix(col,bc,bone);
    col *= mix(1.0,0.55,smoothstep(0.03,0.13,t))*(1.0-0.42*dry);       // (deeper is darker)
    N = normalize(mat3(pc.model)*(-e/edge + 0.35*f1*vec3(0.6,0.2,-0.7) + 0.5*(fold-0.5)*vec3(-0.3,0.7,0.5) + 0.3*f2));
    g_people_rough = mix(bone > 0.5 ? 0.42 : 0.21,0.72,dry);
    g_people_spec = 0.62*(1.0-dry);
    g_people_mat = kPeoplePlain;
    return col;
}

// BLOOD THAT RUNS (2026-12-22): from a wound down over skin or cloth, three threads of their own length, the first seconds fast. `v` from
// the wound, `down` the way it runs (player_body.cpp), `n` the surface's normal, both in the body's space. Returns how much of it is here.
float people_runs(vec3 v, vec3 down, vec3 n, float core, float age, float seed, bool cloth, float pixel) {
    vec3 t = down-n*dot(down,n);
    float tl = length(t);
    if (tl < 0.25) return 0.0;
    t /= tl;
    float s = dot(v,t), lat = dot(v,cross(n,t));
    if (s < -0.01 || s > 0.42 || abs(lat) > 0.05) return 0.0;
    float grow = (1.0-exp(-age*(cloth ? 0.32 : 0.46)))*tl;
    float got = 0.0;
    for (int i=0;i<3;++i) {
        vec3 h = fract(sin(vec3(seed+float(i)*17.3)*vec3(12.9898,78.233,37.719))*43758.5453);
        float L = (0.07+(i==0 ? 0.30 : 0.19)*h.x)*grow*(cloth ? 0.95 : 1.0);
        float mid = (h.y-0.5)*1.7*core + 0.007*sin(s*(24.0+30.0*h.z)+h.x*6.28)*smoothstep(0.0,0.08,s) + 0.004*(2.0*ap_noise(vec3(s*70.0,h.x*9.0,h.y*9.0))-1.0);
        float w = (cloth ? 0.0085 : 0.0034)*(0.75+0.7*h.z)*(1.0-0.45*smoothstep(0.0,L,s));
        w += (cloth ? 0.0012 : 0.0016)*smoothstep(0.018,0.002,abs(s-L+0.006));          // (the drop at its end)
        float aa = max(0.6*pixel,cloth ? 0.0024 : 0.0006);
        got = max(got,(1.0-smoothstep(w-aa,w+aa,abs(lat-mid)))*(1.0-smoothstep(L-0.004,L+0.002,s))*min(1.0,w/max(0.5*pixel,1e-5)));
    }
    return got;
}

// THE RIB CAGE under a torn chest: `r` a place in the rest pose. x: how much rib is there (0 between two), y: the rib's rounded height,
// z: which way its side looks (-1 .. 1, along the body's up). Twelve pairs, 27 mm apart, falling towards the front.
vec3 people_rib(vec3 r, float pixel) {
    float u = (r.y+0.30*abs(r.x)+0.22*r.z)/0.027 + 0.34*(2.0*ap_noise(r*vec3(26,11,26))-1.0);
    float f = fract(u)-0.5;
    float aa = clamp(pixel/0.027,0.02,0.4);
    float on = 1.0-smoothstep(0.20-aa,0.20+aa,abs(f));
    return vec3(on, sqrt(max(1.0-f*f/0.0441,0.0)), clamp(f/0.21,-1.0,1.0));
}

vec3 people_wounds(vec3 col, vec3 p, int base, inout vec3 N, float pixel) {
    // (from a step along the surface in the body's space to one in the rest pose)
    vec3 px = dFdx(p), py = dFdy(p), rx = dFdx(g_people_rest), ry = dFdy(g_people_rest);
    float gxx = dot(px,px), gxy = dot(px,py), gyy = dot(py,py), gdet = gxx*gyy-gxy*gxy;
    gdet = 1.0/max(gdet,1e-22);
    bool trunk = abs(g_people_rest.x) < 0.19;
    float chest = trunk ? smoothstep(1.12,1.16,g_people_rest.y)*(1.0-smoothstep(1.41,1.45,g_people_rest.y)) : 0.0;
    float belly = trunk ? smoothstep(0.90,0.93,g_people_rest.y)*(1.0-smoothstep(1.11,1.14,g_people_rest.y)) : 0.0;
    vec3 bodyup = px*((rx.y*gyy-ry.y*gxy)*gdet)+py*((ry.y*gxx-rx.y*gxy)*gdet);      // (the rest pose's up, along the surface)
    bodyup *= inversesqrt(max(dot(bodyup,bodyup),1e-10));
    vec3 facet = cross(px,py);                                    // (the mesh's own normal, towards the eye: the skin's fine relief would break up what runs over it)
    facet *= inversesqrt(max(dot(facet,facet),1e-24));
    if (dot(facet,transpose(mat3(pc.model))*N) < 0.0) facet = -facet;
    // Extra channels on a fallen body follow the last hair/cloth bone.
    int count = vTexParams.w < -0.1 ? 9 : 3;
    for (int i = 0; i < count; ++i) {
        int row = base + (i < 3 ? kPeopleWoundRow + 2*i : 152*3 + 2*(i-3));
        vec4 A = people_rows[row];
        if (A.w < 0.0) continue;
        vec4 B = people_rows[row + 1];
        // (over the age, in steps of 1024 s: the way its blood runs, 5 + 5 bits of an octahedral direction)
        float code = floor(A.w/1024.0);
        A.w -= 1024.0*code;
        vec2 oct = vec2(mod(code,32.0),floor(code/32.0))/31.0*2.0-1.0;
        vec3 down = vec3(oct,1.0-abs(oct.x)-abs(oct.y));
        if (down.z < 0.0) down.xy = (1.0-abs(down.yx))*vec2(down.x < 0.0 ? -1.0 : 1.0,down.y < 0.0 ? -1.0 : 1.0);
        down = normalize(down);
        vec3 axis = B.xyz * inversesqrt(max(dot(B.xyz,B.xyz),1e-8));
        if (B.w >= 20.0) {
            float R = (B.w-20.0)*0.1;
            vec3 from = p-A.xyz;
            vec3 n = facet;
            // (threads down the face from the rim: measured from the rim's lowest place)
            if (length(from) > R && length(from-B.xyz) < 0.19) {
                float run = people_runs(from-normalize(B.xyz+0.4*R*down)*R*0.9,down,n,0.030,A.w,float(i)+3.0,false,pixel);
                col = mix(col,vec3(0.120,0.005,0.004),0.88*run);
                g_people_rough = mix(g_people_rough,0.24,run);
            }
            col = people_skull(col,A.xyz,A.w,B.xyz,R,p,N,pixel);
            continue;
        }
        if (B.w >= 10.0) { col = people_stump(col, A, axis, (B.w-10.0)*0.1, p, N, pixel); continue; }
        vec3 v = p - A.xyz;
        float along = dot(v,axis);
        vec3 radial = v - axis*along;
        float r2 = dot(radial,radial);
        if (abs(along) >= 0.24 || r2 >= 0.18) continue;
        if (A.w > 0.25 && (g_people_mat == 4 || g_people_mat == 11)) {
            bool on_cloth = g_people_mat == 11;
            vec3 n = facet;
            float heavy = B.w > 4.0 ? 1.0 : smoothstep(0.8,1.8,B.w);
            float run = people_runs(radial,down,n,B.w > 4.0 ? 0.016 : 0.008,A.w*(0.35+0.65*heavy),floor(B.w*20.0)+float(i)*5.0+(along > 0.0 ? 0.0 : 40.0),on_cloth,pixel);
            float old = smoothstep(24.0,145.0,A.w);
            vec3 ink = mix(vec3(0.135,0.005,0.005),vec3(0.048,0.011,0.006),old);
            col = mix(col,on_cloth ? mix(ink,col*vec3(0.55,0.16,0.14),0.30) : ink,run*(on_cloth ? 0.85 : 0.92));
            g_people_rough = mix(g_people_rough,mix(on_cloth ? 0.45 : 0.24,0.7,old),run);
        }
        if (abs(along) >= 0.21 || r2 >= 0.0196) continue;

        // A torn channel is only written for hits after death.
        float tear = clamp(B.w-4.0,0.0,5.0);
        bool cloth = g_people_mat == 11;
        bool skin = g_people_mat == 4;
        float size = clamp(0.65 + 0.30*B.w,0.88,1.78);
        float exitSide = 1.0-smoothstep(-0.035,0.035,along);
        float depth = tear > 0.0 ? 0.21 : mix(0.21,0.145,smoothstep(1.7,2.2,B.w));
        float coverage = 1.0-smoothstep(depth-0.045,depth,abs(along));
        float core = size*mix(0.005,0.0085,exitSide);
        if (tear > 0.0) core = (0.008 + 0.008*tear)*mix(1.0,1.35,exitSide);
        float spread = smoothstep(0.0,cloth ? 25.0 : 7.0,A.w);
        float stain = core + size*(cloth ? 0.019+0.044*spread : 0.010+0.006*spread);
        float r = sqrt(r2);
        float aa = clamp(0.55*pixel,0.0003,0.008);
        if (coverage <= 0.0 || r > 1.5*stain + aa) continue;

        // Two scales of continuous detail. Filter them out as the pixel
        // footprint grows so a turn of the head cannot sparkle at distance.
        vec3 q = g_people_rest;
        vec3 skew = q + 0.53*q.yzx - 0.31*q.zxy;
        float fine = (2.0*ap_noise(skew*616.0)-1.0)*(1.0-smoothstep(0.0007,0.0025,pixel));
        float shape = (2.0*ap_noise(q*122.0+0.26*fine)-1.0)*(1.0-smoothstep(0.003,0.010,pixel));
        float edge = r*(1.0 + 0.21*shape + 0.24*fine);
        float ragged = tear > 0.0 ? 2.0*ap_noise(q*58.0 + 0.19*shape)-1.0 : 0.0;
        if (tear > 0.0) {
            // Use the same irregular boundary for the opening, its exposed
            // rim and loose fibres. Retain a dark core at subpixel sizes.
            edge *= 1.0 + 0.24*ragged;
            if (edge < 0.74*core-aa && coverage > 0.42) {
                // A HOLE, not a mark: from here the eye looks down the bullet's channel. Where its ray meets the channel's
                // wall there is flesh, darker the deeper; where it leaves by the far side there is what stands behind (the
                // length of B.xyz: half the way through; a living person's is 1 m - never through).
                float rc = 0.80*core, T = length(B.xyz);
                vec3 look = transpose(mat3(pc.model))*(vWorldPos-scene.camera_pos.xyz);
                look *= inversesqrt(max(dot(look,look),1e-12));
                float la = dot(look,axis);
                vec3 lr = look - axis*la;
                float a2 = max(dot(lr,lr),1e-6), hb = dot(radial,lr);
                float t = (-hb+sqrt(max(hb*hb-a2*(r2-rc*rc),0.0)))/a2;
                float al = along + t*la;
                if (T < 0.9 && al*sign(la) > T) {
                    // (torn flesh hangs in it: only the middle is open)
                    float far = max((T*sign(la)-along)/(abs(la) > 1e-3 ? la : 1e-3),0.0);
                    if (length(radial+lr*far) < rc*(0.40+0.05*tear+0.22*ragged)) discard;
                    t = min(t,far); al = along+t*la;
                }
                vec3 wall = radial + lr*t;
                vec3 wq = wall*120.0 + axis*al*95.0;
                float fib = 2.0*ap_noise(wq)-1.0, strand = 2.0*ap_noise(wq*3.1+5.0)-1.0;
                float lit = exp(-t*la*la*26.0)*exp(-t*9.0);
                float old = smoothstep(24.0,145.0,A.w);
                vec3 meat = mix(vec3(0.24,0.020,0.016),vec3(0.40,0.19,0.09),0.35*smoothstep(0.35,0.8,fib)*lit);
                vec3 face = -wall/rc + 0.45*fib*axis + 0.3*strand*cross(axis,wall/rc);
                vec3 gone = mix(vec3(0.155,0.006,0.005),vec3(0.050,0.011,0.006),old);
                if (belly > 0.0) {
                    // (the gut: wet coils that fill the channel's wall)
                    float coil = abs(2.0*ap_noise(wq*0.62+0.3*fib)-1.0), round_ = smoothstep(0.0,0.42,coil);
                    vec3 gut = mix(gone*0.6,vec3(0.42,0.17,0.135),round_)*(1.0+0.15*strand);
                    col = mix(col,mix(gut,gone,0.35*smoothstep(0.0,0.6,fib))*(0.08+0.92*lit)*(1.0-0.45*old),0.85*belly);
                    face += (coil-0.3)*0.8*axis;
                }
                float mark = 0.0;
                vec3 bone = vec3(0.62,0.53,0.40)*(1.0+0.16*strand);
                if (chest > 0.0) {
                    // (a rib that crosses the opening a little under the skin, shot through: its broken ends stand in from both sides)
                    float under = 0.010/max(abs(la),0.25);
                    if (t > under) {
                        vec3 o = look*under;
                        float a = dot(o,px), b = dot(o,py);
                        vec3 rib = people_rib(g_people_rest+rx*((a*gyy-b*gxy)*gdet)+ry*((b*gxx-a*gxy)*gdet),pixel);
                        float gap = length(radial+lr*under)/rc + 0.30*fib;
                        mark = chest*rib.x*smoothstep(0.42,0.52,gap);
                        face = mix(face,axis*sign(along)*rib.y+bodyup*rib.z,mark);
                        lit = mix(lit,0.85,mark);
                        bone = mix(bone,vec3(0.24,0.030,0.022),1.0-smoothstep(0.50,0.64,gap));      // (the marrow at the break)
                    }
                } else if (!trunk || g_people_rest.y < 0.86) {
                    // (a limb's bone, broken: the two ends in the channel's wall, up and down the limb)
                    float end = abs(dot(wall/rc,bodyup)), dd = length(vec2(al/0.0125,sqrt(max(1.0-end*end,0.0))*rc/0.0125))+0.22*fib;
                    mark = 1.0-smoothstep(0.92,1.08,dd);
                    bone = mix(bone,vec3(0.24,0.030,0.022),1.0-smoothstep(0.42,0.56,dd));
                    lit = max(lit,0.45*mark);
                }
                bone = mix(bone,gone*1.8,clamp(0.28+0.45*fib,0.0,0.8));
                col = mix(col,bone*(0.10+0.90*lit)*(1.0-0.40*old),mark);
                N = normalize(mat3(pc.model)*face + 1e-5);
                g_people_rough = mix(mix(0.24,0.42,mark),0.7,old);
                g_people_spec = 0.6*lit*(1.0-old);
                g_people_mat = kPeoplePlain;
                continue;
            }
        }
        float centre = 1.0-smoothstep(0.47*core-aa,core+aa,edge);
        float lip = 1.0-smoothstep(0.0,0.37*core+aa,abs(edge-core));
        float wick = r + stain*(0.24*shape + (cloth ? 0.24 : 0.13)*fine);
        float halo = 1.0-smoothstep(0.35*stain,1.17*stain+aa,mix(r,wick,0.55));
        float film = 1.0-smoothstep(core-aa,0.92*stain+aa,wick);
        float flecks = smoothstep(0.54,0.83,fine)*(1.0-smoothstep(0.78*stain,1.43*stain,r));
        film = max(film,0.87*flecks);
        float dry = smoothstep(24.0,145.0,A.w);

        // A translucent margin keeps the underlying skin tone or cloth
        // weave. Only the fresh inner film has a smooth, wet reflection.
        vec3 pigment = mix(vec3(0.155,0.006,0.005),vec3(0.050,0.011,0.006),dry);
        col *= mix(vec3(1),vec3(0.81,0.46,0.42),coverage*halo);
        col = mix(col,pigment*(0.84+0.31*shape+0.19*fine),coverage*film*(cloth ? 0.69 : 0.86));
        col = mix(col,vec3(0.013,0.002,0.002)+pigment*(0.22+0.14*fine),coverage*centre);
        float wet = coverage*max(film*(cloth ? 0.52 : 0.90),lip)*(1.0-0.84*centre);
        g_people_rough = mix(g_people_rough,mix(0.26,0.67,dry),wet);
        if (skin) g_people_spec = mix(g_people_spec,0.68,wet*(1.0-dry));

        if (tear > 0.0) {
            float torn = coverage*(1.0-smoothstep(core,1.36*core+aa,edge));
            float inner = smoothstep(0.68*core-aa,1.03*core+aa,edge);
            vec3 layer = mix(vec3(0.012,0.001,0.002),vec3(0.30,0.033,0.024),inner);
            layer *= (0.82 + 0.32*shape + 0.27*fine)*(1.0-0.58*dry);
            col = mix(col,layer,torn);
            g_people_rough = mix(g_people_rough,mix(0.31,0.7,dry),torn);
            if (torn>0.5) g_people_mat = kPeoplePlain;
            // A RIFLE'S WOUND IN THE CHEST takes the skin off round the hole: ribs, and the torn muscle between them
            float bare = chest*smoothstep(1.6,2.2,tear);
            if (bare > 0.0) {
                float wide = core*mix(1.75,2.15,exitSide)*mix(0.6,1.0,bare);
                float open = coverage*(1.0-smoothstep(wide-aa-0.0008,wide+aa+0.0008,edge*(1.0+0.16*ragged)));
                if (open > 0.0) {
                    vec3 rib = people_rib(q,pixel);
                    // (shreds of muscle still lie over them, more towards the skin that is left)
                    float shred = ap_noise(q*vec3(64,104,64)+4.0)+0.55*clamp((edge-core)/max(wide-core,1e-4),0.0,1.0);
                    float torn_rib = rib.x*smoothstep(0.86*core,1.02*core,edge)*(1.0-smoothstep(0.66,0.80,shred));
                    float old = smoothstep(24.0,145.0,A.w);
                    float grain = 2.0*ap_noise(q*vec3(90,420,90))-1.0;
                    vec3 muscle = vec3(0.225,0.022,0.018)*(1.0+0.35*grain+0.3*fine);
                    vec3 bone = mix(vec3(0.47,0.34,0.235),vec3(0.21,0.022,0.016),clamp(0.40+0.42*shape+0.35*grain+0.30*(1.0-rib.y),0.08,0.92))*(1.0+0.12*fine);
                    vec3 bared = mix(muscle,bone,torn_rib);
                    bared *= mix(0.55,1.0,torn_rib+(1.0-torn_rib)*smoothstep(0.0,1.0,abs(rib.z)*0.6+0.2))*(1.0-0.45*old);
                    // (the fat at the skin's torn edge)
                    float rim = smoothstep(wide-0.0045,wide-0.0015,edge*(1.0+0.16*ragged));
                    bared = mix(bared,mix(vec3(0.44,0.24,0.11),pigment,0.45+0.3*shape),0.8*rim);
                    col = mix(col,bared,open);
                    vec3 out_ = axis*sign(along);
                    vec3 bn = normalize(mat3(pc.model)*(out_*(0.35+0.65*rib.y)+bodyup*rib.z*0.9*torn_rib+0.25*grain*bodyup*(1.0-torn_rib)));
                    N = normalize(mix(N,bn,0.75*open*(1.0-smoothstep(0.004,0.012,pixel))));
                    g_people_rough = mix(g_people_rough,mix(mix(0.23,0.40,torn_rib),0.7,old),open);
                    g_people_spec = mix(g_people_spec,0.6,open*(1.0-old));
                    if (open > 0.5) g_people_mat = kPeoplePlain;
                }
            }
        }

        // Bend the mapped normal towards the centre and back out over
        // the raised rim. Project onto the real surface at grazing angles.
        if (skin || cloth) {
            vec3 outward = mat3(pc.model)*radial/max(r,0.0001);
            vec3 tangent = outward - N*dot(outward,N);
            float slope = 0.58*centre*(1.0-centre)*4.0 - 0.22*lip;
            float detail = 1.0-smoothstep(core,2.5*core,pixel);
            N = normalize(N-tangent*(coverage*detail*slope));
        }
    }
    return col;
}

// A PARAMEDIC'S REFLECTIVE BANDS (2026-12-01; player_body.cpp people_look, Dress::Medic: L3.a = -1): two
// bands of silver-grey tape round the jacket (chest and waist height, arms included) and two round the
// trousers' legs above the boots - at heights in the body's own space (p: feet at 0), so they stay level
// as the person walks.
vec3 people_medic_bands(vec3 col, vec2 vuv, int base, vec3 p) {
    int region = int(floor(vuv.x * 0.25));
    // (a quarry worker - Dress::Worker, L3.a = -2: the helmet, region 8, is a hard hat in L2's colour, smooth plastic)
    if (region == 8 && people_rows[base + kPeopleLookRow + 3].a < -1.5) {
        g_people_rough = 0.35; g_people_mat = 1;
        return people_rows[base + kPeopleLookRow + 2].rgb * mix(0.85, 1.0, clamp(dot(col, vec3(0.333)) * 2.0, 0.0, 1.0));
    }
    if ((region != 3 && region != 4) || people_rows[base + kPeopleLookRow + 3].a > -0.5) return col;
    float y = g_people_rest.y;
    float band = region == 3 ? max(step(abs(y - 1.20), 0.030), step(abs(y - 1.03), 0.030))
                             : max(step(abs(y - 0.33), 0.026), step(abs(y - 0.22), 0.026));
    if (band > 0.5) { g_people_rough = 0.32; g_people_mat = 1; return vec3(0.62, 0.63, 0.62); }     // (tape, not cloth: no sheen)
    return col;
}

// A RACE DRIVER'S CLOTHES (2026-12-30): whoever sits in an open race car has gloves on, a plain overall and a hood under the helmet, over
// whatever else he wears and for as long as he sits there (player_body.cpp "A RACE DRIVER"). The mesh stays his own: the colour and
// the finish change. The row: the left wrist at rest, w 1 = a race driver; the next: the way from elbow to wrist, w the head joint's height.
const int kPeopleRaceRow = 94 * 3;
vec3 people_race_wear(vec3 col, vec4 G, vec4 F, int region, vec3 paint, vec3 band, inout vec3 N, vec3 N0, vec3 p, float pixel) {
    int  part = region - 16;
    bool skin = region == 1 || part == 0 || part == 1;
    if (!skin && !(region >= 2 && region <= 4) && part != 2 && part != 3 && part != 10 && part != 12) return col;
    vec3  r = g_people_rest, l = vec3(-abs(r.x), r.yz) - G.xyz;
    float px = max(pixel, 0.0004), along = dot(l, F.xyz), fine = 1.0 - smoothstep(0.0006, 0.0025, px);
    float weave = 1.0 + 0.10 * fine * (2.0 * ap_noise(r * vec3(900.0, 620.0, 900.0)) - 1.0);
    const vec3 kDark = vec3(0.016, 0.022, 0.040);
    #define RW_IN(e) smoothstep(-px, px, e)
    if (skin && along > -0.062 && dot(l, l) < 0.0625) {
        // the glove: the back of the hand in the car's colour, palm and fingers' insides dark suede, a band at the wrist
        N = N0; g_people_mat = kPeoplePlain; g_people_rough = 0.80;
        // (which way this bit of skin faces at rest, where every palm looks down: the smooth normal turned back as the bones turned it)
        vec3  d1 = dFdx(p), d2 = dFdy(p), e1 = dFdx(r), e2 = dFdy(r), n1 = cross(d1, d2), n2 = cross(e1, e2);
        vec3  at_rest = e1 * dot(vObjectNormal, cross(d2, n1)) + e2 * dot(vObjectNormal, cross(n1, d1)) + n2 * dot(vObjectNormal, n1);
        float up = at_rest.y / max(length(at_rest), 1e-20);
        float back = smoothstep(-0.12, 0.02, up) * RW_IN(0.150 - along);
        vec3  g = mix(vec3(0.020), paint * 0.75, back);
        g = mix(g, kDark, RW_IN(0.0016 - abs(along - 0.092)) * back);          // (a seam before the fingers)
        g = mix(g, band * 0.85, RW_IN(0.011 - abs(along + 0.018)));
        g = mix(g, vec3(0.012), RW_IN(0.0025 - abs(along + 0.0595)));
        return g * weave;
    }
    g_people_mat = 11; g_people_rough = 0.86;
    if (skin) N = N0;
    if (skin && r.y > F.w - 0.16 && abs(r.x) < 0.13) return vec3(0.022) * weave;      // the hood
    // the overall: dark, the shoulders in the car's colour, a line of its second one between
    float shoulder = RW_IN(r.y - F.w + 0.33) , line = RW_IN(0.006 - abs(r.y - F.w + 0.336));
    return mix(mix(kDark, paint * 0.80, shoulder), band * 0.85, line) * weave;
    #undef RW_IN
}

#endif
// WHITE CLOTH (2027-01-01): 0.72 and more, as the wardrobe has it, is the white of fresh paper: in the sun the whole shirt burnt out to one
// flat white, no fold, no seam. Worn cotton gives back some 0.6; what is under 0.40 stays as it is.
void people_white_cloth(inout vec3 col) {
    float wl = dot(col, vec3(0.2126, 0.7152, 0.0722));
    if (g_people_mat == 11 && wl > 0.40) col *= (0.40 + 0.20 * (1.0 - exp(-(wl - 0.40) / 0.20))) / wl;
}
#ifndef PEOPLE_LIVING
vec3 people_surface(sampler2D atlas, vec2 vuv, int base, inout vec3 N, vec3 p, float pixel) {
    if (vTexParams.w < -0.47) discard; // Headgear included in an outfit mesh.
    // (drawn from both sides for the garments' insides alone: skin, hair cards, eyes and the older bodies from the front, as before)
    if (!gl_FrontFacing) {
        int side_part = int(floor(vuv.x / 4.0)) - 16;
        if (side_part != 2 && side_part != 3 && side_part != 10 && side_part != 12) discard;
    }
    // (a burst head, w -0.45: its mesh is pressed flat onto the neck, and the neck's end is a stump like a limb's - people_stump)
    vec3 N0 = N, col = people_medic_bands(people_surface_base(atlas, vuv, base, N, p), vuv, base, p);
    people_white_cloth(col);
    vec4 G = people_rows[base + kPeopleRaceRow];
    if (G.w > 0.5)
        col = people_race_wear(col, G, people_rows[base + kPeopleRaceRow + 1], int(floor(vuv.x * 0.25)), people_rows[base + kPeopleLookRow + 1].rgb, people_rows[base + kPeopleLookRow + 5].rgb, N, N0, p, pixel);
    col = people_wounds(col, p, base, N, pixel);
    // Cabin soot spreads across the rest pose so it follows skin, hair and cloth
    // through the fall. Keep the existing alpha cutouts, seams and surface relief.
    float burn = vTexParams.w < -0.42 ? 0.0 : clamp(4.0*(-vTexParams.w-0.125),0.0,1.0);
    if (burn > 0.0) {
        float patchiness = ap_noise(g_people_rest * 6.0);
        float grain = mix(ap_noise(g_people_rest * 76.0), 0.5, smoothstep(0.003, 0.013, pixel));
        float soot = smoothstep(0.0, 0.65, burn - 0.35 * patchiness);
        float ash = smoothstep(0.55, 0.88, 0.55 * grain + 0.45 * patchiness);
        vec3 carbon = mix(vec3(0.010, 0.008, 0.007), vec3(0.095, 0.086, 0.076), ash);
        carbon *= 0.65 + 0.7 * grain + 0.32 * dot(col, vec3(0.21, 0.72, 0.07));
        col = mix(col, carbon, soot);
        g_people_rough = mix(g_people_rough, 0.91, soot);
        if (soot > 0.5) g_people_mat = kPeoplePlain;
    }
    // Keep leather boots, belts and helmet parts inside the character
    // silhouette. They still use the plain material's roughness.
    if (g_people_mat == 1) g_people_mat = kPeoplePlain;
    return col;
}
#endif

// CLOSE UP (2026-12-01; after the reference game's character shaders, dev notes in
// cd-shaders/characters/REPORT.md): hair strands with a direction, the eye seen through its
// cornea, cloth with a weave and a sheen. These need the surface's texture directions: from the
// screen derivatives (worked out before any branch, so every pixel of a quad has them).
//   Tu, Tv: how far the point moves (m) per unit of u, of v;  gu, gv: how u, v change per metre.
void people_uv_frame(vec2 uv, vec3 N, out vec3 Tu, out vec3 Tv, out vec3 gu, out vec3 gv, out vec2 du1, out vec2 du2) {
    vec3 dp1 = dFdx(vWorldPos), dp2 = dFdy(vWorldPos);
    du1 = dFdx(uv); du2 = dFdy(uv);
    vec3 dp2p = cross(dp2, N), dp1p = cross(N, dp1);
    float D = dot(dp1, dp2p);
    float det = du1.x * du2.y - du2.x * du1.y;
    gu = abs(D) > 1e-24 ? (dp2p * du1.x + dp1p * du2.x) / D : vec3(0.0);
    gv = abs(D) > 1e-24 ? (dp2p * du1.y + dp1p * du2.y) / D : vec3(0.0);
    Tu = abs(det) > 1e-20 ? (dp1 * du2.y - dp2 * du1.y) / det : vec3(0.0);
    Tv = abs(det) > 1e-20 ? (dp2 * du1.x - dp1 * du2.x) / det : vec3(0.0);
}

// THE EYE (region 7; the reference's eye material: the iris is found by a search along the
// view ray in the iris' height map, the pupil scaled by the exposure). Here: the eyeball mesh
// is the wet cornea (its normal stays the G-buffer's: the highlight and the reflection of the
// world - the catch-light - are on it); the iris lies behind it, a dome kIrisDepth deep in the
// middle; the view ray is bent at the cornea (n 1.376) and followed down to the iris (three
// fixed-point steps), the texture read there. The pupil opens in the dark. The occlusion of the
// lids and corners grows away from the iris (the eyeball's visible part is an almond round it).
// The two eyes of the atlas tile (make_people.py "eyes", MakeHuman's eye texture): their iris
// centres and radius in texture space (v as the game samples it: 0 at the image's top).
const vec2  kEyeC0 = vec2(2710.0 / 4096.0, 1891.0 / 5120.0), kEyeC1 = vec2(2920.0 / 4096.0, 1688.0 / 5120.0);
const vec2  kIrisR = vec2(57.0 / 4096.0, 57.0 / 5120.0);
const float kPupilTex = 17.0 / 57.0;          // the pupil's radius in the texture, of the iris'
const float kIrisDepth = 0.0022;              // m: cornea surface to iris at the middle
// THE IRIS'S SIZE (2026-12-01). On the game's eyeballs the texture's iris (57 texels) filled
// nearly the whole opening of the lids (VIBE_OLD_EYES=1 shows it so too: the mesh and texture,
// not the shading) - about 60 % of the opening's width where a real one is about 40 % (11.7 mm in
// some 30 mm). The iris is drawn kIrisShow times its texture size: inside that the iris is read
// scaled up to fill it, outside the white is read stretched from the iris' edge to the white's
// own edge (kScleraTex iris radii), so the texture's white is all used and nothing is cut.
const float kIrisShow = 0.66;
const float kScleraTex = 2.5;
// texture radius (iris radii) read for a point shown at radius r (iris radii of the texture)
float people_iris_remap(float r) {
    if (r < kIrisShow) return r / kIrisShow;
    if (r < kScleraTex) return 1.0 + (r - kIrisShow) * (kScleraTex - 1.0) / (kScleraTex - kIrisShow);
    return r;
}
vec3 people_eye(sampler2D atlas, vec2 uv, vec3 N, vec3 gu, vec3 gv, vec2 du1, vec2 du2, vec3 L5) {
    vec2  c = length((uv - kEyeC0) / kIrisR) < length((uv - kEyeC1) / kIrisR) ? kEyeC0 : kEyeC1;
    if ((scene.lp_flags.x & 4096) != 0) {          // VIBE_OLD_EYES=1: as before (plain, roughness 0.06)
        vec4 t0 = texture(atlas, uv);
        g_people_rough = 0.06;
        return mix(t0.rgb, t0.r * 2.0 * L5.rgb, t0.a);
    }
    vec3  V = normalize(scene.camera_pos.xyz - vWorldPos);
    vec3  Nc = dot(N, V) < 0.0 ? -N : N;
    vec3  Rf = refract(-V, Nc, 1.0 / 1.376);
    // The iris is a flat disc across the eye's axis. The axis from this point's normal: on the
    // ball (radius about 2.05 shown iris radii), a point r shown iris radii from the middle has
    // its normal tilted out by asin(r / 2.05), toward where r grows (tout).
    vec2  d0 = (uv - c) / kIrisR;
    vec3  tout = d0.x * gu / max(dot(gu, gu), 1e-12) + d0.y * gv / max(dot(gv, gv), 1e-12);
    tout -= Nc * dot(tout, Nc);
    float sa = clamp(length(d0) / (2.05 * kIrisShow), 0.0, 0.9);
    vec3  ax = dot(tout, tout) > 1e-16 ? normalize(Nc - normalize(tout) * sa) : Nc;
    float cosr = max(-dot(Rf, ax), 0.25);
    // where the bent ray meets the disc, against where the straight line down the axis meets it
    // (a straight ray, no bending, reads the texture where it is: no shift), per metre of depth
    vec3  slide = Rf / cosr + ax;
    vec2  q = uv;
    for (int i = 0; i < 3; ++i) {
        vec2  d = (q - c) / (kIrisR * kIrisShow);       // (shown iris radii)
        vec3  o = slide * (kIrisDepth * max(1.0 - dot(d, d), 0.0));
        q = uv + vec2(dot(o, gu), dot(o, gv));
    }
    // shown radius -> the texture's radius; then the pupil: wide in the dark, narrow by day
    // (the texture's own pupil: kPupilTex of the iris)
    vec2  d = (q - c) / kIrisR;
    float r = length(d);
    float rt = people_iris_remap(r);
    float day = smoothstep(-0.05, 0.35, scene.sun_direction.y);
    float pup = mix(0.46, 0.25, day);
    if (rt < 1.0) rt = rt < pup ? rt / pup * kPupilTex : kPupilTex + (rt - pup) / (1.0 - pup) * (1.0 - kPupilTex);
    q = c + d * (rt / max(r, 1e-5)) * kIrisR;
    // (the texture's derivatives as the shown point moves: the remap stretches the white)
    vec4  t = textureGrad(atlas, q, du1 / kIrisShow, du2 / kIrisShow);
    float r0 = length((uv - c) / kIrisR) / kIrisShow;   // (shown iris radii)
    g_people_aux = 1.0 - 0.55 * smoothstep(1.6, 3.5, r0);
    g_people_mat = 10;
    g_people_rough = kPeopleCorneaRough;
    return mix(t.rgb, t.r * 2.0 * L5.rgb, t.a);
}

// HAIR CARDS (region 5): the strand's direction. The reference reads it from a flow texture; the
// MakeHuman hair has none, so it is read off the colour itself: strands are lines, the colour
// changes across them - the direction is the one along which it changes least (a gradient of
// four taps a texel and a half apart at the mip in use). Where the texture says little, the
// texture's v (MakeHuman's cards run root to tip down v). Pointed root to tip (+v).
vec3 people_hair_tangent(sampler2D atlas, vec2 uv, vec3 N, vec3 Tu, vec3 Tv, vec2 du1, vec2 du2) {
    float lod = max(0.0, log2(max(length(du1 * kAtlas), length(du2 * kAtlas))));
    vec2  o = 1.5 * exp2(lod) / kAtlas;
    const vec3 Y = vec3(0.2126, 0.7152, 0.0722);
    float lx = dot(textureLod(atlas, uv + vec2(o.x, 0.0), lod).rgb - textureLod(atlas, uv - vec2(o.x, 0.0), lod).rgb, Y);
    float ly = dot(textureLod(atlas, uv + vec2(0.0, o.y), lod).rgb - textureLod(atlas, uv - vec2(0.0, o.y), lod).rgb, Y);
    vec2  g = vec2(lx, ly);
    float gl = length(g);
    vec2  s = vec2(0.0, 1.0);
    if (gl > 1e-4) {
        vec2 a = vec2(-g.y, g.x) / gl;
        if (a.y < 0.0) a = -a;
        s = normalize(mix(s, a, smoothstep(0.05, 0.20, gl) * 0.40));      // (2026-12-07: 0.85 - each texel its own direction: noisy white sparks)
    }
    vec3 T = s.x * Tu + s.y * Tv;
    T -= N * dot(T, N);
    if (dot(T, T) < 1e-12) { T = vec3(0.0, -1.0, 0.0) - N * (-N.y); }
    return dot(T, T) > 1e-12 ? normalize(T) : vec3(0.0, -1.0, 0.0);
}

// CLOTH (regions 2 - 4): a weave in the normal, only close by (the reference: per-garment detail
// normal maps tiled over the garment; there are none here, so a plain weave - a thread over,
// a thread under, h = sin(pi x) sin(pi y) in thread units - pitch kWeave texels of the
// garment's tile, about 2 mm). Faded out before the threads get under two pixels (no shimmer).
const float kWeave = 1.0;             // threads per atlas texel (2026-12-07: 0.5 - threads of 3 mm, a coarse diamond grid over a T-shirt at 3 m)
vec3 people_weave(vec2 uv, vec3 N, vec3 gu, vec3 gv, vec2 du1, vec2 du2) {
    vec2  fw = (abs(du1) + abs(du2)) * kAtlas * kWeave;          // threads per pixel
    float fade = 1.0 - smoothstep(0.25, 0.5, max(fw.x, fw.y));
    if (fade <= 0.0 || dot(gu, gu) < 1e-12 || dot(gv, gv) < 1e-12) return N;
    vec2  a = uv * kAtlas * kWeave * 3.14159265;
    vec2  dh = vec2(cos(a.x) * sin(a.y), sin(a.x) * cos(a.y));
    // (and fibres: a fine ridge along each thread)
    dh += 0.25 * vec2(cos(a.x * 6.0) * step(0.0, sin(a.y)), cos(a.y * 6.0) * step(sin(a.y), 0.0));
    vec3  eu = gu - N * dot(gu, N), ev = gv - N * dot(gv, N);
    eu = normalize(eu); ev = normalize(ev);
    return normalize(N - 0.32 * fade * (dh.x * eu + dh.y * ev));
}

// THE RELIEF (PEOPLE-9, 10 of 2026-12-01 guessed it at run time from the painted colour, darker = deeper,
// x3: painted folds became deep creases, a sunlit leg blotches). Since 2026-12-07 it is baked: the garments'
// own normal maps and the skin's (people_atlas_normal), the faces' (people_face_uv) - make_people.py.
// Smooth noise 0..1 (the skin's uneven colour).
float people_vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(people_hash(i), people_hash(i + vec2(1.0, 0.0)), f.x), mix(people_hash(i + vec2(0.0, 1.0)), people_hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

// A tangent-space normal (0..1 encoded; +x along u, +y UP the picture = against the game's v, which is flipped)
// laid onto N in the frame of the uv's gradients (gu, gv: per metre). k: its strength (1 = as stored).
vec3 people_tangent_normal(vec2 nxy, vec3 N, vec3 gu, vec3 gv, float k) {
    if (dot(gu, gu) < 1e-12 || dot(gv, gv) < 1e-12) return N;
    vec3  eu = gu - N * dot(gu, N), ev = gv - N * dot(gv, N);
    if (dot(eu, eu) < 1e-14 || dot(ev, ev) < 1e-14) return N;
    vec2  t = (nxy * 2.0 - 1.0) * k;
    return normalize(N + t.x * normalize(eu) - t.y * normalize(ev));
}
// The atlas' normal map at a garment's / the body skin's uv (u_normal[54]; flat where a tile has none).
vec3 people_atlas_normal(vec2 uv, vec3 N, vec3 gu, vec3 gv, vec2 du1, vec2 du2, float k) {
    vec2 n = textureGrad(u_normal[kPeopleNormalSlot], uv, du1, du2).rg;
    return people_tangent_normal(n, N, gu, gv, k);
}
// Where a skin pixel is in the faces' texture: t = the skin's own uv (v up); col 0 young, 1 older, 2 a woman's.
// Returns the face texture's uv (game v), or x < 0 outside the head's island.
vec2 people_face_uv(vec2 t, int col) {
    vec2 f = (t - kFaceRect.xy) / kFaceRect.zw;
    if (any(lessThan(f, vec2(0.0))) || any(greaterThan(f, vec2(1.0)))) return vec2(-1.0);
    return vec2((float(col) + clamp(f.x, 0.0005, 0.9995)) * 0.25, 1.0 - f.y);
}

// What a person's pixel writes to gbuffer1 (cube.frag): the normal quantised as the target
// stores it (so the frame for the hair's direction is built from the very normal the deferred
// pass reads), and in .b the hair's direction / the eye's occlusion / the roughness
// (people_gbuf.glsl).
vec4 people_gbuf1(vec3 N, vec4 g1) {
    vec2 e = round(clamp(g1.xy, 0.0, 1.0) * 1023.0) / 1023.0;
    vec3 nq = people_octa_decode(e);
    float b = g1.z;
    if (g_people_mat == 9) b = people_tangent_encode(nq, g_people_T);
    else if (g_people_mat == 10 || g_people_mat == 17) b = clamp(g_people_aux, 0.0, 1.0);
    else if (g_people_mat == 4) b = people_skin_pack(clamp(g1.z, 0.0, 1.0), clamp(g_people_spec, 0.0, 1.0),
                                                     people_hash(gl_FragCoord.xy + vec2(float(scene.rt_flags.w & 63) * 5.31, 11.0)));
    return vec4(e, b, g1.w);
}

// How deep inside the mouth this pixel is, 0..1 (cube_skin.vert: vObjectNormal's length - make_people.py mouth_cavity).
float people_cavity() { return clamp((length(vObjectNormal) - 1.0) * 0.25, 0.0, 1.0); }
// THE MOUTH'S INSIDE (2026-12-07, the owner: "the mouth is bright from the inside"): the light comes in only through the
// lips' opening. Material 17 (people_gbuf.glsl): plain - no light under the skin, no rim - rough, and its occlusion
// in gbuffer1.b holds back the sun, the sky and the sky's reflection in the deferred pass (an albedo alone left a grey
// haze of sky glare); darker deeper in. The tissue itself a little darker too.
void people_in_mouth(float c, inout vec3 alb) {
    if (c <= 0.0) return;
    alb *= mix(1.0, 0.55, c);
    if (c < 0.08) return;
    g_people_mat = 17;
    g_people_aux = mix(1.0, 0.12, smoothstep(0.08, 0.6, c));      // (0.03 until 2027-01-01: a laugh was a black hole, no tongue in it)
}

// METAHUMANS (2026-12-08; engine/mh_people.h, tools/character/make_mh_people.py). Region 16 + part. Which identity: the look
// block's row 0, a (player_body.cpp people_look). Two atlases (vk_engine.h kTexMetaHuman), each colour (+ coverage in a) in
// u_albedo and normal xy (+y up the picture) / roughness / specular in u_normal:
//   55 THE SKIN: per identity a tile of 2048 x 1024 texels - its head's picture on the left, its body's on the right - four
//      tiles to a row, in the cast's order; the files' uv is the tile's own (0..1), placed here.
//   56 THE WARDROBE: what the cast shares, each once - garments, hair and brow cards, eyes, teeth, lashes; the files' uv
//      is the atlas' own.
// Parts: 0 the head's skin, 1 the body's; 2 a garment in the look's top colour (L3) over its own shading, 3 in the bottom
// colour (L4), 12 in the third (L2); 10 a garment in its own colours, 11 shoes (leather, its own colours); 4 hair cards,
// 5 brows, 8 lashes (coverage dithered); 6 the eyes; 7 the teeth; 9 the far hair's helmet (the hair's colour).
// HAIR (2026-12-08, stage 3 - it read grey and noisy): a MetaHuman card atlas draws single strands a pixel or two wide
// (13 % coverage) and gets its colour from the groom's melanin, not from a picture. Dithered as they were, at the distance
// people are seen the strands fell between pixels and the temporal filter mixed the background through them: grey
// frizz. The cook now turns the strands into LOCKS (the coverage spread across the strands of a card, the tips thinning
// out), puts the strands in the colour (the gaps darker, the roots darker than the tips) and the strand's DIRECTION in the
// normal atlas (rg; root to tip, smoothed over the strands near it: the highlight runs along the lock, no sparkle); the
// colour itself is the identity's hair colour (L1, from its melanin). people_gbuf / the deferred pass light it as hair.
const int kPeopleMhSlot = 55;                  // (vk_engine.h kTexMetaHuman: 55 the skin, 56 the wardrobe)
const vec2 kMhSkinTile = vec2(2048.0, 1024.0);
// The atlases STREAM (tex_stream_gpu.cpp, 2026-12-24): the picture in the slot may be without its largest levels. Its size whole
// (cooked 8192 wide, the wardrobe's normals 4096) - tiles, repeats and fades count in it.
const float kMhAtlasW = 8192.0;
vec2 mh_atlas_size(ivec2 now, float w) { return vec2(now) * (w / float(now.x)); }
// SKIN'S MICRO DETAIL (2026-12-08 "skinlit"; the data comes from the cook, make_mh_people.py): the MetaHuman material's
// tiling micro normal - pores and fine lines finer than the skin picture's texels - repeated kMhMicroTiles times over
// each half of a skin tile (head picture, body picture), laid over the picture's normal close by and faded out before
// it is under two pixels (no sparkle). Where it is in the WARDROBE's normal atlas (slot 56): kMhMicroRect = u0, v0, du,
// dv in that atlas' uv (game v: 0 at the image's top), rg the normal as every normal there (+y up the picture). du = 0:
// nothing is added. (2026-12-09, "peoplelit": cooked - the atlas' top-left 1/16, 256 texels of the 4096 atlas, no
// gutter: it tiles by itself, so fract() wraps it without a seam; the fade counts the atlas' own texels.)
const vec4  kMhMicroRect  = vec4(0.0, 0.0, 0.0625, 0.0625);
const float kMhMicroTiles = 24.0;              // repeats over a 1024-texel half of a skin tile (a head: ~1.2 cm a repeat)
const float kMhMicroK     = 0.85;              // its strength against the picture's normal
vec3 people_mh_micro(vec2 uv, vec3 N, vec3 gu, vec3 gv, vec2 du1, vec2 du2) {
#ifdef PEOPLE_FAR
    return N;
#endif
    if (kMhMicroRect.z <= 0.0) return N;
    vec2  t  = uv * vec2(2.0, 1.0) * kMhMicroTiles;              // (each half of the tile its own repeats)
    vec2  g1 = du1 * vec2(2.0, 1.0) * kMhMicroTiles, g2 = du2 * vec2(2.0, 1.0) * kMhMicroTiles;
    vec2  ws = mh_atlas_size(textureSize(u_normal[kPeopleMhSlot + 1], 0), 4096.0);
    vec4  mr = kMhMicroRect * vec4(1.0, ws.x / ws.y, 1.0, ws.x / ws.y);      // (v in the atlas' width: THE WARDROBE'S SECOND PAGE)
    vec2  tx = ws * mr.zw;                                      // (the micro tile's texels a repeat)
    float fw = max(length(g1 * tx), length(g2 * tx));           // (... the texels a pixel covers)
    float fade = 1.0 - smoothstep(0.5, 2.0, fw);
    if (fade <= 0.0) return N;
    vec2  muv = mr.xy + fract(t) * mr.zw;
    vec2  n = textureGrad(u_normal[kPeopleMhSlot + 1], muv, g1 * mr.zw, g2 * mr.zw).rg;
    return people_tangent_normal(mix(vec2(0.5), n, fade), N, gu, gv, kMhMicroK);
}
// The box average of a repeating stripe over a pixel footprint. Small checks
// and threads converge on their weave colour instead of flickering in motion.
float fabric_stripe(float x, float width, float footprint) {
    if (footprint >= 1.0) return width;
    float w = max(footprint, 0.001);
    vec2 ends = x + 0.5 * (width + vec2(-w, w));
    vec2 area = floor(ends) * width + min(fract(ends), vec2(width));
    return mix((area.y - area.x) / w, width, smoothstep(0.55, 1.0, w));
}

// WORK CLOTHES (2026-12-25; wear.txt `fabric staff` / `fabric coverall`). Drawn at the canonical body's places in the rest pose, as the
// bands and the belts are: it faces -Z, its left is -X. Staff: a pique knit, the collar in the accent, a small emblem and a name
// badge. Coverall: the accent on the collar, a zip under a stitched strip, two chest pockets with flaps, a name patch.
float work_box(vec2 p, vec2 c, vec2 half_size) { vec2 d = abs(p - c) - half_size; return max(d.x, d.y); }      // (< 0 inside)
float work_line(float d, float w, float aa) { return (1.0 - smoothstep(w - aa, w + aa, abs(d))) * (1.0 - smoothstep(w, 5.0 * w, aa)); }
vec3 work_dye(bool coverall, vec3 base, vec3 accent, vec2 cloth, vec2 fw) {
    vec3  q  = g_people_rest;
    float aa = max(0.0004, 0.5 * max(fwidth(q.x), fwidth(q.y)));
    vec3  c  = base;
    float px = max(fw.x, fw.y) * 260.0;
    if (!coverall && px < 0.7) {                   // (the knit's small waffle)
        vec2 k = abs(fract(cloth * 260.0) - 0.5);
        c *= 1.0 + 0.16 * (1.0 - smoothstep(0.35, 0.7, px)) * (k.x + k.y - 0.5);
    }
    float collar = smoothstep(1.488 - aa, 1.488 + aa, q.y) * (1.0 - smoothstep(0.088, 0.094, length(vec2(q.x, q.z - 0.005))));
    c = mix(c, accent, collar);
    if (q.z > 0.0 || abs(q.x) > 0.16) return c;
    if (coverall) {
        if (q.y < 1.475 && q.y > 0.93) {      // (from the collar to over the crotch)
            c *= 1.0 - 0.42 * work_line(abs(q.x) - 0.021, 0.0011, aa);
            float teeth = 0.75 + 0.25 * step(0.5, fract(q.y * 260.0));
            float zip = work_line(q.x, 0.0032, aa);
            c = mix(c, vec3(0.34, 0.33, 0.30) * mix(teeth, 0.87, smoothstep(0.0008, 0.002, aa)), zip);
            g_people_rough = mix(g_people_rough, 0.42, zip);
        }
        vec2  s = vec2(abs(q.x), q.y);
        float pocket = work_box(s, vec2(0.086, 1.287), vec2(0.042, 0.050)), flap = work_box(s, vec2(0.086, 1.324), vec2(0.044, 0.015));
        c *= 1.0 - 0.40 * max(work_line(pocket, 0.0012, aa), work_line(flap, 0.0014, aa));
        c *= 1.0 - 0.22 * step(0.0, flap) * (1.0 - smoothstep(0.0, 0.007, flap)) * step(q.y, 1.310);      // (the flap's own shade)
        float stud = length(s - vec2(0.086, 1.316)) - 0.0045;
        c = mix(c, vec3(0.30, 0.29, 0.27), 1.0 - smoothstep(-aa, aa, stud));
    }
    // the badge (a plate; on the overall a sewn patch over the pocket): two dark lines of writing, unread
    vec2  at = coverall ? vec2(-0.086, 1.356) : vec2(-0.088, 1.330), size = coverall ? vec2(0.034, 0.0095) : vec2(0.031, 0.0105);
    float plate = work_box(q.xy, at, size), in_plate = 1.0 - smoothstep(-aa, aa, plate);
    if (in_plate > 0.0) {
        vec2  t = (q.xy - at) / size;
        float letters = step(0.28, people_hash(vec2(floor(t.x * 13.0), 3.0 + floor(t.y * 2.0))));
        float line = (1.0 - smoothstep(0.24, 0.32, abs(t.y - 0.22))) * step(abs(t.x), 0.80) * letters + (1.0 - smoothstep(0.08, 0.14, abs(t.y + 0.55))) * step(abs(t.x), 0.55);
        vec3  plate_c = mix(coverall ? vec3(0.60, 0.58, 0.52) : vec3(0.76, 0.77, 0.76), vec3(0.03, 0.04, 0.06), mix(0.35, clamp(line, 0.0, 1.0), 1.0 - smoothstep(0.0008, 0.0025, aa)) * 0.9);
        c = mix(c, plate_c, in_plate);
        if (!coverall) g_people_rough = mix(g_people_rough, 0.38, in_plate);
    }
    if (!coverall) {                               // (the emblem on the other side: a ring with a wave in it)
        vec2  e = q.xy - vec2(0.086, 1.332);
        float ring = work_line(length(e) - 0.0125, 0.0016, aa), wave = work_line(e.y - 0.0030 * sin(e.x * 420.0), 0.0016, aa) * step(length(e), 0.0125);
        c = mix(c, accent, max(ring, wave));
    }
    return c;
}

vec3 fabric_dye(int style, vec3 base, vec3 accent, vec2 cloth, vec2 fw) {
    // mhp::Fabric. Striped knits match at the side seams in bind space.
    // The other fabrics follow the garment's cut panels, including sleeves,
    // pockets, cuffs and collars. cloth is in the cook's 1024-texel squares.
    if (style == 1) {
        float y = g_people_rest.y;
        float stripe = fabric_stripe(y * 28.0, .34, fwidth(y) * 28.0);
        return mix(base, accent, stripe * (1.0 - smoothstep(1.307, 1.320, y)));
    }
    if (style == 5) {
        float y = g_people_rest.y;
        float aa = max(.001, .5 * fwidth(y));
        float band = abs(y - 1.234);
        float trim = abs(band - .074);
        vec3 dye = mix(base, accent, 1.0 - smoothstep(.052-aa,.052+aa,band));
        return mix(dye, vec3(.70,.65,.52), 1.0 - smoothstep(.005-aa,.005+aa,trim));
    }
    if (style == 8 || style == 9) return work_dye(style == 9, base, accent, cloth, fw);
    if (style == 4) {
        return mix(base, accent, fabric_stripe(cloth.x * 91.0, .21, fw.x * 91.0));
    }
    if (style == 6) {
        // Staggered five-petal flowers. Vary orientation and size per motif.
        vec2 st = cloth * 22.0;
        float px = max(fw.x, fw.y) * 22.0;
        if (px > .65) return mix(base, accent, .13);
        st.x += .5 * mod(floor(st.y),2.0);
        float seed = people_hash(floor(st));
        vec2 q = fract(st) - .5 + vec2(.15,-.12) * (seed - .5);
        float r = length(q);
        vec2 v = q / max(r, .0001);
        vec2 v2 = vec2(v.x*v.x - v.y*v.y, 2.0*v.x*v.y);
        vec2 v4 = vec2(v2.x*v2.x - v2.y*v2.y, 2.0*v2.x*v2.y);
        float petal = dot(v4, vec2(v.x,-v.y)) * (seed < .5 ? 1.0 : -1.0);
        float edge = .17 + .065 * seed + .072 * petal;
        float aa = max(.01, px * .62);
        vec3 dye = mix(base, accent, 1.0 - smoothstep(edge-aa,edge+aa,r));
        dye = mix(dye, vec3(.73,.38,.08), 1.0 - smoothstep(.059-aa,.059+aa,r));
        return mix(dye, mix(base,accent,.13), smoothstep(.18,.65,px));
    }
    if (style == 7) {
        // Sequins (2026-12-24): small discs in staggered rows, each tilted its own way, so a few catch the eye's direction at a
        // time and others do as the wearer or the camera moves. Far off their mean: the dye with a lift of the accent.
        vec2 st = cloth * 230.0;
        float px = max(fw.x, fw.y) * 230.0;
        float near_by = 1.0 - smoothstep(.35, 1.0, px);
        st.x += .5 * mod(floor(st.y), 2.0);
        vec2 cell = floor(st);
        float h1 = people_hash(cell), h2 = people_hash(cell + 37.0);
        vec3 eye = normalize(scene.camera_pos.xyz - vWorldPos);
        float turn = fract(h1 + dot(eye, vec3(2.3, 3.1, 1.7) * (.6 + h2)) + dot(g_people_rest - vWorldPos, vec3(.9, .7, .8)));
        float glint = smoothstep(.86, 1.0, turn);
        float disc = 1.0 - smoothstep(.36, .52, length(fract(st) - .5));
        vec3 dye = mix(base * .45, base * (.75 + .6 * h2), disc);
        dye = mix(dye, accent, glint * disc);
        g_people_rough = mix(.42, mix(.55, .24, disc), near_by);
        return mix(mix(base, accent, .10), dye, near_by);
    }
    // Gingham or brushed plaid, with a pair of narrow overcheck threads.
    float rep = style == 2 ? 42.0 : 14.0;
    vec2 st = cloth * rep, px = fw * rep;
    float a = fabric_stripe(st.x,.46,px.x), b = fabric_stripe(st.y,.46,px.y);
    vec3 dye = mix(base, accent, .5 * (a + b));
    if (style == 3) {
        float line = max(fabric_stripe(st.x + .33,.043,px.x), fabric_stripe(st.y + .33,.043,px.y));
        dye = mix(dye, vec3(.54,.42,.24), line * .61);
        dye *= 1.0 - .46 * max(fabric_stripe(st.x * 2.0,.13,px.x * 2.0), fabric_stripe(st.y * 2.0,.13,px.y * 2.0));
    }
    return dye;
}

// LIVING SKIN (2026-12-23, the owner: "improve the quality of faces and skin"). The pictures of the skin are one even tone with pores:
// a real face is not. Blood shows where the skin is thin - nose, cheeks, ears, knuckles - and in blotches a centimetre or two wide
// everywhere; round the eyes it is cooler and darker; the forehead and the nose are oilier than the cheeks. All of it from the
// rest pose (it moves with the skin), weaker the darker the skin (there the pigment hides the blood, and the oil shows more).
// p: the rest position in the export's metres (the face looks to -z); face: 1 on a head whose landmarks are known.
float skin_blob(vec3 p, vec3 c, float r) { vec3 d = (p - c) / r; return exp(-dot(d, d)); }
vec3 living_skin(vec3 skin, vec3 p, float face, float pixel) {
    float lum = dot(skin, vec3(0.2126, 0.7152, 0.0722));
#ifdef PEOPLE_FAR
    g_people_rough = clamp(g_people_rough + 0.05, 0.36, 0.88);
    return mix(vec3(lum), skin, 0.74);
#endif
    float pale = smoothstep(0.05, 0.30, lum);
    float keep = 1.0 - smoothstep(0.004, 0.012, pixel);            // (metres a pixel covers: far off the even tone is right)
    vec2  a = vec2(p.x + 0.7 * p.z, p.y - 0.4 * p.z), b = vec2(0.8 * p.z - 0.6 * p.x, p.y + 0.3 * p.x);
    float mott = 0.6 * people_vnoise(a * 62.0) + 0.4 * people_vnoise(b * 150.0 + 7.3) - 0.5;
    float flush = 0.0, cool = 0.0, oil = 0.0;
    if (face > 0.0) {
        vec3 q = vec3(abs(p.x), p.yz);
        flush = 0.75 * skin_blob(q, vec3(0.0, 1.738, -0.128), 0.020) + 0.60 * skin_blob(q, vec3(0.046, 1.738, -0.085), 0.026)
              + 0.60 * smoothstep(0.066, 0.078, q.x) * smoothstep(1.70, 1.73, q.y) * (1.0 - smoothstep(1.79, 1.82, q.y))
              + 0.30 * skin_blob(q, vec3(0.0, 1.675, -0.105), 0.018);
        cool  = skin_blob(q, vec3(0.031, 1.757, -0.092), 0.013);
        oil   = max(skin_blob(q, vec3(0.0, 1.742, -0.122), 0.022), 0.8 * skin_blob(q * vec3(0.55, 1.0, 1.0), vec3(0.0, 1.825, -0.100), 0.030));
    }
    float k = mix(0.35, 1.0, pale);
    skin *= 1.0 + keep * k * (vec3(0.07, -0.08, -0.07) * mott);
    skin *= 1.0 + k * (vec3(0.05, -0.07, -0.05) * flush + vec3(-0.10, -0.09, -0.03) * cool);
    // (the tone a little toward grey: in the shade, where only the sky lights it, the pictures' orange came out brick red)
    skin = mix(vec3(dot(skin, vec3(0.2126, 0.7152, 0.0722))), skin, 0.74);
    // (oil: smoother where it lies; between, the pores break the sheen)
    g_people_rough = clamp(g_people_rough + 0.05 - 0.05 * oil + 0.07 * keep * (people_vnoise(a * 420.0) - 0.5), 0.36, 0.88);      // (2026-12-24: 0.28 and 0.09 of oil read as sweat on every forehead and nose)
    return skin;
}
#ifndef PEOPLE_FAR
// BARE ARMS AND LEGS (2027-01-02, "photorealistic"). The body's picture is one tone from the shoulder to the fingers: beside a face with freckles, red
// cheeks and pores an arm was a doll's. What people have: the outer side of the arm tanned and the inner one pale, elbows, knuckles and
// knees redder and darker, blotches a few centimetres wide, moles, and men hair on the forearm and the shin. All of it lies along the limb:
// `along` metres down from the elbow (or the knee), `round_` metres round it from its outer side.
// Small marks, one in some of the cells of a grid: r metres across its middle. 0..1.
float limb_spots(vec2 at, float cell, float share, float r, float soft, float seed, float pixel) {
    vec2  g = at / cell + seed * vec2(3.7, 1.9), i = floor(g);
    float h = people_hash(i + 3.0);
    if (h >= share) return 0.0;      // (also when both are 0: h / share below)
    h /= share;
    float u = people_hash(i + 11.0), v = people_hash(i + 23.0), size = r * (0.35 + 0.9 * h * h * h), w = max(size, 0.6 * pixel);
    vec2  c = vec2(0.16) + 0.68 * vec2(u, v), d = (fract(g) - c) * cell * vec2(0.75 + 0.5 * v, 0.75 + 0.5 * u);      // (none quite round)
    return (1.0 - smoothstep(soft * w, 1.20 * w, length(d))) * (0.5 + 0.5 * u) * size * size / (w * w);
}
// Short hairs lying down the limb: a seventh of a millimetre thick, a centimetre long, one to a cell; thinner than a pixel they are that much paler.
float limb_hairs(vec2 at, float seed, float pixel) {
    const vec2 cell = vec2(0.0125, 0.0015);
    float row = floor(at.y / cell.y), sh = people_hash(vec2(row, seed));
    vec2  g = vec2(at.x / cell.x + sh * 7.0, at.y / cell.y);
    float h = people_hash(vec2(floor(g.x), row + seed * 5.0));
    vec2  f = fract(g);
    float mid = 0.5 + 0.35 * (h - 0.5) + 0.22 * sin(f.x * 2.6 + h * 6.28), d = abs(f.y - mid) * cell.y;
    const float thick = 0.00007;
    float w = max(thick, 0.55 * pixel);
    return h < 0.15 ? 0.0 : (1.0 - smoothstep(0.35 * w, 1.25 * w, d)) * thick / w * smoothstep(0.0, 0.10, f.x) * (1.0 - smoothstep(0.55, 1.0, f.x));
}
vec3 limb_skin(vec3 skin, vec3 p, vec3 tone, float hairy, float seed, float pixel) {
    float keep = 1.0 - smoothstep(0.003, 0.009, pixel);
    if (keep <= 0.0) return skin;
    vec3  q = vec3(abs(p.x), p.yz);
    seed += p.x < 0.0 ? 0.5 : 0.0;
    float along, round_, tan_ = 0.0, red = 0.0, dense = 0.0, slant = 0.45;
    if (q.x > 0.165 && q.y > 0.90) {
        // (the arm as the bodies rest: shoulder - elbow - wrist, and the way the back of the hand looks)
        const vec3 E = vec3(0.364, 1.276, 0.017), U = vec3(0.659, -0.752, -0.004), F = vec3(0.504, -0.482, -0.716), B = vec3(0.735, 0.675, 0.060);
        vec3  o = q - E; bool fore = dot(o, U + F) > 0.0;
        vec3  axis = fore ? F : U; along = dot(o, axis);
        vec3  r = o - along * axis, out_ = normalize(B - axis * dot(B, axis));
        float back = dot(r, out_) / max(length(r), 0.004);
        round_ = atan(dot(r, cross(axis, out_)), dot(r, out_)) * 0.040;
        tan_ = smoothstep(-0.24, 0.02, along) * smoothstep(-0.75, 0.55, back);
        red  = 0.9 * skin_blob(q, vec3(0.372, 1.243, 0.056), 0.030);
        if (along > 0.30) {
            red += 0.55 * (skin_blob(q, vec3(0.549, 1.103, -0.283), 0.013) + skin_blob(q, vec3(0.571, 1.095, -0.268), 0.013) + skin_blob(q, vec3(0.578, 1.085, -0.248), 0.012) + skin_blob(q, vec3(0.576, 1.072, -0.229), 0.011));
            red += 0.22 * smoothstep(0.42, 0.47, along);      // (the fingers' ends)
        }
        dense = smoothstep(-0.03, 0.06, along) * (1.0 - 0.75 * smoothstep(0.25, 0.30, along)) * (1.0 - smoothstep(0.36, 0.39, along)) * smoothstep(-0.50, 0.25, back);
    } else if (q.y < 0.80) {
        vec2  c = vec2(0.141 + 0.10 * (0.537 - q.y), -0.060);
        along = 0.537 - q.y; round_ = atan(q.x - c.x, c.y - q.z) * 0.050; slant = 0.15;
        red   = 0.7 * skin_blob(q, vec3(0.141, 0.545, -0.125), 0.045);
        tan_  = 0.5 * smoothstep(-0.20, 0.05, along);
        dense = smoothstep(-0.25, 0.10, along) * (1.0 - smoothstep(0.36, 0.42, along)) * (1.0 - skin_blob(q, vec3(0.141, 0.545, -0.125), 0.05));
    } else {
        along = -p.y; round_ = atan(p.x, -p.z) * 0.14;
        if (hairy >= 0.0 && p.z < -0.02) {      // (a man's chest: bare at the beach, it was a shop window doll's)
            vec2  n = (q.xy - vec2(0.103, 1.338)) * vec2(0.85, 1.0); float d = length(n) + 0.0022 * (people_vnoise(q.xy * 420.0 + seed) - 0.5);
            skin *= mix(vec3(1.0), vec3(0.70, 0.50, 0.47), 0.85 * (1.0 - smoothstep(0.0085, 0.0135, d))) * mix(vec3(1.0), vec3(0.80, 0.72, 0.70), 1.0 - smoothstep(0.0020, 0.0038, d));
            float heart = (1.0 - smoothstep(0.02, 0.105, q.x)) * smoothstep(1.255, 1.33, q.y) * (1.0 - smoothstep(1.39, 1.455, q.y));
            float line = (1.0 - smoothstep(0.006, 0.026, q.x)) * (1.0 - smoothstep(1.12, 1.26, q.y)) + 0.25 * (1.0 - smoothstep(0.01, 0.05, q.x)) * (1.0 - smoothstep(1.26, 1.32, q.y)) * smoothstep(1.10, 1.26, q.y);
            dense = max(heart, line) * max(hairy * 1.5 - 0.5, 0.0); slant = p.x < 0.0 ? 0.5 : -0.5;
        }
    }
    float lum = dot(skin, vec3(0.2126, 0.7152, 0.0722)), pale = mix(0.45, 1.0, smoothstep(0.05, 0.30, lum));
    vec2  at = vec2(along, round_);
    // (blotches of four and of one and a half centimetres, longer than wide)
    float mott = people_vnoise(at * vec2(17.0, 27.0) + seed * 9.1) + 0.6 * people_vnoise(at * vec2(48.0, 75.0) - seed * 5.3) - 0.8;
    skin *= 1.0 + keep * pale * vec3(0.050, -0.085, -0.075) * mott;
    skin *= 1.0 + pale * (vec3(-0.100, -0.160, -0.190) * tan_ + vec3(-0.02, -0.20, -0.17) * red);
    // (freckles lie in clusters, where the sun comes, and most people have few)
    if (pixel < 0.0032) {
    float few = people_hash(vec2(floor(seed), 5.0)), lots = mix(0.10, 0.75, few * few * few) * (0.15 + 0.85 * tan_) * smoothstep(0.30, 0.75, people_vnoise(at * vec2(21.0, 30.0) + seed));
    float speck = 0.50 * limb_spots(at, 0.046, 0.19, 0.0014, 0.55, seed, pixel) + 0.17 * limb_spots(at + 0.013, 0.0062, lots, 0.0013, 0.0, seed, pixel);
    skin *= 1.0 - (1.0 - smoothstep(0.0018, 0.0032, pixel)) * speck * vec3(0.62, 0.80, 0.88);
    }
    if (hairy > 0.0 && dense > 0.0) {
        // (they lie down the limb and to the little finger's side)
        vec2  a1 = vec2(at.x + slant * at.y, at.y - slant * at.x), a2 = vec2(at.x + 0.6 * slant * at.y, at.y - 0.6 * slant * at.x) + 0.0037;
        float close_ = 1.0 - smoothstep(0.0009, 0.0022, pixel);
        float some = mix(0.13, close_ > 0.0 ? limb_hairs(a1, seed + 1.0, pixel) + limb_hairs(a2, seed + 2.0, pixel) : 0.0, close_);
        some *= dense * hairy * (0.5 + 1.0 * people_vnoise(at * vec2(30.0, 42.0) + 4.0));
        skin = mix(skin, min(tone, skin * 0.75), keep * clamp(some, 0.0, 0.9));
    }
    return skin;
}
#endif
// SWIMMING TRUNKS (2027-01-02). The cast's only bare-chested man wears washed denim, and so did every man at the water. His shorts' cut, in a plain or a printed
// cloth with a band, a cord and a stripe down the side. kind: 1 .. 16, colour and print (engine/mh_people.h swim).
vec3 swim_trunks(vec3 p, int kind, float pixel) {
    const vec3 kBase[8] = vec3[8](vec3(0.018, 0.030, 0.075), vec3(0.016, 0.130, 0.145), vec3(0.500, 0.105, 0.070), vec3(0.018, 0.018, 0.020),
                                  vec3(0.075, 0.092, 0.042), vec3(0.420, 0.345, 0.230), vec3(0.300, 0.016, 0.022), vec3(0.085, 0.230, 0.410));
    const vec3 kTrim[8] = vec3[8](vec3(0.60, 0.58, 0.54), vec3(0.55, 0.47, 0.32), vec3(0.030, 0.045, 0.10), vec3(0.50, 0.12, 0.07),
                                  vec3(0.45, 0.40, 0.28), vec3(0.030, 0.10, 0.11), vec3(0.58, 0.55, 0.50), vec3(0.62, 0.61, 0.58));
    int   k = (kind - 1) % 16;
    vec3  base = kBase[k % 8], trim = kTrim[k % 8], col = base;
    float aa = max(pixel, 0.0006);
    if (k >= 8) {      // (a print: big soft leaves, all one way)
        vec2  a = vec2(p.x + 0.8 * p.z, p.y) * mat2(0.8, 0.6, -0.6, 0.8);
        float v = people_vnoise(a * vec2(19.0, 44.0) + float(k) * 3.1) + 0.45 * people_vnoise(a * vec2(70.0, 95.0));
        float e = max(0.03, aa * 30.0);
        col = mix(base, mix(base, trim, 0.62), smoothstep(0.80 - e, 0.80 + e, v));
    } else if (k % 3 != 2) {
        float s = abs(p.z + 0.030), x = smoothstep(0.10, 0.13, abs(p.x));
        col = mix(base, trim, x * (1.0 - smoothstep(0.011 - aa, 0.011 + aa, s)));
    }
    float band = smoothstep(1.030 - aa, 1.030 + aa, p.y);
    col = mix(col, base * (0.75 + 0.25 * cos(atan(p.x, p.z) * 300.0) * (1.0 - smoothstep(0.0008, 0.002, pixel))), band);
    if (p.z < 0.0 && p.y > 0.945 && p.y < 1.048) {
        float down = 1.036 - p.y, x = abs(p.x - (p.x < 0.0 ? 0.0 : 0.004)), way = 0.004 + 0.16 * down - 0.8 * down * down * (p.x < 0.0 ? 1.0 : 0.6);
        float cord = (1.0 - smoothstep(0.0022, 0.0022 + 2.0 * aa, abs(x - way))) * step(0.0, down) * step(down, p.x < 0.0 ? 0.078 : 0.090);
        cord = max(cord, 1.0 - smoothstep(0.0055, 0.0055 + 2.0 * aa, length(vec2(p.x, down))));
        col = mix(col, vec3(0.60, 0.58, 0.53), cord);
    }
    return col * (0.94 + 0.12 * people_vnoise(p.xy * 260.0 + p.z * 190.0));
}
// Pigment sits in the head UVs so it follows the smile. Use the canonical
// cheek and nose area as a soft mask. Keep the specular and pores intact.
vec3 portrait_skin(vec3 skin, float warmth, float freckles, vec2 uv, float pixel, float scale) {
    skin *= 1.0 + vec3(.074,.027,-.045) * warmth;
    if (freckles <= 0.0 || pixel >= .006) return skin;
    vec3 p = g_people_rest / scale;
    float mask = smoothstep(.065,.098,-p.z) * (1.0 - smoothstep(.009,.025,abs(p.y - 1.748)));
    if (mask <= 0.0) return skin;
    vec2 cell = uv * vec2(126.0,63.0);
    float h = people_hash(floor(cell));
    vec2 q = fract(cell) - .5 + .55 * (fract(vec2(37.0,17.0)*h) - .5);
    float aa = max(.025, pixel * 40.0);
    float dot_mask = 1.0 - smoothstep(.123-aa, .123+aa, length(q));
    float speck = dot_mask * smoothstep(.24,.76,h) * (1.0 - smoothstep(.001,.006,pixel));
    return skin * (1.0 - vec3(.31,.44,.49) * (mask * freckles * speck));
}

// West Court. The same cut lines travel with both character rigs, including
// the moving sleeves. Fade narrow piping before it becomes subpixel.
vec3 training_dye(bool court, bool top, vec3 dye, vec3 trim) {
    vec3 q = g_people_rest;
    float x = abs(q.x);
    float line = top ? q.y - 1.315 : q.z + .025;
    float aa = max(.001, .6 * fwidth(line));
    float visible = 1.0 - smoothstep(.009, .032, aa);
    if (top && court) {
        float stripe = 1.0 - smoothstep(.012-aa, .012+aa, abs(line));
        float piping = 1.0 - smoothstep(.004-aa, .004+aa, abs(line+.031));
        return mix(dye,trim,max(stripe,piping*visible));
    }
    if (top) {
        float panel = smoothstep(.11,.125,x-.18*(q.y-1.10)) * (1.0-smoothstep(1.24,1.34,q.y));
        return mix(dye,trim,.44*panel);
    }
    float seam = 1.0 - smoothstep(.009-aa,.009+aa,abs(line));
    return mix(dye,trim,seam*visible*smoothstep(.094,.135,x));
}

vec3 training_shoe(bool court, vec3 trim, float detail) {
    float h = g_people_rest.y;
    float aa = max(.002,.5*fwidth(h));
    vec3 upper = court ? vec3(.77,.79,.78) : vec3(.045,.054,.072);
    upper = mix(upper,trim,1.0-smoothstep(.006-aa,.006+aa,abs(h-.044)));
    g_people_rough = .68;
    return mix(vec3(.64,.66,.65),upper,smoothstep(.026-aa,.026+aa,h))*detail;
}

vec3 football_sock(vec3 team,vec3 trim) {
    float y=g_people_rest.y;
    float band=1.0-smoothstep(.005,.011,abs(y-.337));
    g_people_mat=11;
    g_people_rough=.84;
    return mix(team,trim,band)*.86;
}

// The groom's colour comes from its pigment alone: next to no blue, so brown hair lit by the sun was brass (2026-12-24). The hue
// of a head of hair: the same lightness, a third less colour.
vec3 people_hair_tone(vec3 c) {
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    // (2027-01-02: a third of every colour went to grey, against orange locks; dark blond came out olive. Fair hair keeps its own)
    float fair = smoothstep(0.05, 0.13, l) * smoothstep(0.35, 0.60, 1.0 - c.b / max(c.r, 1e-4));
    return mix(vec3(1.06, 0.99, 0.92) * l, c, mix(0.66, 0.98, fair)) * mix(1.0, 0.62, smoothstep(0.16, 0.36, l));      // (white and grey hair glowed)
}
// One hair's own share of the head's colour `c` (STRANDS, below): its number 0..1, its place from root to tip 0..1.
vec3 people_hair_pigment(vec3 c, float own, float place) {
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float hue = (max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b))) / max(max(c.r, max(c.g, c.b)), 1e-3);
    float grey = smoothstep(0.08, 0.20, l) * (1.0 - smoothstep(0.16, 0.38, hue));
    float p = own * 2.0 - 1.0;
    vec3  hair = c * exp(0.34 * p) * mix(vec3(1.0), vec3(1.07, 1.0, 0.90), clamp(p, 0.0, 1.0));      // (less pigment: lighter and warmer)
    hair *= 1.0 + 0.30 * smoothstep(0.45, 1.0, place) * smoothstep(0.015, 0.06, l);                  // (the tips have seen more sun)
    vec3  white = c * mix(0.30, 1.18, smoothstep(0.06, 0.42, own));                                  // (grey: most hairs white, some still dark)
    return mix(hair, white, grey);
}
// THE CAST'S EYE (2027-01-01, the owner: "facial expressions must be realistic"). It was the picture laid flat on the ball, as bright at
// the lids as in the middle: a stare. Now, as the eye of region 7 above: the iris a disc behind the wet cornea (the view ray bent and
// followed down to it), the pupil by the light there is; the white a grey one, less red, darker under the upper lid and to both corners;
// and a brown iris brown: a third of the cast's pictures were orange or yellow. Each eye has a picture of 512 texels on a grid of 512,
// the iris in its middle. g_people_aux: what the lids leave of the light.
const float kMhIrisR = 0.152;                 // the iris' radius in its picture
const float kMhPupilR = 0.31;                 // the picture's pupil, of the iris' radius
vec3 people_mh_eye(sampler2D ward, vec2 uv, vec2 per, vec3 N, vec3 gu, vec3 gv, vec2 du1, vec2 du2) {
    vec2  cell = (floor(uv * per) + 0.5) / per, R = vec2(kMhIrisR) / per;
    vec2  d = (uv - cell) / R;                // (iris radii from the middle)
    float r0 = length(d);
    vec3  V = normalize(scene.camera_pos.xyz - vWorldPos), Nc = dot(N, V) < 0.0 ? -N : N;
    vec3  mu = gu / max(dot(gu, gu), 1e-12) * R.x, mv = gv / max(dot(gv, gv), 1e-12) * R.y;      // (an iris radius along u and v, metres)
    vec2  q = d;
    if (r0 < 1.3) {
        vec3  Rf = refract(-V, Nc, 1.0 / 1.376), to = d.x * mu + d.y * mv;
        to -= Nc * dot(to, Nc);
        vec3  ax = dot(to, to) > 1e-16 ? normalize(Nc - normalize(to) * clamp(r0 / 2.05, 0.0, 0.9)) : Nc;      // (the eye's own axis)
        vec3  slide = Rf / max(-dot(Rf, ax), 0.25) + ax;
        for (int i = 0; i < 3; ++i) {
            vec3 o = slide * (kIrisDepth * max(1.0 - dot(q, q), 0.0));
            q = d + vec2(dot(o, gu) / R.x, dot(o, gv) / R.y);
        }
    }
    float r = length(q), rt = r;
    float pup = mix(0.52, 0.33, smoothstep(-0.05, 0.35, scene.sun_direction.y));
    if (r < 1.0) rt = r < pup ? r / pup * kMhPupilR : kMhPupilR + (r - pup) / (1.0 - pup) * (1.0 - kMhPupilR);
    vec3  c = textureGrad(ward, cell + q * (rt / max(r, 1e-5)) * R, du1, du2).rgb;
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722)), iris = 1.0 - smoothstep(0.94, 1.10, r);
    // (where it is on the ball, in metres of the rest pose: up and aside of the iris' middle)
    vec3  ru = dFdx(g_people_rest), rv = dFdy(g_people_rest);
    float det = du1.x * du2.y - du1.y * du2.x;
    vec2  at = vec2(0.0);
    if (abs(det) > 1e-20) {
        vec3 pu = (ru * du2.y - rv * du1.y) / det, pv = (rv * du1.x - ru * du2.x) / det;      // (the rest pose's place by u and by v)
        vec2 s = d * R;
        at = vec2(pu.x * s.x + pv.x * s.y, pu.y * s.x + pv.y * s.y);
    }
    // (the iris: a warm one's colour halved and a little deeper, grey and blue as they are; the ring round it dark)
    float warm = clamp((c.r - c.b) / max(c.r, 1e-4), 0.0, 1.0);
    vec3  ic = mix(c, mix(vec3(1.30, 0.94, 0.62) * l, c, 0.35) * 0.80, warm) * (1.0 - 0.45 * smoothstep(0.72, 1.0, r));
    // (2027-01-02: every iris was near black. The cornea is a lens: light from above is gathered on the iris' lower half, which glows - that,
    //  not its colour, is what makes an eye look alive. The pupil stays black.)
    float glow = smoothstep(-0.0030, 0.0062, -at.y) * smoothstep(pup, pup + 0.22, r);
    ic = (ic + vec3(0.012, 0.009, 0.006) * smoothstep(pup, pup + 0.10, r)) * (1.25 + 0.95 * glow);
    // (and a dark brown one is brown, not a second pupil)
    ic *= 1.0 + 1.3 * (1.0 - smoothstep(0.010, 0.055, dot(ic, vec3(0.2126, 0.7152, 0.0722)))) * smoothstep(pup, pup + 0.10, r);
    vec3  wc = mix(vec3(1.05, 0.99, 0.95) * l, c, 0.45) * 0.86;      // (the white)
    g_people_mat = 10;
    g_people_rough = kPeopleCorneaRough;
    // what the lids leave
    float upper = smoothstep(0.0000, 0.0052, at.y), lower = smoothstep(0.0030, 0.0062, -at.y), corner = smoothstep(0.0055, 0.0130, abs(at.x));
    g_people_aux = (1.0 - 0.62 * upper) * (1.0 - 0.25 * lower) * (1.0 - 0.45 * corner);
    return mix(wc * (1.0 - 0.30 * upper), ic * (1.0 - 0.35 * upper), iris);
}
#ifndef PEOPLE_FAR
// CLOTH CLOSE BY (2027-01-02, the owner: "photorealistic"). A garment's picture has a texel of one or two millimetres: nearer than three metres
// a jumper was smooth rubber. What it lacks, at its true size, in the rest pose's metres so that it sits still on the cloth: yarn
// that is a little thicker and lighter here than there (a millimetre, longer along the thread), and the small crumples worn
// cloth has between its folds (two and five centimetres, under a millimetre high). Each goes out before a pixel is half its size.
float people_noise3(vec3 x) {
    vec3 i = floor(x), f = fract(x); f = f * f * (3.0 - 2.0 * f);
    vec4 lo, hi; ch_h3(i, lo, hi);
    return ch_mix3(lo, hi, f);
}
// FOLDS WHERE CLOTH IS PUSHED TOGETHER (2027-01-02): the crook of the elbow, above the cuff, the armpit, the waist, behind the knee, over the shoe. The
// garments' mesh has a point every two or three centimetres, and a jumper had nothing between that and its yarn: smooth as plastic. Rings round the limb
// or the trunk, some four centimetres apart and nine long, a little askew; at elbow and knee as deep as the joint is bent now. Left out on what sits tight.
//   q: the rest pose, canonical metres; loose 0..1 (assets/people_mh/cloth.loose); gives the height in metres, and `deep` 0..1: how far down between two
float people_bent(int base, int bone, vec3 upper, vec3 lower) {      // (how far a joint is bent now: 0 straight .. 1 past a right angle)
    int  a = base + bone * 3;
    vec3 u = vec3(dot(people_rows[a].xyz, upper), dot(people_rows[a + 1].xyz, upper), dot(people_rows[a + 2].xyz, upper));
    vec3 l = vec3(dot(people_rows[a + 3].xyz, lower), dot(people_rows[a + 4].xyz, lower), dot(people_rows[a + 5].xyz, lower));
    return 1.0 - smoothstep(-0.1, 0.95, dot(u, l) * inversesqrt(max(dot(u, u) * dot(l, l), 1e-12)));
}
// RIBBED KNIT (2027-01-02): a collar, a cuff and a hem of a knitted top are strips of their own on the garment's picture, and lay there as smooth as the
// rest. Ribs across the strip some three millimetres apart; a tank top is ribbed all over (its picture held them a texel wide: streaks).
//   at: the place on the garment's tile 0..1; how many ribs a tile's width has there, 0 none
float people_ribs(ivec2 tile, vec2 at) {
    if (tile == ivec2(7, 1)) return 380.0;
    if (tile == ivec2(4, 4)) {
        bool rib = (at.y < 0.062 && at.x > 0.45) || (at.y < 0.14 && at.x < 0.432) || (at.x > 0.615 && at.y > 0.07 && at.y < 0.21)
            || (at.x < 0.186 && at.y > 0.15 && at.y < 0.29) || (at.x > 0.744 && at.y > 0.265 && at.y < 0.403);
        return rib ? 340.0 : 0.0;
    }
    bool rib = (at.y > 0.435 && at.y < 0.478 && at.x < 0.84) || (at.y > 0.90 && at.x < 0.87) || (at.x > 0.73 && at.y > 0.17 && at.y < 0.435);
    return rib ? 600.0 : 0.0;
}
float people_rings(vec3 at, vec3 axis, float along, float side) {
    float n = (people_noise3(at * 11.0 + axis * (along * 17.0) + vec3(5.3 * side, 1.7, 0.0)) - 0.5) * 6.0;
    return exp(-n * n);      // (a round crest: with a sharp one it was folded paper)
}
float people_folds(vec3 q, int base, bool trousers, float loose, out float deep) {
    float s = q.x < 0.0 ? -1.0 : 1.0, t = q.y, h = 0.0;
    vec3  at = vec3(abs(q.x), q.yz);
    deep = 0.0;
    if (trousers) {
        float knee = people_bent(base, s < 0.0 ? 54 : 58, vec3(s * 0.089, -0.993, -0.075), vec3(s * 0.100, -0.994, 0.038));
        float how = 0.10 + exp(-pow((t - 0.53) / 0.07, 2.0)) * mix(0.30, 1.0, smoothstep(-0.10, 0.0, q.z)) * mix(0.35, 1.2, knee)
            + 0.8 * (1.0 - smoothstep(0.16, 0.30, t)) + 0.55 * exp(-pow((t - 0.87) / 0.05, 2.0)) * (1.0 - smoothstep(0.06, 0.22, at.x));
        float n = people_rings(q, vec3(0.0, 1.0, 0.0), t, 0.0);
        h = n * how; deep = (1.0 - n) * how;
    } else {
        const vec3 kUp = vec3(0.660, -0.751, -0.003), kFore = vec3(0.507, -0.482, -0.713);      // (an arm at rest: shoulder to elbow, elbow to wrist)
        vec3  e = at - vec3(0.366, 1.268, 0.019);
        float up = dot(e, kUp), sleeve = smoothstep(-0.11, -0.07, at.x - (0.162 + (1.50 - t) * 0.88)) * step(0.95, t) * smoothstep(-0.33, -0.27, up);
        if (sleeve > 0.0) {
            float fore = smoothstep(-0.03, 0.05, up), along = mix(up, dot(e, kFore), fore);
            float elbow = people_bent(base, s < 0.0 ? 6 : 25, vec3(s * kUp.x, kUp.yz), vec3(s * kFore.x, kFore.yz));
            float how = 0.14 + exp(-along * along / 0.0045) * mix(0.30, 1.0, smoothstep(-0.03, 0.03, dot(e, vec3(-0.197, 0.347, -0.917)))) * mix(0.30, 1.25, elbow)
                + 0.6 * smoothstep(0.10, 0.19, along) + 0.55 * (1.0 - smoothstep(-0.27, -0.20, along));
            float n = people_rings(at, mix(kUp, kFore, fore), along, s);
            h = n * how * sleeve; deep = (1.0 - n) * how * sleeve;
        }
        if (sleeve < 1.0) {
            float how = 0.06 + 0.6 * exp(-pow((t - 1.07) / 0.07, 2.0)) * mix(0.45, 1.0, smoothstep(0.04, 0.14, at.x))
                + 0.6 * smoothstep(0.09, 0.16, at.x) * exp(-pow((t - 1.36) / 0.06, 2.0));
            float n = people_rings(q, vec3(0.0, 1.0, 0.0), t, 0.0);
            h += n * how * (1.0 - sleeve); deep += (1.0 - n) * how * (1.0 - sleeve);
        }
    }
    loose = sqrt(loose);
    deep = min(deep, 1.0) * loose;
    return h * loose * 0.0046;
}
vec3 people_cloth_close(vec3 N, int base, int part, float scale, float loose, inout vec3 rgb) {
    vec3  dx = dFdx(g_people_rest), dy = dFdy(g_people_rest);
    float px = max(length(dx), length(dy));
    if (px > 0.006 || px <= 0.0) return N;
    vec3  p = g_people_rest;
    float worn = 1.0 - smoothstep(0.0025, 0.006, px), h = 0.0;
    // (worn cloth creases along what it hangs on, a crease three times as long as wide: as round as they were it looked painted in water colours)
    // (trunk and arm each have their own, blended at the armhole: one direction turned into the other there gave a patch of hatching)
    vec3  at = vec3(abs(p.x), p.yz) / scale;
    float arm = part == 3 ? 0.0 : smoothstep(-0.11, -0.07, at.x - (0.162 + (1.50 - at.y) * 0.88)) * step(0.95, at.y), c = 0.0;
    if (arm < 1.0) c += (1.0 - arm) * (people_noise3(p * vec3(24.0, 7.7, 24.0) + 3.7) - 0.5);
    if (arm > 0.0) { vec3 hang = vec3(p.x < 0.0 ? -0.605 : 0.605, -0.645, -0.466); c += arm * (people_noise3((p - hang * (dot(p, hang) * 0.68)) * 24.0 + 3.7) - 0.5); }
    h += (sqrt(c * c + 0.004) - 0.2) * -0.0022 * worn;
    float fine = 1.0 - smoothstep(0.0010, 0.0018, px);      // (two centimetres wide, under a millimetre high: nobody sees them from three metres)
    if (fine > 0.0) h += (people_noise3(p * 52.0 + 11.0) - 0.5) * 0.0009 * fine;
    float deep;
    if (loose > 0.02 && worn > 0.0) {
        h += people_folds(p / scale, base, part == 3, loose, deep) * worn;
        rgb *= 1.0 - 0.14 * deep * worn;
    }
    float grain = 0.0;
    float a1 = 1.0 - smoothstep(0.0004, 0.0013, px), a2 = 1.0 - smoothstep(0.0011, 0.0032, px);
    if (a1 > 0.0) grain += (people_noise3(p * vec3(980.0, 330.0, 980.0)) - 0.5) * 0.20 * a1;
    if (a2 > 0.0) grain += (people_noise3(p * vec3(390.0, 120.0, 390.0) + 5.0) - 0.5) * 0.085 * a2;
    rgb *= 1.0 + grain;
    h += grain * 0.00022;
    vec3  wx = dFdx(vWorldPos), wy = dFdy(vWorldPos), r1 = cross(wy, N), r2 = cross(N, wx);
    float det = dot(wx, r1);
    if (abs(det) < 1e-14) return N;
    vec3  g = sign(det) * (clamp(dFdx(h), -0.6 * px, 0.6 * px) * r1 + clamp(dFdy(h), -0.6 * px, 0.6 * px) * r2);
    return normalize(abs(det) * N - g);
}
#endif
vec3 people_mh_surface(int region, vec2 uv, int base, inout vec3 N, vec3 pgu, vec3 pgv, vec3 pTu, vec3 pTv, vec2 pdu1, vec2 pdu2, vec3 p) {
    int  part = region - 16;
    vec4 L0 = people_rows[base + kPeopleLookRow + 0], L1 = people_rows[base + kPeopleLookRow + 1], L2 = people_rows[base + kPeopleLookRow + 2],
         L3 = people_rows[base + kPeopleLookRow + 3], L4 = people_rows[base + kPeopleLookRow + 4];
    if (part <= 1) {                           // skin: the head's, the body's - the identity's tile of the skin atlas
        if (L3.a>3.5 && part==1 && g_people_rest.y<.37) return football_sock(L3.rgb,L2.rgb);
        // (2027-01-01: bare ankles between an officer's or a medic's trousers and his shoes: dark socks, ribbed)
        if (part == 1 && L3.a < -0.5 && L3.a > -3.5 && g_people_rest.y < 0.34) {
            g_people_mat = 11; g_people_rough = 0.9;
            float rib = 0.5 + 0.5 * cos(atan(g_people_rest.z + 0.02, abs(g_people_rest.x) - 0.11) * 46.0);
            return vec3(0.016, 0.018, 0.026) * (0.75 + 0.5 * rib);
        }
        int  id = int(L0.a + 0.5);
        vec2 as = mh_atlas_size(textureSize(u_albedo[kPeopleMhSlot], 0), kMhAtlasW);
        int  cols = max(int(as.x / kMhSkinTile.x), 1);
        vec2 s = kMhSkinTile / as;
        vec2 auv = (vec2(float(id % cols), float(id / cols)) + uv) * s;
        vec4 c = textureGrad(u_albedo[kPeopleMhSlot], auv, pdu1 * s, pdu2 * s);
        vec4 nm = textureGrad(u_normal[kPeopleMhSlot], auv, pdu1 * s, pdu2 * s);
        // (2027-01-02: HAIR THAT IS PAINTED ON - tools/character/head_maps.py, cube_skin.vert. Every cast skin has hair painted on its scalp up to a
        //  hairline of its own; under another haircut it stood out from the cards as a strip of strokes. Forehead there instead: the bare part of
        //  the same picture, turned over at its edges so that it goes on without a seam. Eight chins have a stubble painted on,
        //  square below and coarse: there a plain chin of the cast - all heads share one layout - in the colour of his own cheek.)
        const int kPlainChin = 37;      // (head_maps.py PLAIN's tile, looked after there)
        vec3 hair_on = part == 0 && L0.a - float(id) > 1e-4 ? clamp(vObjectPos, 0.0, 1.0) : vec3(0.0);
        if (hair_on.x > 0.0) {
            vec2 at = vec2(float(id % cols), float(id / cols));
            vec4 bare, bare_nm;
            if (uv.y > 0.335) {
                vec2 plain = vec2(float(kPlainChin % cols), float(kPlainChin / cols));
                bare    = textureGrad(u_albedo[kPeopleMhSlot], (plain + uv) * s, pdu1 * s, pdu2 * s);
                bare_nm = textureGrad(u_normal[kPeopleMhSlot], (plain + uv) * s, pdu1 * s, pdu2 * s);
                bare.rgb *= clamp(textureLod(u_albedo[kPeopleMhSlot], (at + vec2(0.164, 0.39)) * s, 5.0).rgb / max(textureLod(u_albedo[kPeopleMhSlot], (plain + vec2(0.164, 0.39)) * s, 5.0).rgb, vec3(1e-3)), 0.0, 2.0);
            } else {
                // (2027-01-02, "photorealistic": the strip of bare forehead - v 0.247 .. 0.280; from 0.222 on some tiles still have strokes of the
                //  painted hairline in them - was turned over and over up the head: the same red blotch and the same vein five times, a woven
                //  pattern on every high forehead. Now the forehead's own colour goes on upward, evened out the further up, and of the
                //  strip only what is finer than 3 mm is repeated - the pores -, from two places that change about)
                float ux = clamp(uv.x, 0.175, 0.325);
                vec3  broad = 0.5 * (textureLod(u_albedo[kPeopleMhSlot], (at + vec2(ux, 0.257)) * s, 4.5).rgb + textureLod(u_albedo[kPeopleMhSlot], (at + vec2(ux, 0.274)) * s, 4.5).rgb);
                vec3  even  = 0.5 * (textureLod(u_albedo[kPeopleMhSlot], (at + vec2(0.215, 0.266)) * s, 5.0).rgb + textureLod(u_albedo[kPeopleMhSlot], (at + vec2(0.285, 0.266)) * s, 5.0).rgb);
                broad = mix(even, broad, smoothstep(0.17, 0.255, uv.y));
                vec2  t1 = vec2(0.264, 0.248) + (1.0 - abs(1.0 - mod((uv - vec2(0.264, 0.248)) / vec2(0.044, 0.031), 2.0))) * vec2(0.044, 0.031);
                bare_nm = vec4(0.5, 0.5, textureGrad(u_normal[kPeopleMhSlot], (at + t1) * s, pdu1 * s, pdu2 * s).ba);
#ifdef PEOPLE_FAR
                bare = vec4(broad, 1.0);
#else
                vec2  t2 = vec2(0.196, 0.249) + (1.0 - abs(1.0 - mod((uv + vec2(0.0137, 0.0191)) / vec2(0.037, 0.029), 2.0))) * vec2(0.037, 0.029);
                vec3  p1 = textureGrad(u_albedo[kPeopleMhSlot], (at + t1) * s, pdu1 * s, pdu2 * s).rgb / max(textureLod(u_albedo[kPeopleMhSlot], (at + t1) * s, 3.0).rgb, vec3(1e-3));
                vec3  p2 = textureGrad(u_albedo[kPeopleMhSlot], (at + t2) * s, pdu1 * s, pdu2 * s).rgb / max(textureLod(u_albedo[kPeopleMhSlot], (at + t2) * s, 3.0).rgb, vec3(1e-3));
                bare = vec4(broad * mix(vec3(1.0), clamp(mix(p1, p2, smoothstep(0.35, 0.65, people_vnoise(uv * vec2(2048.0, 1024.0) / 31.0))), 0.75, 1.30), 0.55), 1.0);
#endif
            }
            float off = smoothstep(0.0, 0.12, hair_on.x);      // (whole already where the painted hairline thins out: its last strokes stood on the forehead like a comb)
            c.rgb = mix(c.rgb, bare.rgb, off); nm = mix(nm, bare_nm, off);
        }
        // (2027-01-02: MAKE-UP. Many of the cast's women have a dark shade painted all round the eye, made to be seen in a studio's light; with the
        //  hollow's own shade on it every other one had two black eyes. Half of it is left - of the broad shade: the lash line and the skin's grain stay)
        if (part == 0) {
            vec2  e = vec2(abs(uv.x - 0.249) - 0.061, uv.y - 0.348) / vec2(0.046, 0.060);
            float lid = 1.0 - smoothstep(0.45, 1.0, dot(e, e));
            if (lid > 0.0) {
                vec2 at = vec2(float(id % cols), float(id / cols));
                vec3 cheek = textureLod(u_albedo[kPeopleMhSlot], (at + vec2(0.164, 0.39)) * s, 5.0).rgb, shade = textureLod(u_albedo[kPeopleMhSlot], auv, 4.0).rgb;
                c.rgb *= pow(clamp(cheek * 0.92 / max(shade, vec3(1e-3)), 1.0, 6.0), vec3(0.55 * lid));
#ifndef PEOPLE_FAR
                // (THE LASH LINE, 2027-01-02: the roots of a hundred and fifty lashes make the upper lid's edge a dark line, two millimetres of it; the
                //  cards alone were crumbs, and an eye without that edge is a doll's. The lids' edges lie at the same place of every head's picture.
                //  Thicker outward; the lower one faint. Thinner than a pixel it is that much paler.)
                float ex = (abs(uv.x - 0.249) - 0.0595) / 0.0215, pix = 0.7 * (abs(pdu1.y) + abs(pdu2.y));
                float wu = 0.0036 + 0.0010 * clamp(ex, -1.0, 1.0), wl = 0.0026;
                float up = (1.0 - smoothstep(0.45, 1.0, abs(uv.y - 0.3738 - 0.0022 * ex * ex * ex * ex) / (wu + pix))) * (1.0 - smoothstep(0.80, 1.08, abs(ex))) * wu / (wu + pix);
                float lo = (1.0 - smoothstep(0.35, 1.0, abs(uv.y - 0.3893 + 0.0025 * ex * ex * ex * ex) / (wl + pix))) * (1.0 - smoothstep(0.70, 1.05, abs(ex))) * (0.55 + 0.45 * clamp(ex, -1.0, 1.0)) * wl / (wl + pix);
                c.rgb = mix(c.rgb, min(L1.rgb * 0.30 + vec3(0.006), vec3(0.050, 0.034, 0.026)), 0.85 * up + 0.38 * lo);
#endif
            }
        }
        g_people_mat = 4;
        g_people_rough = clamp(nm.b, 0.3, 0.85);
        // (2026-12-08 "skinlit": the map's SPECULAR - a, the MetaHuman material's Specular, 0.5 the usual; the cook puts no
        //  cavity in it - into the G-buffer: the deferred pass takes skin's reflectance from it, people_skin_f0)
        g_people_spec = nm.a;
        vec3 round_n = N;
        N = people_tangent_normal(nm.rg, N, pgu, pgv, 1.0);
        N = people_mh_micro(uv, N, pgu, pgv, pdu1, pdu2);
        // THE DARKEST SKIN (2026-12-10, agent "castfix"; the owner's tour: "a walking beach woman is near BLACK in full sun"). Three
        // of the cast's skin tiles (zuri, mikel, kaia: the darkest preset) have a base colour of 0.04 / 0.013 / 0.008 linear - made
        // for a skin shader whose scattering and sheen give most of what the eye sees of very dark skin; lit here as a surface it
        // is a silhouette in the sun and nothing in the shade (the other tiles: 0.09 .. 0.42). The colour is lifted where it is
        // darker than skin is: x 2.2 at luminance 0.02 and under, nothing from 0.12 up (the hue kept). Lighter tiles
        // are untouched but for their creases and nostrils.
        // (2026-12-10, agent "plight", the review: with the gain on a smoothstep the lifted luminance was NOT monotonic - 0.08 ->
        //  0.1138, 0.09 -> 0.1130, 0.10 -> 0.1125, 0.11 -> 0.1137: everything between 0.07 and 0.12 came out as one tone, so the
        //  pores and creases of the darker tiles (0.09 on average) lost their contrast. The same end points on a curve that
        //  always rises - 0.04 -> 0.075, 0.06 -> 0.093, 0.09 -> 0.108, 0.12 -> 0.12, slope never under 0.3. Only the colour
        //  changes: the specular (the map's own, g_people_spec), the roughness and the normal are untouched, and the lighting
        //  pass and the denoiser's guides read the same lifted colour from the G-buffer.)
        float sl = dot(c.rgb, vec3(0.2126, 0.7152, 0.0722));
        float lt = clamp((sl - 0.02) / 0.10, 0.0, 1.0);
        vec3 skin = c.rgb * (1.0 + 1.2 * pow(1.0 - lt, 1.5));
        // (the hair that grows here, its roots and short strands on the skin: under a beard's cards, and where a haircut begins)
        if (part == 0 && max(hair_on.y, hair_on.z) > 0.0) {
            float grown = max(hair_on.y, hair_on.z);
            // (texels a pixel; the head's picture has 3 a millimetre. 2027-01-02: by the distance and the round head, not by the picture's own slope: that is one
            //  number a triangle, and the grain on a shorn head went out in rings, triangle row by triangle row)
            vec3  to_eye = scene.camera_pos.xyz - vWorldPos;
            float dist_eye = max(length(to_eye), 0.05);
            float px = 3000.0 * dist_eye * 2.0 / (scene.viewport.y * length(vec3(scene.lp_vp[0].y, scene.lp_vp[1].y, scene.lp_vp[2].y))) / max(abs(dot(round_n, to_eye)) / dist_eye, 0.3);
            vec2  way = hair_on.z > hair_on.y ? vec2(0.75, 0.42) : vec2(0.62, 0.36);      // (on the scalp 0.16 drew strokes of a centimetre)
            vec2  tx = uv * vec2(2048.0, 1024.0);
#ifdef PEOPLE_FAR
            const float roots = 0.5;
#else
            float roots = 0.5 + 0.65 * (people_vnoise(tx * way) - 0.5) * (1.0 - smoothstep(0.8, 2.5, px)) + 0.60 * (people_vnoise(tx * way * 0.38 + 17.0) - 0.5) * (1.0 - smoothstep(2.0, 6.0, px));
#endif
            float cover = smoothstep(0.0, 1.0, grown * 1.25 + (roots - 0.5) * 1.1 * (1.0 - grown * 0.6) * smoothstep(0.0, 0.15, grown));
#ifndef PEOPLE_FAR
            cover *= 1.0 - (hair_on.z > hair_on.y ? 0.75 : 0.38) * people_vnoise(tx * (hair_on.z > hair_on.y ? vec2(0.80, 0.42) : vec2(0.9)) + 5.0) * (1.0 - smoothstep(1.5, 4.5, px));      // (skin between shorn hairs, and between a day's growth on a jaw)
#endif
            // (fair and grey: short hairs over skin are never lighter than it - a grey stubble was shaving foam - and show less)
            const vec3 lw = vec3(0.2126, 0.7152, 0.0722);
            vec3  tone = people_hair_tone(L1.rgb) * 0.9;
            // (and take its colour: what one sees between and through them is skin. In the hair's own grey, a fair man's shorn head was a rubber cap)
            float light = dot(tone, lw), most = 0.72 * dot(skin, lw), thin = smoothstep(0.35, 1.3, light / max(most, 1e-4));
            skin = mix(skin, mix(tone * min(1.0, most / max(light, 1e-4)), skin * 0.66, 0.60 * thin), 0.80 * cover * mix(1.0, 0.70, thin));
            g_people_rough = mix(g_people_rough, 0.74, 0.8 * cover);
            g_people_spec *= 1.0 - 0.55 * cover;      // (short hairs break the skin's shine: with it a shorn head was a purple cap under the sky)
        }
        if (L4.a > 0.0 && any(notEqual(L0.xyz, vec3(0)))) {
            float freckles = part == 0 ? mod(people_rows[base + kPeopleLookRow + 5].a, 2.0) : 0.0;      // (the rest of it is the shoes')
            skin = portrait_skin(skin, L1.a - 1.0, freckles, uv, max(length(pdu1),length(pdu2)), L4.a);
        }
        if (part == 1 && nm.a > 0.68) {
            float nail;
            skin = people_nails(skin, nm.a, people_rows[base + kPeopleLookRow + 5].a, nail);
            g_people_rough = mix(g_people_rough, 0.30, nail);
            return skin;
        }
#ifndef PEOPLE_FAR
        if (part == 1) {
            float pix = length(fwidth(g_people_rest)) * 0.7, pack = people_rows[base + kPeopleLookRow + 5].a;
            skin = limb_skin(skin, L4.a > 0.0 ? g_people_rest / L4.a : g_people_rest, people_hair_tone(L1.rgb) * 0.8, people_limb_hair(pack), L0.a, pix);
        }
#endif
        return living_skin(skin, L4.a > 0.0 ? g_people_rest / L4.a : g_people_rest, part == 0 && L4.a > 0.0 ? 1.0 : 0.0, length(fwidth(g_people_rest)));
    }
    vec2 cloth = uv * 8.0, cloth_fw = (abs(pdu1) + abs(pdu2)) * 8.0;
    // THE WARDROBE'S SECOND PAGE (2026-12-09, agent cast2): a file's wardrobe v counts in the atlas' WIDTH (8192 texels = 1), so the
    // atlas can grow downward past its first square (make_mh_people.py WAT_H) without a single file cooked again: v is
    // scaled here by width / height (1 for a square atlas, as before).
    {
        vec2 wsz = vec2(textureSize(u_albedo[kPeopleMhSlot + 1], 0));
        float vs = wsz.x / wsz.y;
        uv.y *= vs; pdu1.y *= vs; pdu2.y *= vs;
#ifdef PEOPLE_FAR
        if (part == 6) {
            g_people_mat = 10; g_people_rough = kPeopleCorneaRough; g_people_aux = 0.55;      // (a pixel or two: in the lids' shade)
            return textureGrad(u_albedo[kPeopleMhSlot + 1], uv, pdu1, pdu2).rgb * 0.75;
        }
#endif
        if (part == 6 && (scene.lp_flags.x & 4096) == 0) return people_mh_eye(u_albedo[kPeopleMhSlot + 1], uv, vec2(16.0, 16.0 / vs), N, pgu, pgv * vs, pdu1, pdu2);      // (VIBE_OLD_EYES=1: flat, below)
    }
    // (BROWS AND LASHES, 2027-01-02: their hairs are a tenth of a millimetre and drawn several times that. From half a metre off a pixel is wider than a hair:
    //  a brow was hatching in pencil, lashes were clots. `fine_far` 0..1: lashes are read that much softer and cover what hairs that thin do; a brow's hairs
    //  differ less in shade and let more of the brow painted under them through - read softer as well it fell apart into crumbs)
    float fine_far = 0.0;
    if (part == 5 || part == 8) fine_far = smoothstep(0.0003, 0.0009, length(fwidth(vWorldPos)));
    float wide = part == 8 ? 1.0 + 1.8 * fine_far : 1.0;
    vec4 c = textureGrad(u_albedo[kPeopleMhSlot + 1], uv, pdu1 * wide, pdu2 * wide);
    vec4 nm = textureGrad(u_normal[kPeopleMhSlot + 1], uv, pdu1, pdu2);
#ifndef PEOPLE_FAR
    // A TRIANGLE ACROSS TWO PARTS OF THE PICTURE (2027-01-02): where a garment was thinned out over a seam some have their corners in different
    // parts, and everything in between lay squeezed on a few millimetres: light dashes and wedges, 4454 triangles in 165 garments. Cloth has
    // 600 - 1200 texels a metre; with six times as many it is one of those, and plain cloth.
    const vec3 wx = dFdx(vWorldPos), wy = dFdy(vWorldPos);
    if ((part == 2 || part == 3 || part == 12) && 1.588 * (dot(pdu1, pdu1) + dot(pdu2, pdu2)) > dot(wx, wx) + dot(wy, wy)) {      // (8192 / 6500, squared)
        const vec4 about = textureLod(u_albedo[kPeopleMhSlot + 1], uv, 6.0);      // (a printed cloth: its own colours hereabouts)
        c = about.a > 0.5 ? vec4(vec3(0.76), 1.0) : vec4(about.rgb, 0.0); nm = vec4(0.5, 0.5, 0.8, nm.a);
    }
    const ivec2 tile = ivec2(uv * vec2(8.0, 12.0));      // (the wardrobe's tiles)
    // (the tank top's picture: a row of white dots along its edge, undyed, and streaks beyond it that its straps reach into)
    if (part == 2 && tile == ivec2(7, 1)) {
        c = vec4(min(c.rgb, vec3(0.80)), 1.0);
        vec2  lean = textureGrad(u_normal[kPeopleMhSlot + 1], uv, pdu1 * 8.0 + vec2(0.0008, 0.0), pdu2 * 8.0 + vec2(0.0, 0.0008)).rg - 0.5;
        float beyond = smoothstep(0.03, 0.09, length(lean));
        c.rgb = mix(c.rgb, vec3(0.70), beyond);
        nm.rgb = mix(nm.rgb, vec3(0.5, 0.5, 0.8), beyond);
    }
    // A PRINTED CAMOUFLAGE HAS EDGES (2027-01-02): the jacket's and the trousers' pictures have a texel for every two millimetres, and close by
    // the blots ran into one another like water colours. What differs from round about differs more.
    if (part == 10 && tile.y == 6 && (tile.x == 4 || tile.x == 5)) {
        const vec3 about = textureGrad(u_albedo[kPeopleMhSlot + 1], uv, pdu1 + vec2(0.0006, 0.0), pdu2 + vec2(0.0, 0.0006)).rgb;
        c.rgb = clamp(c.rgb + 1.15 * (c.rgb - about), about * 0.45, about * 1.8);
    }
    // CHECKS AND STRIPES ARE WOVEN IN (2027-01-02): what is dyed and what is not ends at a thread. The shirt's picture has a texel for every
    // millimetre and a bit, and from a metre off its checks ran into one another over four pixels. Near by the edge is a pixel wide.
    if (part == 2 && ((tile.y == 7 && (tile.x == 1 || tile.x == 2 || tile.x == 5 || tile.x == 6)) || (tile.y == 9 && tile.x == 4))) {      // (the tiles with a woven pattern: make_mh_people.py)
        vec2 wsz = vec2(textureSize(u_albedo[kPeopleMhSlot + 1], 0)), q = uv * wsz - 0.5, m = (abs(pdu1) + abs(pdu2)) * wsz;
        if (max(m.x, m.y) < 1.0)
            c.a = textureLod(u_albedo[kPeopleMhSlot + 1], (floor(q) + 0.5 + clamp((fract(q) - 0.5) / max(m, vec2(0.05)) + 0.5, 0.0, 1.0)) / wsz, 0.0).a;
    }
#endif
    // (a worker's hard hat: smooth plastic, the shell's own shape, a few dull scuffs)
    if (part == 12 && L3.a < -1.5) {
        g_people_mat = 1;
        g_people_rough = mix(0.30, 0.46, people_vnoise(g_people_rest.xy * 60.0 + g_people_rest.z * 37.0));
        return L2.rgb;
    }
    if (part == 2 || part == 3 || part == 12 || part == 10 || part == 11) {     // garments: cloth (the sheen), their own normal map
        g_people_mat = part == 11 ? 1 : 11;
        // (the INSIDE of a garment, seen under a loose hem or in a sleeve's mouth: the body closes it off, next to no light
        //  gets there - lit as an outside it was a row of white specks along the hem against a bright room)
        // (2027-01-02: at the neck the light does come in; less dark there. And light goes through thin cloth: the lighting knows an
        //  inside by its roughness, kPeopleInside, and gives it that - a cuff's mouth was a black hole)
        const bool lining = part != 11 && !gl_FrontFacing;
        if (lining) c.rgb *= mix(0.60, 0.80, smoothstep(1.36, 1.48, g_people_rest.y / (L4.a > 0.0 ? max(L4.a, 0.5) : 1.0)));
        g_people_rough = lining ? kPeopleInside : clamp(nm.b, 0.3, 0.95);
        // (THREADS, 2026-12-25: under a light that only grazes the cloth - somebody before a lit window - each thread of a coarse
        //  linen was lit on one flank and black on the other: smears down pale trousers. A yarn is round and furry and passes light
        //  on. What is finer than ~8 texels of the map counts for less than half; folds and seams are as they were.)
#ifndef PEOPLE_FAR
        if (part != 11) {
            vec2 broad = textureGrad(u_normal[kPeopleMhSlot + 1], uv, pdu1 * 8.0 + vec2(0.0015, 0.0), pdu2 * 8.0 + vec2(0.0, 0.0015)).rg;
            nm.rg = mix(broad, nm.rg, 0.42);
        }
#else
        if (part != 11) nm.rg = mix(vec2(0.5), nm.rg, 0.6);
#endif
#ifndef PEOPLE_FAR
        if (part == 2 && (tile == ivec2(7, 1) || tile == ivec2(4, 4) || tile == ivec2(5, 2) || tile == ivec2(6, 3) || tile == ivec2(0, 6) || tile == ivec2(4, 8))) {
            vec2  lean = nm.rg - 0.5;
            nm.rg = 0.5 + lean * min(1.0, 0.16 / max(length(lean), 1e-4));      // (beside each piece of the pattern the picture is filled up with steep slopes: none of that at a seam)
            float ribs = people_ribs(tile, fract(uv * vec2(8.0, 12.0)));
            if (ribs > 0.0) {
                float t = uv.x * 8.0 * ribs, seen = 1.0 - smoothstep(0.22, 0.50, (abs(pdu1.x) + abs(pdu2.x)) * 8.0 * ribs), a = 6.2831853 * fract(t);
                float deep = tile == ivec2(7, 1) ? 0.45 : 0.85;      // (fine and shallow all over a top, deep in an edge)
                nm.rg = vec2(0.5 + 0.24 * deep * seen * cos(a), 0.5);
                c.rgb *= 1.0 - 0.20 * deep * mix(0.5, 0.5 - 0.5 * sin(a), seen);
            }
        }
#endif
        N = people_tangent_normal(nm.rg, N, pgu, pgv, 1.0);
#ifndef PEOPLE_FAR
        if (part != 11) N = people_cloth_close(N, base, part, L4.a > 0.0 ? max(L4.a, 0.5) : 1.0, part == 3 ? L0.g : L0.r, c.rgb);
#endif
        if (!gl_FrontFacing) N = -N;
        if (part == 3 && ivec2(uv * vec2(8.0, 12.0)) == ivec2(3, 1)) {
            int swim = people_swim(people_rows[base + kPeopleLookRow + 5].a);
            if (swim > 0) {
                g_people_rough = lining ? kPeopleInside : 0.72;
                vec3 p = L4.a > 0.0 ? g_people_rest / L4.a : g_people_rest;
                return swim_trunks(p, swim, length(fwidth(p)) * 0.7) * (lining ? 0.7 : 1.0);
            }
        }
        if (L3.a>1.5 && part==11)
            return training_shoe(L3.a>2.5,L2.rgb,clamp(.65+dot(c.rgb,vec3(.30,.74,.16)),.65,1.18));
        // The General's jacket and jeans have baked colours (part 10).
        // Keep their folds, with the shirt and lapels in rest coordinates.
        if (L4.a == -5.0 && part != 11) {
            float fold = clamp(0.52 + dot(c.rgb, vec3(1.6, 2.8, 0.6)), 0.35, 1.65);
            vec3 cloth = L2.rgb;
            if (g_people_rest.z < 0.015 && g_people_rest.y > 1.14) {
                float x = abs(g_people_rest.x);
                float y = g_people_rest.y - 1.14;
                float edge = x - y * 0.23;
                float aa = 0.004;
                float lapel = smoothstep(0.0, 0.08, y) * (1.0 - smoothstep(0.04, 0.05, edge));
                cloth *= 1.0 + lapel * 0.55;
                vec3 shirt = mix(vec3(0.18, 0.025, 0.036), L3.rgb, smoothstep(0.018, 0.024, x));
                cloth = mix(shirt, cloth, smoothstep(-aa, aa, edge));
            }
            return cloth * fold;
        }
        // (2026-12-11, agent "uniform": A FIELD UNIFORM'S WEB BELT - L3.a -4, an outfit's "belt 1" (player_body.cpp
        //  people_mh_player_look): olive webbing round the waist at the police belt's height, on whatever is worn there (the
        //  made jacket is an own-coloured garment, part 10), a dull metal buckle at the front - the model faces -Z)
        if ((part == 2 || part == 3 || part == 10) && L3.a < -3.5 && abs(g_people_rest.y - 1.005) < 0.024) {
            if (g_people_rest.z < 0.0 && abs(g_people_rest.x) < 0.030 && abs(g_people_rest.y - 1.005) < 0.020) { g_people_rough = 0.40; g_people_mat = 1; return vec3(0.20, 0.20, 0.18); }
            g_people_rough = 0.85; g_people_mat = 11;
            return vec3(0.070, 0.078, 0.042) * (0.85 + 0.15 * step(0.5, fract(g_people_rest.y * 420.0)));      // (the webbing's ribs)
        }
        if (part == 11) return people_shoe_dye(c.rgb, people_rows[base + kPeopleLookRow + 5].a);
        // (2027-01-01: A UNIFORM'S TROUSERS whatever the cloth was: who wore jeans under a uniform's shirt was an officer in washed
        //  blue denim. The garment's own folds and seams stay, in the force's navy or the ambulance's green; belt and bands as below.)
        bool duty = part == 10 && L3.a < -0.5 && L3.a > -3.5 && g_people_rest.y < 1.07;
        // (2027-01-02: A SOLDIER'S VEST, POUCHES AND HELMET COVER are olive drab. Their picture has cream webbing on black mesh, thirty to one: black
        //  and white blocks across the chest. One tile of the wardrobe's: webbing 0.16, mesh 0.035, as weathered nylon is.)
        if (part == 10 && ivec2(uv * vec2(8.0, 12.0)) == ivec2(3, 6)) {
            const float much = dot(c.rgb, vec3(0.30, 0.59, 0.11));
            return (vec3(0.78, 0.80, 0.47) + 0.25 * c.rgb / max(much, 0.01)) * (0.030 + 0.26 * much);
        }
        if (part == 10 && !duty) return c.rgb;
        if (duty && L3.a < -2.5 && abs(g_people_rest.y - 1.005) < 0.026) { g_people_rough = 0.45; g_people_mat = 1; return vec3(0.018, 0.018, 0.02); }
        if (duty) {
            if (L3.a > -2.5 && max(step(abs(g_people_rest.y - 0.33), 0.026), step(abs(g_people_rest.y - 0.22), 0.026)) > 0.5) { g_people_rough = 0.32; g_people_mat = 1; return vec3(0.62, 0.63, 0.62); }
            float fold = clamp(sqrt(dot(c.rgb, vec3(0.30, 0.59, 0.11)) / 0.11), 0.55, 1.45);
            return (L3.a < -2.5 ? vec3(0.024, 0.029, 0.052) : L3.a < -1.5 ? vec3(0.030, 0.034, 0.050) : vec3(0.030, 0.095, 0.045)) * fold;
        }
        // (2026-12-08, mh4c: a tinted garment's a = how much of the person's colour; where it is 0 - a print, a trim,
        //  stitching, a zipper, buttons - the rgb is the garment's own colour; the cook, make_mh_people.py "THE PERSON'S COLOURS")
        // (2026-12-09, agent cast2: a paramedic's and a worker's uniform - L3.a -1 / -2, player_body.cpp UNIFORMS - has the reflective
        //  bands round the jacket and the trousers at the MakeHuman uniform's heights: every MetaHuman file is on the canonical scale)
        if ((part == 2 || part == 3) && L3.a < -0.5 && L3.a > -2.5) {
            float band = part == 2 ? max(step(abs(g_people_rest.y - 1.20), 0.030), int(L2.a + 0.5) == 9 ? 0.0 : step(abs(g_people_rest.y - 1.03), 0.030))
                                   : max(step(abs(g_people_rest.y - 0.33), 0.026), step(abs(g_people_rest.y - 0.22), 0.026));
            if (band > 0.5) { g_people_rough = 0.32; g_people_mat = 1; return vec3(0.62, 0.63, 0.62); }
        }
        // (2026-12-10, agent "cops": A POLICE OFFICER - L3.a -3, player_body.cpp UNIFORMS - the owner saw officers "dressed as
        //  civilians": a plain shirt over dark trousers is what half the street wears. Marked as police: a band of reflective
        //  yellow and blue squares, two rows, round the chest (and the sleeves where they pass it), and a black duty belt at the
        //  waist on whichever garment is there. Heights on the canonical scale, as the bands above.)
        if ((part == 2 || part == 3) && L3.a < -2.5) {
            if (abs(g_people_rest.y - 1.005) < 0.026) { g_people_rough = 0.45; g_people_mat = 1; return vec3(0.018, 0.018, 0.02); }     // (the belt: leather)
            if (part == 2 && abs(g_people_rest.y - 1.215) < 0.042) {
                float round_m = atan(g_people_rest.x, g_people_rest.z) * 0.16;                                     // (metres round the chest, about)
                float chk = mod(floor(round_m / 0.042) + floor((g_people_rest.y - 1.173) / 0.042), 2.0);
                g_people_rough = 0.32; g_people_mat = 1;
                return chk < 0.5 ? vec3(0.80, 0.66, 0.03) : vec3(0.015, 0.035, 0.20);
            }
        }
        vec3 dye = part == 2 ? L3.rgb : part == 3 ? L4.rgb : L2.rgb;
        if (L3.a>1.5 && (part==2 || part==3)) {
            g_people_rough=.76;
            dye=training_dye(L3.a>2.5,part==2,dye,L2.rgb);
        }
        if (part == 2 && L2.a > .5) {
            vec3 accent = people_rows[base + kPeopleLookRow + 5].rgb;
            dye = fabric_dye(int(L2.a + .5), dye, accent, cloth, cloth_fw);
        }
        return mix(c.rgb, c.r * 2.0 * dye, c.a);
    }
    float k = people_hash(gl_FragCoord.xy + vec2(float(scene.rt_flags.w & 63) * 3.17, 0.0));
    if (part == 4 || part == 5 || part == 8) {     // cards: the coverage dithered (the temporal filter softens it), kept as the mip shrinks
        float lod = log2(max(max(length(pdu1 * 8192.0), length(pdu2 * 8192.0)), 1.0));
        // Preserve the density of scalp cards as their alpha is averaged in
        // smaller mips. Brows and lashes keep their separate coverage.
        float coverage = c.a * (1.0 + 0.25 * lod);
        // (2027-01-02: THE LASHES' picture was made smaller than a lash is thick - its hairs cover a fifth to a third of a texel, and nearly
        //  all of them fell under the threshold below: nobody had lashes, only a crumb here and there. A hair thinner than a pixel is a
        //  part of it, so lashes and brows take the whole range of thresholds)
        if (part == 8) coverage *= mix(1.8, 0.95, fine_far);
        float beard = 0.0;                          // (hair on the chin and the lip)
        if (part == 4) {
            coverage *= 1.0 + 0.20 * smoothstep(0.0,3.0,lod);
            // (a moustache or a beard on the chin: the skin shows between the hairs - it was a black patch)
            // (who has no size of his own there - a uniform, the player - is on the canonical scale)
            vec3 q = g_people_rest / (L4.a > 0.0 ? max(L4.a, 0.5) : 1.0);
            beard = step(abs(q.x), 0.075) * step(q.z, -0.045) * step(q.y, 1.725);
            coverage *= mix(1.0, mix(0.72, 1.0, smoothstep(0.8, 3.0, lod)), beard);
            if (beard < 0.5) k = mix(k,0.5,smoothstep(1.0,4.0,lod)*0.58);
#ifndef PEOPLE_FAR
            // (2027-01-02: WHERE A HAIRCUT BEGINS over the forehead and the temples, hairs come out of the skin one by one, short and fine ones first. The
            //  cards began there all at once with their full cover: the edge of a wig, in sawteeth)
            float front = (1.0 - beard) * smoothstep(-0.015, -0.050, q.z) * smoothstep(1.735, 1.760, q.y) * (1.0 - smoothstep(1.5, 4.0, lod));
            coverage *= mix(1.0, smoothstep(-0.05, 0.34, nm.a + 0.22 * (c.g - 0.5)), 0.9 * front);
            // (how near that line, engine/hair_line.h: hair by hair fewer, by each one's own number. Cards lie six deep there, so half of each is no
            //  thinner to look at: one hair in thirty at the very edge, one in six half a centimetre in.
            //  And toward a lock's end, where its hairs are of all lengths: a metre off, each ended in one piece, cut out of paper)
            float line = people_cavity() * (1.0 - beard) * smoothstep(-0.015, -0.050, q.z) * smoothstep(1.735, 1.760, q.y);
            float most = max(0.86 * pow(line, 0.4), 0.84 * smoothstep(0.55, 1.0, nm.a) * (1.0 - beard));
            if (most > 0.02) {
                vec2  hairs = uv * vec2(8192.0 / 1.6, 8192.0 / 14.0) * exp2(-floor(lod));      // (a pixel or two wide, ten long)
                float own = mix(people_vnoise(hairs), people_vnoise(hairs * 0.5), fract(lod));
                coverage *= smoothstep(most - 0.08, most + 0.08, own);
            }
#endif
        }
        // (2026-12-24, the owner: "make the models super nice": close by the strands' soft edges are kept - with a narrow band of
        //  thresholds a lock was a slab cut out with scissors, a brow a black bar. Far off the band is the old one: calm.)
        float soft = 0.22 * (1.0 - smoothstep(1.0, 3.0, lod));
        if (part != 4 || beard > 0.5) soft = 0.23;      // (a beard's edge on the cheek: thin hairs, not black crumbs)
        if (clamp(coverage,0.0,1.0) * (part == 5 ? mix(0.54, 0.40, fine_far) : 1.0) < mix(0.25 - soft, 0.75 + soft, k)) discard;
        if (part == 4) {
            g_people_mat = 9;
            g_people_rough = kPeopleHairRough;
            // (the inside of the hair - a lock's back over the shoulder, the hair behind the neck - turned toward the eye and
            //  darkened as the head shades it, as the old cards: the cards carry the head shell's normal, cube_skin.vert)
            float inside = 1.0;
            vec3 Vh = normalize(scene.camera_pos.xyz - vWorldPos);
            float nv = dot(N, Vh);
            if (nv < 0.0) { N = normalize(N - 2.0 * nv * Vh); inside = mix(1.0, 0.62, smoothstep(0.0, 0.4, -nv)); }
            vec2 d = nm.rg * 2.0 - 1.0;                  // (the strand, root to tip, in the atlas' x right / y down)
            if (dot(d, d) < 0.04) d = vec2(0.0, 1.0);
            vec3 T = d.x * pTu + d.y * pTv;
            T -= N * dot(T, N);
            T = dot(T, T) > 1e-12 ? normalize(T) : vec3(0.0, -1.0, 0.0);
            // (2026-12-24: each card caught the light by its own direction alone - short and curly hair was a patchwork of orange
            //  and grey. Half of it is the way the hair falls down the head there: neighbours shine together.)
            vec3 fall = vec3(0.0, -1.0, 0.0) + N * N.y;
            if (dot(fall, fall) > 0.02) {
                fall = normalize(fall);
                T = normalize(T * (dot(T, fall) < 0.0 ? -1.0 : 1.0) + 0.8 * fall * smoothstep(0.02, 0.25, 1.0 - N.y * N.y));
            }
            // STRANDS (2027-01-02, the owner: "work on shaders of hair, so it's realistic looking"). A lock was one colour with one band of
            // light straight across it: painted wood. Now every hair of the picture has a number of its own (hair_tiles.py: g). By it the
            // scales of its skin lean a little further or less toward the tip, so the band of light breaks up hair by hair, and by it
            // it has more pigment or less: a head of hair is never one brown, and grey hair is white hairs among dark ones. Further off the
            // numbers average out (the mips), and the lock is as even as one sees it there.
            float own = c.g, lean = (own - 0.5) * 0.36 * (1.0 - smoothstep(1.5, 3.5, lod));
#ifndef PEOPLE_FAR
            // (GLINTS, 2027-01-02: from a metre off those numbers have averaged out already, every hair of a lock lay the same way and the sun lit the lock
            //  as one smooth patch, grey-brown on black hair, beside a lock without any. So also by wisps that are always a pixel or two wide and some
            //  forty long, whatever the distance: each leans its own way, toward the tip and to the side)
            float glints = (1.0 - smoothstep(3.0, 3.9, lod)) * (1.0 - beard);
            if (glints > 0.0) {
                vec2  wisps = uv * vec2(8192.0 / 1.8, 8192.0 / 42.0) * exp2(-floor(lod));
                float w = mix(people_vnoise(wisps), people_vnoise(wisps * 0.5), fract(lod));      // (the same numbers at a whole step of the distance: no seam there)
                lean += 0.62 * (w - 0.5) * glints;
                T = normalize(T + cross(N, T) * (0.40 * (abs(fract(w * 3.0) * 2.0 - 1.0) - 0.5) * glints));
            }
#endif
            N = normalize(N + T * lean);
            T = normalize(T - N * dot(T, N));
            g_people_T = T;
            // (a beard is hairs of several shades, lighter ones among them, and darker between the tufts: in one tone it was a felt patch)
            float tuft = beard > 0.0 ? mix(0.80, 1.12, people_vnoise(g_people_rest.xy * 260.0)) : 1.0;
            return c.r * 2.0 * people_hair_pigment(people_hair_tone(L1.rgb), own, nm.a) * inside * tuft;
        }
        g_people_mat = kPeoplePlain;      // (brow and lash cards: a person's pixel, lit plain - people_gbuf.glsl)
        g_people_rough = 0.65;
        // (2026-12-10, agent "brows": the brows were the hair's colour x 0.6 - but the hair itself is drawn well above its colour
        //  (the strand lobes, people_light.glsl), so mid-brown hair came with near-black brows. A brow is a little darker than
        //  the hair AS SEEN and still the hair's hue: dark hair's colour x 1.9, going to x 0.85 for fair hair (red 0.3 up) -
        //  brown 0.076 -> 0.14 (was 0.046), black 0.012 -> 0.023, blond 0.35 -> 0.30. And three quarters of the cards'
        //  coverage: single hairs over the shade painted under them, not a dotted bar. The lashes stay deep.)
        // (2027-01-02: each hair of a brow its own shade and pigment too, as on the head - people_hair_pigment)
        if (part == 5) return people_hair_pigment(people_hair_tone(L1.rgb), mix(c.g, 0.5, 0.6 * fine_far), 0.3) * mix(1.0, c.r * 2.0, mix(0.7, 0.25, fine_far)) * mix(1.3, 0.85, smoothstep(0.03, 0.30, L1.r)) + vec3(0.004);      // (1.3, was 1.9: the hair itself is drawn darker since, and a dark head had a fair one's brows)
        return L1.rgb * 0.30 + vec3(0.006);
    }
    if (part == 6) {                           // the eyes: the MetaHuman's own iris and white, wet
        g_people_mat = 10;
        g_people_aux = 1.0;
        g_people_rough = kPeopleCorneaRough;
        return c.rgb;
    }
    if (part == 9) {                           // the far hair's helmet: the hair's colour
        g_people_mat = 9;
        g_people_rough = kPeopleHairRough;
        vec3 T = vec3(0.0, -1.0, 0.0) - N * (-N.y);
        g_people_T = dot(T, T) > 1e-6 ? normalize(T) : vec3(1.0, 0.0, 0.0);
        return L1.rgb * 0.85;
    }
    g_people_mat = kPeoplePlain;               // teeth (a person's pixel, lit plain - people_gbuf.glsl)
    g_people_rough = 0.25;
    // (2026-12-08, agent "nadia": the rig's teeth picture is yellow-green; in a talk's close-up under the bar's warm light
    //  the front teeth read olive - 40 % of its colour taken out)
    vec3 a = mix(c.rgb, vec3(dot(c.rgb, vec3(0.299, 0.587, 0.114))), 0.4) * 0.85;
    people_in_mouth(max(people_cavity(), 0.22), a);      // (the front teeth too, 2027-01-02: as a plain surface they had the shade of outdoor skin - two black blocks behind the lips)
    return a;
}

#ifndef PEOPLE_LIVING
// A RACE DRIVER'S HELMET (region 13; tools/character/make_race_helmet.py, player_body.cpp): the shell has no picture - visor, bands and
// trim are drawn from the place on it (metres from its middle: x aside, y up, the face to -z), sharp at any distance. `paint`, `band`: the car's.
vec3 people_race_helmet(vec3 N, bool padding, vec3 paint, vec3 band) {
    g_people_mat = kPeoplePlain;
    vec3  q = g_people_rest - vec3(0.0, 0.056, -0.022);
    float px = max(max(length(dFdx(q)), length(dFdy(q))), 0.0004);
    if (padding) { g_people_rough = 0.9; return vec3(0.012); }
    float a = abs(atan(q.x, -q.z)), k = a * a / 1.7;
    float top = 0.042 + 0.006 * k - q.y, d = min(min(q.y + 0.038 + 0.012 * k, top), (1.32 - a) * 0.13);      // (into the visor)
    float visor = smoothstep(-px, px, d), seal = smoothstep(-px, px, d + 0.005);
    // the paint: a band over the crown, one that rises from the chin to the back with a dark line under it
    #define RH_BAND(e) smoothstep(-px, px, e)
    float crown = RH_BAND(0.021 - abs(q.x)) * RH_BAND(q.y - 0.030), rise = q.y - 0.012 - 0.42 * q.z;
    float side = RH_BAND(0.014 - abs(rise)) * (1.0 - crown), line = RH_BAND(0.003 - abs(rise + 0.022)) * (1.0 - crown);
    vec3  col = mix(paint, band, max(crown, side));
    col = mix(col, vec3(0.012, 0.016, 0.030), line);
    float dark = max(RH_BAND(min(0.030 - abs(q.x), 0.008 - abs(q.y + 0.094))) * step(q.z, 0.0), RH_BAND(-0.142 - q.y));                // (the vent in the chin bar, the edge at the neck)
    #undef RH_BAND
    dark = max(dark, seal);
    col = mix(col, vec3(0.010), dark);
    g_people_rough = mix(0.20, 0.55, dark);
    if (visor > 0.0) {
        // (mirrored glass: a little of the sky or the road in it, bronze going to blue)
        vec3 r = reflect(normalize(vWorldPos - scene.camera_pos.xyz), N);
        vec3 glass = mix(vec3(0.060, 0.028, 0.010), vec3(0.020, 0.045, 0.085), smoothstep(-0.15, 0.55, r.y)) * (0.35 + 0.65 * smoothstep(-0.4, 0.9, r.y));
        glass = mix(glass, band * 0.8, smoothstep(-px, px, 0.013 - top));       // (the strip against the sun)
        col = mix(col, glass, visor);
        g_people_rough = mix(g_people_rough, 0.08, visor);
    }
    return col;
}

vec3 people_surface_base(sampler2D atlas, vec2 vuv, int base, inout vec3 N, vec3 p) {
    int   region = int(floor(vuv.x * 0.25));
    vec2  uv = vec2(vuv.x - 4.0 * float(region), vuv.y);
    vec3  pTu, pTv, pgu, pgv; vec2 pdu1, pdu2;
    people_uv_frame(uv, N, pTu, pTv, pgu, pgv, pdu1, pdu2);
    if (region >= 16) return people_mh_surface(region, uv, base, N, pgu, pgv, pTu, pTv, pdu1, pdu2, p);
    vec4  t = texture(atlas, uv);
    g_people_mat = 1;
    g_people_rough = 0.85;
    if (region == 0) return t.rgb;
    vec4 L0 = people_rows[base + kPeopleLookRow + 0], L1 = people_rows[base + kPeopleLookRow + 1],
         L2 = people_rows[base + kPeopleLookRow + 2], L3 = people_rows[base + kPeopleLookRow + 3],
         L4 = people_rows[base + kPeopleLookRow + 4], L5 = people_rows[base + kPeopleLookRow + 5];
    if (region == 1) {
        if (L5.a>3.5 && g_people_rest.y<.37) return football_sock(L3.rgb,L2.rgb);
        // SKIN: the detail of the younger or the older texture, the person's own tone; hair and
        // beard painted where they grow (the mask in the skin's texture space)
        vec2 suv = uv;
        if (L0.a > 0.5) suv = people_tile_uv(uv, kSkinYoung, kSkinSize, L0.a > 1.5 ? kSkinFemale : kSkinOld, kSkinSize);
        vec3 d = (L0.a > 0.5 ? texture(atlas, suv).rgb : t.rgb) * 2.0;
        // THE FACE (2026-12-07): the head's island from the faces' own texture - twice the atlas' texels, its
        // relief (pores, creases), its roughness (oily forehead and nose, wet lips), its cavity.
        vec2 tsk = (vec2(uv.x, 1.0 - uv.y) - kSkinYoung) / kSkinSize;          // (the skin's own uv, v up)
        vec2 fuv = people_face_uv(tsk, L0.a > 1.5 ? 2 : (L0.a > 0.5 ? 1 : 0));
        vec4 fn = vec4(0.5, 0.5, -1.0, 1.0);
        bool face = fuv.x >= 0.0 && scene.people_info.y < 0.5;
        bool p2s = scene.people_info.y < 0.125;          // (round two - VIBE_OLD_PEOPLE_LIGHT=1: as before)
        // PEOPLE2-5: THE SEAM ROUND THE FACE'S PICTURE. Inside the head's island the colour, relief and roughness are the
        // faces' own texture, outside the atlas' skin: two pictures of a different finish met in a line across the
        // scalp and the temples (on a shaved head a glossy cap with an edge). The last 6 % of the island fades into the
        // atlas' skin (fw: 1 inside, 0 at the edge).
        float fw = 1.0;
        vec3  d_atlas = d;
        if (face) {
            vec2 g1 = pdu1 / kSkinSize / kFaceRect.zw * vec2(0.25, 1.0), g2 = pdu2 / kSkinSize / kFaceRect.zw * vec2(0.25, 1.0);
            d = textureGrad(u_albedo[kPeopleFaceSlot], fuv, g1, g2).rgb * 2.0;
            fn = textureGrad(u_normal[kPeopleFaceSlot], fuv, g1, g2);
            if (p2s) {
                vec2 fr = (tsk - kFaceRect.xy) / kFaceRect.zw;
                fw = smoothstep(0.0, 0.06, min(min(fr.x, 1.0 - fr.x), min(fr.y, 1.0 - fr.y)));
                d = mix(d_atlas, d, fw);
            }
        }
        vec3 alb = d * L0.rgb;
        vec3 m = texture(atlas, people_tile_uv(uv, kSkinYoung, kSkinSize, kMaskT, kMaskSize)).rgb;
        m = pow(max(m, vec3(0.0)), vec3(1.0 / 2.2));           // (stored as data, sampled as colour)
        // a strand of hair, a pore: noise at the texel scale of the skin (about 0.3 mm on a face)
        vec2  q = uv * kAtlas * 2.0;          // (the texel scale of the young tile; a woman's is the same size)
        float n = people_hash(floor(q)), n2 = people_hash(floor(q * 0.5) + 17.0);
        float scalp = m.r * L1.a, beard = max(m.g * L2.a, m.b * max(L3.a, L2.a));
        float stub = max(m.g, m.b) * L4.a + m.r * (L1.a < 0.05 ? 0.35 : 0.0);      // (shaved: the scalp shows the dark of the roots)
        vec3  hc = L1.rgb;
        // a cropped head of hair or a beard: the colour of the hair over the skin, thinner at the edge
        float cover = clamp(max(scalp, beard), 0.0, 1.0);
        float dense = smoothstep(0.15, 0.85, cover) * mix(0.75, 1.0, n);
        alb = mix(alb, hc * mix(0.7, 1.15, n2), dense * 0.92);
        alb *= 1.0 - clamp(stub, 0.0, 1.0) * 0.45 * mix(0.6, 1.0, n) * (1.0 - dense);
        // cavities (the darker detail of the texture) hold less oil: rougher
        float cav = clamp(dot(d, vec3(0.333)), 0.4, 1.3);
        g_people_rough = face ? fn.b : clamp(0.50 + (1.0 - cav) * 0.35, 0.35, 0.8);     // (the face: its own map)
        if (face && p2s) g_people_rough = mix(clamp(0.50 + (1.0 - cav) * 0.35, 0.35, 0.8), fn.b, fw);
        g_people_rough = mix(g_people_rough, 0.72, dense);
        g_people_mat = dense > 0.6 ? 9 : 4;
        if (p2s) {
            // PEOPLE2-6: A SHAVED HEAD IS NOT A GLOSSY CAP. The scalp's skin under the roots of shaved hair is broken by
            // them - stubble scatters the highlight - and has the roots' blue-grey under it: rougher (0.66) and a little
            // cooler where the scalp mask says hair grows and was shaved (it read as a polished dome).
            float shaven = m.r * (1.0 - smoothstep(0.0, 0.35, L1.a)) * (1.0 - dense);
            g_people_rough = mix(g_people_rough, 0.66, shaven);
            alb *= mix(vec3(1.0), vec3(0.90, 0.93, 0.98), shaven);
            // PEOPLE2-7: SKIN'S MICRO FINISH. Pores and fine lines break skin's oily sheen into a fine mottle (one even
            // gloss over a whole face or arm is what reads as plastic): the roughness varies +-0.07 at the pores' scale,
            // and a slower +-0.05 (oilier and drier patches) - only the highlight shows it.
            float pn = people_vnoise(q * 0.5) - 0.5, pb = people_vnoise(q * 0.03 + 5.0) - 0.5;
            g_people_rough = clamp(g_people_rough + pn * 0.14 + pb * 0.10, 0.28, 0.9);
        }
        // PEOPLE-5: skin was as bright as paper (its tone x the detail x 2: an albedo of 0.7 and more) - in
        // shade a face glowed beside a wall. Skin reflects 30 - 55 % at its lightest.
        bool pfx = scene.people_info.y < 0.5;        // (VIBE_PEOPLE_FLAT=1: as before)
        if (pfx) alb *= 0.84;
        // PEOPLE-9: skin is not one colour - blood shows where it is thin and in every hollow (redder,
        // a little darker), and no two patches are the same; its pores and lines turn the light.
        if (pfx) {
            // (2026-12-07: the mottling and the hollows' redness halved - with the relief guessed from the colour at x3
            //  a sunlit leg was blotches; the relief is BAKED now: the face's own map, the body's tile of the atlas'
            //  normal maps - make_people.py skin_relief)
            float mt = people_vnoise(suv * kAtlas / 46.0) * 0.6 + people_vnoise(suv * kAtlas / 11.0) * 0.4;
            alb *= mix(vec3(0.993, 1.0, 1.003), vec3(1.025, 0.982, 0.97), mt);
            alb *= mix(vec3(1.0), vec3(1.02, 0.965, 0.95), clamp((1.0 - cav) * 1.6, 0.0, 1.0) * (1.0 - dense));
            if (g_people_mat == 4) {
                vec3 Na = people_atlas_normal(suv, N, pgu, pgv, pdu1, pdu2, 1.0);
                N = face ? (fw < 0.999 ? normalize(mix(Na, people_tangent_normal(fn.rg, N, pgu, pgv, 1.0), fw))
                                       : people_tangent_normal(fn.rg, N, pgu, pgv, 1.0))
                         : Na;
            }
        }
        if (g_people_mat == 9) {                 // (painted hair: the strands taken to run down the head)
            vec3 T = vec3(0.0, -1.0, 0.0) - N * (-N.y);
            g_people_T = dot(T, T) > 1e-6 ? normalize(T) : normalize(cross(N, vec3(1.0, 0.0, 0.0)));
        }
        people_in_mouth(people_cavity(), alb);       // (the lips' inside)
        return alb;
    }
    // garments: cloth (material 11 - the sheen in deferred_lighting.frag), a weave close by
    // (PEOPLE-10: the folds and seams painted into a garment's picture, as relief - then the weave)
    // (3: at 7 a T-shirt looked like rough plaster)
    // (2026-12-07, "clothes look like crumpled plastic": the relief guessed from the painted picture at x3 made every
    //  painted fold a deep crease. Now each garment's OWN normal map - MakeHuman's, in the atlas' normal maps; the
    //  vest's, the shoes' too - and nothing guessed.)
    if (((region >= 2 && region <= 4) || region == 8 || region == 9) && scene.people_info.y < 0.5) N = people_atlas_normal(uv, N, pgu, pgv, pdu1, pdu2, 1.0);
    if (L5.a>1.5) {
        if (region==9) return training_shoe(L5.a>2.5,L2.rgb,clamp(t.r*2.0,.48,1.18));
        if (region==3 || region==4) {
            g_people_mat=11; g_people_rough=.76;
            N=people_weave(uv,N,pgu,pgv,pdu1,pdu2);
            return t.r*2.0*training_dye(L5.a>2.5,region==3,region==3 ? L3.rgb : L4.rgb,L2.rgb);
        }
    }
    if (region == 2) { g_people_rough = 0.88; g_people_mat = 11; N = people_weave(uv, N, pgu, pgv, pdu1, pdu2); return t.rgb * L2.rgb; }
    if (region == 3) { g_people_rough = 0.86; g_people_mat = 11; N = people_weave(uv, N, pgu, pgv, pdu1, pdu2); return t.r * 2.0 * L3.rgb; }
    if (region == 4) { g_people_rough = 0.80; g_people_mat = 11; N = people_weave(uv, N, pgu, pgv, pdu1, pdu2); return t.r * 2.0 * L4.rgb; }
    if (region == 5 || region == 6) {
        // HAIR CARDS, BROWS: the coverage dithered (the temporal filter makes it soft; no blending)
        float k = people_hash(gl_FragCoord.xy + vec2(float(scene.rt_flags.w & 63) * 3.17, 0.0));
        // PEOPLE2-4 (round two): the coverage kept as the texture shrinks - a mip level averages a strand with the gap
        // beside it and the card thinned out a level at a time (at 3 m the crown was half holes onto the layer under).
        // Each mip level above the first adds a quarter (the usual coverage-keeping scale for alpha-tested foliage).
        float ca = t.a;
        if (scene.people_info.y < 0.125) {
            float lod = log2(max(max(length(pdu1 * kAtlas), length(pdu2 * kAtlas)), 1.0));
            ca = clamp(t.a * (1.0 + 0.25 * lod), 0.0, 1.0);
        }
        if (ca < mix(0.25, 0.75, k)) discard;
        g_people_mat = region == 5 ? 9 : kPeoplePlain;
        g_people_rough = region == 5 ? kPeopleHairRough : 0.7;
        // (round two: a card's normal is the head's shell's now - cube_skin.vert PEOPLE2-3. Where the shell faces away from
        //  the eye this is the INSIDE of the hair - the back of a lock over the shoulder, the hair behind the neck: it is
        //  turned toward the eye (mirrored across the view) and darkened as the head shades it, not lit as the back of
        //  the head would be - a hard black block)
        float inside = 1.0;
        if (region == 5 && scene.people_info.y < 0.125) {
            vec3 Vh = normalize(scene.camera_pos.xyz - vWorldPos);
            float nv = dot(N, Vh);
            if (nv < 0.0) { N = normalize(N - 2.0 * nv * Vh); inside = mix(1.0, 0.62, smoothstep(0.0, 0.4, -nv)); }
        }
        if (region == 5) g_people_T = people_hair_tangent(atlas, uv, N, pTu, pTv, pdu1, pdu2);
        // PEOPLE-11: a head of hair is locks of slightly different shades, and darker where the strands
        // are packed (the dark of the card's picture) - it was one flat colour
        float lock = people_vnoise(vec2(uv.x * kAtlas.x / 9.0, uv.y * kAtlas.y / 140.0));
        float deep = smoothstep(0.55, 0.15, t.r);
        if (scene.people_info.y > 0.5) { lock = 0.556; deep = 0.0; }
        return t.r * 2.0 * L1.rgb * (region == 6 ? 0.75 : mix(0.80, 1.16, lock) * mix(1.0, 0.72, deep) * inside);
    }
    if (region == 13) return people_race_helmet(N, uv.x > 0.5, L1.rgb, L5.rgb);
    if (region == 7) return people_eye(atlas, uv, N, pgu, pgv, pdu1, pdu2, L5.rgb);   // THE EYE: wet; the iris the person's colour, seen through the cornea
    // PEOPLE2-8: LEATHER (round two): shoes (9) and the boots of the gear (8, below the shins) had one plain gloss.
    // Leather is a fine pebbled grain - a bump at the grain's scale, faded out before it is under two pixels - and a
    // finish that is not one: polished on the toe and the creases' crowns, duller in the creases and where it is
    // scuffed (roughness 0.36 .. 0.66 by a slow noise and the grain). The rest of the gear (vest, webbing, helmet
    // cover) is woven: the cloth's sheen (material 11).
    bool p2g = scene.people_info.y < 0.125;
    if ((region == 9 || (region == 8 && p.y < 0.28)) && p2g) {
        vec2  gq = uv * kAtlas * 1.6;
        vec2  fwg = (abs(pdu1) + abs(pdu2)) * kAtlas * 1.6;
        float fade = 1.0 - smoothstep(0.3, 0.6, max(fwg.x, fwg.y));
        float g0 = people_vnoise(gq), gx = people_vnoise(gq + vec2(0.35, 0.0)), gy = people_vnoise(gq + vec2(0.0, 0.35));
        if (fade > 0.0 && dot(pgu, pgu) > 1e-12 && dot(pgv, pgv) > 1e-12) {
            vec3 eu = normalize(pgu - N * dot(pgu, N)), ev = normalize(pgv - N * dot(pgv, N));
            N = normalize(N - 0.35 * fade * ((gx - g0) * eu + (gy - g0) * ev) / 0.35);
        }
        float scuff = people_vnoise(uv * kAtlas / 24.0);
        g_people_rough = clamp(mix(0.36, 0.62, scuff) + (g0 - 0.5) * 0.08, 0.3, 0.7);
        g_people_mat = 1;
        if (region == 9) return t.r * 2.0 * mix(vec3(0.030, 0.028, 0.026), vec3(0.20, 0.11, 0.055), L5.a) * mix(0.92, 1.05, g0);
        return t.rgb * L2.rgb * mix(0.92, 1.05, g0);
    }
    if (region == 8) {
        // (not the helmet - steel under paint - nor a hard hat)
        if (p2g && p.y < 1.45 && people_rows[base + kPeopleLookRow + 3].a > -1.5) { g_people_rough = 0.80; g_people_mat = 11; N = people_weave(uv, N, pgu, pgv, pdu1, pdu2); }
        else g_people_rough = 0.72;
        return t.rgb * L2.rgb;
    }
    if (region == 9) { g_people_rough = 0.5; return t.r * 2.0 * mix(vec3(0.030, 0.028, 0.026), vec3(0.20, 0.11, 0.055), L5.a); }
    if (region == 10) {
        // TEETH, TONGUE, EYELASHES (2026-12-07; the faces' texture, its fourth column - make_people.py FACEX)
        vec4  c = texture(u_albedo[kPeopleFaceSlot], uv);
        vec2  px = vec2(uv.x, 1.0 - uv.y) * kFaceTex;                      // (texels, rows up)
        g_people_mat = kPeoplePlain;      // (lashes and teeth: a person's pixel, lit plain; the tongue below is skin)
        if (px.x >= 3584.0 && px.y < 1024.0) {
            // the lashes: their coverage dithered as the brows', the hair's colour much deepened
            float k = people_hash(gl_FragCoord.xy + vec2(float(scene.rt_flags.w & 63) * 3.17, 0.0));
            if (pow(c.r, 1.0 / 2.2) < mix(0.25, 0.75, k)) discard;      // (coverage stored as data, read as colour)
            g_people_rough = 0.6;
            return L1.rgb * 0.30 + vec3(0.008);
        }
        // (inside the mouth: the light comes in only through the lips' opening - 2026-12-07, the face shapes: an open
        //  jaw showed the tongue lit as the cheek, and it read as stuck out: people_in_mouth, by the depth baked per vertex.)
        vec3 a;
        if (px.y >= 1024.0) { g_people_rough = 0.22; a = c.rgb * 0.92; }    // teeth: enamel (plain: no light under it)
        else { g_people_mat = 4; g_people_rough = 0.32; a = c.rgb * 0.85; }  // the tongue: wet
        people_in_mouth(people_cavity(), a);
        return a;
    }
    return t.rgb;
}
#endif
