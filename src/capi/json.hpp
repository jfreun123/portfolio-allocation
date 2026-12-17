/*
 * Just enough JSON writing for the C interface: nested objects and arrays,
 * strings, integers, booleans and null, with commas handled for the caller.
 */
#pragma once

#include <cstdint>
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
    void member_boolean(std::string_view name, bool value);

    const std::string& text() const { return text_; }

private:
    void separate();
    void append_quoted(std::string_view text);

    std::string text_;
    std::vector<bool> needs_comma_;
    bool after_key_ = false;
};

}
