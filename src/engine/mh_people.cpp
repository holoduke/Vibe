// METAHUMAN PEOPLE: the extra joints' rows from the canonical pose (mh_people.h).
#include "engine/mh_people.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace vibe::mhp {

bool parse_rig(std::string_view text, Rig& out, std::string* why) {
    out = Rig{};
    std::istringstream in{ std::string(text) };
    std::string line;
    bool head = false;
    while (std::getline(in, line)) {
        std::istringstream l(line);
        std::string w;
        if (!(l >> w)) continue;
        if (w == "mhrig") { int v = 0; l >> v; head = v == 1; continue; }
        if (w == "eye_m") { l >> out.eye_m; continue; }
        if (w == "sex") { std::string s; l >> s; out.female = s == "f"; continue; }
        if (w == "places") { std::string s; l >> s; out.places = place_bits(s); continue; }
        if (w == "hair") { glm::vec3 c; if (l >> c.r >> c.g >> c.b) out.hair = glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)); continue; }
        if (w == "girth") { float g = 0.0f; if (l >> g && g > 0.5f && g < 2.0f) out.girth = g; continue; }
        if (w == "tint") {
            std::string s; l >> s;
            const int slot = s == "top" ? 0 : s == "bottom" ? 1 : s == "third" ? 2 : -1;
            glm::vec3 c;
            while (slot >= 0 && out.tint[slot].size() < 32 && (l >> c.r >> c.g >> c.b)) out.tint[slot].push_back(glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)));
            continue;
        }
        if (w != "extra") continue;
        Extra e;
        std::string kind;
        if (!(l >> e.row >> kind >> e.a >> e.b >> e.t)) { if (why) *why = "bad extra line: " + line; return false; }
        l >> e.name;
        if (kind == "slerp") e.kind = Kind::Slerp;
        else if (kind == "twist_up") e.kind = Kind::TwistUp;
        else if (kind == "twist_lo") e.kind = Kind::TwistLo;
        else if (kind == "rigid") e.kind = Kind::Rigid;
        else { if (why) *why = "unknown kind " + kind; return false; }
        if (e.row < 0 || e.row > 255 || e.a < 0 || e.b < 0) { if (why) *why = "bad joint in: " + line; return false; }
        out.extras.push_back(std::move(e));
    }
    if (!head) { if (why) *why = "not an mhrig 1 file"; return false; }
    out.ok = true;
    return true;
}

uint32_t place_bits(std::string_view words) {
    uint32_t b = 0;
    size_t i = 0;
    while (i < words.size()) {
        size_t j = words.find(',', i);
        if (j == std::string_view::npos) j = words.size();
        const std::string_view w = words.substr(i, j - i);
        if (w == "beach") b |= kBeach;
        else if (w == "beachstaff") b |= kBeachStaff;
        else if (w == "civil") b |= kCivil;
        else if (w == "office") b |= kOffice;
        else if (w == "tech") b |= kTech;
        else if (w == "bartender") b |= kBartender;
        else if (w == "army") b |= kArmy;
        else if (w == "offduty") b |= kOffDuty;
        else if (w == "player") b |= kPlayer;
        else if (w == "medic") b |= kMedic;
        else if (w == "worker") b |= kWorker;
        else if (w == "police") b |= kPolice;
        else if (w == "pilot") b |= kPilot;
        i = j + 1;
    }
    return b;
}

int pick_identity(std::span<const Rig> rigs, std::span<const bool> ok, uint32_t place, bool female, uint32_t h) {
    int fit[kMaxIds];
    int n = 0;
    for (size_t k = 0; k < rigs.size() && k < ok.size() && n < kMaxIds; ++k)
        if (ok[k] && rigs[k].ok && (rigs[k].places & place) && rigs[k].female == female) fit[n++] = int(k);
    return n ? fit[h % uint32_t(n)] : -1;
}

