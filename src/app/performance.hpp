/*
 * How the whole portfolio did over time, one entry in every list per date.
 *
 * It covers everything stored, estimated weeks included when asked for. With from,
 * it starts on that exact date, rebuilding what was held then if there is no
 * snapshot or estimate for it, and every return is measured from there.
 *
 * Each period's change in value splits into contributed, income, price, and what
 * could not be told apart. dimensions break the total down four ways. Three add up to
 * it, and Group leaves out labels that have no group, such as cash. Where the transactions cover the period the first two are
 * exact and price is the rest. Otherwise they come from comparing the two snapshots,
 * so has_exact_flows is only true when some period was covered.
 *
 * A period's return is what was earned over the value it opened with plus half of
 * what was put in. growth compounds those, and is what one dollar became.
 * average_invested is the opening value plus each deposit, counted for the part of
 * the time it was there, and dollar_return_bp is what was earned over that.
 */
#pragma once

#include "app/benchmark.hpp"
#include "core/date.hpp"
#include "core/money.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

struct TimelineDate {
    Date date;
    bool is_estimated = false;

    auto operator<=>(const TimelineDate&) const = default;
};

struct AccountFlows {
    std::string account;
    std::vector<Money> contributed;
    std::vector<Money> income;
};

struct LabelledValues {
    std::string label;
    std::vector<Money> values;
};

struct Dimension {
    std::string name;
    std::vector<LabelledValues> series;
};

struct Performance {
    std::vector<TimelineDate> dates;
    std::vector<Money> total;
    std::vector<Money> contributed;
    std::vector<Money> income;
    std::vector<Money> price;
    std::vector<Money> unclassified;
    std::vector<double> period_return;
    std::vector<double> growth;
    std::vector<AccountFlows> accounts;
    std::vector<Dimension> dimensions;
    bool has_exact_flows = false;
    double average_invested = 0.0;
    std::int64_t dollar_return_bp = 0;
    std::vector<Benchmark> benchmarks;
    RiskReport risk;

    Money earned(std::size_t index) const { return income[index] + price[index]; }
};

std::expected<Performance, std::string> performance(const std::filesystem::path& data_dir, bool include_estimates,
                                                    std::optional<Date> from);

}
