/*
 * What a row of life.csv may hold: which items exist, what each is measured in
 * and the range that makes sense. life.hpp explains what every item means.
 *
 * Values are whole numbers: cents, hundredths of a percent, years, or 0 and 1.
 * parse_value reads what was typed and check_range says why a value is refused.
 */
#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace portfolio::app {

inline constexpr int oldest_age = 120;
inline constexpr double whole_percent = 10'000.0;
inline constexpr std::string_view expense_prefix = "expense:";
inline constexpr std::string_view set_prefix = "set:";
inline constexpr std::string_view add_prefix = "add:";
inline constexpr std::string_view set_expense_prefix = "set:expense:";
inline constexpr std::string_view set_rent = "set:expense:Rent / owning";
inline constexpr std::string_view from_savings_item = "from_savings";
inline constexpr std::string_view until_decision_item = "until_decision";

enum class Unit { Age, Dollars, Percent, Switch };

struct ItemRule {
    Unit unit = Unit::Dollars;
    int low = 0;
    int high = 0;
};

std::optional<ItemRule> rule_of(std::string_view kind, std::string_view item);
std::expected<std::int64_t, std::string> parse_value(Unit unit, std::string text);
std::expected<void, std::string> check_range(const ItemRule& rule, std::int64_t value);
std::string stored_value(Unit unit, std::int64_t value);

bool is_expense(std::string_view item);
bool is_end(std::string_view item);
bool is_timing(std::string_view item);

}
