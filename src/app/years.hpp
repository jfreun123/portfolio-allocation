/*
 * The yearly review: one row per calendar year.
 *
 * What the owner types is kept in yearly.csv:
 *   year, income, expenses, contribution, performance, outside, net_worth, notes
 * where any cell but the year may be empty, performance is a percentage and
 * the rest are dollars. outside is money the app does not track, such as a
 * bank account.
 *
 * For each year the transaction history covers from its first day, the app
 * fills in, up to the year's end or the latest snapshot:
 *   contribution  deposits less withdrawals of the chosen account, or of all
 *                 taxable accounts together (all_taxable). Left empty, the
 *                 choice is the taxable account worth the most.
 *   performance   time-weighted return of every account at the chosen
 *                 account's broker, compounded weekly. A week's return is what
 *                 was earned divided by the starting value plus half of the
 *                 week's deposits.
 *   net_worth     the value of every account, plus outside
 * net_worth is also filled in for the year before, from its last day.
 * A typed figure always wins; the filled one is still reported beside it.
 * change compares net worth with the year directly before.
 *
 * set_year stores one cell. An empty value clears it, and a year left with
 * nothing typed is dropped from the file.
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

inline constexpr std::string_view all_taxable = "*";

struct YearFigure {
    std::optional<std::int64_t> typed;
    std::optional<std::int64_t> filled;

    std::optional<std::int64_t> shown() const { return typed ? typed : filled; }
};

struct YearRow {
    int year = 0;
    std::optional<Date> filled_through;
    YearFigure income;
    YearFigure expenses;
    YearFigure contribution;
    YearFigure performance_bp;
    YearFigure outside;
    YearFigure net_worth;
    std::optional<std::int64_t> change;
    std::optional<std::int64_t> change_bp;
    std::string notes;
};

struct YearReview {
    std::string account;
    std::string broker;
    std::vector<std::string> accounts;
    std::vector<YearRow> rows;
};

std::expected<YearReview, std::string> years(const std::filesystem::path& data_dir, const std::string& account);
std::expected<void, std::string> set_year(const std::filesystem::path& data_dir, int year, const std::string& field,
                                          const std::string& value);

}
