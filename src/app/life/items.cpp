#include "app/life/items.hpp"

#include "core/money.hpp"

#include <cstdlib>
#include <format>
#include <span>

namespace portfolio::app {

namespace {

constexpr int most_dollars = 1'000'000'000;

constexpr ItemRule age{Unit::Age, 0, oldest_age};
constexpr ItemRule on_or_off{Unit::Switch, 0, 1};
constexpr ItemRule cost{Unit::Dollars, 0, most_dollars};
constexpr ItemRule in_or_out{Unit::Dollars, -most_dollars, most_dollars};
constexpr ItemRule growth{Unit::Percent, -20, 30};
constexpr ItemRule part{Unit::Percent, 0, 100};
constexpr ItemRule any_percent{Unit::Percent, -200, 200};

struct Item {
    std::string_view name;
    ItemRule rule;
};

constexpr Item base_items[] = {
    {"current_age", age},
    {"end_age", age},
    {"start", in_or_out},
    {"comp", cost},
    {"married", on_or_off},
    {"tax_drag", part},
    {"crash", part},
    {"own_401k", part},
    {"match_401k", part},
    {"withdraw_tax", {Unit::Percent, 0, 80}},
    {"raise", {Unit::Percent, -5, 20}},
    {"creep", {Unit::Percent, -5, 20}},
    {"bad_growth", growth},
    {"bad_job_years", age},
    {"bad_partner", part},
    {"bad_job_late", age},
    {"bad_job_pay", {Unit::Percent, 0, 99}},
    {"bad_kids_early", age},
    {"bad_lost_age", age},
    {"bad_lost_pay", cost},
    {"bad_ai_age", age},
    {"bad_ai_pay", cost},
    {"bad_kids_cost", {Unit::Percent, 0, 500}},
    {"bad_health_age", age},
    {"bad_health_cost", cost},
    {"bad_inflation", {Unit::Percent, -5, 20}},
    {"bad_creep", {Unit::Percent, -5, 20}},
    {"bad_divorce_age", age},
    {"bad_divorce_share", part},
    {"bad_partner_stops", age},
    {"bad_parent_age", age},
    {"bad_parent_cost", cost},
    {"bad_care_age", age},
    {"bad_care_years", age},
    {"bad_care_cost", cost},
    {"bad_flat_years", age},
    {"bad_home_cost", {Unit::Percent, 0, 500}},
    {"good_job_early", age},
    {"good_side_pay", cost},
    {"good_side_until", age},
    {"good_college", part},
    {"good_home_help", cost},
    {"good_creep", {Unit::Percent, -5, 20}},
    {"good_job_pay", {Unit::Percent, 0, 1'000}},
    {"good_partner", {Unit::Percent, 0, 1'000}},
    {"good_windfall_age", age},
    {"good_windfall", cost},
    {"good_growth", growth},
    {"good_inflation", {Unit::Percent, -5, 20}},
    {"act_spend_less", cost},
    {"act_spend_more", cost},
    {"act_wait_years", age},
    {"act_less_for_years", cost},
    {"act_less_years", {Unit::Age, 1, 60}},
    {"act_more_for_years", cost},
    {"act_more_years", {Unit::Age, 1, 60}},
    {"act_buy", cost},
    {"act_raise", cost},
    {"act_raise_for_years", cost},
    {"act_raise_years", age},
    {"act_401k", part},
    {"act_earn_less", cost},
    {"act_earn_less_always", cost},
    {"plan_b_spending", part},
    {"plan_b_spending_more", {Unit::Percent, 0, 1'000}},
    {"plan_b_leave", cost},
    {"plan_b_rent", cost},
    {"plan_b_home_price", cost},
    {"plan_b_home_early", age},
    {"plan_b_home_wait", age},
    {"plan_b_partner_until", age},
    {"plan_b_retire_age", age},
    {"plan_b_retire", on_or_off},
    {"plan_b_spend_less", on_or_off},
    {"plan_b_spend_more", on_or_off},
    {"right_job_more", on_or_off},
    {"right_partner_more", on_or_off},
    {"right_windfall", on_or_off},
    {"right_growth_more", on_or_off},
    {"right_inflation_less", on_or_off},
    {"plan_b_leave_less", on_or_off},
    {"plan_b_cap_rent", on_or_off},
    {"plan_b_skip_home", on_or_off},
    {"plan_b_cheaper_home", on_or_off},
    {"plan_b_early_home", on_or_off},
    {"plan_b_wait_home", on_or_off},
    {"plan_b_partner_works", on_or_off},
    {"right_job_early", on_or_off},
    {"right_side", on_or_off},
    {"right_college_less", on_or_off},
    {"right_home_help", on_or_off},
    {"right_creep_less", on_or_off},
    {"wrong_divorce", on_or_off},
    {"wrong_partner_stops", on_or_off},
    {"wrong_parent", on_or_off},
    {"wrong_old_care", on_or_off},
    {"wrong_flat", on_or_off},
    {"wrong_home_cost", on_or_off},
    {"wrong_creep", on_or_off},
    {"wrong_job_never", on_or_off},
    {"wrong_job_late", on_or_off},
    {"wrong_job_short", on_or_off},
    {"wrong_job_less", on_or_off},
    {"wrong_job_lost", on_or_off},
    {"wrong_job_replaced", on_or_off},
    {"wrong_marry_never", on_or_off},
    {"wrong_partner", on_or_off},
    {"wrong_kids_early", on_or_off},
    {"wrong_growth", on_or_off},
    {"wrong_kids_cost", on_or_off},
    {"wrong_health", on_or_off},
    {"wrong_crash", on_or_off},
    {"wrong_inflation", on_or_off},
    {"wrong_benefits", on_or_off},
};

constexpr Item decision_items[] = {
    {"on", on_or_off},
    {"from_age", age},
    {"until_age", age},
    {"for_years", age},
    {"from_savings", cost},
    {"comp", cost},
    {"one_off", in_or_out},
    {"leave", cost},
    {"health_until_65", cost},
    {"spending", {Unit::Percent, 0, 200}},
    {"market_drop", part},
    {"benefit_cut", part},
    {"kids_count", {Unit::Age, 1, 8}},
    {"kids_apart", {Unit::Age, 0, 15}},
    {"partner_comp", cost},
    {"partner_pay", cost},
    {"partner_until", age},
    {"partner_savings", in_or_out},
    {"partner_costs", cost},
    {"partner_benefit", cost},
    {"asset_price", cost},
    {"asset_help", cost},
    {"asset_down", part},
    {"asset_growth", growth},
    {"asset_sold", age},
    {"pay_steps", on_or_off},
    {"pension", cost},
    {"asset_rate", {Unit::Percent, 0, 30}},
};

std::optional<ItemRule> find_rule(std::span<const Item> items, std::string_view name) {
    for (const Item& item : items) {
        if (item.name == name) {
            return item.rule;
        }
    }
    return std::nullopt;
}

std::optional<ItemRule> target_rule(std::string_view target) {
    if (target == "growth") {
        return growth;
    }
    if (target == "pay" || target == "retirement" || is_expense(target)) {
        return cost;
    }
    return std::nullopt;
}

std::optional<ItemRule> change_rule(std::string_view target) {
    const std::optional<ItemRule> rule = target_rule(target);
    if (!rule) {
        return std::nullopt;
    }
    return rule->unit == Unit::Percent ? any_percent : in_or_out;
}

}

std::optional<ItemRule> rule_of(std::string_view kind, std::string_view item) {
    if (kind == "base") {
        const std::optional<ItemRule> rule = find_rule(base_items, item);
        return rule ? rule : target_rule(item);
    }
    if (kind != "decision") {
        return std::nullopt;
    }
    if (item.starts_with(set_prefix)) {
        return target_rule(item.substr(set_prefix.size()));
    }
    if (item.starts_with(add_prefix)) {
        return change_rule(item.substr(add_prefix.size()));
    }
    if (const std::optional<ItemRule> rule = find_rule(decision_items, item)) {
        return rule;
    }
    return item.starts_with("kids_") ? std::optional{cost} : std::nullopt;
}

std::expected<std::int64_t, std::string> parse_value(Unit unit, std::string text) {
    std::erase_if(text, [](char c) { return c == ' ' || c == '%'; });
    const auto amount = parse_money(text);
    if (!amount) {
        return std::unexpected(amount.error());
    }
    if (unit == Unit::Age) {
        if (amount->cents % 100 != 0 || amount->cents < 0 || amount->cents > oldest_age * 100) {
            return std::unexpected(std::format("an age has to be a whole number up to {}", oldest_age));
        }
        return amount->cents / 100;
    }
    if (unit == Unit::Percent && std::abs(amount->cents) > any_percent.high * 100) {
        return std::unexpected("a percentage has to be between -200 and 200");
    }
    return amount->cents;
}

std::expected<void, std::string> check_range(const ItemRule& rule, std::int64_t value) {
    const std::int64_t low = std::int64_t{rule.low} * 100;
    const std::int64_t high = std::int64_t{rule.high} * 100;
    if (rule.unit == Unit::Percent && (value < low || value > high)) {
        return std::unexpected(std::format("that has to be between {}% and {}%", rule.low, rule.high));
    }
    if (rule.unit == Unit::Age && (value < rule.low || value > rule.high)) {
        return std::unexpected(std::format("that has to be between {} and {}", rule.low, rule.high));
    }
    if (rule.unit == Unit::Dollars && value < 0 && low == 0) {
        return std::unexpected("that can't be below $0");
    }
    if (rule.unit == Unit::Dollars && std::abs(value) > high) {
        return std::unexpected("that is over $1 billion, so it looks like a typo");
    }
    return {};
}

std::string stored_value(Unit unit, std::int64_t value) {
    switch (unit) {
    case Unit::Age:
        return std::to_string(value);
    case Unit::Switch:
        return value != 0 ? "1" : "0";
    case Unit::Dollars:
    case Unit::Percent:
        break;
    }
    return plain_money(Money{value});
}

bool is_expense(std::string_view item) {
    return item.starts_with(expense_prefix) && item.size() > expense_prefix.size();
}

bool is_end(std::string_view item) {
    return item == "until_age" || item == "for_years" || item == until_decision_item;
}

bool is_timing(std::string_view item) {
    return item == "on" || item == "from_age" || is_end(item);
}

}