UniformPick pick_uniform(std::span<const Rig> rigs, std::span<const bool> ok, uint32_t place, bool female, uint32_t h) {
    UniformPick fit[2][kMaxIds];
    int n[2] = { 0, 0 };
    for (size_t k = 0; k < rigs.size() && k < ok.size(); ++k) {
        if (!ok[k] || !rigs[k].ok) continue;
        const std::vector<Outfit>& more = rigs[k].outfits.more;
        for (size_t o = 0; o < more.size(); ++o)
            if ((more[o].places & place) && more[o].weight > 0.0f) {
                const int s = rigs[k].female == female ? 0 : 1;
                if (n[s] < kMaxIds) fit[s][n[s]++] = UniformPick{ int(k), int(o) + 1 };
                break;
            }
    }
    const int s = n[0] ? 0 : 1;
    return n[s] ? fit[s][h % uint32_t(n[s])] : UniformPick{};
}

glm::vec3 pick_tint(std::span<const glm::vec3> colours, uint32_t h, glm::vec3 fallback) {
    return colours.empty() ? fallback : colours[h % uint32_t(colours.size())];
}

glm::vec3 pick_tint(const Rig& rig, int slot, uint32_t h, glm::vec3 fallback) {
    if (slot < 0 || slot > 2) return fallback;
    return pick_tint(std::span<const glm::vec3>(rig.tint[slot]), h, fallback);
}

bool parse_outfits(std::string_view text, Outfits& out) {
    out = Outfits{};
    std::istringstream in{ std::string(text) };
    std::string line;
    bool head = false;
    Outfit* cur = nullptr;
    while (std::getline(in, line)) {
        std::istringstream l(line);
        std::string w;
        if (!(l >> w)) continue;
        if (w == "mhoutfits") { int v = 0; l >> v; head = v == 1; continue; }
        if (w == "own") { float x = 1.0f; if (l >> x) out.own = std::max(x, 0.0f); continue; }
        if (w == "outfit") {
            cur = nullptr;
            Outfit o;
            if (!(l >> o.name) || o.name.empty() || int(out.more.size()) >= kMaxOutfits) continue;
            if (!(l >> o.weight)) o.weight = 1.0f;
            o.weight = std::max(o.weight, 0.0f);
            for (std::string f, ws; l >> f >> ws;) {
                if (f == "for") o.places = place_bits(ws);       // (a uniform: "for medic")
                else if (f == "at") o.at = scene_bits(ws);       // (only there: "at day", "at bar")
                else if (f == "hat") o.hat = ws != "0";          // (a hat: the outfit's own hair files)
                else if (f == "belt") o.belt = ws != "0";        // (a web belt the game draws: the player's field uniform)
            }
            out.more.push_back(std::move(o));
            cur = &out.more.back();
            continue;
        }
        if (w == "tint" && cur) {
            std::string s; l >> s;
            const int slot = s == "top" ? 0 : s == "bottom" ? 1 : s == "third" ? 2 : -1;
            glm::vec3 c;
            while (slot >= 0 && cur->tint[slot].size() < 32 && (l >> c.r >> c.g >> c.b)) cur->tint[slot].push_back(glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)));
        }
    }
    if (!head) out = Outfits{};
    return head;
}

uint32_t scene_bits(std::string_view words) {
    uint32_t b = 0;
    size_t i = 0;
    while (i < words.size()) {
        size_t j = words.find(',', i);
        if (j == std::string_view::npos) j = words.size();
        const std::string_view w = words.substr(i, j - i);
        if (w == "day") b |= kAtDay;
        else if (w == "bar") b |= kAtBar;
        i = j + 1;
    }
    return b;
}

int find_outfit(const Outfits& o, std::string_view name) {
    if (name.empty() || name == "own" || name == "first") return 0;
    for (size_t k = 0; k < o.more.size(); ++k)
        if (o.more[k].name == name && o.more[k].weight > 0.0f) return int(k) + 1;
    return -1;
}

int pick_outfit(const Outfits& o, uint32_t h, uint32_t scene) {
    float sum = o.own;
    auto w_of = [scene](const Outfit& x) { return x.places || (x.at && !(x.at & scene)) ? 0.0f : x.weight; };      // (uniforms: only by pick_uniform; an outfit for a scene only there)
    for (const Outfit& x : o.more) sum += w_of(x);
    if (o.more.empty() || sum <= 0.0f) return 0;
    float t = float(h % 4096u) * (1.0f / 4096.0f) * sum - o.own;
    if (t < 0.0f) return 0;
    for (size_t k = 0; k < o.more.size(); ++k) {
        t -= w_of(o.more[k]);
        if (t < 0.0f) return int(k) + 1;
    }
    for (size_t k = o.more.size(); k-- > 0;) if (w_of(o.more[k]) > 0.0f) return int(k) + 1;      // (rounding at the very end)
    return 0;
}

