// The rule for a saved header (engine/code_hot.h header_rest).
#include "engine/code_hot.h"

#include <cctype>

namespace vibe::hot {

std::string header_rest(const std::string& text) {
    // comments out, white space to one blank
    std::string t; t.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i], n = i + 1 < text.size() ? text[i + 1] : 0;
        if (c == '/' && n == '/') { while (i < text.size() && text[i] != '\n') ++i; t += '\n'; continue; }
        if (c == '/' && n == '*') { i = text.find("*/", i + 2); if (i == std::string::npos) break; ++i; t += ' '; continue; }
        if (c == '"') { t += c; for (++i; i < text.size() && text[i] != '"' && text[i] != '\n'; ++i) { t += text[i]; if (text[i] == '\\' && i + 1 < text.size()) t += text[++i]; } t += '"'; continue; }
        if (c == '\r') continue;
        t += c;
    }
    // statement by statement: one that declares a function goes (not a virtual one: it has a place in a table)
    std::string out, cur;
    auto declares = [](const std::string& s) {
        const size_t open = s.find('('); if (open == std::string::npos || open == 0) return false;
        const std::string head = s.substr(0, open);
        for (const char* no : { "virtual", "=", "using", "typedef", "operator", "#", "{", "[" }) if (head.find(no) != std::string::npos) return false;
        size_t e = head.size(); while (e && std::isspace(uint8_t(head[e - 1]))) --e;
        size_t b = e; while (b && (std::isalnum(uint8_t(head[b - 1])) || head[b - 1] == '_')) --b;
        if (b == e) return false;
        size_t k = b; while (k && std::isspace(uint8_t(head[k - 1]))) --k;
        if (!k) return false;                                       // (no type in front: a macro, a constructor)
        int d = 0; size_t i = open;
        for (; i < s.size(); ++i) { if (s[i] == '(') ++d; if (s[i] == ')' && !--d) break; }
        const std::string tail = i < s.size() ? s.substr(i + 1) : "?";
        std::string word;
        for (char c : tail + " ") { if (std::isspace(uint8_t(c))) { if (!word.empty() && word != "const" && word != "noexcept") return false; word.clear(); } else word += c; }
        return true;
    };
    int paren = 0;
    auto flush = [&](char end) {
        std::string s; for (char c : cur) if (!std::isspace(uint8_t(c))) s += c; else if (!s.empty() && s.back() != ' ') s += ' ';
        while (!s.empty() && s.back() == ' ') s.pop_back();
        const bool gone = end == ';' && declares(s);
        if (!gone) { out += s; if (end) out += end; if (!s.empty() || end) out += '\n'; }
        cur.clear();
    };
    for (size_t i = 0; i < t.size(); ++i) {
        const char c = t[i];
        if (c == '#' && cur.find_first_not_of(" \n\t") == std::string::npos) {      // (a line of the preprocessor's stays whole)
            flush(0); std::string l; while (i < t.size() && (t[i] != '\n' || (!l.empty() && l.back() == '\\'))) l += t[i++]; out += l + '\n'; continue; }
        if (c == '"') { cur += c; for (++i; i < t.size() && t[i] != '"'; ++i) { cur += t[i]; if (t[i] == '\\' && i + 1 < t.size()) cur += t[++i]; } cur += '"'; continue; }
        if (c == '(') ++paren; if (c == ')') --paren;
        if (!paren && (c == ';' || c == '{' || c == '}')) { flush(c); continue; }
        if (!paren && c == ':' && (i + 1 >= t.size() || t[i + 1] != ':') && (i == 0 || t[i - 1] != ':') && cur.find('?') == std::string::npos) {
            const size_t a = cur.find_first_not_of(" \n\t"); const std::string w = a == std::string::npos ? "" : cur.substr(a);
            if (w.rfind("public", 0) == 0 || w.rfind("private", 0) == 0 || w.rfind("protected", 0) == 0) { flush(':'); continue; } }
        cur += c;
    }
    flush(0);
    return out;
}

} // namespace vibe::hot
