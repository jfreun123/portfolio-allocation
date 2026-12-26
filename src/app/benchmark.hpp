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
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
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

bool has_benchmarks(const std::filesystem::path& data_dir);
std::expected<std::vector<Benchmark>, std::string> benchmarks(const std::filesystem::path& data_dir,
                                                              const std::vector<Date>& dates, Money start,
                                                              const std::vector<Deposit>& deposits,
                                                              double average_invested_cents);

}