glm::quat twist_about(const glm::quat& q, glm::vec3 axis) {
    const glm::vec3 v(q.x, q.y, q.z);
    const glm::vec3 p = axis * glm::dot(v, axis);
    glm::quat t(q.w, p.x, p.y, p.z);
    const float n = std::sqrt(t.w * t.w + glm::dot(p, p));
    if (n < 1e-6f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);       // (a half turn about a line across the axis: no twist)
    t = glm::quat(t.w / n, t.x / n, t.y / n, t.z / n);
    if (t.w < 0.0f) t = -t;
    return t;
}

namespace {
glm::quat qpow(const glm::quat& q, float s) {          // (q to the power s: the same axis, s of the angle; q.w >= 0)
    return glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), q, s);
}
}  // namespace

void extra_rows(const Rig& rig, std::span<const glm::mat3> R, std::span<const glm::vec3> P, std::span<const glm::vec3> g,
                std::span<const int> parent, std::span<glm::vec4> rows) {
    const int n = int(std::min({ R.size(), P.size(), g.size(), parent.size() }));
    // THE TWIST SHARES (2026-12-08, stage 2, agent "mh2"; docs/ARCHITECTURE.md "MetaHuman people, stage 2"). A limb's roll
    // goes along it, from none where it grows out to all of it at its end: the skin of the upper arm and the thigh
    // from kRootTwist of the bone's own twist (its row, the flesh at the shoulder / hip) through the twist joints
    // (kRootTwist + (1 - kRootTwist) t) to all of it at the elbow / knee; the forearm and the shin from NONE at the
    // elbow / knee (the forearm row loses its own roll against the upper arm: an elbow is a hinge, what the clips
    // keep there - 14 degrees on average, 28 at the 95th percentile - is the forearm's roll, which a forearm makes
    // along its length) through the twist joints (t of the roll of the hand against that) to all of it at the wrist.
    // Before, the bone's own row carried all of its twist: the flesh at the shoulder turned whole with the upper arm
    // (63 degrees at the 95th percentile) while a third of the way down only a third did - the shoulder twisted
    // against the arm. Rows of joints with no twist extras are as written.
    constexpr float kRootTwist = 0.25f;
    thread_local std::vector<glm::mat3> Rt;            // (the rows' own turns after the shares; R where nothing changes)
    Rt.assign(R.begin(), R.begin() + n);
    std::array<uint8_t, 256> kind_of{};                // (1: the root of a twist_up chain, 2: of a twist_lo one)
    for (const Extra& e : rig.extras)
        if (e.a < n && e.b < n && (e.kind == Kind::TwistUp || e.kind == Kind::TwistLo)) kind_of[size_t(e.a)] = e.kind == Kind::TwistUp ? 1 : 2;
    for (int a = 0; a < n; ++a) {
        if (!kind_of[size_t(a)]) continue;
        const int p = parent[size_t(a)];
        int child = -1;
        for (const Extra& e : rig.extras) if (e.a == a && (e.kind == Kind::TwistUp || e.kind == Kind::TwistLo)) { child = e.b; break; }
        const glm::vec3 d = g[size_t(child)] - g[size_t(a)];
        if (p < 0 || p >= n || glm::dot(d, d) < 1e-10f) continue;
        const glm::quat tw = twist_about(glm::quat_cast(glm::transpose(R[size_t(p)]) * R[size_t(a)]), glm::normalize(d));
        Rt[size_t(a)] = R[size_t(a)] * glm::mat3_cast(glm::inverse(qpow(tw, kind_of[size_t(a)] == 1 ? 1.0f - kRootTwist : 1.0f)));
        if (size_t(a) * 3 + 3 > rows.size()) continue;
        const glm::mat3& Re = Rt[size_t(a)];
        const glm::vec3 T = P[size_t(a)] - Re * g[size_t(a)];
        glm::vec4* r = &rows[size_t(a) * 3];
        r[0] = glm::vec4(Re[0][0], Re[1][0], Re[2][0], T.x);
        r[1] = glm::vec4(Re[0][1], Re[1][1], Re[2][1], T.y);
        r[2] = glm::vec4(Re[0][2], Re[1][2], Re[2][2], T.z);
    }
    for (const Extra& e : rig.extras) {
        if (e.a >= n || e.b >= n || size_t(e.row) * 3 + 3 > rows.size()) continue;
        const glm::mat3& Ra = R[size_t(e.a)];
        glm::mat3 Re = Ra;
        glm::vec3 Pe = P[size_t(e.a)] + Ra * (e.rest - g[size_t(e.a)]);
        const glm::vec3 d = g[size_t(e.b)] - g[size_t(e.a)];
        const glm::vec3 axis = glm::dot(d, d) > 1e-10f ? glm::normalize(d) : glm::vec3(0.0f, 1.0f, 0.0f);   // (the bone at rest; rest turns are none)
        switch (e.kind) {
        case Kind::Rigid: break;
        case Kind::Slerp: {
            const glm::quat qa = glm::quat_cast(Ra), qb = glm::quat_cast(R[size_t(e.b)]);
            Re = glm::mat3_cast(glm::slerp(qa, glm::dot(qa, qb) < 0.0f ? -qb : qb, e.t));
            const glm::vec3 Pb = P[size_t(e.b)] + R[size_t(e.b)] * (e.rest - g[size_t(e.b)]);
            Pe = glm::mix(Pe, Pb, e.t);
            break;
        }
        case Kind::TwistUp: {          // (A's twist against its parent, undone toward A's root)
            const int p = parent[size_t(e.a)];
            const glm::mat3 Rp = p >= 0 && p < n ? R[size_t(p)] : glm::mat3(1.0f);
            const glm::quat rel = glm::quat_cast(glm::transpose(Rp) * Ra);
            Re = Ra * glm::mat3_cast(glm::inverse(qpow(twist_about(rel, axis), 1.0f - (kRootTwist + (1.0f - kRootTwist) * e.t))));
            break;
        }
        case Kind::TwistLo: {          // (B's twist against A without A's own roll, taken up along A)
            const glm::mat3& Ra0 = Rt[size_t(e.a)];
            const glm::quat rel = glm::quat_cast(glm::transpose(Ra0) * R[size_t(e.b)]);
            Re = Ra0 * glm::mat3_cast(qpow(twist_about(rel, axis), e.t));
            break;
        }
        }
        const glm::vec3 T = Pe - Re * e.rest;
        glm::vec4* r = &rows[size_t(e.row) * 3];
        r[0] = glm::vec4(Re[0][0], Re[1][0], Re[2][0], T.x);
        r[1] = glm::vec4(Re[0][1], Re[1][1], Re[2][1], T.y);
        r[2] = glm::vec4(Re[0][2], Re[1][2], Re[2][2], T.z);
    }
}

}  // namespace vibe::mhp

