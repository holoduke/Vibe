// What happens in a place: sector_logic.h. The reader (text -> steps) and the runner (a small stack machine).
#include "engine/sector_logic.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace vibe::sector_logic {
namespace {

enum Op : uint8_t {
    kPush, kVar, kStore, kNow, kHour, kNight, kRain, kWho, kValue, kX, kY, kZ, kIn,
    kAdd, kSub, kMul, kDiv, kMod, kLt, kGt, kLe, kGe, kEq, kNe, kAnd, kOr, kNot, kNeg, kRandom, kMin, kMax, kAbs, kFloor, kSqrt,
    kJump, kJumpIfNot, kRepeat, kWait, kStop,
    kAskSay, kAskTitle, kAskTask, kAskSound, kAskEffect, kAskShow, kAskHide, kAskMove, kAskTurn, kAskHeal, kAskSend,
};

struct Token { enum K : uint8_t { Word, Number, Words, Sign } k = Word; std::string s; float v = 0.0f; };

bool split(std::string_view line, std::vector<Token>& out, std::string& why) {
    out.clear();
    for (size_t i = 0; i < line.size();) {
        const char c = line[i];
        if (c == '#') break;
        if (c == ' ' || c == '\t' || c == '\r') { ++i; continue; }
        Token t;
        if (c == '"') {
            const size_t e = line.find('"', i + 1);
            if (e == std::string_view::npos) { why = "a \" without its end"; return false; }
            t.k = Token::Words; t.s = std::string(line.substr(i + 1, e - i - 1));
            if (t.s.size() > 200) { why = "words longer than 200 characters"; return false; }
            for (char& q : t.s) if (static_cast<unsigned char>(q) < 32) q = ' ';
            i = e + 1;
        } else if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && i + 1 < line.size() && std::isdigit(static_cast<unsigned char>(line[i + 1])))) {
            size_t e = i;
            while (e < line.size() && (std::isdigit(static_cast<unsigned char>(line[e])) || line[e] == '.')) ++e;
            t.k = Token::Number; t.s = std::string(line.substr(i, e - i)); t.v = std::min(std::strtof(t.s.c_str(), nullptr), 1e9f);
            i = e;
        } else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            size_t e = i;
            while (e < line.size() && (std::isalnum(static_cast<unsigned char>(line[e])) || line[e] == '_')) ++e;
            t.s = std::string(line.substr(i, e - i));
            if (t.s.size() > 64) { why = "a name longer than 64 characters"; return false; }
            i = e;
        } else {
            t.k = Token::Sign;
            const char d = i + 1 < line.size() ? line[i + 1] : ' ';
            if ((c == '<' || c == '>' || c == '=' || c == '!') && d == '=') { t.s = { c, d }; i += 2; }
            else if (std::string_view("+-*/%()<>=,").find(c) != std::string_view::npos) { t.s = c; ++i; }
            else { why = std::string("`") + c + "` means nothing here"; return false; }
        }
        out.push_back(std::move(t));
        if (out.size() > 200) { why = "a line of over 200 words"; return false; }
    }
    return true;
}

const char* const kReserved[] = { "now", "hour", "night", "rain", "who", "value", "x", "y", "z", "and", "or", "not", "in", "at", "to", "by", "random", "min", "max", "abs", "floor", "sqrt", "players", "npcs", "cars", "if", "elseif", "else", "end", "while", "repeat", "stop", "set", "wait", "on" };

struct Reader {
    Program P;
    std::vector<Token> t;
    size_t at = 0;
    int depth = 0, line_no = 0, nest = 0;
    std::string why;

    struct Open { enum K { If, While, Repeat } k; size_t top = 0; size_t test = 0; std::vector<size_t> ends; bool had_else = false; };
    std::vector<Open> open;
    // (a prop, an area named further down than it is used would be an error: they are read in a pass of their own)

    bool fail(std::string w) { if (why.empty()) why = std::move(w); return false; }
    bool more() const { return at < t.size(); }
    bool is(std::string_view s) const { return at < t.size() && t[at].k != Token::Words && t[at].s == s; }
    bool take(std::string_view s) { if (!is(s)) return false; ++at; return true; }
    bool word(std::string& s) { if (!more() || t[at].k != Token::Word) return false; s = t[at++].s; return true; }
    bool number(float& v) {                                   // a plain number
        const bool neg = take("-");
        if (!more() || t[at].k != Token::Number) return false;
        v = t[at++].v; if (neg) v = -v;
        return std::isfinite(v) && std::abs(v) < 1e7f;
    }
    int str(const std::string& s) {
        for (size_t i = 0; i < P.strings.size(); ++i) if (P.strings[i] == s) return int(i);
        P.strings.push_back(s);
        return int(P.strings.size()) - 1;
    }
    int var(const std::string& n) {
        if (const int v = P.var_at(n); v >= 0) return v;
        for (const char* r : kReserved) if (n == r) { fail("`" + n + "` is a word of its own, not a variable"); return -1; }
        if (P.vars.size() >= kVarsMost) { fail("over " + std::to_string(kVarsMost) + " variables"); return -1; }
        P.vars.push_back(n); P.first.push_back(0.0f); P.kept.push_back(0);
        return int(P.vars.size()) - 1;
    }
    bool put(uint8_t op, int push, uint8_t a = 0, int b = 0, float f = 0.0f) {
        if (P.steps.size() >= kStepsMost) return fail("over " + std::to_string(kStepsMost) + " steps");
        P.steps.push_back({ op, a, uint16_t(b), f });
        depth += push;
        return depth <= kStack - 1 || fail("too deep");
    }

