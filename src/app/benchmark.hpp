/*
 * What the same money would have done in an index fund.
 *
 * Input, written by a front end into the data directory:
 *   history/benchmarks.csv   symbol, name, date, price
 * where price is the close adjusted for dividends and splits, so a rise in
 * it is the fund's total return with dividends reinvested.
 *
 * For each fund the owner's money is replayed: the starting value buys units
 * at the price on the first date, and every later deposit buys (a withdrawal
 * sells) units at the price on its own date. The price on a date is the
 * latest one on or before it. values holds what those units are worth on
 * each date asked for.
 *
 * return_bp is the fund's own total return from the first date to the last,
 * in hundredths of a percent; it is what the owner's time-weighted return is
 * compared with. dollar_return_bp is what the replayed money earned, divided
 * by the same average money invested used for the owner's own figure.
 *
 * A fund with no price within stale_days before the first date is left out.
 *
 * risk compares how bumpy the ride was. growth is what one dollar in the
 * owner's portfolio became by each date, deposits taken out. Returns are
 * taken Friday to Friday, for the owner and each fund alike, and yearly
 * figures scale them by the 52 weeks in a year:
 *   volatility_bp   standard deviation of the weekly returns
 *   sharpe          average weekly return above the risk-free rate divided by
 *                   the standard deviation of those excess returns
 *   sortino         the same, divided by the size of the weeks below the
 *                   risk-free rate only; absent when there were none
 *   worst_drop_bp   deepest fall from an earlier high, by Friday values
 *   beta            how far it moved when the first fund in the file moved 1
 * sharpe, sortino and beta are in hundredths. The risk-free rate is
 * the return of the fund called risk_free_symbol, a Treasury bill fund kept
 * in the same file and never listed as a benchmark. rows is empty, the owner
 * first otherwise, when there are fewer than fewest_risk_weeks weeks, a
 * Friday is missing, or the risk-free fund or first fund has no prices.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio::app {

struct Deposit {
    Date date;
    Money amount;
};

struct Benchmark {
    std::string symbol;
    std::string name;
    std::vector<Money> values;
    std::int64_t return_bp = 0;
    std::int64_t dollar_return_bp = 0;
};

inline constexpr std::string_view risk_free_symbol = "BIL";
inline constexpr std::size_t fewest_risk_weeks = 25;

struct RiskRow {
    std::string symbol;
    std::string name;
    std::int64_t volatility_bp = 0;
    std::int64_t sharpe = 0;
    std::optional<std::int64_t> sortino;
    std::int64_t worst_drop_bp = 0;
    std::int64_t beta = 0;
};

struct RiskReport {
    std::size_t weeks = 0;
    std::int64_t risk_free_bp = 0;
    std::vector<RiskRow> rows;
};

bool has_benchmarks(const std::filesystem::path& data_dir);
std::expected<std::vector<Benchmark>, std::string> benchmarks(const std::filesystem::path& data_dir,
                                                              const std::vector<Date>& dates, Money start,
                                                              const std::vector<Deposit>& deposits,
                                                              double average_invested_cents);
std::expected<RiskReport, std::string> risk(const std::filesystem::path& data_dir, const std::vector<Date>& dates,
                                            const std::vector<double>& growth);

}
