/*
 * A calendar day, written and read as YYYY-MM-DD.
 */
#pragma once

#include <chrono>
#include <expected>
#include <string>
#include <string_view>

namespace portfolio {

using Date = std::chrono::year_month_day;

std::expected<Date, std::string> parse_date(std::string_view text);
std::string format_date(Date date);

}