    // ---- values ----
    struct Deeper { int& n; explicit Deeper(int& x) : n(x) { ++n; } ~Deeper() { --n; } };
    bool factor() {
        const Deeper d(nest);
        if (nest > 40) return fail("too many brackets");
        if (take("-")) return factor() && put(kNeg, 0);
        if (take("not")) return factor() && put(kNot, 0);
        if (take("(")) return expr() && (take(")") || fail("a ( without its )"));
        if (!more()) return fail("a value is missing");
        if (t[at].k == Token::Number) return put(kPush, 1, 0, 0, t[at++].v);
        std::string w;
        if (!word(w)) return fail("a value was expected");
        static const struct { const char* w; Op op; } plain[] = { { "now", kNow }, { "hour", kHour }, { "night", kNight }, { "rain", kRain }, { "who", kWho }, { "value", kValue }, { "x", kX }, { "y", kY }, { "z", kZ } };
        for (const auto& q : plain) if (w == q.w) return put(q.op, 1);
        for (int k = 0; k < 3; ++k) if (w == (k == 0 ? "players" : k == 1 ? "npcs" : "cars")) {
            std::string a;
            if (!take("in") || !word(a)) return fail(w + " in <area>");
            const int i = P.area_at(a);
            if (i < 0) return fail("no area `" + a + "`");
            P.watched[k] |= 1ull << i;
            return put(kIn, 1, uint8_t(k), i);
        }
        static const struct { const char* w; Op op; int n; } calls[] = { { "random", kRandom, 2 }, { "min", kMin, 2 }, { "max", kMax, 2 }, { "abs", kAbs, 1 }, { "floor", kFloor, 1 }, { "sqrt", kSqrt, 1 } };
        for (const auto& q : calls) if (w == q.w) {
            if (!take("(") || !expr()) return fail(w + "( .. )");
            if (q.n == 2 && (!take(",") || !expr())) return fail(w + "(a, b)");
            return (take(")") || fail("a ( without its )")) && put(q.op, 1 - q.n);
        }
        const int v = var(w);
        return v >= 0 && put(kVar, 1, 0, v);
    }
    bool term() {
        if (!factor()) return false;
        for (;;) {
            const Op o = is("*") ? kMul : is("/") ? kDiv : is("%") ? kMod : kPush;
            if (o == kPush) return true;
            ++at;
            if (!factor() || !put(o, -1)) return false;
        }
    }
    bool sum() {
        if (!term()) return false;
        for (;;) {
            const Op o = is("+") ? kAdd : is("-") ? kSub : kPush;
            if (o == kPush) return true;
            ++at;
            if (!term() || !put(o, -1)) return false;
        }
    }
    bool compare() {
        if (!sum()) return false;
        static const struct { const char* w; Op op; } ops[] = { { "<", kLt }, { ">", kGt }, { "<=", kLe }, { ">=", kGe }, { "==", kEq }, { "=", kEq }, { "!=", kNe } };
        for (const auto& q : ops) if (is(q.w)) { ++at; return sum() && put(q.op, -1); }
        return true;
    }
    bool both() { if (!compare()) return false; while (take("and")) if (!compare() || !put(kAnd, -1)) return false; return true; }
    bool expr() { if (!both()) return false; while (take("or")) if (!both() || !put(kOr, -1)) return false; return true; }
    bool three() { return (factor() && factor() && factor()) || fail("x y z were expected (write a sum in brackets)"); }

    // ---- the parts of the place: read first, so that a rule may name what stands below it ----
    bool named(const char* what, std::string& n, bool taken) {
        if (taken) return fail(std::string("a second ") + what + " `" + n + "`");
        return true;
    }
    bool thing(const std::string& kw) {
        std::string n;
        if (kw == "wake") { float m; if (!number(m) || m <= 0.0f) return fail("wake <metres>"); P.wake = std::min(m, kWakeMost); return true; }
        if (kw == "via") {
            if (P.tracks.empty()) return fail("`via` stands under a `track`");
            Track& T = *P.tracks.back();
            while (more()) {
                glm::vec3 q;
                if (!number(q.x) || !number(q.y) || !number(q.z)) return fail("via x y z [stop] x y z ..");
                if (T.p.size() >= kViaMost) return fail("over " + std::to_string(kViaMost) + " points");
                if (T.p.empty() || glm::distance(T.p.back(), q) > 0.05f) { T.s.push_back(T.p.empty() ? 0.0 : T.s.back() + double(glm::distance(T.p.back(), q))); T.p.push_back(q); }
                if (float v; take("pace")) {
                    if (!number(v) || !(v >= 0.5f && v <= 120.0f)) return fail("pace <0.5 .. 120 m/s>");
                    T.paces.push_back({ T.s.back(), v });
                }
                if (take("stop")) { T.stops.push_back(T.s.back()); T.side.push_back(take("left") ? int8_t(1) : take("right") ? int8_t(-1) : int8_t(0)); }
            }
            return true;
        }
        if (kw == "keep") {
            if (!word(n)) return fail("keep <variable> [= <number>]");
            const int v = var(n);
            if (v < 0) return false;
            P.kept[size_t(v)] = 1;
            if (take("=") && !number(P.first[size_t(v)])) return fail("keep <variable> = <number>");
            return true;
        }
        if (!word(n)) return fail(kw + " <name> ..");
        std::string k;
        if (kw == "area") {
            Area a; a.name = n;
            if (!named("area", n, P.area_at(n) >= 0)) return false;
            if (P.areas.size() >= kAreasMost) return fail("over " + std::to_string(kAreasMost) + " areas");
            if (!word(k) || (k != "disc" && k != "box")) return fail("area <name> disc x z r | box x0 z0 x1 z1");
            a.disc = k == "disc";
            if (!number(a.b.x) || !number(a.b.y) || !number(a.b.z) || (!a.disc && !number(a.b.w))) return fail(a.disc ? "disc x z r" : "box x0 z0 x1 z1");
            if (!a.disc) a.b = { std::min(a.b.x, a.b.z), std::min(a.b.y, a.b.w), std::max(a.b.x, a.b.z), std::max(a.b.y, a.b.w) };
            if (take("range")) a.range = true;
            if (more() && (!number(a.lo) || !number(a.hi) || a.hi <= a.lo)) return fail("the area's lowest and highest metre");
            if (take("range")) a.range = true;
            P.areas.push_back(a);
            return true;
        }
        if (kw == "target") {
            Target g; g.name = n;
            if (!named("target", n, P.target_at(n) >= 0)) return false;
            if (P.targets.size() >= kTargetsMost) return fail("over " + std::to_string(kTargetsMost) + " targets");
            glm::vec3 a, b;
            if (!take("box") || !number(a.x) || !number(a.y) || !number(a.z) || !number(b.x) || !number(b.y) || !number(b.z)) return fail("target <name> box x0 y0 z0 x1 y1 z1");
            g.lo = glm::min(a, b); g.hi = glm::max(a, b);
            P.targets.push_back(g);
            return true;
        }
        if (kw == "track") {
            if (std::any_of(P.tracks.begin(), P.tracks.end(), [&](const auto& q) { return q->name == n; })) return fail("a second track `" + n + "`");
            if (P.tracks.size() >= kTracksMost) return fail("over " + std::to_string(kTracksMost) + " tracks");
            auto T = std::make_shared<Track>(); T->name = n;
            if (take("speed") && (!number(T->speed) || !(T->speed >= 0.5f && T->speed <= 120.0f))) return fail("speed <0.5 .. 120 m/s>");
            if (take("wait") && (!number(T->wait) || !(T->wait >= 0.0f && T->wait <= 600.0f))) return fail("wait <seconds, 600 at most>");
            P.tracks.push_back(std::move(T));
            return true;
        }
        Prop p; p.name = n;      // prop
        if (!named("prop", n, P.prop_at(n) >= 0)) return false;
        if (P.props.size() >= kPropsMost) return fail("over " + std::to_string(kPropsMost) + " props");
        if (take("at") && (!number(p.at.x) || !number(p.at.y) || !number(p.at.z))) return fail("prop <name> at x y z");
        if (take("axis")) { if (!word(k) || k.size() != 1 || k[0] < 'x' || k[0] > 'z') return fail("axis x, y or z"); p.axis = k[0] - 'x'; }
        if (take("hidden")) p.hidden = true;
        if (take("spin") && (!number(p.spin) || !(std::abs(p.spin) <= 720.0f))) return fail("spin <degrees a second, 720 at most>");
        if (take("on")) {
            if (!word(k)) return fail("on <track>");
            const auto T = std::find_if(P.tracks.begin(), P.tracks.end(), [&](const auto& q) { return q->name == k; });
            if (T == P.tracks.end()) return fail("no track `" + k + "` above this line");
            p.on = *T;
            if (take("start") && (!number(p.start) || !(p.start >= 0.0f && p.start <= 1.0f))) return fail("start <0..1>");
            if (take("behind") && (!number(p.behind) || !(p.behind >= 0.0f && p.behind <= 500.0f))) return fail("behind <metres, 500 at most>");
            if (take("reach") && (!number(p.reach) || !(p.reach >= 0.2f && p.reach <= 50.0f))) return fail("reach <metres, 0.2 .. 50>");
            if (take("door")) {
                p.side = take("left") ? int8_t(1) : take("right") ? int8_t(-1) : int8_t(0);
                if (!p.side || !number(p.slide.x) || !(std::abs(p.slide.x) <= 5.0f)) return fail("door left|right <metres, 5 at most>");
            }
            std::vector<float>& S = (*T)->starts;
            if (std::find(S.begin(), S.end(), p.start) == S.end()) S.push_back(p.start);
        } else if (take("by")) {
            if (!word(k)) return fail("by <track>");
            const auto T = std::find_if(P.tracks.begin(), P.tracks.end(), [&](const auto& q) { return q->name == k; });
            if (T == P.tracks.end()) return fail("no track `" + k + "` above this line");
            float s = -1.0f;
            if (!take("stop") || !number(s) || !(s >= 0.0f && s < float((*T)->stops.size()))) return fail("by <track> stop <one of its stops, 0 the first>");
            if (!take("slide") || !number(p.slide.x) || !number(p.slide.y) || !number(p.slide.z) || !(glm::length(p.slide) <= 20.0f)) return fail("slide x y z (20 m at most)");
            p.by = *T; p.stop = int(s);
        }
        P.props.push_back(p);
        return true;
    }

