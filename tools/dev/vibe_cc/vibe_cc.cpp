// vibe_cc - the compile cache every work folder of the game shares (docs/systems/build-and-release.md "Build speed").
//
//   vibe_cc --root <tree> --build <build folder> [--keep <path>]... -- cl.exe <arguments>
//       stands in front of one compile (CMake: CXX_COMPILER_LAUNCHER of the game's own targets)
//   vibe_cc --stats | --trim <GB> | --zero
//
// WHY NOT ONLY sccache: it cannot cache a compile that uses a precompiled header, and in a hit from another git worktree it
// replays THAT tree's include notes, so Ninja would watch the wrong headers. Here
//   * the precompiled header is made once per machine, in the cache, and every folder compiles against that one - so an
//     object made in one folder links in another (MSVC ties an object to the exact precompiled header it was made with);
//   * paths are kept with the tree's own folder taken out (<R>, <B>) and written back as the paths of the tree that asks.
//
// What is a hit: same compiler, same arguments, same source text, and every header the compiler read then has the same
// content now (the tree's own files: SHA-256; all others - compiler, SDK, dependencies: size and time).
// In every doubtful case the compiler is simply run as it was asked to (plain()).
//   VIBE_CC=off        no cache at all          VIBE_CC_RECACHE=1   compile always, store the result
//   VIBE_CC_DIR=<dir>  the store (default %LOCALAPPDATA%\vibe_build_cache\cc)
// Known limit (as with every cache of this kind): a NEW header that hides one found further down the include path is not seen.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <compressapi.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "cabinet.lib")
namespace fs = std::filesystem;
using std::string;
using std::vector;

static const char* kVersion = "vibe_cc 2";
static const char* kNote = "Note: including file:";
static string g_root, g_build, g_dir;
static vector<string> g_keep;

static string env(const char* n) { char b[32768]; const DWORD k = GetEnvironmentVariableA(n, b, sizeof b); return k && k < sizeof b ? string(b, k) : string(); }

