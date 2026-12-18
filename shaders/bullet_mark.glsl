// Bullet impacts in the footprint's local frame. +x is the tangential flight direction.
// ID order matches bullet_mark::Surface. One projection covers the pit, lip and debris.
const int bmFirst = 32, bmSoil = 0, bmStone = 1, bmMetal = 2, bmWood = 3,
          bmGlass = 4, bmPlastic = 5, bmAsphalt = 6, bmSand = 7, bmPaint = 8;

GdLook bullet_surface(int mat, vec2 q, float seed, float coverage, vec3 base, vec3 N, vec3 X, vec3 Z) {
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
    float dip = 0.;
    vec3 radial = X*ray.x + Z*ray.y;
    if (mat == bmPaint || mat == bmMetal || mat == bmPlastic) {
        // The narrow torn edge catches a highlight. Its surrounding dimple
        // changes the normal of the original paint all the way to the shoulder.
        float bore = r * (1. + .53*edge);
        float pit = 1. - smoothstep(.124,.165,bore);
        float tear = 1. - smoothstep(.182,.245,d);
        float flake = 1. - smoothstep(.27,.34,d + .18*(grain-.5));
        float press = 1. - smoothstep(.20,.74,d);
        vec3 bare = mat == bmPlastic ? vec3(.115,.108,.103) : vec3(.49,.50,.52);
        vec3 primer = mix(base*.32,vec3(.16,.147,.125),.55);
        vec3 steel = bare * (.48 + .68*grain + .31*facet);
        vec3 dent = base * (1. - .43*press);
        o.col = mix(mix(mix(dent,primer,flake),steel,tear),vec3(.002,.0025,.003),pit);
        o.rgh = mix(mix(.36,.67,flake),mat == bmPlastic ? .72 : .28,tear);
        o.rgh = mix(o.rgh,.97,pit);
        dip = press * (-.32 + .22*(coarse-.5)) + tear*.86 - pit*.59;
        o.a = max(max(pit,tear),max(flake*.94,press*.73));
    } else if (mat == bmSoil || mat == bmSand) {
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
        float pit = 1. - smoothstep(.092,.16,d);
        o.col = mix(vec3(.39,.21,.093)*(.58+.92*splinter),vec3(.012,.006,.003),pit);
        o.a = max(pit,1.-smoothstep(.19,.42,cut));
        dip = -.46 + .65*(splinter-.5);
    } else {
        // Brittle masonry. Faceted spall, crooked fractures with different
        // lengths, aggregate exposed between a light edge and the dark cavity.
        bool road = mat == bmAsphalt;
        float pit = 1. - smoothstep(.078,.132,d);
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
        o.col = mix(colour,vec3(.006,.004,.003),max(pit,crack*.82));
        o.a = max(max(chip,lip),max(crack,max(speck*.54,dust*.38)));
        dip = lip*.41 - chip*(.32+.54*facet);
        o.rgh = .93;
    }
    o.a *= coverage * (1.-smoothstep(.71,1.,r));
    o.nn = normalize(N + radial*dip + (Z*ray.x-X*ray.y)*(.24*(grain-.5)));
    return o;
}
