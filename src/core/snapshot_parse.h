#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <system_error>
#include <vector>

namespace KartaCore::SnapshotParse {

inline constexpr size_t kMaxReserveHint = 256;

inline size_t count_lines(std::string_view data) {
    return static_cast<size_t>(std::count(data.begin(), data.end(), '\n')) + 1;
}

inline std::vector<std::string_view> split_tokens(std::string_view line) {
    std::vector<std::string_view> tokens;
    size_t start = 0;
    while (start < line.size()) {
        const auto first = line.find_first_not_of(" \t\r", start);
        if (first == std::string_view::npos)
            break;
        const auto last = line.find_first_of(" \t\r", first);
        if (last == std::string_view::npos) {
            tokens.emplace_back(line.substr(first));
            break;
        }
        tokens.emplace_back(line.substr(first, last - first));
        start = last + 1;
    }
    return tokens;
}

template <typename T>
bool parse_token(std::string_view token, T& out);

template <>
inline bool parse_token<int>(std::string_view token, int& out) {
    if (token.empty())
        return false;
    const auto* begin = token.data();
    const auto* end = token.data() + token.size();
    const auto [ptr, ec] = std::from_chars(begin, end, out);
    return ec == std::errc{} && ptr == end;
}

template <>
inline bool parse_token<unsigned long long>(std::string_view token, unsigned long long& out) {
    if (token.empty())
        return false;
    const auto* begin = token.data();
    const auto* end = token.data() + token.size();
    const auto [ptr, ec] = std::from_chars(begin, end, out);
    return ec == std::errc{} && ptr == end;
}

template <>
inline bool parse_token<double>(std::string_view token, double& out) {
    if (token.empty())
        return false;
    const auto* begin = token.data();
    const auto* end = token.data() + token.size();
    const auto [ptr, ec] = std::from_chars(begin, end, out);
    return ec == std::errc{} && ptr == end && std::isfinite(out);
}

inline bool parse_size_token(std::string_view token, size_t& out) {
    unsigned long long value = 0;
    if (!parse_token(token, value) || value > std::numeric_limits<size_t>::max())
        return false;
    out = static_cast<size_t>(value);
    return true;
}

inline bool parse_key_token(std::string_view token, uintptr_t& out) {
    unsigned long long value = 0;
    if (!parse_token(token, value) || value > std::numeric_limits<uintptr_t>::max())
        return false;
    out = static_cast<uintptr_t>(value);
    return true;
}

inline bool parse_u64_token(std::string_view token, uint64_t& out) {
    unsigned long long value = 0;
    if (!parse_token(token, value) || value > std::numeric_limits<uint64_t>::max())
        return false;
    out = static_cast<uint64_t>(value);
    return true;
}

inline bool parse_bool_token(std::string_view token, bool& out) {
    int value = 0;
    if (!parse_token(token, value))
        return false;
    if (value != 0 && value != 1)
        return false;
    out = value != 0;
    return true;
}

} // namespace KartaCore::SnapshotParse