// ---- files ----
static bool read_file(const string& p, string& out) {
    HANDLE h = CreateFileA(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER s{}; GetFileSizeEx(h, &s); out.resize(size_t(s.QuadPart));
    size_t at = 0; bool ok = true;
    while (at < out.size()) { DWORD n = 0; if (!ReadFile(h, &out[at], DWORD(std::min<size_t>(out.size() - at, 1u << 30)), &n, nullptr) || !n) { ok = false; break; } at += n; }
    CloseHandle(h); return ok;
}
static bool write_file(const string& p, const string& d) {
    HANDLE h = CreateFileA(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    size_t at = 0; bool ok = true;
    while (at < d.size()) { DWORD n = 0; if (!WriteFile(h, d.data() + at, DWORD(std::min<size_t>(d.size() - at, 1u << 30)), &n, nullptr)) { ok = false; break; } at += n; }
    if (!CloseHandle(h)) ok = false;
    if (!ok) DeleteFileA(p.c_str());
    return ok;
}
// (written beside its place and moved there: a reader sees a whole file or none)
static bool publish(const string& p, const string& d) {
    const string t = p + "." + std::to_string(GetCurrentProcessId()) + ".tmp";
    if (!write_file(t, d)) return false;
    if (MoveFileExA(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DeleteFileA(t.c_str()); return false;
}
static bool stat_file(const string& p, uint64_t& size, uint64_t& time) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExA(p.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    size = uint64_t(a.nFileSizeHigh) << 32 | a.nFileSizeLow; time = uint64_t(a.ftLastWriteTime.dwHighDateTime) << 32 | a.ftLastWriteTime.dwLowDateTime; return true;
}
static uint64_t now_ft() { FILETIME f; GetSystemTimeAsFileTime(&f); return uint64_t(f.dwHighDateTime) << 32 | f.dwLowDateTime; }
static void touch(const string& p) {       // "used": the clean-up goes by the time (written once an hour at most)
    uint64_t s, t; if (!stat_file(p, s, t) || now_ft() - t < 36000000000ull) return;
    HANDLE h = CreateFileA(p.c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return;
    FILETIME f; GetSystemTimeAsFileTime(&f); SetFileTime(h, nullptr, nullptr, &f); CloseHandle(h);
}
static string sha(const string& d) {
    unsigned char h[32]; if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, PUCHAR(d.data()), ULONG(d.size()), h, 32) != 0) { fprintf(stderr, "vibe_cc: no SHA-256\n"); exit(1); }
    string s; char b[3]; for (int i = 0; i < 20; ++i) { snprintf(b, 3, "%02x", h[i]); s += b; } return s;
}

// ---- paths: the tree's folder out of them and in again ----
static char fold(char c) { return c == '\\' ? '/' : char(c >= 'A' && c <= 'Z' ? c + 32 : c); }
static bool at_path(const string& s, size_t i, const string& p) {     // p stands at s[i], as a whole folder name
    if (p.empty() || s.size() - i < p.size()) return false;
    for (size_t k = 0; k < p.size(); ++k) if (fold(s[i + k]) != fold(p[k])) return false;
    if (i + p.size() == s.size()) return true;
    const char c = s[i + p.size()]; return !(isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.');
}
static bool kept(const string& s, size_t i) { for (auto& k : g_keep) if (at_path(s, i, k)) return true; return false; }
static string norm(const string& s) {
    string o; o.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        if (fold(s[i]) == fold(g_root[0]) && !kept(s, i)) {
            if (at_path(s, i, g_build)) { o += "<B>"; i += g_build.size(); continue; }
            if (at_path(s, i, g_root)) { o += "<R>"; i += g_root.size(); continue; }
        }
        o += s[i++];
    }
    return o;
}
static string back(string p) { for (char& c : p) if (c == '/') c = '\\'; return p; }
static string denorm(const string& s) {
    static const string r = back(g_root), b = back(g_build); string o; o.reserve(s.size() + 4096);
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '<' && i + 2 < s.size() && s[i + 2] == '>' && (s[i + 1] == 'R' || s[i + 1] == 'B')) { o += s[i + 1] == 'R' ? r : b; i += 3; }
        else o += s[i++];
    }
    return o;
}
static bool ours(const string& normed) { return normed.rfind("<R>", 0) == 0 || normed.rfind("<B>", 0) == 0; }

// ---- a file's fingerprint (once per process) ----
static std::map<string, string> g_print;
static vector<string> g_rootdefs;          // the names of definitions (-DNAME="<the tree>...") that hold the tree's own folder
static bool g_uses_root = false;           // ... and a file of ours uses one: its object is this tree's alone
static bool g_dated = false;               // a file of ours asks for the date or time: not to be stored
static string fingerprint(const string& normed) {
    auto it = g_print.find(normed); if (it != g_print.end()) return it->second;
    string f; const string p = denorm(normed);
    if (normed == "=root") return g_print[normed] = sha(norm(g_root) + back(g_root) + back(g_build));
    if (ours(normed)) {
        string d; if (read_file(p, d)) { f = sha(d); if (d.find("__DATE__") != string::npos || d.find("__TIME__") != string::npos || d.find("__TIMESTAMP__") != string::npos) g_dated = true;
            for (auto& n : g_rootdefs) if (d.find(n) != string::npos) g_uses_root = true; }
    } else { uint64_t s, t; if (stat_file(p, s, t)) f = std::to_string(s) + "." + std::to_string(t); }
    return g_print[normed] = f;
}

// ---- running the compiler ----
static string quote(const string& a) {
    if (!a.empty() && a.find_first_of(" \t\"") == string::npos) return a;
    string o = "\""; size_t bs = 0;
    for (char c : a) { if (c == '\\') { ++bs; continue; } if (c == '"') { o.append(bs * 2 + 1, '\\'); bs = 0; o += c; } else { o.append(bs, '\\'); bs = 0; o += c; } }
    o.append(bs * 2, '\\'); return o + "\"";
}
static int run(const vector<string>& args, string* out) {
    string cmd; for (auto& a : args) { if (!cmd.empty()) cmd += ' '; cmd += quote(a); }
    STARTUPINFOA si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{}; HANDLE rd = nullptr, wr = nullptr;
    if (out) {
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE}; if (!CreatePipe(&rd, &wr, &sa, 1 << 20)) return -1;
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = wr; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    }
    if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) { fprintf(stderr, "vibe_cc: cannot start %s\n", args[0].c_str()); return 127; }
    if (out) { CloseHandle(wr); char b[65536]; DWORD n; while (ReadFile(rd, b, sizeof b, &n, nullptr) && n) out->append(b, n); CloseHandle(rd); }
    WaitForSingleObject(pi.hProcess, INFINITE); DWORD rc = 1; GetExitCodeProcess(pi.hProcess, &rc); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); return int(rc);
}
static void say(const string& s) { DWORD n; size_t at = 0; HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE); while (at < s.size() && WriteFile(h, s.data() + at, DWORD(s.size() - at), &n, nullptr) && n) at += n; }
static void count(char c) {                // one letter a compile: h hit, m made, p not for the cache
    HANDLE h = CreateFileA((g_dir + "\\stats").c_str(), FILE_APPEND_DATA, 7, nullptr, OPEN_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return;
    DWORD n; WriteFile(h, &c, 1, &n, nullptr); CloseHandle(h);
}
static int plain(const vector<string>& cl) { count('p'); return run(cl, nullptr); }

static vector<string> includes_of(const string& out) {      // the files of the compiler's include notes, tree folder taken out
    vector<string> v; std::map<string, bool> seen; const size_t kn = strlen(kNote);
    for (size_t i = 0; i < out.size();) {
        size_t e = out.find('\n', i); if (e == string::npos) e = out.size();
        if (out.compare(i, kn, kNote) == 0) {
            size_t a = i + kn; while (a < e && out[a] == ' ') ++a; size_t z = e; while (z > a && (out[z - 1] == '\r' || out[z - 1] == ' ')) --z;
            string p = norm(out.substr(a, z - a)); if (!seen[p]) { seen[p] = true; v.push_back(p); }
        }
        i = e + 1;
    }
    return v;
}

// ---- the store ----
static bool pack(const string& in, string& out) {
    COMPRESSOR_HANDLE c; if (!CreateCompressor(COMPRESS_ALGORITHM_XPRESS, nullptr, &c)) return false;
    SIZE_T n = 0; Compress(c, in.data(), in.size(), nullptr, 0, &n); out.resize(n);
    const bool ok = Compress(c, in.data(), in.size(), out.data(), out.size(), &n); CloseCompressor(c); out.resize(ok ? n : 0); return ok;
}
static bool unpack(const string& in, string& out) {
    DECOMPRESSOR_HANDLE d; if (!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS, nullptr, &d)) return false;
    SIZE_T n = 0; Decompress(d, in.data(), in.size(), nullptr, 0, &n); if (n > (size_t(1) << 31)) { CloseDecompressor(d); return false; }
    out.resize(n); const bool ok = Decompress(d, in.data(), in.size(), out.data(), out.size(), &n) && n == out.size(); CloseDecompressor(d); return ok;
}
static string place(const string& key, const char* ext) { const string d = g_dir + "\\" + key.substr(0, 2); CreateDirectoryA(d.c_str(), nullptr); return d + "\\" + key + ext; }
struct Entry { string result; vector<std::pair<string, string>> deps; };
static vector<Entry> load(const string& file) {            // "E <result>" then "<fingerprint>\t<path>" lines
    vector<Entry> v; string d; if (!read_file(file, d)) return v;
    for (size_t i = 0; i < d.size();) {
        size_t e = d.find('\n', i); if (e == string::npos) break;
        const string l = d.substr(i, e - i); i = e + 1;
        if (l.rfind("E ", 0) == 0) v.push_back({l.substr(2), {}});
        else { const size_t t = l.find('\t'); if (t != string::npos && !v.empty()) v.back().deps.push_back({l.substr(t + 1), l.substr(0, t)}); }
    }
    return v;
}
static string text(const vector<Entry>& v) { string s; for (auto& e : v) { s += "E " + e.result + "\n"; for (auto& d : e.deps) s += d.second + "\t" + d.first + "\n"; } return s; }
static bool holds(const Entry& e) { for (auto& d : e.deps) if (d.second.empty() || fingerprint(d.first) != d.second) return false; return !e.deps.empty(); }
struct Lock { HANDLE h; explicit Lock(const string& key) { h = CreateMutexA(nullptr, FALSE, ("vibe_cc_" + key).c_str()); if (h) WaitForSingleObject(h, 600000); } ~Lock() { if (h) { ReleaseMutex(h); CloseHandle(h); } } };
// The compiler's word on what it read, checked: false = do not store (a file changed while it was being compiled, a date in it).
static bool deps_of(const vector<string>& files, uint64_t began, Entry& e) {
    for (auto& f : files) {
        uint64_t s, t; if (!stat_file(denorm(f), s, t) || t + 10000000ull >= began) return false;
        const string p = fingerprint(f); if (p.empty()) return false; e.deps.push_back({f, p});
    }
    if (g_uses_root) e.deps.push_back({"=root", fingerprint("=root")});
    return !g_dated;
}
static void remember(const string& file, const string& key, const Entry& e) {
    Lock l(key); auto v = load(file); v.erase(std::remove_if(v.begin(), v.end(), [&](const Entry& o) { return o.result == e.result; }), v.end());
    v.insert(v.begin(), e); if (v.size() > 12) v.resize(12); publish(file, text(v));
}

