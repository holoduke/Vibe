#pragma once
// THE SETTINGS FILE'S VALUES (2026-12-14, agent "outfit_floor"; out of vk_engine/core/settings.cpp so the unit tests read and write
// a value as the game does - tests/test_settings_io.cpp). A line is `key = value`, trimmed; a value is written by write_value and
// read back by parse_value: bool (0 / 1), int, float, glm::vec3 ("x y z"), an enum (its number), std::string (the rest of the
// line - a name such as player_outfit's; empty is allowed).
#include <glm/glm.hpp>

#include <charconv>
#include <cmath>
#include <cstdio>
#include <ostream>
#include <string>
#include <type_traits>

namespace vibe::settings_io {

inline std::string trim(std::string s) {
    auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// "key = value" -> key, value (both trimmed); false when the line has none (a comment, a blank line)
inline bool split_line(std::string line, std::string& key, std::string& value) {
    line = trim(line);
    if (line.empty() || line[0] == '#') return false;
    const auto eq = line.find('=');
    if (eq == std::string::npos) return false;
    key = trim(line.substr(0, eq));
    value = trim(line.substr(eq + 1));
    return true;
}

template <class T> void write_value(std::ostream& o, const T& v) {
    if constexpr (std::is_same_v<T, bool>)            o << (v ? 1 : 0);
    else if constexpr (std::is_same_v<T, float>) {
        // The default stream precision loses metres at distant player positions.
        // Use the shortest decimal that round-trips to the same float.
        char digits[32];
        const auto result = std::to_chars(digits, digits + sizeof(digits), v, std::chars_format::general);
        if (result.ec == std::errc{}) o.write(digits, result.ptr - digits);
        else o.setstate(std::ios::failbit);
    } else if constexpr (std::is_same_v<T, glm::vec3>) {
        write_value(o, v.x); o << ' ';
        write_value(o, v.y); o << ' ';
        write_value(o, v.z);
    }
    else if constexpr (std::is_enum_v<T>)             o << static_cast<int>(v);
    else                                              o << v;
}

// Returns false on a malformed value (the field is left unchanged). May throw (std::stoi / std::stof): the caller catches.
template <class T> bool parse_value(const std::string& s, T& out) {
    if constexpr (std::is_same_v<T, bool>)      { out = std::stoi(s) != 0; }
    else if constexpr (std::is_same_v<T, int>)  { out = std::stoi(s); }
    else if constexpr (std::is_same_v<T, float>) {
        const float f = std::stof(s);
        if (!std::isfinite(f)) return false;   // NaN would also break the autosave change check
        out = f;
    }
    else if constexpr (std::is_same_v<T, std::string>) { out = s; }      // (the line's value, trimmed)
    else if constexpr (std::is_same_v<T, glm::vec3>) {
        glm::vec3 v;
        if (std::sscanf(s.c_str(), "%f %f %f", &v.x, &v.y, &v.z) != 3) return false;
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) return false;
        out = v;
    } else if constexpr (std::is_enum_v<T>) {
        // TerrainBrushMode is the only persisted enum.
        const int m = std::stoi(s);
        if (m < 0 || m > static_cast<int>(T::ZonePaint)) return false;
        out = static_cast<T>(m);
    } else {
        static_assert(sizeof(T) == 0, "settings: add a parse_value overload for this type");
    }
    return true;
}

}  // namespace vibe::settings_io
