/*
 * backup copies the data files (not earlier backups, reference files or
 * reports) into a timestamped folder and keeps the newest backups_to_keep.
 */
#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace portfolio::app {

inline constexpr std::size_t backups_to_keep = 30;

std::expected<std::filesystem::path, std::string> backup(const std::filesystem::path& data_dir,
                                                         const std::filesystem::path& destination,
                                                         std::string_view label);

}
