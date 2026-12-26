/*
 * Life paths: how net worth could grow under different decisions.
 *
 * Everything is in life.csv, one value a row, so new decisions are data and
 * never code:
 *   kind, name, item, value
 *
 * kind "base" (no name) is life as it is now:
 *   current_age       only used without a date of birth
 *   end_age           last age shown
 *   start             starting amount; empty follows today's net worth
 *   growth, tax_drag  yearly growth and the part of it lost to tax, in percent
 *   volatility        how much a year's growth typically swings, in percent
 *   pay_growth        percent a year, for pay and retirement contributions
 *   inflation         percent a year, for expenses and one-off amounts
 *   pay, retirement   yearly take-home pay and retirement contributions
 *   leave             what should be left at end_age, such as for children
 *   expense:NAME      a yearly cost
 *
 * kind "decision" is a named set of effects that hold from from_age (empty:
 * now) until just before until_age (empty: for good):
 *   set:TARGET        the target becomes this amount
 *   add:TARGET        the target changes by this amount
 *   one_off           money in, or below zero out, once at from_age
 *   asset_price, asset_growth
 *                     something bought outright at from_age, such as a home:
 *                     its price today, and how fast that rises
 * where TARGET is pay, retirement, growth, volatility, leave or expense:NAME. A
 * change to leave still counts after until_age. With several
 * decisions on, every set is applied first, the one that started latest
 * winning (on a tie, the one listed last), and then every add, so adds stack in any order.
 *
 * kind "path" is a named choice of decisions, one row each:
 *   decision:NAME     1
 *
 * Every amount is in today's money and is grown to the year it falls in. A
 * year's invested is pay plus retirement less expenses, and may be below
 * zero. The next year starts with this year's amount grown, plus invested.
 * An amount below zero does not grow; runs_out is the first age it is there.
 * net_worth leaves out what was bought with asset_price, which is in assets.
 * The figures ending in _today have inflation taken out. The first path
 * returned is the base alone.
 *
 * Those figures use the same growth every year. Each path is also run through
 * market_runs made-up market histories. A year's growth in one is
 *   (1 + growth after tax) * exp(volatility * shock) - 1
 * with shocks from a Student t distribution with 5 degrees of freedom, scaled
 * to a standard deviation of 1, so bad years are more common than in a normal
 * distribution. The middle history grows at about the steady rate, and losses
 * are not softened by tax. The seed is fixed and every path meets the same
 * histories, so results repeat and paths differ only by their decisions.
 *   low, middle, high  net worth that 10, 50 and 90 percent of runs are below
 *   lasts              runs that had not gone below zero by that age, in
 *                      hundredths of a percent
 *   lasts_if_slower    the same at the last age, if growth is 2 points lower
 * Pay, expenses and inflation do not vary between runs.
 *   leaves             runs that never ran out and ended with at least the
 *                      goal, counting anything bought with asset_price
 *   endings            runs by net worth at the last age, in even steps from
 *                      zero. Runs that ever went below zero are one bin with
 *                      has_run_out set, and the top 5 percent of the others
 *                      share the last bin, which has no upper end (to is zero)
 *   samples            four of the runs in full: the lowest ending, the middle
 *                      one, the one closest to the average ending (counting
 *                      runs that ran out as zero), and the highest. A year's
 *                      growth is what happened since the year before
 *
 * add_decision fills in a new decision from a template; the templates only
 * choose which effects are listed. The date of birth is kept in profile.csv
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

struct LifeValue {
    std::string item;
    std::int64_t value = 0;
};

struct Decision {
    std::string name;
    std::optional<int> from_age;
    std::optional<int> until_age;
    std::vector<LifeValue> effects;
};

struct LifeYear {
    int age = 0;
    Money invested;
    Money net_worth;
    Money assets;
    Money invested_today;
    Money net_worth_today;
    Money assets_today;
    Money low;
    Money middle;
    Money high;
    Money low_today;
    Money middle_today;
    Money high_today;
    int lasts = 0;
};

struct EndingBin {
    Money from;
    Money to;
    int share = 0;
    bool has_run_out = false;
};

struct SampleYear {
    int age = 0;
    int growth = 0;
    Money net_worth;
    Money net_worth_today;
};

struct SampleRun {
    std::string name;
    std::optional<int> runs_out;
    std::vector<SampleYear> years;
};

inline constexpr int market_runs = 5'000;

struct LifePath {
    std::string name;
    std::vector<std::string> decisions;
    std::optional<int> runs_out;
    int lasts_if_slower = 0;
    Money goal;
    Money goal_today;
    int leaves = 0;
    std::vector<LifeYear> years;
    std::vector<EndingBin> endings;
    std::vector<EndingBin> endings_today;
    std::vector<SampleRun> samples;
};

struct Life {
    std::optional<int> current_age;
    std::vector<LifeValue> base;
    std::vector<Decision> decisions;
    std::vector<LifePath> paths;
};

std::expected<Life, std::string> life(const std::filesystem::path& data_dir, Money todays_net_worth,
                                      std::optional<int> age_from_birth);
std::expected<void, std::string> set_life(const std::filesystem::path& data_dir, const std::string& kind,
                                          const std::string& name, const std::string& item, const std::string& value);
std::expected<void, std::string> rename_life(const std::filesystem::path& data_dir, const std::string& kind,
                                             const std::string& from, const std::string& to);
std::expected<void, std::string> delete_life(const std::filesystem::path& data_dir, const std::string& kind,
                                             const std::string& name);
std::vector<std::string> decision_templates();
std::expected<void, std::string> add_decision(const std::filesystem::path& data_dir, const std::string& template_name,
                                              const std::string& name);

std::expected<std::optional<Date>, std::string> birth_date(const std::filesystem::path& data_dir);
std::expected<void, std::string> set_birth_date(const std::filesystem::path& data_dir, std::optional<Date> date);
int age_on(Date birth, Date day);

}
