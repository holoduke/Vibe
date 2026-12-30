// The sector register: sector_register.h.
#include "engine/sector_register.h"

#include "engine/globe.h"
#include "engine/place_fetch.h"
#include "engine/resource.h"
#include "engine/sector_card.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace vibe::sector_register {
namespace {
bool starts(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }
bool url(std::string_view s) { return s.find("://") != std::string_view::npos; }
bool id_ok(const std::string& w) {
    if (w.empty() || w.size() > 64) return false;
    for (const char c : w) if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') return false;
    return true;
}
// Whether a sector has a point within `radius` metres of G (by its bounding circle).
bool reaches(sector::Id id, const glm::dvec3& G, double radius) { return globe::ground_distance(sector::centre(id), G) <= radius + sector::radius_m(id); }
std::string words(std::istringstream& ls) {      // "<words>", of printing characters only
    std::string s, w;
    if (!(ls >> w) || w[0] != '"') return {};
    s = w.substr(1);
    while (s.empty() || s.back() != '"') { if (!(ls >> w)) return {}; s += " " + w; }
    s.pop_back();
    for (char& c : s) if (static_cast<unsigned char>(c) < 32) c = ' ';
    if (s.size() > 60) s.resize(60);
    return s;
}
}  // namespace

std::string join(const std::string& file, const std::string& rel) {
    if (rel.empty() || rel.size() > 600) return {};
    if (url(rel)) return starts(rel, "file://") || starts(rel, "http://") || starts(rel, "https://") ? rel : std::string();
    const bool from_net = starts(file, "http://") || starts(file, "https://");
    const bool whole = rel[0] == '/' || rel[0] == '\\' || (rel.size() > 1 && rel[1] == ':');
    if (whole) return from_net ? std::string() : rel;                              // (somebody's server does not name files on this machine)
    std::string base = file.substr(0, file.find_last_of("/\\"));
    const size_t host_end = url(file) ? file.find('/', file.find("://") + 3) : 0;
    std::istringstream in(rel);
    std::string part;
    while (std::getline(in, part, '/')) {
        if (part.empty() || part == ".") continue;
        if (part == "..") {
            const size_t cut = base.find_last_of('/');
            if (cut == std::string::npos || (host_end != std::string::npos && host_end && cut < host_end)) return {};      // (not out of its server)
            base.resize(cut);
        } else base += "/" + part;
    }
    return base;
}

bool parse(std::string_view text, const std::string& file, sector::Id within, Node& out, std::string* error) {
    Node n;
    if (text.size() > kBytesMost) { if (error) *error = "over " + std::to_string(kBytesMost) + " bytes"; return false; }
    std::istringstream in{ std::string(text) };
    std::string line;
    int no = 0, format = 0;
    const auto bad = [&](const std::string& w) { if (n.problems.size() < 8) n.problems.push_back("line " + std::to_string(no) + ": " + w); };
    while (std::getline(in, line)) {
        if (++no > int(kLinesMost)) { bad("more lines than one file may have"); break; }
        if (const size_t h = line.find('#'); h != std::string::npos) line.resize(h);
        std::istringstream ls(line);
        std::string kw, s;
        if (!(ls >> kw)) continue;
        if (format == 0) {
            if (kw != "vibe-sectors" || !(ls >> format) || format < 1) { if (error) *error = "the first statement must be `vibe-sectors <format>`"; return false; }
            if (format > kFormat) { if (error) *error = "format " + std::to_string(format) + " is newer than this game reads"; return false; }
            continue;
        }
        if (kw == "overview") {
            if (!(ls >> s) || (s = join(file, s)).empty()) { bad("overview <file>"); continue; }
            n.overview = s;
            continue;
        }
        sector::Id id;
        if (kw != "branch" && kw != "place" && kw != "road" && kw != "village" && kw != "empty") { bad("`" + kw + "` is not branch, place, road, village, empty or overview"); continue; }
        if (!(ls >> s) || !sector::parse(s, id)) { bad(kw + " <sector>, such as 2-9-263-255"); continue; }
        if (within.v && !sector::contains(within, id)) { bad(s + " lies outside " + sector::name(within) + ", which this file speaks for"); continue; }
        if (kw == "branch") {
            if (within.v && id.level() <= within.level()) { bad("a branch goes deeper than its own file"); continue; }
            std::string a = s + ".sectors";
            ls >> a;
            a = join(file, a);
            if (a.empty()) { bad("no address this register may give"); continue; }
            n.branches.push_back({ id, a });
            continue;
        }
        Entry e; e.sector = id;
        if (kw == "place" || kw == "road") {
            e.what = kw == "road" ? Entry::Road : Entry::Place;
            std::string from;
            if (!(ls >> e.id >> e.version >> from) || !id_ok(e.id) || e.version < 0) { bad(kw + " <sector> <id> <version> <address>"); continue; }
            if (id.level() < 6) { bad("a " + kw + " stands in a sector of level 6 or deeper"); continue; }
            e.from = join(file, from);
            if (e.from.empty()) { bad("no address this register may give"); continue; }
            while (e.from.size() > 1 && e.from.back() == '/') e.from.pop_back();
        } else e.what = kw == "empty" ? Entry::Empty : Entry::Village;
        bool ok = true;
        while (ok && ls >> s) {
            if (s == "name") { e.name = words(ls); ok = !e.name.empty(); }
            else if (s == "reach" && e.package()) { ok = bool(ls >> e.reach) && e.reach > 0.0f; e.reach = std::min(e.reach, kReachMost); }
            else if (s == "high" && e.package()) ok = bool(ls >> e.high) && e.high > 0.0f;
            else if (s == "kind" && e.what == Entry::Village) { ok = bool(ls >> s) && (e.wish.kind = settlements::kind_of(s)) != settlements::Kind::None; }
            else if (s == "houses" && e.what == Entry::Village) ok = bool(ls >> e.wish.houses) && e.wish.houses > 0 && e.wish.houses <= 24;
            else ok = false;
        }
        if (!ok) { bad(kw + ": what follows is not understood"); continue; }
        if (e.what == Entry::Village) {
            if (id.level() != settlements::kLevel) { bad("a village has a sector of level " + std::to_string(settlements::kLevel)); continue; }
            e.wish.name = e.name; e.wish.must = true;
        }
        n.entries.push_back(std::move(e));
    }
    if (format == 0) { if (error) *error = "empty"; return false; }
    out = std::move(n);
    return true;
}