    // ---- rules ----
    bool by(Rule& r, int area) {
        r.who = Who::Player;
        if (take("by")) {
            std::string w;
            if (!word(w)) return fail("by player, npc, car or anyone");
            if (w == "player") r.who = Who::Player; else if (w == "npc") r.who = Who::Npc; else if (w == "car") r.who = Who::Car; else if (w == "anyone") r.who = Who::Anyone;
            else return fail("by player, npc, car or anyone");
        }
        for (int k = 0; k < 3; ++k) if (r.who == Who::Anyone || int(r.who) == k) P.watched[k] |= 1ull << area;
        return true;
    }
    bool rule() {
        if (P.rules.size() >= kRulesMost) return fail("over " + std::to_string(kRulesMost) + " rules");
        Rule r; std::string e, n;
        if (!word(e)) return fail("on <event>");
        const auto area = [&] { if (!word(n) || (r.about = P.area_at(n)) < 0) return fail("on " + e + " <area>" + (n.empty() ? "" : ": no area `" + n + "`")); return true; };
        if (e == "start") r.on = On::Start;
        else if (e == "enter" || e == "leave") { r.on = e == "enter" ? On::Enter : On::Leave; if (!area() || !by(r, r.about)) return false; }
        else if (e == "use") {
            r.on = On::Use;
            if (!area()) return false;
            if (!more() || t[at].k != Token::Words) return fail("on use <area> \"PROMPT\"");
            r.words = str(t[at++].s.substr(0, 32));
        } else if (e == "shot" || e == "explosion") { r.on = e == "shot" ? On::Shot : On::Explosion; if (take("in") && !area()) return false; }
        else if (e == "hit") { r.on = On::Hit; if (!word(n) || (r.about = P.target_at(n)) < 0) return fail("on hit <target>"); }
        else if (e == "every") { r.on = On::Every; if (!number(r.param) || r.param < 0.05f) return fail("on every <seconds>, 0.05 at the least"); }
        else if (e == "hour") { r.on = On::Hour; if (!number(r.param) || r.param < 0.0f || r.param >= 24.0f) return fail("on hour <0..24>"); }
        else if (e == "morning") r.on = On::Morning;
        else if (e == "evening") r.on = On::Evening;
        else if (e == "message") { r.on = On::Message; if (!word(n)) return fail("on message <name>"); r.words = str(n); }
        else return fail("`" + e + "` is no event of version " + std::to_string(kFormat));
        r.pc = uint32_t(P.steps.size());
        P.listens |= 1u << int(r.on);
        P.rules.push_back(r);
        return true;
    }
    bool close_rule() {
        if (!open.empty()) return fail("an `end` is missing before this line");
        return P.rules.empty() || put(kStop, 0);
    }
    bool text(int& s) { if (!more() || t[at].k != Token::Words) return false; s = str(t[at++].s); return true; }
    bool over(float d) { return put(kPush, 1, 0, 0, d); }      // a value that was not given

