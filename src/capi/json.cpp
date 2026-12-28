#include "capi/json.hpp"

#include <format>

namespace portfolio::capi {

void Json::separate() {
    if (after_key_) {
        after_key_ = false;
        return;
    }
    if (needs_comma_.empty()) {
        return;
    }
    if (needs_comma_.back()) {
        text_ += ',';
    }
    needs_comma_.back() = true;
}

void Json::append_quoted(std::string_view text) {
    text_ += '"';
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            text_ += '\\';
            text_ += c;
        } else if (c == '\n') {
            text_ += "\\n";
        } else if (byte < 0x20) {
            text_ += std::format("\\u{:04x}", byte);
        } else {
            text_ += c;
        }
    }
    text_ += '"';
}

void Json::begin_object() {
    separate();
    text_ += '{';
    needs_comma_.push_back(false);
}

void Json::end_object() {
    text_ += '}';
    needs_comma_.pop_back();
}

void Json::begin_array() {
    separate();
    text_ += '[';
    needs_comma_.push_back(false);
}

void Json::end_array() {
    text_ += ']';
    needs_comma_.pop_back();
}

void Json::key(std::string_view name) {
    separate();
    append_quoted(name);
    text_ += ':';
    after_key_ = true;
}

void Json::string(std::string_view text) {
    separate();
    append_quoted(text);
}

void Json::number(std::int64_t value) {
    separate();
    text_ += std::to_string(value);
}

void Json::boolean(bool value) {
    separate();
    text_ += value ? "true" : "false";
}

void Json::null() {
    separate();
    text_ += "null";
}

void Json::member(std::string_view name, std::string_view text) {
    key(name);
    string(text);
}

void Json::member_number(std::string_view name, std::int64_t value) {
    key(name);
    number(value);
}

void Json::member_count(std::string_view name, std::size_t value) {
    member_number(name, static_cast<std::int64_t>(value));
}

void Json::member_boolean(std::string_view name, bool value) {
    key(name);
    boolean(value);
}

void write_strings(Json& json, std::string_view name, const std::vector<std::string>& values) {
    write_list(json, name, values, [](Json& to, const std::string& value) { to.string(value); });
}

void write_amounts(Json& json, std::string_view name, const std::vector<Money>& values) {
    write_list(json, name, values, [](Json& to, Money value) { to.number(value.cents); });
}

void write_optional(Json& json, std::string_view name, const std::optional<std::int64_t>& value) {
    json.key(name);
    if (value) {
        json.number(*value);
    } else {
        json.null();
    }
}

}
