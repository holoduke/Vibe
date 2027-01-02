// SWAY: spring bones for loose cloth and long hair (engine/sway.h).
#include "engine/sway.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace vibe::sway {

int Def::last_row() const {
    int r = 0;
    for (const Chain& k : c) r = std::max(r, k.row + k.bones);
    return r;
}

// The joints of two neighbouring chains at the same height, pair by pair (the longer one's last joints stay free).
static void tie(Def& d, int ca, int cb) {
    const Chain &a = d.c[size_t(ca)], &b = d.c[size_t(cb)];
    for (int j = 1; j <= std::min(a.bones, b.bones); ++j) {
        Tie t;
        t.a = a.first + j; t.b = b.first + j; t.chain = ca;
        t.rest = glm::distance(d.p[size_t(t.a)].rest, d.p[size_t(t.b)].rest);
        t.depth = float(j) / float(std::max(a.bones, b.bones));
        if (t.rest > 1e-4f) d.ties.push_back(t);
    }
}

bool parse(std::string_view text, float scale, Def& out, std::string* why) {
    out = Def{};
    auto fail = [&](const char* m) { if (why) *why = m; out = Def{}; return false; };
    size_t at = 0;
    bool head = false;
    int left = 0;                   // particle lines the chain being read still wants
    struct Ring { int a, b; };
    std::vector<Ring> rings;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string_view::npos) e = text.size();
        const std::string line(text.substr(at, e - at));
        at = e + 1;
        if (line.empty() || line[0] == '#' || line[0] == '\r') continue;
        if (!head) {
            int ver = 0;
            if (std::sscanf(line.c_str(), "sway %d", &ver) != 1 || ver != 1) return fail("not a sway file (version 1)");
            head = true;
            continue;
        }
        if (line.rfind("chain", 0) == 0) {
            if (left) return fail("a chain with too few joints");
            Chain k;
            unsigned caps = 0;
            if (std::sscanf(line.c_str(), "chain %d %d %f %f %f %f %f %u", &k.row, &k.bones, &k.stiff, &k.zeta, &k.wind, &k.limit, &k.radius, &caps) != 8)
                return fail("a bad chain line");
            if (k.bones < 1 || k.bones > 8 || k.row < kFirstRow || k.row + k.bones > kRows) return fail("a chain outside the sway rows");
            k.caps = caps;
            k.first = int(out.p.size());
            k.limit *= scale; k.radius *= scale;
            out.c.push_back(k);
            left = k.bones + 1;
        } else if (line.rfind("ring", 0) == 0) {
            Ring r{};
            if (std::sscanf(line.c_str(), "ring %d %d", &r.a, &r.b) != 2) return fail("a bad ring line");
            rings.push_back(r);
        } else if (line[0] == 'p') {
            if (!left) return fail("a joint without a chain");
            Particle p;
            if (std::sscanf(line.c_str(), "p %f %f %f %d %f %d %f %d %f %d %f", &p.rest.x, &p.rest.y, &p.rest.z, &p.bone[0], &p.w[0], &p.bone[1], &p.w[1],
                            &p.bone[2], &p.w[2], &p.bone[3], &p.w[3]) != 11)
                return fail("a bad joint line");
            float sum = 0.0f;
            for (int i = 0; i < 4; ++i) {
                if (p.bone[i] < 0 || p.bone[i] >= kFirstRow) return fail("a joint riding on a row that is not the body's");
                p.w[i] = std::max(p.w[i], 0.0f);
                sum += p.w[i];
            }
            if (sum <= 1e-6f) return fail("a joint without weights");
            for (float& w : p.w) w /= sum;
            p.rest *= scale;
            out.p.push_back(p);
            --left;
        }
    }
    if (!head) return fail("empty");
    if (left) return fail("a chain with too few joints");
    for (const Ring& r : rings) {
        if (r.a < 0 || r.b < 0 || r.a == r.b || size_t(std::max(r.a, r.b)) >= out.c.size()) return fail("a ring between chains that are not there");
        tie(out, r.a, r.b);
    }
    return true;
}

void close_old_skirts(Def& d) {
    if (!d.ties.empty()) return;
    int n = 0;
    while (size_t(n) < d.c.size() && d.c[size_t(n)].row < kHairRow && d.c[size_t(n)].bones == d.c[0].bones && d.c[size_t(n)].caps == d.c[0].caps) ++n;
    if (n < 9 || d.c[0].bones < 2) return;
    for (int i = 0; i < n; ++i) tie(d, i, (i + 1) % n);
}