// ---- one command line taken apart ----
struct Cmd { vector<string> cl; int src = -1, fo = -1, fp = -1, yu = -1, yc = -1, fi = -1; bool notes = false; };
static bool sw(const string& a, const char* n) { return a.size() > strlen(n) && (a[0] == '/' || a[0] == '-') && a.compare(1, strlen(n), n) == 0; }
static bool parse(Cmd& c) {
    for (int i = 1; i < int(c.cl.size()); ++i) {
        const string& a = c.cl[i];
        if (a.empty() || a[0] == '@') return false;
        if (a == "-c" || a == "/c") { if (i + 2 != int(c.cl.size())) return false; c.src = i + 1; break; }
        if (a == "/showIncludes" || a == "-showIncludes") c.notes = true;
        else if (sw(a, "Fo")) c.fo = i; else if (sw(a, "Fp")) c.fp = i; else if (sw(a, "Yu")) c.yu = i; else if (sw(a, "Yc")) c.yc = i;
        else if (sw(a, "FI")) { if (c.fi >= 0) return false; c.fi = i; }
        else if (sw(a, "Zi") || sw(a, "ZI") || a == "/Zi" || a == "/ZI" || a == "-Zi" || a == "-ZI") return false;       // (debug information in a file of its own)
    }
    return c.src > 0 && c.fo > 0 && c.notes;
}
static string key_of(const Cmd& c, const string& extra) {
    uint64_t s = 0, t = 0; char full[MAX_PATH] = ""; SearchPathA(nullptr, c.cl[0].c_str(), ".exe", MAX_PATH, full, nullptr); stat_file(full, s, t);
    string k = string(kVersion) + "\n" + full + "\n" + std::to_string(s) + "." + std::to_string(t) + "\n" + env("INCLUDE") + "\n" + env("CL") + "\n" + env("_CL_") + "\n";
    for (int i = 1; i < int(c.cl.size()); ++i) {
        const string& a = c.cl[i];
        if (i == c.fo || sw(a, "Fd") || (c.yc >= 0 && (i == c.fp || i == c.yc || i == c.fi || i == c.src))) continue;
        const string n = norm(a); k += n + "\n";
        if (sw(a, "D") && n != a) g_rootdefs.push_back(a.substr(2, a.find('=') - 2));
    }
    return sha(k + extra);
}