// ---- WHO IS SEEN WHERE IN WHAT (mh_people.h "Ctx"; assets/people_mh/wear.txt)
namespace vibe::mhp {

namespace { const struct { const char* name; uint32_t bit; } kCtx[] = { { "beach", kCtxBeach }, { "bar", kCtxBar }, { "street", kCtxStreet },
                                                                      { "office", kCtxOffice }, { "tech", kCtxTech }, { "shop", kCtxShop },
                                                                      { "gym", kCtxGym }, { "tennis", kCtxTennis }, { "house", kCtxHouse }, { "hotel", kCtxHotel }, { "club", kCtxClub }, { "hike", kCtxHike } }; }

uint32_t ctx_bit(std::string_view word) {
    for (const auto& c : kCtx) if (word == c.name) return c.bit;
    return 0;
}

const char* ctx_name(uint32_t ctx) {
    for (const auto& c : kCtx) if (ctx == c.bit) return c.name;
    return "none";
}

int shoe_colour(uint32_t person, uint32_t ctx, bool uniform) {
    if (uniform || (ctx & (kCtxHouse | kCtxShop))) return 1;
    uint32_t h = person ^ 0x3c6ef372u;
    h ^= h >> 16; h *= 0x7feb352du;
    h ^= h >> 15; h *= 0x846ca68bu;
    h ^= h >> 16;
    //  1 black  2 dark brown  3 tan  4 off-white  5 grey  6 navy  7 burgundy  8 sand  9 olive  10 coral  11 sea green
    static constexpr uint8_t kDesk[8] = {1, 1, 2, 2, 3, 6, 7, 8}, kOut[8] = {1, 1, 1, 2, 7, 6, 8, 4};
    static constexpr uint8_t kSand[8] = {3, 8, 1, 6, 10, 11, 9, 4}, kStreet[10] = {1, 4, 5, 6, 2, 3, 7, 8, 9, 4};
    if (ctx & (kCtxOffice | kCtxTech)) return kDesk[h % 8u];
    if (ctx & (kCtxClub | kCtxHotel)) return kOut[h % 8u];
    if (ctx & (kCtxBeach | kCtxBar)) return kSand[h % 8u];
    return kStreet[h % 10u];
}

int nail_polish(uint32_t person, uint32_t ctx, bool female, bool uniform) {
    if (!female || uniform) return 0;
    uint32_t h = person ^ 0xa54ff53au;
    h ^= h >> 16; h *= 0x7feb352du;
    h ^= h >> 15; h *= 0x846ca68bu;
    h ^= h >> 16;
    if (h % 100u >= ((ctx & (kCtxClub | kCtxHotel)) ? 75u : 40u)) return 0;
    return 1 + int((h >> 8) % uint32_t(kNailPolishes));
}

glm::vec3 not_like_skin(glm::vec3 c) {
    const bool skin = c.r > 1.25f * c.g && c.r < 3.6f * c.g && c.g > 0.9f * c.b && c.g < 2.4f * c.b;
    return skin ? glm::vec3(0.6f * c.b, 1.2f * c.g, c.r) : c;
}
int limb_hair(uint32_t person, bool female) {
    if (female) return 0;
    uint32_t h = person ^ 0x510e527fu; h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    static constexpr uint8_t kMen[8] = { 1, 2, 2, 3, 3, 3, 4, 4 };
    return kMen[h % 8u];
}
int swim(uint32_t person, uint32_t ctx, bool female) {
    if (female || !(ctx & kCtxBeach)) return 0;
    uint32_t h = person ^ 0x9b05688cu; h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    return 1 + int(h % 16u);
}

Portrait portrait(uint32_t person, glm::vec3 hair) {
    // Avalanche the whole person key, including the high bits that distinguish
    // neighbours sharing a look byte. Separate streams from the wardrobe draw.
    auto sample = [person](uint32_t salt) {
        uint32_t h = person ^ salt;
        h ^= h >> 16; h *= 0x7feb352du;
        h ^= h >> 15; h *= 0x846ca68bu;
        return h ^ (h >> 16);
    };
    const uint32_t f = sample(0x59d21685u), g = sample(0xd94e38c7u);
    auto signed_byte = [](uint32_t b) { return float(b & 255u) * (2.f / 255.f) - 1.f; };
    Portrait p;
    p.shape = {signed_byte(f), signed_byte(f >> 8), signed_byte(f >> 16)};
    p.warmth = signed_byte(f >> 24);
    p.freckles = glm::clamp(signed_byte(g) * 1.65f - .35f, 0.f, 1.f);
    // Keep roots, brows and distant hair related to the original groom.
    // Less pigment can reveal a warm chestnut or cooler silver strands.
    const float tone = signed_byte(g >> 8);
    // (2027-01-01: one in eight of ANY age went grey - young women with olive-grey hair. Grey comes to who has begun to: a groom that is
    //  light and has little colour left. The others, when their hair is not black, have it fairer: dark blond to blond.)
    const float some = glm::clamp((signed_byte(g >> 16) - .74f) * 2.8f, 0.f, .68f);
    const float light = glm::dot(hair, glm::vec3(.2126f, .7152f, .0722f)), pale = hair.b / std::max(hair.r, 1e-4f);
    const bool  greying = light > .10f && pale > .55f;
    const float grey = greying ? some : 0.f, fair = !greying && light > .03f ? some : 0.f;
    const glm::vec3 dye = tone > 0 ? glm::vec3(.18f,.064f,.028f) : glm::vec3(.014f,.010f,.008f);
    p.hair = glm::mix(glm::mix(glm::mix(hair, dye, greying ? 0.f : .53f * std::abs(tone)), glm::vec3(.28f,.255f,.228f), grey), glm::vec3(.235f,.142f,.066f), fair);
    return p;
}

void parse_wear(std::string_view text, std::span<const std::string> names, std::span<const Rig> rigs, std::span<const bool> ok, Wardrobe& out) {
    out = Wardrobe{};
    out.home.resize(rigs.size());
    uint32_t remaining = UINT32_MAX;  // keep every cumulative weight representable
    std::istringstream in{ std::string(text) };
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        ++n;
        if (const size_t c = line.find('#'); c != std::string::npos) line.resize(c);
        std::istringstream l(line);
        std::string w, ctx, who, fit;
        if (!(l >> w)) continue;
        auto fault = [&](const std::string& why) { out.faults.push_back("line " + std::to_string(n) + ": " + why); };
        if (w != "wear") { fault("unknown word '" + w + "'"); continue; }
        if (!(l >> ctx >> who >> fit)) { fault("wear <context> <who> <outfit|own>"); continue; }
        Wear r;
        r.ctx = ctx_bit(ctx);
        if (!r.ctx) { fault("unknown context '" + ctx + "'"); continue; }
        for (size_t k = 0; k < names.size() && k < rigs.size(); ++k) if (names[k] == who) { r.id = int(k); break; }
        if (r.id < 0) { fault("nobody of the cast is called '" + who + "'"); continue; }
        if (size_t(r.id) >= ok.size() || !ok[size_t(r.id)] || !rigs[size_t(r.id)].ok) { fault(who + " is not loaded"); continue; }
        const Outfits& o = rigs[size_t(r.id)].outfits;
        if (fit != "own") {
            r.outfit = -1;
            for (size_t i = 0; i < o.more.size(); ++i) if (o.more[i].name == fit) { r.outfit = int(i) + 1; break; }
            if (r.outfit < 0) { fault(who + " has no outfit '" + fit + "'"); continue; }
            if (o.more[size_t(r.outfit) - 1].weight <= 0.0f) { fault(who + "'s outfit '" + fit + "' has no files"); continue; }
        }
        bool bad = false;
        for (std::string f; l >> f;) {
            const int slot = f == "top" ? 0 : f == "bottom" ? 1 : f == "third" ? 2 : -1;
            if (slot >= 0) {
                glm::vec3 c;
                if (!(l >> c.r >> c.g >> c.b)) { bad = true; break; }
                r.tint[slot] = glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)); r.has_tint[slot] = true;
            } else if (f == "fabric") {
                std::string name;
                if (!(l >> name >> r.accent.r >> r.accent.g >> r.accent.b)) { bad = true; break; }
                if (name == "breton") r.fabric = Fabric::Breton;
                else if (name == "check") r.fabric = Fabric::Check;
                else if (name == "flannel") r.fabric = Fabric::Flannel;
                else if (name == "oxford") r.fabric = Fabric::Oxford;
                else if (name == "alpine") r.fabric = Fabric::Alpine;
                else if (name == "blossom") r.fabric = Fabric::Blossom;
                else if (name == "sequin") r.fabric = Fabric::Sequin;
                else if (name == "staff") r.fabric = Fabric::Staff;
                else if (name == "coverall") r.fabric = Fabric::Coverall;
                else { bad = true; break; }
                r.accent = glm::clamp(r.accent, glm::vec3(0.f), glm::vec3(1.f));
            } else if (f == "bands") {
                std::string b; l >> b;
                r.bands = b == "medic" ? 1 : b == "worker" ? 2 : 0;
                if (!r.bands) { bad = true; break; }
            } else {
                char* end = nullptr;
                const float x = std::strtof(f.c_str(), &end);
                if (end == f.c_str() || *end || !std::isfinite(x)) { bad = true; break; }
                r.weight = std::max(x, 0.0f);
            }
        }
        if (bad) { fault("bad words after the outfit"); continue; }
        if (r.weight <= 0.0f) continue;
        // Build cumulative weights once. Appearance is queried several times for
        // each visible pedestrian. Keep file order and the original 1/64 weights.
        const double scaled = double(r.weight) * 64.0 + .5;
        if (scaled >= double(remaining) + 1.0) { fault("outfit weights exceed table capacity"); continue; }
        const uint32_t units = uint32_t(scaled);
        if (!units) continue;
        remaining -= units;
        const size_t i = out.rows.size();
        out.ruled |= r.ctx;
        out.rows.push_back(r);
        auto append = [&](Wardrobe::Pool& pool) {
            pool.push_back({int(i), (pool.empty() ? 0u : pool.back().end) + units});
        };
        const size_t id = size_t(r.id);
        append(out.by_context[std::countr_zero(r.ctx)][rigs[id].female]);
        if (r.ctx == kCtxStreet) append(out.home[id].street);
        if (r.ctx == kCtxBar) append(out.home[id].bar);
    }
}

