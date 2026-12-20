// CAR DEFORMATION: the crumple field (car_deform.h).
#include "engine/car_deform.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace vibe::car_deform {

namespace {
float smooth01(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// a lattice point's value, -1 .. 1
float lat(int x, int y, int z, uint32_t seed) {
    uint32_t h = uint32_t(x) * 0x8DA6B343u ^ uint32_t(y) * 0xD8163841u ^ uint32_t(z) * 0xCB1AB31Fu ^ (seed * 0x9E3779B9u + 0x7F4A7C15u);
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return float(h & 0xFFFFu) / 32767.5f - 1.0f;
}
}  // namespace

Cell cell_from(glm::vec3 hip, float hull_x, float roof_y, float body_rear_z) {
    Cell c;
    if (hull_x < 0.2f || roof_y < hip.y + 0.3f) return c;
    const float rear = (body_rear_z > hip.z + 1.9f) ? hip.z + 1.45f : hip.z + 0.55f;      // (a rear bench under the roof, or two seats)
    c.lo = glm::vec3(-hull_x, 0.0f, hip.z - 0.95f);
    c.hi = glm::vec3(hull_x, roof_y, rear);
    c.valid = true;
    c.occ_x = std::min(std::abs(hip.x) + kOccReach, hull_x - 0.08f);
    c.occ_y0 = hip.y - 0.05f; c.occ_y1 = roof_y - 0.08f;
    return c;
}

glm::vec3 keep_out(const Cell& c, glm::vec3 rest, glm::vec3 bent) {
    if (!c.valid || c.occ_x <= 0.0f) return bent;
    const float m = c.occ_x + kOccMargin;
    if (std::abs(rest.x) < m || rest.y < c.occ_y0 || rest.y > c.occ_y1) return bent;      // (the seats, the dash, the floor: their own)
    const float w = smooth01(c.lo.z - 0.2f, c.lo.z, rest.z) * (1.0f - smooth01(c.hi.z, c.hi.z + 0.2f, rest.z));
    if (w <= 0.0f) return bent;
    const float side = rest.x < 0.0f ? -1.0f : 1.0f;
    const float held = std::max(side * bent.x, m);
    bent.x += (side * held - bent.x) * w;
    return bent;
}

float falloff(float d, float r) {
    if (r <= 0.0f || d >= r) return 0.0f;
    const float q = std::max(d, 0.0f) / r, k = 1.0f - q * q;
    return k * k;
}

// E = 1/2 k x^2 with k = 5.3e6 N/m for 1500 kg: x = v sqrt(m / k) = 0.0168 v; from 2 m/s (under it a
// bumper takes it), a tougher body less.
float crush_depth(float closing, float toughness) {
    return std::clamp((closing - 2.0f) * 0.0168f / std::max(toughness, 0.2f), 0.0f, kMaxCrush);
}
float crush_radius(float closing) { return std::clamp(0.30f + 0.028f * std::max(closing, 0.0f), 0.30f, 1.10f); }
float closing_of(float joules, float mass) { return std::sqrt(2.0f * std::max(joules, 0.0f) / std::max(mass, 1.0f)); }
float crash_energy(float mass_a, float mass_b, float closing) {
    const float mu = mass_a * mass_b / std::max(mass_a + mass_b, 1.0f);
    return 0.5f * mu * closing * closing;
}

float shared_closing(float mass_self, float mass_other, float closing) {
    const float k = std::sqrt(2.0f * std::max(mass_other, 1.0f) / std::max(mass_self + mass_other, 1.0f));
    return std::max(closing, 0.0f) * std::min(k, 1.3f);
}

float fold_noise(glm::vec3 p, uint8_t seed) {
    const glm::vec3 q = p / kFoldLength;
    const glm::vec3 f0 = glm::floor(q);
    const glm::vec3 t = q - f0;
    const glm::vec3 s = t * t * (3.0f - 2.0f * t);
    const int x = int(f0.x), y = int(f0.y), z = int(f0.z);
    float v = 0.0f;
    for (int k = 0; k < 8; ++k) {
        const int dx = k & 1, dy = (k >> 1) & 1, dz = (k >> 2) & 1;
        const float w = (dx ? s.x : 1.0f - s.x) * (dy ? s.y : 1.0f - s.y) * (dz ? s.z : 1.0f - s.z);
        v += w * lat(x + dx, y + dy, z + dz, seed);
    }
    return v;
}

glm::vec3 displace(const Impact& m, glm::vec3 p) {
    if (m.depth <= 0.0f || m.radius <= 0.0f) return glm::vec3(0.0f);
    const glm::vec3 v = p - m.p;
    // (how far from the blow: along it counted whole, across it 0.75 - a blow spreads a little over the
    //  face it lands on, as a wall or a bumper is wider than a point)
    const float al = glm::dot(v, m.dir);
    const glm::vec3 ac = v - m.dir * al;
    const float d = std::sqrt(al * al + 0.5625f * glm::dot(ac, ac));
    const float f = falloff(d, m.radius);
    if (f <= 0.0f) return glm::vec3(0.0f);
    glm::vec3 out = m.dir * (m.depth * f);
    // THE FOLDS: strongest where the skin is squeezed most - half way out (f (1 - f) x 4 is 1 there, 0 at
    // the middle and the rim) - and only for a blow that is more than a knock (from 3 cm)
    const float squeeze = std::max(m.depth,m.shortening);
    const float amplitude = squeeze*smooth01(0.03f,0.10f,squeeze);
    const float fold = kFoldShare * amplitude * (0.35f * f + 2.6f * f * (1.0f - f));
    if (fold > 1e-5f) {
        // (the ridges lie across the blow: the noise is taken at the vertex's place ACROSS it - so a ridge
        //  runs the same along the blow's depth - and moves the vertex along the blow, and a little
        //  sideways with a second noise: a crease, not a wave)
        const float n1 = fold_noise(ac + m.p, m.seed);
        const float n2 = fold_noise(ac * 1.7f + m.p + glm::vec3(3.1f, 1.7f, 5.3f), uint8_t(m.seed + 17u));
        // (2026-12-12, round 3, "creases and sharp folds": the smooth noise read as soft waves; sheet metal folds along LINES.
        //  Half of it is now ridged - 1 - 2|n| has a sharp crest where the noise crosses zero - so each fold has a crease)
        const float ridged = 0.4f * n1 + 0.6f * (1.0f - 2.0f * std::abs(n1));
        out += m.dir * (fold * ridged);
        const float al2 = glm::dot(ac, ac);
        if (al2 > 1e-8f) out += (ac / std::sqrt(al2)) * (0.5f * fold * n2);
    }
    // THE BUCKLE (2026-12-12, the owner: "make it super high quality, with nice deformation"). The folds above move the
    // skin ALONG the blow - on a face that meets the blow that is a crease, but the panels that run along it (a bonnet,
    // the wings, the roof's edge, the sill in a frontal hit) only slid back and stayed smooth: a nose 30 cm shorter
    // with a flawless bonnet. Sheet metal pushed along its length is shorter than it was and must go somewhere: it
    // bows out of the line of the push in waves (a crushed tube's rings, a bonnet's tent). So: across the blow, away
    // from its axis, a wave along the blow (kBuckleLength from crest to crest, placed by the seed), mostly outward,
    // strongest where the panel is shortened most - half way out - and nothing on the axis or at the rim. Every
    // vertex at a place gets the same (an inner face moves with its outer face: no panel grows thick or thin).
    const float buck = kBuckleShare * amplitude * 4.0f * f * (1.0f - f);
    if (buck > 1e-5f) {
        const float acl = std::sqrt(glm::dot(ac, ac));
        const float away = smooth01(0.04f, 0.22f, acl);      // (on the axis there is no "away": the bow fades in)
        if (away > 0.0f) {
            const float ph = 6.2831853f * al / kBuckleLength + 0.37f * float(m.seed);
            // (round 3: a crease at each crest - 1 - 2|cos(ph/2)| has a sharp top and a round trough - not a sine's soft roll)
            out += (ac / acl) * (buck * away * (0.45f + 0.55f * (1.0f - 2.0f * std::abs(std::cos(0.5f * ph)))));
        }
    }
    return out;
}

float limit(const Cell& c, glm::vec3 p) {
    if (!c.valid) return kMaxCrush;
    // (how far outside the cell along the car: the cell's sides and roof are its own skin - doors, pillars -
    //  so only ahead of it and behind it is "outside")
    const float dz = std::max({ c.lo.z - p.z, p.z - c.hi.z, 0.0f });
    return kCabinGive + (kMaxCrush - kCabinGive) * smooth01(0.0f, kCellBlend, dz);
}

float limit(const Cell& c, glm::vec3 p, glm::vec3 disp) {
    const float most = limit(c, p);
    const float l = glm::length(disp);
    if (!c.valid || l < 1e-6f) return most;
    // A SIDE BLOW INTO THE CABIN (2026-12-12, round 2, the owner: "side impacts: doors and the B-pillar crush inward, the
    // cabin intrudes a bit at high speed"). The cell's 10 cm held a 90 km/h T-bone's door as a 30 km/h one's. A door and
    // its pillar have half a metre of room to the seat (the side's crush zone is the door itself, its beam and the
    // pillar): a movement mostly ACROSS the car may go kCabinSide - how far it does is the blow's own depth (the speed).
    // Along the car and from above the cell keeps kCabinGive (the footwell, the roof's own rule is the cage's).
    const float across = std::abs(disp.x) / l;
    const float dz = std::max({ c.lo.z - p.z, p.z - c.hi.z, 0.0f });
    const float side = kCabinSide + (kMaxCrush - kCabinSide) * smooth01(0.0f, kCellBlend, dz);
    return std::max(most, most + (side - most) * smooth01(0.55f, 0.85f, across));
}

glm::vec3 hold(const Cell& c, glm::vec3 p, glm::vec3 disp) {
    const float l = glm::length(disp);
    const float most = limit(c, p, disp);
    if (l <= most || l < 1e-9f) return disp;
    // (a soft knee: up to 70 % of the limit as it is, the rest eased in - no crease where the limit begins)
    const float knee = 0.7f * most;
    const float over = l - knee, room = most - knee;
    const float held = knee + room * (1.0f - std::exp(-over / std::max(room, 1e-6f)));
    return disp * (held / l);
}

float tyre_distance(glm::vec3 offset,float radius,float width) {
    if (width<=0.f) return std::max(0.f,glm::length(offset)-radius);
    // Treat the tread as a cylinder. A wide tyre can be loaded across
    // its full tread, while a narrow tyre sits inboard of the body.
    const float axial=std::max(0.f,std::abs(offset.x)-.5f*width);
    const float radial=std::max(0.f,std::sqrt(offset.y*offset.y+offset.z*offset.z)-radius);
    return std::sqrt(axial*axial+radial*radial);
}

bool knock(Align& a, glm::vec3 wheel, float r, glm::vec3 p, glm::vec3 dir, float closing, float toughness, float width) {
    if (closing <= kWheelKnock || r <= 0.0f) return false;
    const float d=tyre_distance(p-wheel,r,width)/.50f;
    if (d >= 1.0f) return false;
    const float k = (closing - kWheelKnock) * 0.011f * (1.0f - d * d) / std::max(toughness, 0.2f);      // radians: 60 km/h on the wheel 0.13
    if (k < 1e-4f) return false;
    const float side = wheel.x < 0.0f ? -1.0f : 1.0f;         // which side of the car the wheel is on
    // from the side (dir.x): the end of the wheel the blow is nearer goes in - ahead of the axle: the front
    // goes in (toward the car's middle); and the top leans in. From ahead / behind (dir.z): the wheel is
    // pushed back / forward on its arm, which turns it outward at the front / in.
    const float fore = std::clamp((wheel.z - p.z) / std::max(r, 0.1f), -1.0f, 1.0f);      // + : the blow is ahead of the axle
    const float in = -side * dir.x;                           // + : the blow goes toward the car's middle
    float toe = 0.0f, camber = 0.0f;
    if (in > 0.0f) {
        toe += -side * in * k * (0.35f + 0.65f * fore) ;      // (its front toward the middle: a left wheel's front to the right is + ... below)
        camber += -side * in * k * 0.8f * std::clamp((p.y - wheel.y) / std::max(r, 0.1f) + 0.4f, -1.0f, 1.0f);
    }
    toe += side * dir.z * k * 0.8f;                           // (struck from ahead, dir.z > 0: a left wheel's front goes out - to the left, -)
    a.toe = std::clamp(a.toe + toe, -kMaxToe, kMaxToe);
    a.camber = std::clamp(a.camber + camber, -kMaxCamber, kMaxCamber);
    return true;
}

bool knock_landing(Align& a, bool left, float dv, float toughness, uint8_t seed) {
    if (dv <= kLandingKnock) return false;
    const float k = (dv - kLandingKnock) * 0.012f / std::max(toughness, 0.2f);
    const float side = left ? -1.0f : 1.0f;
    const float j = lat(int(seed), left ? 1 : 2, 7, 99u);     // (not both sides alike)
    a.camber = std::clamp(a.camber - side * k * (0.8f + 0.4f * j), -kMaxCamber, kMaxCamber);       // (the top leans in: a left wheel's to the right, +)
    a.toe = std::clamp(a.toe + 0.35f * k * j, -kMaxToe, kMaxToe);
    return true;
}

float steer_pull(const Align& fl, const Align& fr, float max_steer, float cage_toe) {
    // WHAT A BENT WHEEL DOES TO A CAR LEFT TO ITSELF (2026-12-04, round 4). Before, the front wheels' mean toe (and
    // the cage's bend at them, on top) was given to the car as a steering angle: a 60 km/h corner hit (toe 3.1 deg,
    // camber 4.1 deg on one wheel) was a steady 2 degrees of lock - a 78 m circle, 121 m off the line in 100 m.
    // But the two front wheels hang on one rack, and with the wheel let go the rack turns until the two wheels'
    // aligning moments balance: a toe on one wheel is shared out as toe-in on one and toe-out on the other, and their
    // side forces cancel. What is left to pull the car: the rack's own friction holds a few per cent of the toe
    // (kRackHold), and a leaning wheel pushes toward its lean - camber thrust, about a twenty-fifth of the side force
    // the same angle of slip gives (kCamberThrust). As the car drives that is an angle of steer of about 0.13 degrees
    // for a hard hit: 2 - 4 m off the line in 100 m with the wheel let go, held with a touch of steering.
    constexpr float kRackHold = 0.03f, kCamberThrust = 0.04f;
    const float toe = 0.5f * (fl.toe + fr.toe) + cage_toe;
    const float camber = 0.5f * (fl.camber + fr.camber);
    const float ang = kRackHold * toe + kCamberThrust * camber;
    return std::clamp(ang / std::max(max_steer, 0.1f), -0.05f, 0.05f);
}

float grip_left(const Align& a) {
    const float bend = std::max(std::abs(a.toe) / kMaxToe, std::abs(a.camber) / kMaxCamber);
    // A small misalignment scrubs the tyre while most of its contact patch
    // remains loaded. Increase the loss progressively as it leans onto the edge.
    const float k = std::clamp(bend, 0.0f, 1.0f);
    return 1.0f - 0.3f * k * (0.25f + 0.75f * k);
}

}  // namespace vibe::car_deform
