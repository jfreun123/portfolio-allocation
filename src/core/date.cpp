#include "core/date.hpp"

#include <charconv>
#include <format>

namespace portfolio {

namespace {

bool parse_digits(std::string_view text, int& value) {
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

}

std::expected<Date, std::string> parse_date(std::string_view text) {
    int year = 0;
    int month = 0;
    int day = 0;
    const bool shaped = text.size() == 10 && text[4] == '-' && text[7] == '-';
    if (!shaped || !parse_digits(text.substr(0, 4), year) || !parse_digits(text.substr(5, 2), month) ||
        !parse_digits(text.substr(8, 2), day) || month < 1 || day < 1) {
        return std::unexpected(std::format("'{}' is not a YYYY-MM-DD date", text));
    }
    const auto month_number = static_cast<unsigned>(month);
    const auto day_number = static_cast<unsigned>(day);
    const Date date{std::chrono::year{year}, std::chrono::month{month_number}, std::chrono::day{day_number}};
    if (!date.ok()) {
        return std::unexpected(std::format("'{}' is not a real calendar date", text));
    }
    return date;
}

std::string format_date(Date date) {
    const int year{date.year()};
    const unsigned month{date.month()};
    const unsigned day{date.day()};
    return std::format("{:04}-{:02}-{:02}", year, month, day);
}

}
