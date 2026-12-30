#include "npc/jet_pilot.h"
#include <algorithm>
#include <cmath>

namespace vibe::npc {
namespace {
constexpr float kG = 9.81f, kPi = 3.14159265f;
float toward(float x, float to, float by) { return x < to ? std::min(to, x + by) : std::max(to, x - by); }
float ease(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }
float turned(float from, float to) { return std::remainder(to - from, 2.f * kPi); }
}

AirWay::Point AirWay::point(double s) const {
    if (at.empty()) return {};
    const double u = std::clamp(s / kStep, 0.0, double(at.size() - 1));
    const size_t i = std::min(size_t(u), at.size() > 1 ? at.size() - 2 : 0), j = std::min(i + 1, at.size() - 1);
    const float f = float(u - double(i));
    const Point &a = at[i], &b = at[j];
    return {glm::mix(a.p, b.p, double(f)), a.yaw + turned(a.yaw, b.yaw) * f, a.bend + (b.bend - a.bend) * f, a.grade + (b.grade - a.grade) * f, a.v + (b.v - a.v) * f};
}

AirWay AirWay::through(const std::vector<Corner>& in, const Runway* land) {
    std::vector<Corner> c = in;
    if (land) {
        const auto t = land->at(land->aim);
        c.push_back({t.x, t.y, JetPilot::kRef, land->start.y});
    }
    // The line on the ground: straight, and round the corners on an arc of a radius for the speed there.
    std::vector<glm::dvec2> line; std::vector<float> speed; std::vector<double> high, mark(c.size(), 0.0);
    double total = 0, left = 0;                      // left: m until the next point
    const auto put = [&](glm::dvec2 p, float v) { line.push_back(p); speed.push_back(v); };
    glm::dvec2 pen(c[0].x, c[0].z);
    put(pen, c[0].v); left = kStep;
    const auto run = [&](auto&& where, double len, float v0, float v1) {
        double s = left;
        for (; s <= len; s += kStep) put(where(s), v0 + (v1 - v0) * float(s / std::max(len, 1.0)));
        left = s - len; total += len;
    };
    for (size_t i = 1; i < c.size(); ++i) {
        const glm::dvec2 b(c[i].x, c[i].z), d1 = glm::normalize(b - pen);
        double cut = 0, radius = 0, angle = 0;
        if (i + 1 < c.size()) {
            const glm::dvec2 d2 = glm::normalize(glm::dvec2(c[i + 1].x, c[i + 1].z) - b);
            angle = std::atan2(d1.x * d2.y - d1.y * d2.x, glm::dot(d1, d2));      // (above 0: to the right)
            radius = double(c[i].v) * c[i].v / (kG * std::tan(22.0 * kPi / 180));
            cut = radius * std::tan(std::abs(angle) / 2);
        }
        const double len = glm::length(b - pen) - cut;
        run([&](double s) { return pen + d1 * s; }, len, c[i - 1].v, c[i].v);
        mark[i] = total + std::abs(angle) * radius / 2;
        if (cut > 0) {
            const glm::dvec2 a = b - d1 * cut, side = glm::dvec2(-d1.y, d1.x) * (angle > 0 ? 1.0 : -1.0), mid = a + side * radius;
            run([&](double s) { const double w = s / radius; return mid - side * (radius * std::cos(w)) + d1 * (radius * std::sin(w)); }, std::abs(angle) * radius, c[i].v, c[i].v);
            const double w = std::abs(angle);
            pen = mid - side * (radius * std::cos(w)) + d1 * (radius * std::sin(w));
        }
    }
    AirWay out;
    const int n = int(line.size());
    // Its height: straight between the corners that name one; the last kilometres are the glide path.
    std::vector<std::pair<double, double>> knots;
    for (size_t i = 0; i < c.size(); ++i) if (c[i].y > -1e8) knots.push_back({mark[i], c[i].y});
    std::vector<double> y(size_t(n), 0.0), smooth;
    size_t k = 0;
    for (int i = 0; i < n; ++i) {
        const double s = i * kStep;
        while (k + 2 < knots.size() && s > knots[k + 1].first) ++k;
        const auto &a = knots[k], &b = knots[std::min(k + 1, knots.size() - 1)];
        const double f = b.first > a.first ? std::clamp((s - a.first) / (b.first - a.first), 0.0, 1.0) : 0.0;
        y[size_t(i)] = a.second + (b.second - a.second) * f;
    }
    // (no kinks: the mean over 500 m to either side; not on the last 1500 m, where the runway asks for its own line)
    const int w = int(500 / kStep);
    for (int i = 0; i < n; ++i) {
        const int r = std::min({w, i, land ? std::max(0, n - 1 - i - int(1500 / kStep)) : n - 1 - i});
        double sum = 0; for (int j = i - r; j <= i + r; ++j) sum += y[size_t(j)];
        smooth.push_back(sum / (2 * r + 1));
    }
    for (int i = 0; i < n; ++i) {
        const int a = std::max(0, i - 1), b = std::min(n - 1, i + 1);
        const glm::dvec2 d = line[size_t(b)] - line[size_t(a)];
        Point p; p.p = {line[size_t(i)].x, smooth[size_t(i)], line[size_t(i)].y};
        p.yaw = float(std::atan2(d.x, -d.y)); p.grade = float((smooth[size_t(b)] - smooth[size_t(a)]) / (kStep * std::max(1, b - a))); p.v = speed[size_t(i)]; p.bend = 0;
        out.at.push_back(p);
    }
    for (int i = 1; i + 1 < n; ++i) out.at[size_t(i)].bend = turned(out.at[size_t(i - 1)].yaw, out.at[size_t(i + 1)].yaw) / float(2 * kStep);
    // The speed does not jump either: 0.35 m/s2 up, 0.45 down.
    for (int i = n - 2; i >= 0; --i) out.at[size_t(i)].v = std::min(out.at[size_t(i)].v, std::sqrt(out.at[size_t(i + 1)].v * out.at[size_t(i + 1)].v + 2.f * .45f * float(kStep)));
    return out;
}

void JetPilot::take_off(JetBody& b) {
    begin(RunUp); along = 0; touched = -1; trim_ = 0; bank_ = 0; pitch_ = b.pitch();
    b.want = {}; b.want.flap = .4f; b.want.brake = 1;
}

void JetPilot::go_around(JetBody& b) {
    begin(GoAround); touched = -1; pitch_ = b.pitch(); bank_ = b.roll();
    b.want.spoiler = b.want.reverse = b.want.brake = 0; b.want.flap = .5f;
}

void JetPilot::hold_bank(JetBody& b, float bank, float h) {
    bank_ = toward(bank_, bank, .11f * h);                                  // 6 degrees a second at most
    const float fast = std::clamp(80.f / std::max(b.airspeed, 40.f), .5f, 1.4f);
    b.want.aileron = std::clamp((2.4f * (bank_ - b.roll()) + 1.1f * b.spin.z) * fast, -1.f, 1.f);
    // The pedals keep the nose in the wind and take the wag out.
    const float r = -b.spin.y, should = kG * std::tan(b.roll()) * std::cos(b.roll()) / std::max(b.airspeed, 40.f);
    b.want.rudder = std::clamp(1.6f * (should - r) + .8f * b.beta, -1.f, 1.f);
}

void JetPilot::hold_pitch(JetBody& b, float pitch, float rate, float h) {
    pitch_ = toward(pitch_, pitch, rate * h);
    const float q = std::max(b.airspeed, 35.f), k = std::clamp(3600.f / (q * q), .12f, 1.8f);
    const float e = pitch_ - b.pitch();
    trim_ = std::clamp(trim_ + e * 1.1f * k * h, -.5f, .5f);
    const float level = (.95f * b.alpha - .055f + .035f * b.flap - .03f * b.spoiler) / .52f;
    b.want.elevator = std::clamp(level + trim_ + (3.6f * e - 2.0f * b.spin.x) * k, -1.f, 1.f);
}

void JetPilot::hold_speed(JetBody& b, float v, float climb, float h) {
    const float q = .5f * 1.2f * b.airspeed * b.airspeed * JetBody::kArea;
    const float cl = JetBody::kMass * kG / std::max(q, 1.f);
    const float need = q * b.drag_of(cl, 100.f) + JetBody::kMass * kG * climb;      // N, to keep it as it is
    const float e = v - b.airspeed;
    thr_ = std::clamp(thr_ + .012f * e * h, -.25f, .25f);
    const float most = JetBody::kThrust * (1.f - std::min(b.airspeed, 200.f) / 460.f);
    const float u = std::clamp((need + JetBody::kMass * .22f * std::clamp(e, -6.f, 6.f)) / most, 0.f, 1.f);
    const float n = (-.35f + std::sqrt(.1225f + 2.6f * u)) / 1.3f;                   // (what the fans' curve needs for that)
    b.want.throttle = std::clamp((n * .8f - .035f) / .765f + thr_, 0.f, 1.f);
    const float over = b.airspeed - v;
    b.want.spoiler = b.flying() ? toward(b.want.spoiler, over > 5.f && b.want.throttle < .02f ? std::min(.55f, .06f * (over - 4.f)) : 0.f, .3f * h) : b.want.spoiler;
}

// Straight on along the middle: the nose wheel while it goes slowly, the rudder when there is wind over it.
void JetPilot::steer_runway(JetBody& b, const Runway& r) {
    const glm::dvec2 q = r.of(b.cg);
    const float v = std::max(b.ground_speed(), 1.f);
    const float course = turned(r.yaw, b.yaw()), rate = -b.spin.y;
    const float to = std::clamp(-float(q.y) / (12.f + 1.6f * v), -.12f, .12f);
    const float e = to - course;
    b.want.steer = std::clamp(1.3f * e - .5f * rate, -.5f, .5f) * std::clamp(14.f / v, .06f, 1.f);
    b.want.rudder = std::clamp(5.f * e - 2.4f * rate, -1.f, 1.f);
}

void JetPilot::step(JetBody& b, const Runway& from, const Runway& to, const AirWay& way, const JetBody::Ground& ground, glm::vec3 wind) {
    const float h = JetBody::kStep;
    t += h;
    const float gs = std::max(b.ground_speed(), 1.f), v = std::max(b.airspeed, 1.f);
    const JetGround under = ground(float(b.cg.x), float(b.cg.z));
    const float high = b.height(under);
    const float climbing = b.vel.y;

    // Which height the wing holds at a pitch: the angle it needs for its weight, as it is flapped and banked now.
    const auto needs = [&](float extra) {
        const float q = .5f * 1.2f * v * v * JetBody::kArea, n = (1.f + extra) / std::max(.7f, std::cos(b.roll()));
        const float up = .22f + .50f * b.flap - .48f * b.spoiler * (.4f + .6f * b.flap);
        return std::clamp((JetBody::kMass * kG * n / q - up) / 5.1f, -.08f, .24f);
    };

    switch (doing) {
    case Standing:
        b.want.throttle = 0; b.want.brake = 1;
        break;

    case RunUp:
        b.want.brake = 1; b.want.flap = .4f;
        b.want.throttle = ready ? .62f : 0.f;
        if (!ready) t = std::min(t, .5f);
        steer_runway(b, from);
        if (ready && t > 3.2f && b.n1[0] > .62f) begin(TakeOff);
        break;

    case TakeOff: {
        b.want.brake = 0; b.want.throttle = toward(b.want.throttle, .97f, .35f * h);
        const float a = needs(0);
        if (b.wheels_down() && v < kRotate) {
            steer_runway(b, from);
            b.want.elevator = .10f; pitch_ = b.pitch(); trim_ = 0; bank_ = 0;
            b.want.aileron = std::clamp(2.f * -b.roll(), -1.f, 1.f);
        } else {
            // The nose comes up by three degrees a second and stays there: the speed does the rest.
            hold_pitch(b, .155f, .055f, h);
            if (b.wheels_down()) { steer_runway(b, from); b.want.aileron = std::clamp(2.5f * -b.roll(), -1.f, 1.f); }
            else {
                const glm::dvec2 q = from.of(b.cg);
                const float side = b.vel.x * float(-from.ahead().y) + b.vel.z * float(from.ahead().x);
                hold_bank(b, std::clamp(-.0022f * float(q.y) - .010f * side, -.10f, .10f), h);
            }
        }
        (void)a;
        if (b.flying() && high > 9.f && climbing > 1.5f) b.want.gear = 0;
        if (high > 60.f) {
            // On to the line, wherever along it this is.
            double best = 1e18;
            for (double s = 0; s < std::min(6000.0, way.length()); s += AirWay::kStep) {
                const auto p = way.point(s).p; const double d = (p.x - b.cg.x) * (p.x - b.cg.x) + (p.z - b.cg.z) * (p.z - b.cg.z);
                if (d < best) { best = d; along = s; }
            }
            begin(OnWay); thr_ = 0;
        }
        break;
    }

    case GoAround: {
        b.want.throttle = toward(b.want.throttle, .97f, .6f * h);
        b.want.reverse = b.want.brake = 0; b.want.spoiler = 0;
        hold_pitch(b, v < kRotate ? .06f : .15f, .06f, h);
        const glm::dvec2 q = to.of(b.cg);
        const float side = b.vel.x * float(-to.ahead().y) + b.vel.z * float(to.ahead().x);
        if (b.flying()) hold_bank(b, std::clamp(-.0022f * float(q.y) - .010f * side, -.12f, .12f), h); else steer_runway(b, to);
        if (b.flying() && climbing > 2.f && high > 15.f) { b.want.gear = 0; b.want.flap = .4f; }
        break;      // (the caller gives it the circuit's way, and `along` on it: npc/charter.cpp)
    }

    case OnWay: case Final: {
        // Along the line. Where it is beside it and how it goes there give the bank; how high, the climb; the speed, the levers.
        AirWay::Point p = way.point(along);
        for (int k = 0; k < 3; ++k) {
            const double ds = (b.cg.x - p.p.x) * std::sin(double(p.yaw)) - (b.cg.z - p.p.z) * std::cos(double(p.yaw));
            along = std::clamp(along + ds, 0.0, way.length()); p = way.point(along);
        }
        const float e = float((b.cg.x - p.p.x) * std::cos(double(p.yaw)) + (b.cg.z - p.p.z) * std::sin(double(p.yaw)));      // (to the right of it)
        const float drift = float(b.vel.x * std::cos(p.yaw) + b.vel.z * std::sin(p.yaw));
        const bool landing = doing == Final;
        const float w = landing ? .24f : .11f;
        const auto ahead = way.point(along + gs * 1.6);                      // (a bank takes its time)
        const float want_e = std::clamp(e, -400.f, 400.f);
        const float side = gs * gs * ahead.bend - w * w * want_e - 1.9f * w * drift;
        const float most = landing ? std::clamp(high * .012f + .05f, .08f, .40f) : std::clamp(.15f + (high - 60.f) * .003f, .15f, .46f);
        hold_bank(b, std::clamp(std::atan(side / kG), -most, most), h);

        const double left = lands ? way.length() - along : 1e6;
        const float he = float(p.p.y - (b.cg.y - JetBody::kCg.y));
        float up = gs * ahead.grade + std::clamp((landing ? .30f : .10f) * he, landing ? -3.f : -8.f, landing ? 2.5f : 8.f);
        if (!landing) up = std::clamp(up, -.105f * gs, .20f * gs);
        // (not more climb than there is thrust for: the speed comes first)
        const float room = (b.airspeed - (landing ? 50.f : 72.f)) * .012f + .03f;
        const float path = std::min(std::asin(std::clamp(up / v, -.3f, .3f)), std::max(room, -.06f));
        sink_ = up;
        hold_pitch(b, path + needs(0), landing ? .06f : .045f, h);

        const float slow = float(left) < 9000.f ? 1.f : 0.f;
        float speed = p.v;
        if (left < 9000.0 && !way.at.empty() && slow > 0.f) speed = std::min(speed, 74.f + 30.f * ease(5600.f, 9000.f, float(left)));
        // (faster by the better half of the wind on the nose: near the ground there is less of it, and that much less air over the wings)
        head_ += (std::clamp(b.airspeed - gs, 0.f, 12.f) - head_) * (1.f - std::exp(-h / 4.f));
        if (left < 4600.0) speed = std::min(speed, kRef + 3.f + (high < 60.f ? std::min(add_, 7.f) : add_ = std::min(.7f * head_, 7.f)) + 14.f * ease(2300.f, 4600.f, float(left)));
        hold_speed(b, speed, std::sin(path), h);
        // Flaps and wheels by the speed and by how far it still is.
        if (left > 9000.0) { b.want.flap = v > 78.f && high > 110.f ? 0.f : b.want.flap; b.want.gear = high > 30.f ? 0.f : b.want.gear; }
        else {
            b.want.flap = left < 3600.0 && v < 78.f ? 1.f : left < 7600.0 && v < 98.f ? .45f : b.want.flap;
            if (left < 5000.0) b.want.gear = 1;
        }
        if (!landing && left < 4300.0) begin(Final);
        if (landing) {
            if (!clear && high > 12.f && left < 1500.0) { go_around(b); break; }
            if (high < 160.f && (std::abs(e) > 12.f + .12f * high || std::abs(he) > 6.f + .12f * high || b.gear < .99f)) { go_around(b); break; }
            // (with the wind from behind it comes down faster: it rounds out from higher up)
            if (high < 7.5f + std::clamp(4.5f * (-climbing - 3.f), 0.f, 7.f)) { begin(Flare); sink_ = climbing; }
        }
        break;
    }

    case Flare: {
        const glm::dvec2 q = to.of(b.cg);
        const glm::vec2 a(to.ahead());
        const float side = b.vel.x * -a.y + b.vel.z * a.x;
        // The sinking is taken off as the runway comes up: what is left is a firm half metre a second.
        const float down = -(.55f + .36f * std::max(high, 0.f));
        sink_ = toward(sink_, std::max(down, -3.4f), 1.9f * h);
        b.want.throttle = toward(b.want.throttle, 0.f, (high < 5.f && b.airspeed > kRef - 5.f ? .30f : .05f) * h);
        const float path = std::asin(std::clamp(sink_ / v, -.1f, .1f)), lag = std::clamp((sink_ - climbing) * .035f, -.05f, .05f);
        hold_pitch(b, std::clamp(path + needs(0) + lag, -.01f, .165f), .10f, h);
        // One wing a little low into the wind, and the nose round to the runway with the pedals.
        const float bank = std::clamp(-.010f * float(q.y) - .055f * side, -.09f, .09f);
        hold_bank(b, bank, h);
        const float e = turned(b.yaw(), to.yaw);
        if (high < 4.f) b.want.rudder = std::clamp(4.2f * e + 2.2f * b.spin.y, -1.f, 1.f);
        if (b.leg[1].down || b.leg[2].down) { if (touched < 0) { touched = 0; touch_sink = -climbing; pitch_ = b.pitch(); begin(Rollout); } }
        if (t > 14.f || q.x > to.length * .62f) go_around(b);
        break;
    }

    case Rollout: {
        touched += h;
        const glm::dvec2 q = to.of(b.cg);
        steer_runway(b, to);
        b.want.throttle = 0;
        b.want.aileron = std::clamp(-3.f * b.roll() + 1.f * b.spin.z, -1.f, 1.f);
        b.want.spoiler = touched > .35f ? 1.f : 0.f;
        // The nose is held off for a moment and let down, not dropped.
        if (!b.leg[0].down && touched < 5.f) hold_pitch(b, -.03f, touched < .7f ? .004f : .040f, h);
        else b.want.elevator = toward(b.want.elevator, 0.f, 1.2f * h);
        const bool nose = b.leg[0].down;
        const float room = std::max(5.f, exit_at - float(q.x));
        const float need = std::max(0.f, (gs * gs - 7.f * 7.f) / (2.f * room));                    // m/s2 to be slow at the exit
        if (nose && gs > 24.f && touched > 1.2f) { b.want.reverse = 1; b.want.throttle = b.reverse > .9f ? std::clamp(.25f + .16f * (need - .8f), .2f, .62f) : 0.f; }
        else { b.want.reverse = 0; b.want.throttle = 0; }
        const float have = std::max(0.f, -b.push.z * -1.f);
        (void)have;
        last_v_ = gs;
        const float brake = nose && touched > 1.6f ? std::clamp((need - (gs > 24.f ? 1.25f : .25f)) / 3.6f, 0.f, .95f) : 0.f;
        b.want.brake = std::max(brake, gs < 16.f && need > .4f ? .1f : 0.f);
        break;
    }
    }
    (void)wind;
}

}  // namespace vibe::npc