    bool statement(const std::string& kw) {
        depth = 0;
        for (const Open& o : open) depth += o.k == Open::Repeat;
        std::string n; int s = -1, s2 = -1;
        const auto prop = [&](int& i) { if (!word(n) || (i = P.prop_at(n)) < 0) return fail(kw + " <prop>" + (n.empty() ? "" : ": no prop `" + n + "`")); return true; };
        if (kw == "set") {
            if (!word(n) || !take("=")) return fail("set <variable> = <value>");
            const int v = var(n);
            return v >= 0 && expr() && put(kStore, -1, 0, v);
        }
        if (kw == "wait") return expr() && put(kWait, -1);
        if (kw == "stop") return put(kStop, 0);
        if (kw == "if" || kw == "while") {
            if (open.size() > 12) return fail("too deep");
            Open o; o.k = kw == "if" ? Open::If : Open::While; o.top = P.steps.size();
            if (!expr() || !put(kJumpIfNot, -1)) return false;
            o.test = P.steps.size() - 1;
            open.push_back(o);
            return true;
        }
        if (kw == "repeat") {
            if (open.size() > 12) return fail("too deep");
            Open o; o.k = Open::Repeat;
            if (!expr()) return false;
            o.top = o.test = P.steps.size();
            open.push_back(o);
            return put(kRepeat, 0);
        }
        if (kw == "else" || kw == "elseif") {
            if (open.empty() || open.back().k != Open::If || open.back().had_else) return fail(kw + " without its if");
            Open& o = open.back();
            if (!put(kJump, 0)) return false;
            o.ends.push_back(P.steps.size() - 1);
            P.steps[o.test].b = uint16_t(P.steps.size());
            o.test = 0;
            if (kw == "else") { o.had_else = true; return true; }
            if (!expr() || !put(kJumpIfNot, -1)) return false;
            o.test = P.steps.size() - 1;
            return true;
        }
        if (kw == "end") {
            if (open.empty()) return fail("an `end` too many");
            Open o = open.back();
            if (o.k != Open::If && !put(kJump, 0, 0, int(o.top))) return false;
            if (o.k != Open::If || !o.had_else) P.steps[o.test].b = uint16_t(P.steps.size());
            for (const size_t e : o.ends) P.steps[e].b = uint16_t(P.steps.size());
            open.pop_back();
            return true;
        }
        if (kw == "say" || kw == "task") {
            if (!text(s)) return fail(kw + " \"words\"");
            if (kw == "task") return put(kAskTask, 0, 0, s);
            return (more() ? expr() : over(0.0f)) && put(kAskSay, -1, 0, s);
        }
        if (kw == "title") {
            if (!text(s)) return fail("title \"BIG\" [\"small\"]");
            if (!text(s2)) s2 = str("");
            return over(float(s2)) && put(kAskTitle, -1, 0, s);
        }
        if (kw == "sound" || kw == "effect") {
            if (!word(n)) return fail(kw + " <name>");
            const bool fx = kw == "effect";
            if (fx && n != "smoke" && n != "spark" && n != "dust" && n != "blast") return fail("effect smoke, spark, dust or blast");
            s = str(n);
            const bool placed = take("at");
            if (fx && !placed) return fail("effect <name> at x y z");
            if (!(placed ? three() : over(0) && over(0) && over(0))) return false;
            if (!(take(fx ? "size" : "volume") ? expr() : over(1.0f))) return false;
            return put(fx ? kAskEffect : kAskSound, -4, placed, s);
        }
        int p = -1;
        if (kw == "show" || kw == "hide") return prop(p) && put(kw == "show" ? kAskShow : kAskHide, 0, 0, p);
        if (kw == "move") return prop(p) && (take("to") || fail("move <prop> to x y z [in <seconds>]")) && three() && (take("in") ? expr() : over(0.0f)) && put(kAskMove, -4, take("steady") ? 1 : 0, p);
        if (kw == "turn") {
            if (!prop(p)) return false;
            const uint8_t by = take("by") ? 2 : 0;
            if (!by && !take("to")) return fail("turn <prop> to|by <degrees> [in <seconds>] [steady]");
            return sum() && (take("in") ? expr() : over(0.0f)) && put(kAskTurn, -2, uint8_t(by | (take("steady") ? 1 : 0)), p);
        }
        if (kw == "heal") return expr() && put(kAskHeal, -1);
        if (kw == "send") {
            if (!word(n)) return fail("send <name> [value <v>] [to <place>]");
            s = str(n); s2 = str("");
            if (!(take("value") ? expr() : over(0.0f))) return false;
            if (take("to")) { if (!more() || t[at].k == Token::Sign) return fail("to <place id>"); s2 = str(t[at++].s); }
            return over(float(s2)) && put(kAskSend, -2, 0, s);
        }
        return fail("`" + kw + "` is nothing version " + std::to_string(kFormat) + " knows");
    }
};

float fin(float v) { return std::isfinite(v) ? std::clamp(v, -1e9f, 1e9f) : 0.0f; }
bool in_area(const Area& a, glm::vec3 p, float slack) {
    if (p.y < a.lo - slack || p.y > a.hi + slack) return false;
    if (a.disc) { const float dx = p.x - a.b.x, dz = p.z - a.b.y, r = a.b.z + slack; return dx * dx + dz * dz <= r * r; }
    return p.x >= a.b.x - slack && p.x <= a.b.z + slack && p.z >= a.b.y - slack && p.z <= a.b.w + slack;
}
template<class V> int find_name(const V& v, std::string_view n) { for (size_t i = 0; i < v.size(); ++i) if (v[i].name == n) return int(i); return -1; }
}  // namespace

int Program::area_at(std::string_view n) const { return find_name(areas, n); }
int Program::target_at(std::string_view n) const { return find_name(targets, n); }
int Program::prop_at(std::string_view n) const { return find_name(props, n); }
int Program::var_at(std::string_view n) const { for (size_t i = 0; i < vars.size(); ++i) if (vars[i] == n) return int(i); return -1; }

bool parse(std::string_view text, Program& out, std::string* error) {
    const auto say = [&](const std::string& w) { if (error) *error = w; return false; };
    if (text.size() > kTextMost) return say("over " + std::to_string(kTextMost >> 10) + " KB");
    std::vector<std::string_view> lines;
    for (size_t a = 0; a <= text.size();) { size_t e = text.find('\n', a); if (e == std::string_view::npos) e = text.size(); lines.push_back(text.substr(a, e - a)); a = e + 1; }
    Reader R;
    const auto part = [](const std::string& w) { return w == "wake" || w == "keep" || w == "area" || w == "target" || w == "prop" || w == "track" || w == "via"; };
    for (int pass = 0; pass < 2; ++pass) {
        int format = 0;
        bool in_rule = false;
        for (size_t i = 0; i < lines.size(); ++i) {
            const auto bad = [&](const std::string& w) { return say("line " + std::to_string(i + 1) + ": " + w); };
            std::string why;
            if (!split(lines[i], R.t, why)) return bad(why);
            R.at = 0;
            if (R.t.empty()) continue;
            std::string kw;
            if (!format) {
                // (`vibe-logic 1`: read as a value it is vibe - logic)
                if (R.t.size() != 4 || R.t[0].s != "vibe" || R.t[1].s != "-" || R.t[2].s != "logic" || R.t[3].k != Token::Number) return bad("the first statement must be `vibe-logic <version>`");
                format = int(R.t[3].v);
                if (format < 1 || format > kFormat) return bad("version " + std::to_string(format) + " is not one this game reads (" + std::to_string(kFormat) + ")");
                continue;
            }
            if (!R.word(kw)) return bad("a statement was expected");
            if (part(kw)) { if (pass == 0) { if (!R.thing(kw)) return bad(R.why); } else continue; }
            else if (pass == 0) continue;
            else if (kw == "on") { if ((in_rule && !R.close_rule()) || !R.rule()) return bad(R.why); in_rule = true; }
            else if (!in_rule) return bad("`" + kw + "` stands before the first `on`");
            else if (!R.statement(kw)) return bad(R.why);
            if (R.more()) return bad("`" + R.t[R.at].s + "`: too much on this line");
            if (R.P.strings.size() > kStringsMost) return bad("over " + std::to_string(kStringsMost) + " different words");
        }
        if (!format) return say("empty");
        if (pass == 0) for (const auto& T : R.P.tracks) if (!T->close()) return say("track " + T->name + ": three points at least, 40 m long at least, and its stations as far apart as a train needs to start and stop");
        if (pass == 1 && in_rule && !R.close_rule()) return say("the last rule: " + (R.open.empty() ? R.why : std::string("an `end` is missing")));
    }
    out = std::move(R.P);
    return true;
}