void Register::add_source(const std::string& folder) {
    std::string f = folder;
    while (f.size() > 1 && (f.back() == '/' || f.back() == '\\')) f.pop_back();
    sources_.push_back(f + "/root.sectors");
}

void Register::walk(const std::string& file, sector::Id within, int depth, const glm::dvec3& G, double radius, double now, std::vector<Entry>& out, std::vector<Overview>* far_out) {
    Held& h = nodes_[file];
    h.used = ++tick_;
    if (now >= h.retry) {
        std::string text, err;
        bool gone = false;
        ++reads_;
        if (read_(file, text, gone, &err)) {
            Node n;
            if (parse(text, file, within, n, &err)) {
                for (const std::string& p : n.problems) log_.push_back(file + ", " + p);
                h.node = std::move(n); h.have = true; h.gone = false; h.tries = 0; h.at = now; h.retry = now + kFresh;
            } else { log_.push_back(file + ": not used - " + err); h.retry = now + kFresh; }
        } else if (gone) { h.gone = true; h.have = false; h.node = {}; h.retry = now + kFresh; }
        else {
            ++h.tries;
            h.retry = now + place_fetch::retry_delay(h.tries, false);
            if (h.tries == 1) log_.push_back(file + ": no answer - " + err + (h.have ? " (what it said before still counts)" : ""));
        }
    }
    if (!h.have) return;
    // (a copy: what is read below may move the table)
    std::vector<Branch> down;
    Overview o;
    for (const Entry& e : h.node.entries) if (reaches(e.sector, G, radius)) { out.push_back(e); if (e.package()) o.places.push_back(e); }
    if (far_out && !h.node.overview.empty() && !o.places.empty()) { o.address = h.node.overview; far_out->push_back(std::move(o)); }
    for (const Branch& b : h.node.branches) if (reaches(b.sector, G, radius)) down.push_back(b);
    if (depth + 1 < kDepthMost) for (const Branch& b : down) walk(b.file, b.sector, depth + 1, G, radius, now, out, far_out);
}

void Register::around(const glm::dvec3& G, double radius, double now, std::vector<Entry>& out, std::vector<Overview>* far_out) {
    for (const std::string& s : sources_) walk(s, sector::Id{}, 0, G, radius, now, out, far_out);
    while (nodes_.size() > kNodesMost) {
        auto old = nodes_.begin();
        for (auto it = nodes_.begin(); it != nodes_.end(); ++it) if (it->second.used < old->second.used) old = it;
        nodes_.erase(old);
    }
}

const Entry* of_sector(const std::vector<Entry>& all, sector::Id cell) {
    // (later sources and deeper files stand later in the list; a deeper sector inside the cell speaks for its place all the same)
    const Entry* e = nullptr;
    for (const Entry& q : all) if (sector::contains(q.sector, cell) || sector::contains(cell, q.sector)) {
        if (q.what == Entry::Road || (q.what == Entry::Village && !(q.sector == cell))) continue;      // (a road passes through)
        e = &q;
    }
    return e;
}

static bool read_kept(const std::string& address, const char* ending, size_t most, std::string& text, bool& gone, std::string* error) {
    namespace fs = std::filesystem;
    gone = false;
    const auto slurp = [&](const std::string& path) {
        std::ifstream f(fs::u8path(path), std::ios::binary);
        if (!f) return false;
        std::ostringstream s; s << f.rdbuf(); text = s.str();
        return true;
    };
    if (!url(address)) {
        if (slurp(address)) return true;
        gone = true;
        return false;
    }
    const size_t cut = address.find_last_of('/');
    const std::string copy = res::where("cache:sectors") + "/.register/" + res::hex64(res::fnv1a64(address.data(), address.size())) + ending;
    std::string err; int why = 0;
    if (place_fetch::get_from(address.substr(0, cut), address.substr(cut + 1), copy, most, &err, nullptr, &why)) return slurp(copy);
    if (why == place_fetch::kNotThere) { gone = true; return false; }
    if (error) *error = err;
    return why != place_fetch::kCancelled && slurp(copy);      // (the server is silent: what it said the last time)
}
bool read_address(const std::string& address, std::string& text, bool& gone, std::string* error) { return read_kept(address, ".sectors", kBytesMost, text, gone, error); }
bool read_overview(const std::string& address, std::string& bytes, bool& gone, std::string* error) { return read_kept(address, ".cards", sector_card::kBytesMost, bytes, gone, error); }

}  // namespace vibe::sector_register