// The precompiled header: made once for the machine under <store>\pch\<key>_<n>\; the build folder's .pch is a note that says where.
static const string kStub = "vibe_cc pch ";
// (a header a dependency wrote into the build folder - the test framework's settings - may be in it: the same text in every folder,
//  checked by its content like any other, and with an include guard)
static const char* deps_ = "<B>\\_deps\\";
static int make_pch(Cmd& c) {
    const string hxx = c.cl[c.yc].substr(3), pch = c.cl[c.fp].substr(3), obj = c.cl[c.fo].substr(3);
    string h; if (c.fi < 0 || !read_file(hxx, h)) return plain(c.cl);
    // the tree's own header(s) it names are copied next to it
    vector<std::pair<string, string>> own; string hs; const string inc = "#include \"";
    for (size_t i = 0; i < h.size();) {
        size_t e = h.find('\n', i); e = e == string::npos ? h.size() : e + 1; string l = h.substr(i, e - i); i = e;
        const size_t q = l.find(inc), z = q == string::npos ? q : l.find('"', q + inc.size());
        if (z != string::npos) {
            const string p = l.substr(q + inc.size(), z - q - inc.size());
            if (ours(norm(p))) { string d; if (!read_file(p, d)) return plain(c.cl); const string n = "own" + std::to_string(own.size()) + ".h"; own.push_back({p, d}); l.replace(q + inc.size(), p.size(), n); }
        }
        hs += l;
    }
    string all = "pch\n" + hs; for (auto& o : own) all += "\n--\n" + o.second;
    const string key = key_of(c, all); const string base = g_dir + "\\pch"; CreateDirectoryA(base.c_str(), nullptr);
    string dir, notes; { Lock lock(key);
        for (int n = 0; n < 100 && dir.empty(); ++n) {
            const string d = base + "\\" + key + "_" + std::to_string(n); auto v = load(d + "\\deps");
            if (v.empty()) {
                std::error_code ec; fs::remove_all(d, ec); if (fs::exists(d, ec)) continue;
                CreateDirectoryA(d.c_str(), nullptr); bool ok = write_file(d + "\\pch.hxx", hs) && write_file(d + "\\pch.cxx", "/* vibe_cc */\n");
                for (size_t k = 0; k < own.size(); ++k) ok = ok && write_file(d + "\\own" + std::to_string(k) + ".h", own[k].second);
                Cmd m = c; m.cl[c.yc] = "/Yc" + d + "\\pch.hxx"; m.cl[c.fi] = "/FI" + d + "\\pch.hxx"; m.cl[c.fp] = "/Fp" + d + "\\pch.pch"; m.cl[c.fo] = "/Fo" + d + "\\pch.obj"; m.cl[c.src] = d + "\\pch.cxx";
                // (a definition with this tree's folder in it stays out of what all trees share: each compile brings its own)
                m.cl.erase(std::remove_if(m.cl.begin() + 1, m.cl.end(), [](const string& a) { return sw(a, "D") && norm(a) != a; }), m.cl.end());
                const uint64_t began = now_ft(); string out; const int rc = ok ? run(m.cl, &out) : 1; Entry e; e.result = "pch"; vector<string> files;
                for (auto& f : includes_of(out)) { if (ours(f) && f.rfind(deps_, 0) != 0) ok = false; if (!at_path(f, 0, d)) files.push_back(f); }        // (it reads more of the tree: not to be shared)
                if (rc != 0 || !ok || !deps_of(files, began, e) || !write_file(d + "\\notes", norm(out)) || !publish(d + "\\deps", text({e}))) { fs::remove_all(d, ec); return plain(c.cl); }
                count('m'); dir = d;
            } else if (holds(v[0])) { count('h'); dir = d; }
        }
    }
    string o; if (dir.empty() || !read_file(dir + "\\pch.obj", o) || !read_file(dir + "\\notes", notes) || (notes = denorm(notes)).empty() || !write_file(obj, o) || !write_file(pch, kStub + dir)) return plain(c.cl);
    touch(dir + "\\deps");
    // the notes for Ninja: the copies' names back to the tree's own files
    string say_; for (size_t i = 0; i < notes.size();) {
        size_t e = notes.find('\n', i); e = e == string::npos ? notes.size() : e + 1; string l = notes.substr(i, e - i); i = e;
        const size_t a = l.find(dir); if (a != string::npos) {
            const size_t w = l.find("\\own", a); if (w != string::npos) { const size_t k = size_t(atoi(l.c_str() + w + 4)); if (k < own.size()) l = l.substr(0, a) + back(own[k].first) + "\r\n"; }
            else l = l.substr(0, a) + back(hxx) + "\r\n";
        }
        say_ += l;
    }
    say(say_); return 0;
}

