// Bullet impacts in the footprint's local frame. +x is the tangential flight direction.
// ID order matches bullet_mark::Surface. One projection covers the pit, lip and debris.
const int bmFirst = 32, bmSoil = 0, bmStone = 1, bmMetal = 2, bmWood = 3,
          bmGlass = 4, bmPlastic = 5, bmAsphalt = 6, bmSand = 7, bmPaint = 8;

// A facade may be in front of its collision plane. The projection axis
// follows the original shot through cladding. Undo its in-plane component
// before measuring the footprint and keep the surface normal perpendicular.
vec3 bm_local(vec3 r, vec3 x, vec3 y, vec3 z, out vec3 normal) {
    normal = normalize(cross(x,z));
    float h = dot(r,normal)/dot(y,normal);
    vec3 inPlane = r - h*y;
    return vec3(dot(inPlane,x)/dot(x,x),h,dot(inPlane,z)/dot(z,z));
}

// Heights in bore radii. The throat, chipped lip and pressed shoulder form
// one continuous surface. A negative height is behind the receiver.
float bm_height(float r, vec3 profile) {
    float wall = smoothstep(.49, 1.18, r);
    float lip = smoothstep(.94, 1.47, r) * (1. - smoothstep(1.47, 2.26, r));
    return -profile.x * (1. - wall) + profile.y * lip
           - profile.z * (1. - smoothstep(1.6, 3.95, r));
}

// Follow the view ray from the crest down to the first visible part of the
// bore. Hold the fracture scale fixed along this short ray. This also keeps
// the outer edge still while the bottom moves behind the near wall.
float bm_intersect(vec2 uv, vec2 slope, vec3 profile) {
    float top = profile.y, stepH = (top + profile.x + profile.z) / 12.;
    float hi = top, lo = top;
    for (int i = 1; i <= 12; ++i) {
        lo = top - stepH * float(i);
        if (lo <= bm_height(length(uv + slope*lo), profile)) break;
        hi = lo;
    }
    for (int i = 0; i < 4; ++i) {
        float mid = (hi + lo) * .5;
        if (mid > bm_height(length(uv + slope*mid), profile)) hi = mid;
        else lo = mid;
    }
    float above = hi - bm_height(length(uv + slope*hi), profile);
    float below = bm_height(length(uv + slope*lo), profile) - lo;
    return mix(lo,hi,clamp(below/max(above + below,1e-6),0.,1.));
}

