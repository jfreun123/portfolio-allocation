/*
 * verify_against compares a stored snapshot with a broker export obtained
 * some other way, position by position. Share counts must match exactly;
 * prices and cash are compared loosely because the two were read at
 * different moments.
 */
#pragma once

#include "core/date.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace portfolio::app {

struct Mismatch {
    std::string account;
    std::string symbol;
    std::string what;
    std::string in_snapshot;
    std::string in_file;
};

struct Verification {
    std::string source;
    Date file_date;
    Date snapshot_date;
    std::size_t positions_checked = 0;
    std::vector<Mismatch> mismatches;
};

std::expected<Verification, std::string> verify_against(const std::filesystem::path& data_dir,
                                                        const std::filesystem::path& export_path);

}