static int compile(Cmd& c) {
    if (c.yc >= 0) return c.fp >= 0 ? make_pch(c) : plain(c.cl);
    if (c.yu >= 0) {
        string s; if (c.fp < 0 || c.fi < 0) return plain(c.cl);
        const string pch = c.cl[c.fp].substr(3); HANDLE h = CreateFileA(pch.c_str(), GENERIC_READ, 7, nullptr, OPEN_EXISTING, 0, nullptr);
        char b[1024]; DWORD n = 0; if (h != INVALID_HANDLE_VALUE) { ReadFile(h, b, sizeof b, &n, nullptr); CloseHandle(h); } s.assign(b, n);
        if (s.rfind(kStub, 0) != 0) return plain(c.cl);       // (a real precompiled header of this folder's own)
        const string dir = s.substr(kStub.size()); uint64_t a, t;
        if (!stat_file(dir + "\\pch.pch", a, t)) { DeleteFileA(pch.c_str()); fprintf(stderr, "vibe_cc: error: the shared precompiled header is gone (%s). Build again: it is made anew.\n", dir.c_str()); return 1; }
        touch(dir + "\\deps");
        const string old = c.cl[c.yu].substr(3); if (norm(back(c.cl[c.fi].substr(3))) != norm(back(old))) return plain(c.cl);
        c.cl[c.yu] = "/Yu" + dir + "\\pch.hxx"; c.cl[c.fi] = "/FI" + dir + "\\pch.hxx"; c.cl[c.fp] = "/Fp" + dir + "\\pch.pch";
    }
    const string src = c.cl[c.src], obj = c.cl[c.fo].substr(3); string text_; if (!read_file(src, text_)) return plain(c.cl);
    const string key = key_of(c, sha(text_)), list = place(key, ".m");
    if (env("VIBE_CC_RECACHE").empty())
        for (auto& e : load(list)) {
            if (!holds(e)) continue;
            string z, o, out, zo; const string r = place(e.result, ".o");
            // (an object is stored under the hash of its own content: a damaged one is seen here)
            if (!read_file(r, z) || !unpack(z, o) || o.size() < 41 || sha(o.substr(41)) != o.substr(0, 40)) { DeleteFileA(r.c_str()); break; }
            if (!read_file(place(e.result, ".t"), zo) || !unpack(zo, out)) break;
            if (!write_file(obj, o.substr(41))) break;
            touch(r); touch(place(e.result, ".t")); touch(list); count('h'); say(denorm(out)); return 0;
        }
    g_print.clear(); g_dated = g_uses_root = false;         // (looked at again after the compile)
    const uint64_t began = now_ft(); string out; const int rc = run(c.cl, &out); say(out); count('m');
    if (rc != 0) return rc;
    auto files = includes_of(out); if (files.empty() && text_.find("#include \"") != string::npos) return 0;     // (no notes from a file that includes ours: a compiler that speaks another language)
    files.push_back(norm(fs::absolute(src).string())); Entry e; if (!deps_of(files, began, e)) return 0;
    string all = key; for (auto& d : e.deps) all += d.second + d.first; e.result = sha(all);
    string o, z, zo; if (!read_file(obj, o) || !pack(sha(o) + "\n" + o, z) || !pack(norm(out), zo)) return 0;
    if (publish(place(e.result, ".o"), z) && publish(place(e.result, ".t"), zo)) remember(list, key, e);
    return 0;
}

