/*
 * Estimated weekly snapshots for the gaps between real ones.
 *
 * Every Friday from a start date to the latest real snapshot is rebuilt (rebuild.hpp)
 * and written to estimates/YYYY-MM-DD.csv, in the same format as real snapshots but
 * never mixed with them: reviews and accuracy checks only ever see real snapshots.
 *
 * This is the only part of the history that changes files. As well as estimates/, it
 * saves each code it matched to a holding in securities.csv as an import_symbol, so
 * later imports know it too, and adds the Uncategorized label when it is missing.
 */
#pragma once

#include "app/history_check.hpp"
#include "core/date.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace portfolio::app {

struct EstimateResult {
    std::size_t weeks = 0;
    std::string first;
    std::string last;
    std::size_t transactions = 0;
    std::vector<std::string> notes;
    std::vector<ShareMismatch> mismatches;
};

std::expected<EstimateResult, std::string> build_estimates(const std::filesystem::path& data_dir, Date start);

}
