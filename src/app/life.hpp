/*
 * What if: where net worth ends up if nothing changes, and after each decision.
 *
 * Everything is in life.csv, one value a row, so new decisions are data and
 * never code:
 *   kind, name, item, value
 *
 * kind "default" holds what an item falls back to: for life now, figures from
 * YNAB; with a decision's name, what its template or the program chose. A row
 * of kind "base" or "decision" is something typed, and wins. A set: default
 * that is empty means no change from life now.
 *
 * kind "base" (no name) is life as it is now:
 *   current_age       empty follows the date of birth; an age here overrides it
 *   end_age           last age shown. Stopping work is a decision like any other
 *   start             starting amount; empty follows today's net worth
 *   growth, tax_drag  yearly growth and the part of it lost to tax, in percent.
 *                     Empty growth follows the mix of stocks and the rest
 *   raise             percent a year that pay, contributions and prices rise
 *   pay, retirement   yearly take-home pay and retirement contributions
 *   expense:NAME      a yearly cost
 *   creep             percent a year these costs rise beyond prices, in years
 *                     with pay. Costs a decision sets do not creep
 *   withdraw_tax      percent lost to tax on money taken from retirement
 *                     accounts; early_penalty more is lost before penalty_age
 *   crash             percent lost in the year used to test earliest; empty
 *                     follows the mix, with stocks falling as in 2008
 * Every one of these has a default when it is missing. retirement falls back
 * to what went into retirement accounts over the last year.
 *
 * kind "decision" is a named set of changes that hold from from_age (empty:
 * now) until just before until_age (empty: for good):
 *   on                1 when it is part of the path
 *   set:TARGET        the target becomes this amount
 *   add:TARGET        the target changes by this amount
 *   one_off           money in, or below zero out, once at from_age
 *   market_drop       percent everything invested falls, once at from_age
 *   spending          percent of every cost that is still spent, other than
 *                     costs this same decision sets, a mortgage and
 *                     health_until_65
 *   health_until_65   a yearly cost that ends when Medicare starts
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
 *
 * Net worth is held in two parts. Retirement accounts receive the retirement
 * contributions and grow without tax drag; everything else goes through open
 * savings. When those are below zero at the start of a year, retirement
 * accounts are drawn on, losing the tax and penalty above.
 *
 * net_worth leaves out what was bought with asset_price, which is in assets
 * less what is still owed on it. Mortgage payments come out of invested.
 * earliest is worked out for a decision that sets pay, such as retiring, as if
 * it were on: the first age it could happen with money lasting to lasts_to
 * (long_life or end_age, whichever is later) and
 * the rest of the path unchanged. earliest_safe is the same with a crash in
 * that first year, which markets do not win back. It stays between the decisions that set pay
 * before and after it, and is empty when no age works.
 * The figures ending in _today have the yearly raise taken back out.
 *
 * set_life with an empty value removes what was typed, which puts an item back
 * on its default and adds the item when it was not there. With kind "default"
 * an empty value removes the item altogether.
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
inline constexpr int medicare_age = 65;
inline constexpr int penalty_age = 60;
inline constexpr double early_penalty = 0.10;
inline constexpr int long_life = 95;
inline constexpr double stock_growth = 0.075;
inline constexpr double other_growth = 0.04;
inline constexpr double stock_crash = 0.37;

struct Holdings {
    Money net_worth;
    Money retirement;
    double stocks = 1.0;
    Money contributed;
};

struct LifeValue {
    std::string item;
    std::int64_t value = 0;
    std::int64_t fallback = 0;
    bool is_typed = true;
};

struct Decision {
    std::string name;
    bool is_on = false;
    std::optional<int> from_age;
    std::optional<int> from_age_fallback;
    bool is_from_age_typed = false;
    std::optional<int> until_age;
    std::vector<LifeValue> effects;
    std::optional<int> earliest;
    std::optional<int> earliest_safe;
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
    int lasts_to = long_life;
    std::int64_t mix_growth = 0;
    std::int64_t mix_crash = 0;
    std::vector<LifeValue> base;
    std::vector<Decision> decisions;
    std::vector<LifeStep> steps;
};

std::expected<Life, std::string> life(const std::filesystem::path& data_dir, const Holdings& today,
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
