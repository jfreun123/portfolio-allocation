/*
 * Just enough JSON writing for the C interface: nested objects and arrays,
 * strings, integers, booleans and null, with commas handled for the caller.
 *
 * write_list writes each item with a function. The rest write a whole list, or a
 * value that may be missing, under one name.
 */
#pragma once

#include "core/money.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio::capi {

class Json {
public:
    void begin_object();
    void end_object();
    void begin_array();
    void end_array();
    void key(std::string_view name);
    void string(std::string_view text);
    void number(std::int64_t value);
    void boolean(bool value);
    void null();

    void member(std::string_view name, std::string_view text);
    void member_number(std::string_view name, std::int64_t value);
    void member_count(std::string_view name, std::size_t value);
    void member_boolean(std::string_view name, bool value);

    const std::string& text() const { return text_; }

private:
    void separate();
    void append_quoted(std::string_view text);

    std::string text_;
    std::vector<bool> needs_comma_;
    bool after_key_ = false;
};

template <typename Items, typename Write>
void write_list(Json& json, std::string_view name, const Items& items, const Write& write) {
    json.key(name);
    json.begin_array();
    for (const auto& item : items) {
        write(json, item);
    }
    json.end_array();
}

void write_strings(Json& json, std::string_view name, const std::vector<std::string>& values);
void write_amounts(Json& json, std::string_view name, const std::vector<Money>& values);
void write_optional(Json& json, std::string_view name, const std::optional<std::int64_t>& value);

}
