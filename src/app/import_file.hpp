/*
 * Reads a broker's export into the data folder as a snapshot.
 *
 * An import never stops on something new. An account the data folder has
 * not seen is added to accounts.csv with an unknown tax type, and a symbol
 * it has not seen is added to securities.csv under the Uncategorized
 * category; both are reported so the owner can fill them in afterwards.
 *
 * Every import makes a backup inside the data directory before changing anything.
 *
 * An import also recognises a ticker change by itself. When a symbol the
 * data folder has never seen arrives in an account, and a holding that was
 * there has gone with exactly the same share count and a similar price, the
 * new symbol is recorded as the old one renamed (securities.csv, formerly)
 * and keeps its label, so it is followed instead of looking like a sale and
 * a purchase. A whole-number share count needs the price within 3%; a
 * fractional one within 15%.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

struct ImportSummary {
    std::string source;
    std::size_t account_count = 0;
    Date as_of;
    Money total;
    bool merged = false;
    std::optional<Date> base_date;
    std::vector<std::string> carried_forward;
    std::vector<std::string> warnings;
    std::vector<std::string> added_accounts;
    std::vector<std::string> added_securities;
    std::vector<std::string> renamed;
    std::filesystem::path written;
};

std::expected<ImportSummary, std::string> import_file(const std::filesystem::path& data_dir,
                                                      const std::filesystem::path& export_path);

}