// ============================================================================ running
static float eased(bool steady, float u) { return steady ? glm::clamp(u, 0.0f, 1.0f) : glm::smoothstep(0.0f, 1.0f, u); }
glm::vec3 Motion::offset(double t) const {
    const float u = m1 <= m0 || t >= m1 ? 1.0f : eased(steady_move, float((t - m0) / (m1 - m0)));
    return glm::mix(from, to, u);
}
float Motion::angle(double t) const {
    const float u = t1 <= t0 || t >= t1 ? 1.0f : eased(steady_turn, float((t - t0) / (t1 - t0)));
    return a0 + (a1 - a0) * u;
}
// ---- a track: between two stations as fast as it may, away from the one and up to the other evenly (kTrackPull)
static double leg_time(double d, double v) { return d >= v * v / kTrackPull ? d / v + v / kTrackPull : 2.0 * std::sqrt(d / kTrackPull); }
bool Track::close() {
    if (p.size() < 3) return false;
    s.push_back(s.back() + double(glm::distance(p.back(), p.front()))); p.push_back(p.front());
    length = s.back();
    if (length < 40.0) return false;
    if (stops.empty() && paces.empty()) { round = length / double(speed); return true; }
    for (size_t i = 0; i < stops.size(); ++i) if ((i + 1 < stops.size() ? stops[i + 1] - stops[i] : length - stops[i] + stops[0]) < 10.0) return false;
    if (!paces.empty()) { work_out(); round = run_.back().t + double(wait) * double(stops.size()); return true; }
    round = 0.0;
    for (size_t i = 0; i < stops.size(); ++i) {
        const double d = i + 1 < stops.size() ? stops[i + 1] - stops[i] : length - stops[i] + stops[0];
        legs_.push_back(leg_time(d, double(speed)));
        round += double(wait) + legs_.back();
    }
    return true;
}
// Every two metres and at every stop: as fast as that stretch lets it, no faster than it can have become by then, nor than it can still slow down from.
void Track::work_out() {
    std::vector<double> at = stops;
    for (double m = 0.0; m < length; m += 2.0) at.push_back(m);
    std::sort(at.begin(), at.end());
    at.erase(std::unique(at.begin(), at.end(), [](double a, double b) { return b - a < 1e-6; }), at.end());
    const size_t n = at.size();
    const auto limit = [&](double m) { float v = paces.back().second; for (const auto& [from, q] : paces) if (m >= from - 1e-6) v = q; return double(v); };
    std::vector<double> v(n);
    for (size_t i = 0; i < n; ++i) v[i] = std::min(limit(at[i]), limit(at[(i + n - 1) % n]));
    for (const double q : stops) v[size_t(std::lower_bound(at.begin(), at.end(), q - 1e-6) - at.begin())] = 0.0;
    const auto far = [&](size_t i) { return i + 1 < n ? at[i + 1] - at[i] : length - at[i]; };
    for (size_t k = 0; k < 2 * n; ++k) { const size_t i = k % n, j = (i + 1) % n; v[j] = std::min(v[j], std::sqrt(v[i] * v[i] + 2.0 * kTrackPull * far(i))); }
    for (size_t k = 2 * n; k-- > 0;) { const size_t i = k % n, j = (i + 1) % n; v[i] = std::min(v[i], std::sqrt(v[j] * v[j] + 2.0 * kTrackPull * far(i))); }
    double t = 0.0;
    for (size_t i = 0; i < n; ++i) { run_.push_back({ at[i], v[i], t }); t += 2.0 * far(i) / std::max(v[i] + v[(i + 1) % n], 1e-3); }
    run_.push_back({ length, v[0], t });
    const auto when = [&](double m) { return std::lower_bound(run_.begin(), run_.end(), m - 1e-6, [](const Run& r, double q) { return r.m < q; })->t; };
    for (size_t i = 0; i < stops.size(); ++i) legs_.push_back(i + 1 < stops.size() ? when(stops[i + 1]) - when(stops[i]) : t - when(stops[i]) + when(stops[0]));
}
double Track::metres(double t) const {
    t = std::fmod(t, round); if (t < 0.0) t += round;
    const double v = double(speed);
    const auto along = [&](double q) {      // (the metres after so many seconds of driving, from the track's first point)
        q = std::fmod(q, run_.back().t);
        const size_t i = size_t(std::clamp<ptrdiff_t>(std::upper_bound(run_.begin(), run_.end(), q, [](double a, const Run& r) { return a < r.t; }) - run_.begin() - 1, 0, ptrdiff_t(run_.size()) - 2));
        const Run &a = run_[i], &b = run_[i + 1];
        const double h = q - a.t;
        return std::min(b.m, a.m + a.v * h + (b.v * b.v - a.v * a.v) / (4.0 * std::max(b.m - a.m, 1e-6)) * h * h);
    };
    if (stops.empty()) return run_.empty() ? t * v : along(t);
    for (size_t i = 0; i < stops.size(); ++i) {
        if (t <= double(wait)) return stops[i];
        t -= double(wait);
        const double d = i + 1 < stops.size() ? stops[i + 1] - stops[i] : length - stops[i] + stops[0], T = legs_[i];
        if (t >= T) { t -= T; continue; }
        if (!run_.empty()) return std::fmod(along(std::lower_bound(run_.begin(), run_.end(), stops[i] - 1e-6, [](const Run& r, double q) { return r.m < q; })->t + t), length);
        const double up = std::min(v / kTrackPull, 0.5 * T), top = up * kTrackPull;      // (how long it gathers speed, and to what)
        const double u = t < up ? 0.5 * kTrackPull * t * t : t < T - up ? 0.5 * top * up + top * (t - up) : d - 0.5 * kTrackPull * (T - t) * (T - t);
        return std::fmod(stops[i] + u, length);
    }
    return stops[0];
}
Track::Stand Track::stand(double t) const {
    if (stops.empty()) return {};
    t = std::fmod(t, round); if (t < 0.0) t += round;
    const double w = double(wait);
    for (size_t i = 0; i < stops.size(); ++i) {
        if (t <= w) return { int(i), t, w - t };
        t -= w;
        const double T = legs_[i];
        if (t < T) return { int((i + 1) % stops.size()), t - T, T - t + w };
        t -= T;
    }
    return { 0, 0.0, w };
}
float Track::doors(const Stand& s) {
    if (s.stop < 0) return 0.0f;
    return float(glm::smoothstep(0.0, 1.0, std::min(s.since - kDoorsAfter, s.left - kDoorsBefore) / kDoorsTake));
}
float Track::gate(int stop, double t) const {
    float open = 0.0f;
    for (const float b : starts) if (const Stand s = stand(t + double(b) * round); s.stop == stop) open = std::max(open, doors(s));
    return open;
}
glm::vec3 Prop::slid(double t) const {
    if (by) return slide * by->gate(stop, t);
    if (!on || !side) return glm::vec3(0.0f);
    const Track::Stand s = on->stand(t + double(start) * on->round);
    return s.stop >= 0 && on->side[size_t(s.stop)] == side ? slide * Track::doors(s) : glm::vec3(0.0f);
}
bool Prop::goes(double t) const {
    if (on) return true;
    if (!by) return false;
    const float a = by->gate(stop, t);
    return a > 0.0f && a < 1.0f;
}
glm::vec3 Track::point(double m) const {
    m = std::fmod(m, length); if (m < 0.0) m += length;
    const size_t i = size_t(std::clamp<ptrdiff_t>(std::upper_bound(s.begin(), s.end(), m) - s.begin() - 1, 0, ptrdiff_t(p.size()) - 2));
    return glm::mix(p[i], p[i + 1], float((m - s[i]) / std::max(s[i + 1] - s[i], 1e-6)));
}
glm::mat4 Motion::pose(const Prop& p, double t) const {
    if (p.on) {      // (its middle lies between its axles, its front looks from the one to the other)
        const double m = p.on->metres(t + double(p.start) * p.on->round) - double(p.behind);
        const glm::vec3 a = p.on->point(m - double(p.reach)), b = p.on->point(m + double(p.reach)), x = glm::normalize(b - a), z = glm::normalize(glm::cross(x, glm::vec3(0.0f, 1.0f, 0.0f))), y = glm::cross(z, x);
        const glm::mat4 F(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(0.5f * (a + b) + offset(t), 1.0f));
        return glm::translate(F, (p.side ? p.slid(t) : glm::vec3(0.0f)) - p.at);
    }
    const glm::mat4 T = glm::translate(glm::mat4(1.0f), p.at + offset(t) + (p.by ? p.slid(t) : glm::vec3(0.0f)));
    glm::vec3 axis(0.0f); axis[p.axis] = 1.0f;
    const float a = angle(t) + (p.spin != 0.0f ? float(std::fmod(double(p.spin) * t, 360.0)) : 0.0f);
    return glm::translate(a == 0.0f ? T : glm::rotate(T, glm::radians(a), axis), -p.at);
}