void append(Def& to, const Def& more) {
    const int base = int(to.p.size()), chains = int(to.c.size());
    for (Tie t : more.ties) { t.a += base; t.b += base; t.chain += chains; to.ties.push_back(t); }
    to.tie_clear.clear();
    to.p.insert(to.p.end(), more.p.begin(), more.p.end());
    for (Chain k : more.c) { k.first += base; to.c.push_back(k); }
    to.clear.clear();
}

namespace {
glm::vec3 nearest_on(const people_caps::Capsule& k, glm::vec3 p) {
    const glm::vec3 ba = k.b - k.a;
    const float t = std::clamp(glm::dot(p - k.a, ba) / std::max(glm::dot(ba, ba), 1e-10f), 0.0f, 1.0f);
    return k.a + ba * t;
}
// A capsule made ready for many points (its axis' length worked out once).
struct Ready {
    glm::vec3 a, ba; float inv, r;
    glm::vec3 nearest(glm::vec3 p) const { return a + ba * std::clamp(glm::dot(p - a, ba) * inv, 0.0f, 1.0f); }
};
// the smallest turn that takes unit a onto unit b
glm::mat3 arc(glm::vec3 a, glm::vec3 b) {
    const float c = glm::dot(a, b);
    if (c > 0.999999f) return glm::mat3(1.0f);
    glm::vec3 ax = glm::cross(a, b);
    if (c < -0.999999f) {           // opposite: half a turn about anything square to a
        ax = glm::cross(a, std::abs(a.x) < 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0));
        ax = glm::normalize(ax);
        return glm::mat3(2.0f * glm::outerProduct(ax, ax)) - glm::mat3(1.0f);
    }
    const float s = glm::length(ax);
    ax /= s;
    const float t = 1.0f - c;
    return glm::mat3(glm::vec3(t * ax.x * ax.x + c, t * ax.x * ax.y + s * ax.z, t * ax.x * ax.z - s * ax.y),
                     glm::vec3(t * ax.x * ax.y - s * ax.z, t * ax.y * ax.y + c, t * ax.y * ax.z + s * ax.x),
                     glm::vec3(t * ax.x * ax.z + s * ax.y, t * ax.y * ax.z - s * ax.x, t * ax.z * ax.z + c));
}
// A garment's joint, `off` from its target: `stand` clear of the body at least, not up the limb, `side_max` to the side (kStand ..).
glm::vec3 lie_on_body(glm::vec3 off, glm::vec3 out, glm::vec3 down, float unit, float stand, float side_max) {
    const float in = glm::dot(off, out), low = stand * unit;
    if (in < low) off += out * (low - in);
    const float up = -glm::dot(off, down), high = kRise * unit;
    if (up > high) off += down * (up - high);
    const glm::vec3 away = out * std::max(glm::dot(off, out), 0.0f), side = off - away;
    const float sl = glm::length(side), sm = side_max * unit;
    return sl > sm ? away + side * (sm / sl) : off;
}
}  // namespace

void fit_clearance(Def& d, const people_caps::Capsule* rest_caps) {
    const int kc = people_caps::kCaps;
    d.clear.assign(d.p.size() * size_t(kc), 1.0f);
    for (const Chain& k : d.c)
        for (int i = k.first; i <= k.first + k.bones; ++i)
            for (int j = 0; j < kc; ++j) {
                const float need = rest_caps[j].r * kCapGrow + k.radius;
                const float have = glm::distance(d.p[size_t(i)].rest, nearest_on(rest_caps[j], d.p[size_t(i)].rest));
                d.clear[size_t(i) * kc + j] = need > 1e-5f ? std::clamp(have / need * 0.98f, 0.0f, 1.0f) : 0.0f;
            }
    d.tie_clear.assign(d.ties.size() * size_t(kc), 1.0f);
    for (size_t i = 0; i < d.ties.size(); ++i) {
        const Tie& t = d.ties[i];
        const glm::vec3 m = 0.5f * (d.p[size_t(t.a)].rest + d.p[size_t(t.b)].rest);
        for (int j = 0; j < kc; ++j) {
            const float need = rest_caps[j].r * kCapGrow + d.c[size_t(t.chain)].radius;
            d.tie_clear[i * size_t(kc) + size_t(j)] = need > 1e-5f ? std::clamp(glm::distance(m, nearest_on(rest_caps[j], m)) / need * 0.98f, 0.0f, 1.0f) : 0.0f;
        }
    }
}