static int choose(const Wardrobe::Pool& pool, uint32_t h) {
    if (pool.empty()) return -1;
    const uint32_t x = h % pool.back().end;
    return std::upper_bound(pool.begin(), pool.end(), x,
        [](uint32_t value, const Wardrobe::Choice& c) { return value < c.end; })->row;
}

int pick_wear(const Wardrobe& w, uint32_t ctx, bool female, uint32_t h) {
    if (!(w.ruled & ctx) || !std::has_single_bit(ctx)) return -1;
    const auto& group = w.by_context[std::countr_zero(ctx)];
    return choose(group[female].empty() ? group[!female] : group[female], h);
}

int pick_home_wear(const Wardrobe& w, int id, bool female, uint32_t h) {
    if (id >= 0 && size_t(id) < w.home.size()) {
        const auto& own = w.home[size_t(id)];
        if (!own.street.empty()) return choose(own.street, h);
        if (!own.bar.empty()) return choose(own.bar, h);
    }
    return pick_wear(w, kCtxStreet, female, h);
}

bool wear_allows(const Wardrobe& w, uint32_t ctx, int id, int outfit) {
    if (!(w.ruled & ctx)) return true;
    for (const Wear& r : w.rows) if (r.ctx == ctx && r.id == id && r.outfit == outfit) return true;
    return false;
}

