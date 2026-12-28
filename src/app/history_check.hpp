/*
 * As a check on the transaction history, each earlier real snapshot is also
 * rebuilt the same way; any share count or cash balance that does not come
 * back to what was actually held is reported as a mismatch. Holdings a
 * snapshot records only by value are not compared. A snapshot can be taken
 * before the broker has posted that day's transactions (a reinvested
 * distribution often lands overnight): when a difference is exactly the
 * transactions dated the snapshot's own day, it is reported as a late posting
 * instead of a mismatch.
 *
 * left_out in HistoryCheck names holdings the weekly history has to leave
 * out, and price_fallbacks those held at a price from far away in time.
 */
#pragma once

#include "app/ledger.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace portfolio::app {

struct ShareMismatch {
    std::string date;
    std::string account;
    std::string symbol;
    std::string held;
    std::string rebuilt;
};

struct Validation {
    std::vector<ShareMismatch> mismatches;
    std::vector<std::string> late_postings;
};

struct HistoryCheck {
    std::size_t transactions = 0;
    std::size_t snapshots_checked = 0;
    std::vector<ShareMismatch> mismatches;
    std::vector<std::string> late_postings;
    std::vector<std::string> left_out;
    std::vector<std::string> price_fallbacks;
};

Validation validate(const Ledger& ledger);
std::expected<HistoryCheck, std::string> check_history(const std::filesystem::path& data_dir);

}