Trains trains_of(const Program& P) {
    Trains r;
    for (size_t i = 0; i < P.props.size(); ++i) if (const Prop& p = P.props[i]; p.on && !p.side && !p.on->stops.empty() && (!r.track || p.on.get() == r.track)) { r.track = p.on.get(); r.cars.push_back(int(i)); }
    std::sort(r.cars.begin(), r.cars.end(), [&](int a, int b) { const Prop &p = P.props[size_t(a)], &q = P.props[size_t(b)]; return p.start != q.start ? p.start < q.start : p.behind < q.behind; });
    for (const int i : r.cars) if (const float s = P.props[size_t(i)].start; r.starts.empty() || r.starts.back() != s) r.starts.push_back(s);
    r.each = r.starts.empty() ? 0 : int(r.cars.size() / r.starts.size());
    if (r.starts.size() * size_t(r.each) != r.cars.size()) r.each = 0;      // (trains of one length only)
    return r;
}
glm::mat4 Trains::car(const Program& P, int train, int c, double t) const {
    const Prop& p = P.props[size_t(cars[size_t(train * each + c)])];
    return glm::translate(Motion{}.pose(p, t), p.at);
}

Place::Place(std::shared_ptr<const Program> p) : p_(std::move(p)) {
    vars_ = p_->first;
    motions_.resize(p_->props.size());
    for (size_t i = 0; i < motions_.size(); ++i) motions_[i].shown = !p_->props[i].hidden;
    next_.assign(p_->rules.size(), -1.0);
    for (const char c : p_->vars.empty() ? std::string("v") : p_->vars[0]) dice_ = dice_ * 31u + uint32_t(c);
}

void Place::post(const Event& e) {
    if (asleep_ || !p_->hears(e.on)) return;
    for (size_t i = 0; i < p_->rules.size(); ++i) {
        const Rule& r = p_->rules[i];
        if (r.on != e.on) continue;
        switch (e.on) {
        case On::Enter: case On::Leave: if (r.about != e.about || (r.who != Who::Anyone && r.who != e.who)) continue; break;
        case On::Hit: if (r.about != e.about) continue; break;
        case On::Shot: case On::Explosion: if (r.about >= 0 && !in_area(p_->areas[size_t(r.about)], e.at, 0.0f)) continue; break;
        case On::Message: if (p_->strings[size_t(r.words)] != e.name) continue; break;
        case On::Use: if (int(i) != e.about) continue; break;
        case On::Every: case On::Hour: if (int(i) != e.about) continue; break;
        default: break;
        }
        if (queue_.size() >= size_t(kQueueMost)) { ++dropped_; return; }
        queue_.push_back({ int(i), e });
    }
}

void Place::look(Who who, const Seen* s, size_t n) {
    const int k = int(who);
    if (asleep_ || k > 2 || !p_->watched[k]) return;
    for (size_t a = 0; a < p_->areas.size(); ++a) {
        if (!((p_->watched[k] >> a) & 1u)) continue;
        std::vector<uint32_t>& in = inside_[k][a];
        const Area& A = p_->areas[a];
        for (size_t q = 0; q < in.size();) {      // gone, or no longer there
            const uint32_t id = in[q];
            const Seen* f = std::find_if(s, s + n, [&](const Seen& x) { return x.id == id; });
            if (f != s + n && in_area(A, f->at, 0.35f)) { ++q; continue; }
            in[q] = in.back(); in.pop_back();
            post({ On::Leave, who, int(a), {}, 0.0f, f != s + n ? f->at : glm::vec3(0.0f) });
        }
        for (size_t q = 0; q < n && in.size() < size_t(kInsideMost); ++q) {
            if (!in_area(A, s[q].at, 0.0f) || std::find(in.begin(), in.end(), s[q].id) != in.end()) continue;
            in.push_back(s[q].id);
            post({ On::Enter, who, int(a), {}, 0.0f, s[q].at });
        }
    }
}

