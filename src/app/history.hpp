/*
 * Keeping transactions for longer than the source does.
 *
 * A front end fetches a recent window of transactions and hands the file
 * over; merge_transactions folds it into history/transactions.csv. For each
 * account in the fetched file, everything from that account's earliest
 * fetched date on is replaced by what was fetched, so corrections and late
 * postings come through and nothing is counted twice; older rows are kept.
 * An account missing from the fetched file (a broken connection) keeps all
 * its rows. Columns are matched by name, and a column only one side has is
 * left empty for the other.
 *
 * The result is written beside the file and moved into place, so a failure
 * part way leaves the old history as it was.
 */
#pragma once

#include "core/date.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

struct MergeResult {
    std::size_t kept = 0;
    std::size_t fetched = 0;
    std::optional<Date> first;
    std::vector<std::string> symbols;
};

std::expected<MergeResult, std::string> merge_transactions(const std::filesystem::path& data_dir,
                                                           const std::filesystem::path& fetched_path);

}