glm::vec3 row_point(const glm::vec4* r, glm::vec3 p) {
    return { glm::dot(glm::vec3(r[0]), p) + r[0].w, glm::dot(glm::vec3(r[1]), p) + r[1].w, glm::dot(glm::vec3(r[2]), p) + r[2].w };
}
glm::mat3 row_turn(const glm::vec4* r) {
    return glm::mat3(glm::vec3(r[0].x, r[1].x, r[2].x), glm::vec3(r[0].y, r[1].y, r[2].y), glm::vec3(r[0].z, r[1].z, r[2].z));
}

void targets(const Def& d, std::span<const glm::vec4> rows, std::vector<glm::vec3>& out) {
    out.resize(d.p.size());
    for (size_t i = 0; i < d.p.size(); ++i) {
        const Particle& p = d.p[i];
        glm::vec3 a(0.0f);
        for (int k = 0; k < 4; ++k)
            if (p.w[k] > 0.0f && size_t(p.bone[k]) * 3 + 2 < rows.size()) a += row_point(&rows[size_t(p.bone[k]) * 3], p.rest) * p.w[k];
        out[i] = a;
    }
}

void step(const Def& d, State& s, std::span<const glm::vec3> target, std::span<const glm::mat3> tilt,
          const people_caps::Capsule* caps, float cap_scale, float unit, const Env& env, float dt, bool near_eye) {
    const size_t n = d.p.size();
    if (target.size() < n || n == 0) return;
    bool reset = !s.live || s.x.size() != n || dt > 0.3f || dt <= 0.0f;
    if (!reset)
        for (const Chain& k : d.c)
            if (glm::distance(target[size_t(k.first)], s.target[size_t(k.first)]) > kJump * std::max(unit, 0.1f)) { reset = true; break; }
    if (reset) {
        if (dt <= 0.0f && s.live && s.x.size() == n) return;          // (a frame without time: as it was)
        s.x.assign(target.begin(), target.begin() + std::ptrdiff_t(n));
        s.target = s.x;
        s.v.assign(n, glm::vec3(0.0f));
        s.blend = 0.0f;
        s.live = true;
        return;
    }
    const float span_t = std::min(dt, kStepMax * float(kStepsMax));
    const int steps = std::clamp(int(std::ceil(span_t / kStepMax - 1e-4f)), 1, std::clamp(env.steps_max, 1, kStepsMax));
    const float h = span_t / float(steps);
    const glm::vec3 g(0.0f, -env.gravity, 0.0f);
    const float wl = glm::length(env.wind);
    const glm::vec3 wside = wl > 1e-3f ? glm::cross(glm::vec3(0, 1, 0), env.wind) : glm::vec3(0.0f);
    const bool has_clear = d.clear.size() == n * size_t(people_caps::kCaps);
    const bool has_tie_clear = d.tie_clear.size() == d.ties.size() * size_t(people_caps::kCaps);
    Ready ready[people_caps::kCaps];
    for (int j = 0; caps && j < people_caps::kCaps; ++j) {
        const glm::vec3 ba = caps[j].b - caps[j].a;
        ready[j] = { caps[j].a, ba, 1.0f / std::max(glm::dot(ba, ba), 1e-10f), caps[j].r * cap_scale };
    }
    // Which way is out of the body, and down the cloth, at every garment joint's target. All the limbs near it count, the near ones
    // most: between the legs the two sides cancel and it points forward, without a jump from one leg to the other.
    static thread_local std::vector<glm::vec3> out, down;
    out.assign(n, glm::vec3(0.0f)); down.assign(n, glm::vec3(0.0f));
    for (const Chain& k : d.c) {
        if (!caps || !k.caps || k.row >= kHairRow) continue;
        for (size_t i = size_t(k.first) + 1; i <= size_t(k.first + k.bones); ++i) {
            glm::vec3 o(0.0f);
            for (int cj = 0; cj < people_caps::kCaps; ++cj) {
                if (!(k.caps >> cj & 1u)) continue;
                const glm::vec3 e = target[i] - ready[cj].nearest(target[i]);
                const float e2 = std::max(glm::dot(e, e), 1e-6f);
                o += e / (e2 * e2);
            }
            const glm::vec3 dn = target[i] - target[i - 1];
            const float ol = glm::length(o), dl = glm::length(dn);
            if (ol < 1e-4f || dl < 1e-5f) continue;
            down[i] = dn / dl;
            o = o / ol - down[i] * glm::dot(o / ol, down[i]);           // (square to the cloth's own run)
            const float sq = glm::length(o);
            if (sq > 0.2f) out[i] = o / sq; else down[i] = glm::vec3(0.0f);
        }
    }
    for (int st = 0; st < steps; ++st) {
        const float a = float(st + 1) / float(steps);
        const float time = env.time + a * dt;
        for (const Chain& k : d.c) {
            const size_t r = size_t(k.first);
            const float c = 2.0f * k.zeta * std::sqrt(std::max(k.stiff, 0.0f));
            s.x[r] = glm::mix(s.target[r], target[r], a);
            s.v[r] = (target[r] - s.target[r]) / dt;
            for (int j = 1; j <= k.bones; ++j) {
                const size_t i = r + size_t(j);
                const glm::vec3 t = glm::mix(s.target[i], target[i], a), tp = glm::mix(s.target[i - 1], target[i - 1], a);
                const glm::vec3 vt = (target[i] - s.target[i]) / dt;
                const float depth = float(j) / float(k.bones);
                glm::vec3 x = s.x[i], v = s.v[i];
                // the air: the wind in gusts that travel along it, a little across
                glm::vec3 air(0.0f);
                if (wl > 1e-3f) {
                    const float g1 = std::sin(time * 1.9f + env.phase + glm::dot(x, kGustDir)), g2 = std::sin(time * 0.7f + 1.3f + float(i) * 0.37f);
                    air = env.wind * (0.6f + 0.3f * g1 + 0.2f * g2) + wside * (0.25f * std::sin(time * 2.6f + float(i) * 1.1f));
                }
                const glm::vec3 hang = i < tilt.size() ? g - tilt[i] * g * (k.row >= kHairRow ? 1.0f - env.hair_hang : 1.0f) : glm::vec3(0.0f);
                const glm::vec3 acc = k.stiff * (t - x) + c * (vt - v) + k.wind * depth * (air - v) + hang * depth;
                v += acc * h;
                glm::vec3 xn = x + v * h;
                const float len = glm::distance(t, tp);
                const float rad = k.radius * unit;
                for (int it = 0; it < 2; ++it) {
                    // the bone's own length from the joint above
                    const glm::vec3 dv = xn - s.x[i - 1];
                    const float l = glm::length(dv);
                    xn = l > 1e-6f ? s.x[i - 1] + dv * (len / l) : s.x[i - 1] + (t - tp);
                    if (down[i] != glm::vec3(0.0f)) xn = t + lie_on_body(xn - t, out[i], down[i], unit, kStand * depth, kSide);
                    // outside the person's capsules
                    bool hit = false;
                    for (int cj = 0; caps && k.caps && cj < people_caps::kCaps; ++cj) {
                        if (!(k.caps >> cj & 1u)) continue;
                        const float keep = (ready[cj].r + rad) * (has_clear ? d.clear[i * people_caps::kCaps + size_t(cj)] : 1.0f);
                        if (keep <= 1e-4f) continue;
                        const glm::vec3 q = ready[cj].nearest(xn);
                        glm::vec3 o = xn - q;
                        const float o2 = glm::dot(o, o);
                        if (o2 >= keep * keep) continue;
                        float ol = std::sqrt(o2);
                        if (ol < 1e-5f) { o = t - nearest_on(caps[cj], t); ol = glm::length(o); if (ol < 1e-5f) { o = glm::vec3(0, 0, 1); ol = 1.0f; } }
                        xn = q + o * (keep / ol);
                        hit = true;
                    }
                    if (!hit) break;
                }
                // never far from where the body's own skinning has it
                const float lim = k.limit * unit * depth;
                const glm::vec3 off = xn - t;
                const float ol = glm::length(off);
                if (ol > lim) xn = t + off * (lim / std::max(ol, 1e-6f));
                s.v[i] = (xn - x) / h;
                s.x[i] = xn;
            }
        }
        // the cloth between neighbours (Tie)
        for (size_t ti = 0; ti < d.ties.size(); ++ti) {
            const Tie& q = d.ties[ti];
            const Chain& k = d.c[size_t(q.chain)];
            const size_t ia = size_t(q.a), ib = size_t(q.b);
            const glm::vec3 xa = s.x[ia], xb = s.x[ib];
            glm::vec3 na = xa, nb = xb;
            const glm::vec3 dv = nb - na;
            const float l = glm::length(dv);
            // (its targets may stand further apart than the cloth is wide - a stride in a narrow skirt: the limit below has the last word)
            const float hi = q.rest * unit * kStretch, lo = q.rest * unit * kFold;
            if (l > 1e-5f && (l > hi || l < lo)) {
                const glm::vec3 c = dv * (0.5f * (l - (l > hi ? hi : lo)) / l);
                na += c; nb -= c;
            }
            const float rad = k.radius * unit;
            for (int cj = 0; caps && k.caps && cj < people_caps::kCaps; ++cj) {
                if (!(k.caps >> cj & 1u)) continue;
                const float keep = (ready[cj].r + rad) * (has_tie_clear ? d.tie_clear[ti * people_caps::kCaps + size_t(cj)] : 1.0f);
                const glm::vec3 m = 0.5f * (na + nb), o = m - ready[cj].nearest(m);
                const float o2 = glm::dot(o, o);
                if (o2 >= keep * keep || o2 < 1e-10f) continue;
                const float ol = std::sqrt(o2);
                const glm::vec3 push = o * ((keep - ol) / ol);
                na += push; nb += push;
            }
            const float lim = k.limit * unit * q.depth;
            auto put = [&](size_t i, glm::vec3 was, glm::vec3 now) {
                const glm::vec3 t = glm::mix(s.target[i], target[i], a);
                glm::vec3 off = now - t;
                if (down[i] != glm::vec3(0.0f)) { off = lie_on_body(off, out[i], down[i], unit, 0.0f, 1.0f); now = t + off; }
                const float ol = glm::length(off);
                if (ol > lim) now = t + off * (lim / std::max(ol, 1e-6f));
                s.v[i] += (now - was) * (0.9f / h);      // (a little is lost: cloth rubs)
                s.x[i] = now;
            };
            put(ia, xa, na); put(ib, xb, nb);
        }
    }
    s.target.assign(target.begin(), target.begin() + std::ptrdiff_t(n));
    s.blend = std::clamp(s.blend + (near_eye ? dt : -dt) / 0.35f, 0.0f, 1.0f);
}

