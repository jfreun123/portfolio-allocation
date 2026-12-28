/*
 * Where each account's data came from, when, and the total the broker
 * reported are recorded per snapshot in sources/YYYY-MM-DD.csv (account,
 * source, reported_total, as_of) when a snapshot is imported.
 *
 * read_sources is empty when a snapshot has no such file, which is so for one made by
 * hand, and an error when the file is there and cannot be read.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

struct SourceRow {
    std::string account;
    std::string source;
    std::optional<Money> reported_total;
    std::string as_of;
};

std::expected<std::vector<SourceRow>, std::string> read_sources(const std::filesystem::path& data_dir, Date snapshot);
std::expected<void, std::string> write_sources(const std::filesystem::path& data_dir, Date snapshot,
                                               const std::vector<SourceRow>& rows);

}