int Place::offer(glm::vec3 p) const {
    if (asleep_ || !p_->hears(On::Use)) return -1;
    // (not again while it is still going on: a minute on the range offers no second one in the middle of it)
    const auto busy = [&](size_t i) { for (const Run& r : runs_) if (r.rule == int(i)) return true; return false; };
    for (size_t i = 0; i < p_->rules.size(); ++i) if (p_->rules[i].on == On::Use && !busy(i) && in_area(p_->areas[size_t(p_->rules[i].about)], p, 0.0f)) return int(i);
    return -1;
}
const std::string& Place::prompt(int rule) const { return p_->strings[size_t(p_->rules[size_t(rule)].words)]; }
void Place::use(int rule, glm::vec3 at) { post({ On::Use, Who::Player, rule, {}, 0.0f, at }); }

bool Place::range_at(glm::vec3 p) const {
    for (const Area& a : p_->areas) if (a.range && in_area(a, p, 0.0f)) return !asleep_;
    return false;
}

int Place::target_on(glm::vec3 a, glm::vec3 b, float& along) const {
    int best = -1; along = 1.0f;
    if (asleep_) return -1;
    const glm::vec3 d = b - a;
    for (size_t i = 0; i < p_->targets.size(); ++i) {
        const Target& T = p_->targets[i];
        float t0 = 0.0f, t1 = along;
        bool hit = true;
        for (int k = 0; k < 3 && hit; ++k) {
            if (std::abs(d[k]) < 1e-9f) { hit = a[k] >= T.lo[k] && a[k] <= T.hi[k]; continue; }
            float u = (T.lo[k] - a[k]) / d[k], v = (T.hi[k] - a[k]) / d[k];
            if (u > v) std::swap(u, v);
            t0 = std::max(t0, u); t1 = std::min(t1, v);
            hit = t0 <= t1;
        }
        if (hit) { along = t0; best = int(i); }
    }
    return best;
}

float Place::value(std::string_view v) const { const int i = p_->var_at(v); return i < 0 ? 0.0f : vars_[size_t(i)]; }

std::string Place::words(int s) const {
    const std::string& t = p_->strings[size_t(s)];
    if (t.find('{') == std::string::npos) return t;
    std::string o;
    for (size_t i = 0; i < t.size(); ++i) {
        const size_t e = t[i] == '{' ? t.find('}', i) : std::string::npos;
        if (e == std::string::npos) { o += t[i]; continue; }
        const float v = value(std::string_view(t).substr(i + 1, e - i - 1));
        char b[32];
        std::snprintf(b, sizeof(b), std::abs(v - std::round(v)) < 0.005f ? "%.0f" : "%.1f", double(v));
        o += b[0] == '-' && b[1] == '0' && !b[2] ? "0" : b;
        i = e;
    }
    return o;
}

std::string Place::kept() const {
    std::string o;
    for (size_t i = 0; i < p_->vars.size(); ++i) if (p_->kept[i]) { char b[120]; std::snprintf(b, sizeof(b), "%s %.6g\n", p_->vars[i].c_str(), double(vars_[i])); o += b; }
    return o;
}
void Place::restore(std::string_view text) {
    for (size_t a = 0; a < text.size();) {
        size_t e = text.find('\n', a); if (e == std::string_view::npos) e = text.size();
        const std::string ln(text.substr(a, e - a)); a = e + 1;
        const size_t s = ln.find(' ');
        if (s == std::string::npos) continue;
        if (const int v = p_->var_at(ln.substr(0, s)); v >= 0 && p_->kept[size_t(v)]) vars_[size_t(v)] = fin(std::strtof(ln.c_str() + s + 1, nullptr));
    }
}

void Place::start(int rule, const Event& e) {
    const On on = p_->rules[size_t(rule)].on;
    int mine = 0;
    for (const Run& r : runs_) mine += r.rule == rule;
    if (runs_.size() >= size_t(kRunsMost) || mine >= ((on == On::Every || on == On::Hour) ? 1 : 8)) { ++dropped_; return; }      // (a beat that still runs is not started over)
    Run r;
    r.pc = p_->rules[size_t(rule)].pc; r.rule = rule; r.who = float(int(e.who)); r.value = e.value; r.at = e.at;
    runs_.push_back(r);
}

size_t Place::tick(const Now& now, size_t steps, std::vector<Request>& out) {
    ready_ = false;
    if (asleep_) return 0;
    const float dt = last_ < 0.0 ? 0.0f : float(std::clamp(now.t - last_, 0.0, 1.0));
    last_ = now.t;
    asks_ = std::min(asks_ + dt * kAsksPerSecond, kAsksBurst);
    if (!begun_) { begun_ = true; post({ On::Start }); }
    if (p_->hears(On::Every)) for (size_t i = 0; i < p_->rules.size(); ++i) {
        if (p_->rules[i].on != On::Every) continue;
        if (next_[i] < 0.0) next_[i] = now.t + p_->rules[i].param;
        if (now.t < next_[i]) continue;
        next_[i] = std::max(next_[i] + double(p_->rules[i].param), now.t);      // (a long frame is one beat, not ten)
        post({ On::Every, Who::Player, int(i) });
    }
    if (hour_ >= 0.0f && now.hour != hour_ && p_->hears(On::Hour)) {
        float step = now.hour - hour_; if (step < -12.0f) step += 24.0f;
        if (step > 0.0f && step < 2.0f) for (size_t i = 0; i < p_->rules.size(); ++i) {      // (the clock set by hand is no hour that struck)
            if (p_->rules[i].on != On::Hour) continue;
            float to = p_->rules[i].param - hour_; if (to <= 0.0f) to += 24.0f;
            if (to <= step) post({ On::Hour, Who::Player, int(i) });
        }
    }
    if (night_ >= 0.0f) {
        if (night_ < 0.5f && now.night >= 0.5f) post({ On::Evening });
        if (night_ >= 0.5f && now.night < 0.5f) post({ On::Morning });
    }
    hour_ = now.hour; night_ = now.night;
    for (const Due& d : queue_) start(d.rule, d.e);
    queue_.clear();

    size_t left = steps;
    // (each run in turn, starting where the last frame ran out: one long rule does not starve the others)
    const size_t n = runs_.size();
    std::vector<char> over(n, 0);
    for (size_t k = 0; k < n && left && !asleep_; ++k) {
        const size_t i = (turn_ + k) % n;
        Run& r = runs_[i];
        if (r.wake > now.t) continue;
        if (!step(r, now, out, left)) over[i] = 1;
        else if (r.wake <= now.t) { ready_ = true; turn_ = i; }
    }
    if (n) { size_t w = 0; for (size_t i = 0; i < n; ++i) if (!over[i]) { if (w != i) runs_[w] = runs_[i]; ++w; } runs_.resize(w); turn_ = w ? turn_ % w : 0; }
    if (asleep_) { runs_.clear(); queue_.clear(); }
    return steps - left;
}