// THE FAR RULE (mh_people.h). The file: "QCH1", bones, vertices, indices (u32 counts); a bone 60 bytes; a vertex 40 - place
// 3 f, normal 3 f, uv 2 f, joints 4 u8, weights 4 u8; indices u32, three a triangle. A triangle's part is its first vertex's.
bool worn_cover(std::span<const uint8_t> q, Cover& out) {
    out = Cover{};
    if (q.size() < 16 || std::memcmp(q.data(), "QCH1", 4) != 0) return false;
    uint32_t n[3];
    std::memcpy(n, q.data() + 4, 12);
    const uint64_t at_v = 16ull + uint64_t(n[0]) * 60ull, at_i = at_v + uint64_t(n[1]) * 40ull;
    if (at_i + uint64_t(n[2]) * 4ull > q.size()) return false;
    auto vert = [&](uint32_t i, glm::vec3& p) { float f[8]; std::memcpy(f, q.data() + at_v + uint64_t(i) * 40ull, 32); p = { f[0], f[1], f[2] }; return f[6]; };
    for (uint32_t t = 0; t + 2 < n[2]; t += 3) {
        uint32_t i[3];
        std::memcpy(i, q.data() + at_i + uint64_t(t) * 4ull, 12);
        if (i[0] >= n[1] || i[1] >= n[1] || i[2] >= n[1]) return false;
        glm::vec3 a, b, c;
        const float u = vert(i[0], a);
        vert(i[1], b); vert(i[2], c);
        const int part = int(std::floor(u / 4.0f)) - 16;
        if (part >= 0 && part < kCoverParts) out.area[part] += 0.5f * glm::length(glm::cross(b - a, c - a));
    }
    return true;
}

uint32_t far_missing(const Cover& near, const Cover& far) {
    uint32_t bits = 0;
    for (int p = 0; p < kCoverParts; ++p)
        if (is_garment_part(p) && near.area[p] >= kWornMin && far.area[p] < kFarKeep * near.area[p]) bits |= 1u << p;
    return bits;
}

}  // namespace vibe::mhp