static int stats() {
    string s; read_file(g_dir + "\\stats", s); size_t n[256] = {}; for (unsigned char ch : s) ++n[ch]; uint64_t bytes = 0; size_t files = 0; std::error_code ec;
    for (auto& f : fs::recursive_directory_iterator(g_dir, ec)) if (f.is_regular_file(ec)) { bytes += f.file_size(ec); ++files; }
    const double all = double(n['h'] + n['m']); printf("vibe_cc: %zu compiles taken from the cache, %zu made (%.0f %% saved), %zu not for the cache; %.1f GB in %zu files, %s\n",
        n['h'], n['m'], all > 0 ? 100.0 * double(n['h']) / all : 0.0, n['p'], double(bytes) / 1e9, files, g_dir.c_str());
    return 0;
}
static int trim(double gb) {                                // the longest unused go first; shared precompiled headers after 30 days
    std::error_code ec; const auto now = fs::file_time_type::clock::now(); struct F { fs::file_time_type t; uint64_t n; fs::path p; }; vector<F> v; uint64_t sum = 0, gone = 0;
    for (auto& d : fs::directory_iterator(g_dir, ec)) {
        if (!d.is_directory(ec)) continue;
        if (d.path().filename() == "pch") { for (auto& p : fs::directory_iterator(d.path(), ec)) { auto t = fs::last_write_time(p.path() / "deps", ec); if (!ec && now - t > std::chrono::hours(24 * 30)) fs::remove_all(p.path(), ec); } continue; }
        for (auto& f : fs::directory_iterator(d.path(), ec)) { F x{f.last_write_time(ec), f.file_size(ec), f.path()}; if (x.p.extension() == ".tmp" && now - x.t > std::chrono::hours(2)) { fs::remove(x.p, ec); continue; } sum += x.n; v.push_back(x); }
    }
    std::sort(v.begin(), v.end(), [](const F& a, const F& b) { return a.t < b.t; });
    if (double(sum) > gb * 1e9) for (auto& f : v) { if (double(sum) <= gb * 0.8e9) break; if (fs::remove(f.p, ec)) { sum -= f.n; ++gone; } }
    if (gone) printf("vibe_cc: %llu old files let go, %.1f GB kept\n", (unsigned long long)gone, double(sum) / 1e9);
    return 0;
}

