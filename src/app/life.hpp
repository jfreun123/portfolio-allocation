/*
 * What if: where net worth ends up if nothing changes, and after each decision.
 *
 * Everything is in life.csv, one value a row, so new decisions are data and
 * never code:
 *   kind, name, item, value
 *
 * kind "base" (no name) is life as it is now:
 *   current_age       empty follows the date of birth; an age here overrides it
 *   end_age           last age shown. Stopping work is a decision like any other
 *   start             starting amount; empty follows today's net worth
 *   growth, tax_drag  yearly growth and the part of it lost to tax, in percent
 *   raise             percent a year that pay, contributions and prices rise
 *   pay, retirement   yearly take-home pay and retirement contributions
 *   expense:NAME      a yearly cost
 *
 * kind "decision" is a named set of changes that hold from from_age (empty:
 * now) until just before until_age (empty: for good):
 *   on                1 when it is part of the path
 *   set:TARGET        the target becomes this amount
 *   add:TARGET        the target changes by this amount
 *   one_off           money in, or below zero out, once at from_age
 *   asset_price, asset_growth
 *                     something bought outright at from_age, such as a home:
 *                     its price today, and how fast that rises
 *   asset_down, asset_rate
 *                     with a mortgage: the part of the price paid at once
 *                     (empty: all of it) and the yearly rate on the rest,
 *                     repaid in equal monthly payments over mortgage_years.
 *                     Payments do not rise with prices
 * where TARGET is pay, retirement, growth or expense:NAME.
 *
 * There is one path. steps[0] is life with no decisions, and each later step
 * adds the next decision that is on, in order of age and then of the file, to
 * the step before. Every set is applied first, the latest decision winning,
 * and then every add. decisions keeps the order of the file.
 *
 * Every amount is in today's money and is grown to the year it falls in. A
 * year's invested is pay plus retirement less expenses, and may be below
 * zero. The next year starts with this year's amount grown, plus invested.
 * An amount below zero does not grow; runs_out is the first age it is there.
 * net_worth leaves out what was bought with asset_price, which is in assets
 * less what is still owed on it. Mortgage payments come out of invested.
 * earliest is worked out for a decision that is on and sets pay, such as
 * retiring: the first age it could happen with money lasting to end_age and
 * the rest of the path unchanged. It stays between the decisions that set pay
 * before and after it, and is empty when no age works.
 * The figures ending in _today have the yearly raise taken back out.
 *
 * add_decision fills in a new decision from a template; the templates only
 * choose which changes are listed. The date of birth is kept in profile.csv
 * (item, value).
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

inline constexpr int mortgage_years = 30;

struct LifeValue {
    std::string item;
    std::int64_t value = 0;
};

struct Decision {
    std::string name;
    bool is_on = false;
    std::optional<int> from_age;
    std::optional<int> until_age;
    std::vector<LifeValue> effects;
    std::optional<int> earliest;
};

struct LifeYear {
    int age = 0;
    Money invested;
    Money net_worth;
    Money assets;
    Money invested_today;
    Money net_worth_today;
    Money assets_today;
};

struct LifeStep {
    std::string decision;
    std::optional<int> runs_out;
    std::vector<LifeYear> years;
};

struct Life {
    std::optional<int> current_age;
    std::vector<LifeValue> base;
    std::vector<Decision> decisions;
    std::vector<LifeStep> steps;
};

std::expected<Life, std::string> life(const std::filesystem::path& data_dir, Money todays_net_worth,
                                      std::optional<int> age_from_birth);
std::expected<void, std::string> set_life(const std::filesystem::path& data_dir, const std::string& kind,
                                          const std::string& name, const std::string& item, const std::string& value);
std::vector<std::string> decision_templates();
std::expected<void, std::string> add_decision(const std::filesystem::path& data_dir, const std::string& template_name,
                                              const std::string& name);
std::expected<void, std::string> rename_decision(const std::filesystem::path& data_dir, const std::string& from,
                                                 const std::string& to);
std::expected<void, std::string> delete_decision(const std::filesystem::path& data_dir, const std::string& name);

std::expected<std::optional<Date>, std::string> birth_date(const std::filesystem::path& data_dir);
std::expected<void, std::string> set_birth_date(const std::filesystem::path& data_dir, std::optional<Date> date);
int age_on(Date birth, Date day);

}
