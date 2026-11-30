/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Minimal fmt-style formatter supporting "{}" placeholders
 *        ({{ and }} escape to literal braces). No third-party dependency.
 */

#pragma once

#include <charconv>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace wolif {
namespace logging {

namespace detail {

inline std::string trimFloatZeros(std::string s) {
    if (s.find('.') == std::string::npos) return s;
    const std::size_t epos = s.find_first_of("eE");
    std::string mantissa = epos == std::string::npos ? s : s.substr(0, epos);
    std::string exponent = epos == std::string::npos ? "" : s.substr(epos);
    while (!mantissa.empty() && mantissa.back() == '0') mantissa.pop_back();
    if (!mantissa.empty() && mantissa.back() == '.') mantissa.pop_back();
    return mantissa + exponent;
}

// --- value -> text ---------------------------------------------------------

inline std::string toText(const char* v) {
    return v ? std::string(v) : std::string("(null)");
}
inline std::string toText(std::string v) { return v; }
inline std::string toText(std::string_view v) { return std::string(v); }
inline std::string toText(char v) { return std::string(1, v); }
inline std::string toText(bool v) { return v ? "true" : "false"; }
inline std::string toText(std::nullptr_t) { return "nullptr"; }

template <typename T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
std::string toText(T v) {
    return std::to_string(v);
}

// Detect whether this standard library supports floating-point to_chars
// (GCC/libstdc++ >= 11, libc++ >= 14, MSVC >= 16.4).
template <typename T, typename = void>
struct has_fp_to_chars : std::false_type {};
template <typename T>
struct has_fp_to_chars<T, std::void_t<decltype(std::to_chars(
                               std::declval<char*>(), std::declval<char*>(),
                               std::declval<T>(), std::chars_format::general))>>
    : std::true_type {};

template <typename T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
std::string toText(T v) {
    if (v != v) return "nan";
    if (v == std::numeric_limits<T>::infinity()) return "inf";
    if (v == -std::numeric_limits<T>::infinity()) return "-inf";
    if constexpr (has_fp_to_chars<T>::value) {
        // shortest round-trip representation ("3.14", not "3.1400000000000001")
        char buf[64];
        const auto res =
            std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::general);
        return std::string(buf, res.ptr);
    } else {
        std::ostringstream oss;
        oss << std::setprecision(std::numeric_limits<T>::max_digits10) << v;
        return trimFloatZeros(oss.str());
    }
}

template <typename T, std::enable_if_t<std::is_pointer_v<T>, int> = 0>
std::string toText(T v) {
    std::ostringstream oss;
    oss << static_cast<const void*>(v);
    return oss.str();
}

template <typename T, std::enable_if_t<!std::is_arithmetic_v<T> && !std::is_pointer_v<T>, int> = 0>
std::string toText(const T& v) {
    std::ostringstream oss;
    oss << v;
    return oss.str();
}

} // namespace detail

/// @brief Replace "{}" placeholders in @p pattern with the text form of @p args.
///        Extra args are ignored; missing args leave the placeholder as-is.
template <typename... Args>
std::string format(const std::string& pattern, Args&&... args) {
    std::vector<std::string> values;
    values.reserve(sizeof...(Args));
    (values.push_back(detail::toText(std::forward<Args>(args))), ...);

    std::string out;
    out.reserve(pattern.size() + 32);
    std::size_t vi = 0;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const char c = pattern[i];
        if (c == '{') {
            if (i + 1 < pattern.size() && pattern[i + 1] == '{') {
                out += '{';
                ++i;
            } else if (i + 1 < pattern.size() && pattern[i + 1] == '}') {
                if (vi < values.size()) out += values[vi++];
                else out += "{}";
                ++i;
            } else {
                out += c;
            }
        } else if (c == '}') {
            if (i + 1 < pattern.size() && pattern[i + 1] == '}') {
                out += '}';
                ++i;
            } else {
                out += c;
            }
        } else {
            out += c;
        }
    }
    return out;
}

inline std::string format(const char* pattern) {
    return pattern ? std::string(pattern) : std::string();
}

inline std::string format(const std::string& pattern) { return pattern; }

template <typename... Args>
std::string format(const char* pattern, Args&&... args) {
    return format(std::string(pattern ? pattern : ""), std::forward<Args>(args)...);
}

} // namespace logging
} // namespace wolif