void blended(const State& s, std::span<const glm::vec3> target, std::vector<glm::vec3>& out) {
    out.assign(target.begin(), target.end());
    if (!s.live || s.x.size() != target.size() || s.blend <= 0.0f) return;
    const float b = s.blend * s.blend * (3.0f - 2.0f * s.blend);
    for (size_t i = 0; i < out.size(); ++i) out[i] = glm::mix(target[i], s.x[i], b);
}

void write_rows(const Def& d, std::span<const glm::vec3> pos, std::span<glm::vec4> rows) {
    for (const Chain& k : d.c)
        for (int j = 0; j < k.bones; ++j) {
            const size_t i = size_t(k.first + j), row = size_t(k.row + j) * 3;
            if (row + 2 >= rows.size() || i + 1 >= pos.size()) continue;
            const Particle& lo = d.p[i + 1];
            int best = 0;
            for (int q = 1; q < 4; ++q) if (lo.w[q] > lo.w[best]) best = q;
            glm::mat3 R = size_t(lo.bone[best]) * 3 + 2 < rows.size() ? row_turn(&rows[size_t(lo.bone[best]) * 3]) : glm::mat3(1.0f);
            const glm::vec3 seg = d.p[i + 1].rest - d.p[i].rest, now = pos[i + 1] - pos[i];
            const glm::vec3 from = R * seg;
            const float fl = glm::length(from), nl = glm::length(now);
            if (fl > 1e-6f && nl > 1e-6f) R = arc(from / fl, now / nl) * R;
            const glm::vec3 T = pos[i] - R * d.p[i].rest;
            rows[row + 0] = glm::vec4(R[0][0], R[1][0], R[2][0], T.x);
            rows[row + 1] = glm::vec4(R[0][1], R[1][1], R[2][1], T.y);
            rows[row + 2] = glm::vec4(R[0][2], R[1][2], R[2][2], T.z);
        }
}

}  // namespace vibe::sway