bool Place::step(Run& r, const Now& now, std::vector<Request>& out, size_t& left) {
    const std::vector<Step>& S = p_->steps;
    float* st = r.st;
    int sp = r.sp;
    const auto ask = [&](Request q) { if (asks_ < 1.0f) { ++dropped_; return; } asks_ -= 1.0f; out.push_back(std::move(q)); };
    while (left) {
        --left;
        if (++r.since > kRunaway) {
            ++strikes_;
            why_ = "a rule ran for " + std::to_string(kRunaway) + " steps without a wait";
            if (strikes_ >= kStrikes) asleep_ = true;
            return false;
        }
        const Step& q = S[r.pc++];
        switch (q.op) {
        case kPush: st[sp++] = q.f; break;
        case kVar: st[sp++] = vars_[q.b]; break;
        case kStore: vars_[q.b] = fin(st[--sp]); break;
        case kNow: st[sp++] = float(now.t); break;
        case kHour: st[sp++] = now.hour; break;
        case kNight: st[sp++] = now.night; break;
        case kRain: st[sp++] = now.rain; break;
        case kWho: st[sp++] = r.who; break;
        case kValue: st[sp++] = r.value; break;
        case kX: st[sp++] = r.at.x; break;
        case kY: st[sp++] = r.at.y; break;
        case kZ: st[sp++] = r.at.z; break;
        case kIn: st[sp++] = float(inside_[q.a][q.b].size()); break;
        case kAdd: --sp; st[sp - 1] += st[sp]; break;
        case kSub: --sp; st[sp - 1] -= st[sp]; break;
        case kMul: --sp; st[sp - 1] = fin(st[sp - 1] * st[sp]); break;
        case kDiv: --sp; st[sp - 1] = st[sp] == 0.0f ? 0.0f : fin(st[sp - 1] / st[sp]); break;
        case kMod: --sp; st[sp - 1] = st[sp] == 0.0f ? 0.0f : fin(st[sp - 1] - std::floor(st[sp - 1] / st[sp]) * st[sp]); break;
        case kLt: --sp; st[sp - 1] = st[sp - 1] < st[sp]; break;
        case kGt: --sp; st[sp - 1] = st[sp - 1] > st[sp]; break;
        case kLe: --sp; st[sp - 1] = st[sp - 1] <= st[sp]; break;
        case kGe: --sp; st[sp - 1] = st[sp - 1] >= st[sp]; break;
        case kEq: --sp; st[sp - 1] = std::abs(st[sp - 1] - st[sp]) < 1e-4f; break;
        case kNe: --sp; st[sp - 1] = std::abs(st[sp - 1] - st[sp]) >= 1e-4f; break;
        case kAnd: --sp; st[sp - 1] = st[sp - 1] != 0.0f && st[sp] != 0.0f; break;
        case kOr: --sp; st[sp - 1] = st[sp - 1] != 0.0f || st[sp] != 0.0f; break;
        case kNot: st[sp - 1] = st[sp - 1] == 0.0f; break;
        case kNeg: st[sp - 1] = -st[sp - 1]; break;
        case kRandom: { dice_ = dice_ * 1664525u + 1013904223u; --sp; st[sp - 1] += (st[sp] - st[sp - 1]) * (float(dice_ >> 8) / 16777216.0f); break; }
        case kMin: --sp; st[sp - 1] = std::min(st[sp - 1], st[sp]); break;
        case kMax: --sp; st[sp - 1] = std::max(st[sp - 1], st[sp]); break;
        case kAbs: st[sp - 1] = std::abs(st[sp - 1]); break;
        case kFloor: st[sp - 1] = std::floor(st[sp - 1]); break;
        case kSqrt: st[sp - 1] = std::sqrt(std::max(st[sp - 1], 0.0f)); break;
        case kJump: r.pc = q.b; break;
        case kJumpIfNot: if (st[--sp] == 0.0f) r.pc = q.b; break;
        case kRepeat: if (st[sp - 1] < 0.5f) { --sp; r.pc = q.b; } else st[sp - 1] -= 1.0f; break;
        case kWait: r.wake = now.t + double(std::clamp(st[--sp], 0.0f, 86400.0f)); r.since = 0; r.sp = uint8_t(sp);
            if (r.wake <= now.t) r.wake = now.t + 1e-6;      // (`wait 0`: the next frame)
            return true;
        case kStop: return false;
        case kAskSay: { Request a; a.what = Ask::Say; a.words = words(q.b); a.seconds = std::clamp(st[--sp], 0.0f, 30.0f); ask(std::move(a)); break; }
        case kAskTitle: { Request a; a.what = Ask::Title; a.words = words(q.b); a.more = words(int(st[--sp])); ask(std::move(a)); break; }
        case kAskTask: { Request a; a.what = Ask::Task; a.words = words(q.b); ask(std::move(a)); break; }
        case kAskSound: case kAskEffect: {
            Request a; a.what = q.op == kAskSound ? Ask::Sound : Ask::Effect; a.words = p_->strings[q.b]; a.placed = q.a != 0;
            sp -= 4; a.at = { fin(st[sp]), fin(st[sp + 1]), fin(st[sp + 2]) }; a.value = std::clamp(st[sp + 3], 0.0f, 4.0f); ask(std::move(a)); break;
        }
        case kAskShow: case kAskHide: motions_[q.b].shown = q.op == kAskShow; break;      // (the props are the place's own: nothing to ask)
        case kAskMove: {
            Motion& m = motions_[q.b]; sp -= 4;
            m.from = m.offset(now.t); m.to = glm::clamp(glm::vec3(st[sp], st[sp + 1], st[sp + 2]), glm::vec3(-500.0f), glm::vec3(500.0f)); m.m0 = now.t; m.m1 = now.t + double(std::clamp(st[sp + 3], 0.0f, 600.0f)); m.steady_move = (q.a & 1) != 0; break;
        }
        case kAskTurn: { Motion& m = motions_[q.b]; sp -= 2; m.a0 = m.angle(now.t); m.a1 = std::clamp(st[sp], -36000.0f, 36000.0f);
            if (q.a & 2) { m.a0 = std::fmod(m.a0, 360.0f); m.a1 += m.a0; }      // (by: on from where it is, for ever)
            m.steady_turn = (q.a & 1) != 0; m.t0 = now.t; m.t1 = now.t + double(std::clamp(st[sp + 1], 0.0f, 600.0f)); break; }
        case kAskHeal: { Request a; a.what = Ask::Heal; a.value = std::clamp(st[--sp], 0.0f, 100.0f); ask(std::move(a)); break; }
        case kAskSend: { Request a; a.what = Ask::Send; a.words = p_->strings[q.b]; sp -= 2; a.value = fin(st[sp]); a.more = p_->strings[size_t(st[sp + 1])]; ask(std::move(a)); break; }
        default: return false;
        }
        r.sp = uint8_t(sp);
    }
    return true;
}

}  // namespace vibe::sector_logic
