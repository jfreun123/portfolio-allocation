/*
 * Lists of names kept in the order they were first seen, and the size of a number
 * whatever its sign.
 */
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio {

constexpr std::int64_t magnitude(std::int64_t value) {
    return value < 0 ? -value : value;
}

inline bool contains(const std::vector<std::string>& values, std::string_view value) {
    return std::ranges::find(values, value) != values.end();
}

inline void add_once(std::vector<std::string>& values, std::string_view value) {
    if (!contains(values, value)) {
        values.emplace_back(value);
    }
}

}