int main(int argc, char** argv) {
    g_dir = env("VIBE_CC_DIR"); if (g_dir.empty()) g_dir = env("LOCALAPPDATA") + "\\vibe_build_cache\\cc"; g_dir = back(g_dir);
    std::error_code ec; if (!fs::is_directory(g_dir, ec)) fs::create_directories(g_dir, ec);
    Cmd c; int i = 1;
    for (; i < argc; ++i) {
        const string a = argv[i]; if (a == "--") { ++i; break; }
        if (a == "--stats") return stats();
        if (a == "--zero") { DeleteFileA((g_dir + "\\stats").c_str()); return 0; }
        if (i + 1 >= argc) { fprintf(stderr, "vibe_cc: %s?\n", a.c_str()); return 2; }
        if (a == "--trim") return trim(atof(argv[i + 1]));
        if (a == "--root") g_root = argv[++i]; else if (a == "--build") g_build = argv[++i]; else if (a == "--keep") g_keep.push_back(argv[++i]);
        else { fprintf(stderr, "vibe_cc: %s?\n", a.c_str()); return 2; }
    }
    for (; i < argc; ++i) c.cl.push_back(argv[i]);
    if (c.cl.empty()) { fprintf(stderr, "vibe_cc: no compiler named\n"); return 2; }
    if (g_root.empty() || env("VIBE_CC") == "off" || !parse(c)) return plain(c.cl);
    return compile(c);
}
