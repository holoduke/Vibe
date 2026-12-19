// Registration plates. Distances are in plate heights, with a different
// width for letters and digits. Cover the strokes analytically close up
// and converge on the mean ink coverage as the lettering gets subpixel.
float regLine(vec2 p, vec2 a, vec2 b) {
    vec2 v = b - a;
    return length(p - a - v * clamp(dot(p - a, v) / dot(v, v), 0.0, 1.0));
}

float regBowl(vec2 p, float y, float halfHeight) {
    vec2 q = abs(p - vec2(0,y)) - vec2(.052,halfHeight-.097);
    return abs(length(max(q,vec2(0))) + min(max(q.x,q.y),0.0) - .097);
}

// Centre lines of 0..9 and A B C E F H K L N P R S T U X Y.
float regStroke(vec2 p, uint id) {
    const vec2 tl = vec2(-.149,.287), tr = vec2(.149,.287);
    const vec2 bl = vec2(-.149,-.287), br = vec2(.149,-.287);
    const vec2 l = vec2(-.149,0), r = vec2(.149,0);
    if (id == 0u) return regBowl(p,0.,.287);
    if (id == 1u) return min(regLine(p,vec2(.036,-.287),vec2(.036,.287)),regLine(p,vec2(-.105,.18),vec2(.036,.287)));
    if (id == 2u) {
        float a = regBowl(p,.138,.149);
        if (p.y < .175 && p.x < .05) a = 1.;
        return min(a,min(regLine(p,vec2(.135,.062),bl),regLine(p,bl,br)));
    }
    if (id == 3u) {
        float d = regBowl(vec2(p.x,abs(p.y)),.1435,.1435);
        return max(d,min(-p.x-.026,.209-abs(p.y)));
    }
    if (id == 4u) return min(regLine(p,vec2(.088,-.287),vec2(.088,.125)),
        min(regLine(p,vec2(.033,.287),vec2(-.16,-.090)),regLine(p,vec2(-.16,-.09),vec2(.17,-.09))));
    if (id == 5u || id == 21u) {
        float d = max(regBowl(p,-.1435,.1435),min(-p.x-.026,.212+p.y));
        if (id == 5u) return min(d,min(regLine(p,tl,tr),min(regLine(p,tl,l),regLine(p,l,vec2(0)))));
        return min(d,max(regBowl(p,.1435,.1435),min(p.x-.026,.212-p.y)));
    }
    if (id == 6u || id == 9u) {
        if (id == 9u) p = -p;
        return min(regBowl(p,-.1435,.1435),max(regBowl(p,0.,.287),min(p.x,.216-p.y)));
    }
    if (id == 7u) return min(regLine(p,tl,tr),regLine(p,tr,vec2(-.073,-.287)));
    if (id == 8u || id == 11u) {
        float d=regBowl(vec2(p.x,abs(p.y)),.1435,.1435);
        return id == 8u ? d : min(d,regLine(p,tl,bl));
    }
    if (id == 10u) return min(regLine(vec2(abs(p.x),p.y),vec2(.165,-.287),vec2(.012,.287)),
                               regLine(p,vec2(-.10,-.085),vec2(.10,-.085)));
    if (id == 12u) return max(regBowl(p,0.,.287),min(.18-abs(p.y),p.x));
    if (id == 22u) return min(regLine(p,tl,tr),regLine(p,vec2(0,.287),vec2(0,-.287)));
    if (id == 23u) return min(regLine(vec2(abs(p.x),p.y),tr,r), max(regBowl(p,0.,.287),p.y));
    if (id == 24u) return regLine(abs(p),vec2(0),tr);
    if (id == 25u) return min(regLine(vec2(abs(p.x),p.y),tr,vec2(0)),regLine(p,vec2(0),vec2(0,-.287)));
    float left = regLine(p,tl,bl);
    if (id == 13u || id == 14u) {
        float d = min(left,min(regLine(p,tl,tr),regLine(p,l,vec2(.092,0))));
        return id == 13u ? min(d,regLine(p,bl,br)) : d;
    }
    if (id == 15u || id == 18u) return min(min(left,regLine(p,tr,br)),id == 15u ? regLine(p,l,r) : regLine(p,tl,br));
    if (id == 16u) return min(left,min(regLine(p,tr,vec2(-.149,-.053)),regLine(p,vec2(-.03,.076),br)));
    if (id == 17u) return min(left,regLine(p,bl,br));
    float d = min(left,regBowl(p,.1435,.1435));
    return id == 20u ? min(d,regLine(p,vec2(.01,0),br)) : d;
}

vec3 registrationPlate(vec2 uv, uint code) {
    bool rear = uv.x > 1.5;
    vec2 p = (uv - vec2(rear ? 2.5 : .5, .5)) * vec2(4.32,1.);
    float aa = max(.001, .5 * max(fwidth(p.x),fwidth(p.y)));
    vec3 ink = vec3(.009,.013,.018);
    if (uv.x < -.5) return ink;
    vec3 base = rear ? vec3(.94,.53,.035) : vec3(.87,.90,.86);
    if (aa > .54) return base * .62;
    vec2 edge = abs(p) - vec2(2.01,.35);
    float rim = length(max(edge,vec2(0))) + min(max(edge.x,edge.y),0.);
    float enamel = 1. - smoothstep(.095-aa,.095+aa,rim);
    float stroke;
    if (p.x < -1.70) {
        // Blue island strip with a white compass star and a pair of waves.
        vec2 q = p - vec2(-1.895,.108);
        vec2 a = abs(q);
        float star = min(a.x+.24*a.y,a.y+.31*a.x) - .042;
        float waves = abs(abs(q.y + .302 + .017*sin(28.*q.x)) - .038) - .012;
        float badge = 1. - smoothstep(-aa,aa,min(star,waves));
        base = mix(vec3(.012,.075,.32),vec3(.95),badge);
        stroke = 1.;
    } else if (p.x < -.536) {
        bool first = p.x < -1.04;
        uint letter = first ? code / 160000u : (code / 10000u) % 16u;
        stroke = regStroke(p + vec2(first ? 1.29 : .79,0.),10u+letter);
    } else if (p.x < -.134) {
        stroke = regLine(p,vec2(-.42,0),vec2(-.25,0));
    } else {
        int i = clamp(int(floor((p.x+.12)*2.)),0,3);
        uint divisor = i==0 ? 1000u : i==1 ? 100u : i==2 ? 10u : 1u;
        stroke = regStroke(p - vec2(.13+.5*float(i),0), (code/divisor)%10u);
    }
    float coverage = 1. - smoothstep(.047-aa,.047+aa,stroke);
    vec3 face = mix(base,ink,coverage);
    float screw = length(vec2(abs(p.x-.185)-1.77,p.y));
    face = mix(face,vec3(.21,.22,.21),1.-smoothstep(.036-aa,.036+aa,screw));
    vec3 col = mix(ink,face,enamel);
    vec3 mean = rear ? vec3(.58,.33,.027) : vec3(.54,.56,.54);
    return mix(col,mean,smoothstep(.055,.34,aa));
}