// V points to the viewer. Axes A and B have their physical half lengths,
// including any stretch along a glancing strike. shift is along V in metres.
GdLook bullet_surface(int mat, vec2 q, float seed, float coverage, vec3 base, vec3 N,
                      vec3 A, vec3 axis, vec3 B, vec3 V, float pixels, out float shift) {
    shift = 0.;
    GdLook o;
    o.a = 0.; o.col = base; o.rgh = .9; o.nn = N; o.wet = 0.;
    float r = length(q);
    if (r >= 1. || coverage <= .001) return o;
    vec2 offset = vec2(seed, fract(23.41*seed))*41.7;
    vec2 ray = q / max(r,.001);
    float coarse = gd_vn(q*5.7 + offset);
    float grain = gd_vn(q*24. + offset);
    float facet = gd_vn(ray*3.4 + offset);
    float edge = .48*(facet-.5) + .36*(coarse-.5) + .16*(grain-.5);
    float d = r * (1. + edge);
    bool sheet = mat == bmPaint || mat == bmMetal || mat == bmPlastic;
    bool loose = mat == bmSoil || mat == bmSand;
    float radius = sheet ? .178 : loose ? .145 : mat == bmWood ? .129 : .151;
    radius *= 1. - (sheet ? .42 : .69) * edge;
    float rz = length(B), aspect = rz / length(A);
    vec3 X = normalize(A), Z = normalize(B);
    float viewCos = dot(V,axis);
    float detail = smoothstep(4.,14.,pixels) * smoothstep(.06,.26,viewCos);
    vec2 uv = q / radius;
    float t = length(uv);
    float relief = 0.;
    vec3 reliefNormal = N;
    if (detail > 0. && t < 4.) {
        vec3 profile = sheet ? vec3(1.38,.34,.19) : loose ? vec3(.90,.23,.04) :
                       mat == bmWood ? vec3(1.60,.26,.06) : vec3(1.31,.18,.09);
        profile.y *= .62 + .64*facet + .22*grain;
        float inv = 1. / max(.30,viewCos);
        vec2 slope = vec2(dot(V,X)*aspect,dot(V,Z)) * inv * detail;
        relief = bm_intersect(uv,slope,profile);
        uv += slope * relief;
        t = length(uv);
        shift = relief * radius * rz * inv * detail;
        // The radial derivative includes the reversal on the outside of the
        // raised lip. Use the actual aspect ratio when turning it into a normal.
        float gradient = (bm_height(t+.035,profile)-bm_height(t-.035,profile))/.07;
        vec2 dir = uv / max(.001,t);
        vec3 outward = X*(dir.x*aspect) + Z*dir.y;
        reliefNormal = normalize(axis - outward*gradient + (Z*dir.x-X*dir.y)*(.33*(grain-.5)));
    }
    float dip = 0.;
    vec3 radial = X*ray.x + Z*ray.y;
    if (sheet) {
        // The narrow torn edge catches a highlight. Its surrounding dimple
        // changes the normal of the original paint all the way to the shoulder.
        float tear = 1. - smoothstep(.182,.245,d);
        float flake = 1. - smoothstep(.27,.34,d + .18*(grain-.5));
        float press = 1. - smoothstep(.20,.74,d);
        vec3 bare = mat == bmPlastic ? vec3(.115,.108,.103) : vec3(.49,.50,.52);
        vec3 primer = mix(base*.32,vec3(.16,.147,.125),.55);
        vec3 steel = bare * (.48 + .68*grain + .31*facet);
        vec3 dent = base * (1. - .43*press);
        o.col = mix(mix(dent,primer,flake),steel,tear);
        o.rgh = mix(mix(.36,.67,flake),mat == bmPlastic ? .72 : .28,tear);
        dip = press * (-.32 + .22*(coarse-.5)) + tear*.86;
        o.a = max(tear,max(flake*.94,press*.73));
    } else if (loose) {
        // Excavated earth, a broken collar and scattered grains. Neutral tint
        // on the pre-lit terrain keeps the sand, grass or mud underneath.
        float bowl = 1. - smoothstep(.10,.36,d);
        float hole = 1. - smoothstep(.04,.18,d);
        float ridge = smoothstep(.17,.33,d) * (1.-smoothstep(.34,.55,d));
        float crumbs = smoothstep(.60,.80,grain) * smoothstep(.26,.64,coarse);
        float shade = 1. - .79*bowl - .17*hole + (.23 + .60*grain)*ridge + .45*crumbs;
        vec3 earth = mat == bmSand ? vec3(1.,.96,.84) : vec3(.84,.63,.46);
        o.col = base * earth * shade * (.76 + .46*grain);
        o.a = max(1.-smoothstep(.34,.76,d),crumbs);
        dip = ridge*.54 - bowl*.75;
        o.rgh = .98;
    } else if (mat == bmWood) {
        vec2 st = q*vec2(.65,1.8);
        float splinter = gd_vn(st*vec2(4.,25.)+offset);
        float cut = length(st) + .29*(splinter-.5);
        o.col = vec3(.39,.21,.093)*(.58+.92*splinter);
        o.a = 1.-smoothstep(.19,.42,cut);
        dip = -.46 + .65*(splinter-.5);
    } else {
        // Brittle masonry. Faceted spall, crooked fractures with different
        // lengths, aggregate exposed between a light edge and the dark cavity.
        bool road = mat == bmAsphalt;
        float chip = 1. - smoothstep(.232,.309,d + .11*(grain-.5));
        float lip = smoothstep(.14,.29,d) * (1.-smoothstep(.30,.42,d));
        float sectors = 5. + floor(seed*3.);
        float kink = gd_vn(q*13. + offset*3.);
        float phase = atan(q.y,q.x+.00001)*(.159155*sectors) + seed*8. +
                      .28*(coarse-.5) + .13*(kink-.5) + .044*(grain-.5);
        float reach = gd_h21(vec2(mod(floor(phase+.5),sectors),seed*42.));
        float dist = abs(fract(phase+.5)-.5) * r / sectors;
        float crack = (1.-smoothstep(.00052,.0026,dist)) * (1.-smoothstep(.17+.46*reach,.32+.56*reach,r));
        crack *= smoothstep(.10,.29,r) * (.66+.34*grain);
        float speck = smoothstep(.71,.83,grain) * smoothstep(.41,.70,coarse);
        float dust = 1.-smoothstep(.27,.76,d);
        vec3 stone = mix(base,vec3(.37,.32,.26),road ? .16 : .61);
        vec3 exposed = stone*(.51 + .8*grain + .53*facet);
        vec3 colour = mix(base,exposed*(1. + lip*.39),max(dust,speck));
        colour = mix(colour,exposed*(.36 + .41*coarse + .36*kink),chip);
        o.col = mix(colour,vec3(.006,.004,.003),crack*.82);
        o.a = max(max(chip,lip),max(crack,max(speck*.54,dust*.38)));
        dip = lip*.41 - chip*(.32+.54*facet);
        o.rgh = .93;
    }
    // The lip hides the near wall at grazing angles. Deep recesses lose
    // skylight and specular response, even on pre-lit ground and glossy paint.
    float inside = 1. - smoothstep(.90,1.30,t);
    float floorMask = 1. - smoothstep(.48,.78,t);
    float rim = smoothstep(.99,1.36,t) * (1.-smoothstep(1.45,1.97,t));
    float inner = 1. - smoothstep(1.28,1.72,t);
    vec3 cut = sheet ? (mat == bmPlastic ? vec3(.19,.16,.13) : vec3(.46,.45,.43)) :
               mat == bmWood ? vec3(.41,.21,.08) : loose ? base : mix(base,vec3(.30,.26,.20),.47);
    float cavity = smoothstep(-1.26,.075,relief);
    float light = mix(.13,.75,cavity) * (.52 + .66*grain + .22*facet);
    vec3 wall = mix(cut*light,vec3(.0015,.0012,.001),floorMask);
    // Keep an opaque hole when the projection is too small to trace.
    wall = mix(wall,vec3(.003,.002,.0015),inside*(1.-detail));
    o.col = mix(o.col,wall,inner);
    o.col = mix(o.col,cut*(.72 + .81*grain + .32*facet),rim*(sheet ? .92 : .64));
    o.rgh = mix(o.rgh, .98, inside);
    o.a = max(o.a,max(inner,rim*.92)) * coverage * (1.-smoothstep(.71,1.,r));
    vec3 outer = normalize(N + radial*dip + (Z*ray.x-X*ray.y)*(.24*(grain-.5)));
    o.nn = normalize(mix(outer,reliefNormal,detail*(1.-smoothstep(2.2,3.98,t))));
    return o;
}
