/*
 * gains answers "what did each account and each label earn" over the last
 * month, three months, six months, year to date (from the close of 31
 * December) and year, for as far back as the history reaches. Estimates begin
 * on the first Friday of the history, so it is taken to reach up to six days
 * further back than the first of them. Each position's gain is its value at the end, less its value at
 * the start, less the money that went into it: purchases, exchanges in and
 * plan contributions count in, sales and exchanges out count out, and cash
 * it paid (dividends, interest, distributions) or was charged counts as
 * taken out. A fee paid in shares is simply a loss. What an account earned
 * that no position explains (interest on cash, cash fees) is the gain of its
 * cash. The rows therefore add up to exactly what the whole portfolio earned.
 * The rate divides a gain by the money that was in: the starting value plus
 * each amount put in, counted for the part of the period it was there. It is
 * left out when that is under $100. holdings gives the same figures for each
 * position, and one Cash row per account, so the holdings of an account or of
 * a label add up to its row. portfolio_gain is what the whole portfolio
 * earned worked out without looking at any holding (change in value less
 * deposits), for the audit to hold the rows to.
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

struct GainPeriod {
    std::string name;
    Date from;
};

struct GainRow {
    std::string label;
    Money value;
    std::vector<Money> gain;
    std::vector<std::optional<std::int64_t>> rate_bp;
};

struct HoldingGain {
    std::string account;
    std::string category;
    GainRow row;
};

struct GainReport {
    Date to;
    std::vector<GainPeriod> periods;
    std::vector<GainRow> accounts;
    std::vector<GainRow> labels;
    std::vector<HoldingGain> holdings;
    std::vector<Money> portfolio_gain;
    GainRow total;
};

std::expected<GainReport, std::string> gains(const std::filesystem::path& data_dir);

}
